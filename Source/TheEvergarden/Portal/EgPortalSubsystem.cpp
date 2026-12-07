// The Evergarden

#include "Portal/EgPortalSubsystem.h"
#include "Portal/EgPortal.h"
#include "Portal/EgPortalGhost.h"
#include "Character/EgCharacter.h"
#include "Gravity/EgGravityComponent.h"
#include "Tether/EgTetherSolver.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"

namespace EgPortals
{
	/** How often the list of things that can travel is refreshed (s). New crates join within this. */
	static constexpr float GatherInterval = 0.5f;

	static void Say(const FString& Message, const FColor& Color = FColor(255, 200, 60))
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 4.f, Color, Message);
		}
		UE_LOG(LogTemp, Log, TEXT("%s"), *Message);
	}
}

UEgPortalSubsystem* UEgPortalSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UEgPortalSubsystem>() : nullptr;
}

TStatId UEgPortalSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEgPortalSubsystem, STATGROUP_Tickables);
}

bool UEgPortalSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UEgPortalSubsystem::Deinitialize()
{
	for (FTraveller& Traveller : Travellers)
	{
		if (AEgPortalGhost* Ghost = Traveller.Ghost.Get())
		{
			Ghost->Destroy();
		}
	}
	Travellers.Reset();
	Portals.Reset();
	Super::Deinitialize();
}

void UEgPortalSubsystem::RegisterPortal(AEgPortal* Portal)
{
	if (Portal)
	{
		Portals.AddUnique(Portal);
	}
}

void UEgPortalSubsystem::UnregisterPortal(AEgPortal* Portal)
{
	Portals.Remove(Portal);
}

// ------------------------------------------------------------------------------------------------
// Per frame

void UEgPortalSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Portals.RemoveAll([](const TWeakObjectPtr<AEgPortal>& P) { return !P.IsValid(); });

	if (!bTokensSetUp && Portals.Num() > 0)
	{
		SetUpTokens();
	}

	GatherCooldown -= DeltaTime;
	if (GatherCooldown <= 0.f)
	{
		GatherCooldown = EgPortals::GatherInterval;
		GatherTravellers();
	}

	for (FTraveller& Traveller : Travellers)
	{
		UpdateTraveller(Traveller);
	}
}

bool UEgPortalSubsystem::CanTravel(const AActor* Actor)
{
	if (!IsValid(Actor) || Actor->IsA<AEgPortalGhost>())
	{
		return false;
	}
	if (Actor->IsA<ACharacter>())
	{
		return true;
	}
	// Physics objects that carry their own gravity (crates). Ropes have no physics root.
	const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
	return Root && Root->IsSimulatingPhysics() && UEgGravityComponent::FindOn(Actor) != nullptr;
}

FVector UEgPortalSubsystem::GetCentre(const AActor* Actor)
{
	if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent()))
	{
		return Root->Bounds.Origin;
	}
	return Actor->GetActorLocation();
}

float UEgPortalSubsystem::GetRadius(const AActor* Actor)
{
	if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent()))
	{
		return Root->Bounds.SphereRadius;
	}
	return 50.f;
}

void UEgPortalSubsystem::GatherTravellers()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Drop the gone, keep the known (they remember where they were), add the new.
	for (int32 I = Travellers.Num() - 1; I >= 0; --I)
	{
		if (!CanTravel(Travellers[I].Actor.Get()))
		{
			if (AEgPortalGhost* Ghost = Travellers[I].Ghost.Get())
			{
				Ghost->Destroy();
			}
			Travellers.RemoveAtSwap(I);
		}
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!CanTravel(Actor))
		{
			continue;
		}
		const bool bKnown = Travellers.ContainsByPredicate([Actor](const FTraveller& T) { return T.Actor.Get() == Actor; });
		if (!bKnown)
		{
			FTraveller Traveller;
			Traveller.Actor = Actor;
			Traveller.LastCentre = GetCentre(Actor);
			Travellers.Add(Traveller);
		}
	}
}

AEgPortal* UEgPortalSubsystem::FindPortalCrossed(const FVector& From, const FVector& To, FVector* OutHit) const
{
	AEgPortal* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<AEgPortal>& Weak : Portals)
	{
		AEgPortal* Portal = Weak.Get();
		FVector Hit;
		if (Portal && Portal->CanPass() && Portal->CrossesFrontToBack(From, To, &Hit))
		{
			const float DistSq = FVector::DistSquared(From, Hit);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Best = Portal;
				if (OutHit)
				{
					*OutHit = Hit;
				}
			}
		}
	}
	return Best;
}

void UEgPortalSubsystem::UpdateTraveller(FTraveller& Traveller)
{
	AActor* Actor = Traveller.Actor.Get();
	if (!Actor)
	{
		return;
	}

	const FVector Centre = GetCentre(Actor);
	const UEgTetherSolver* Solver = UEgTetherSolver::Get(this);
	const bool bTied = Solver && Solver->IsTiedToRope(Actor);

	if (!bTied)
	{
		if (AEgPortal* Portal = FindPortalCrossed(Traveller.LastCentre, Centre))
		{
			Cross(Actor, Portal);
		}
	}

	Traveller.LastCentre = GetCentre(Actor);
	UpdateGhost(Traveller);
}

void UEgPortalSubsystem::Cross(AActor* Actor, AEgPortal* Portal)
{
	const FTransform T = Portal->GetTransformToPartner();
	const FQuat R = T.GetRotation();

	if (AEgCharacter* Character = Cast<AEgCharacter>(Actor))
	{
		Character->CrossPortal(T);
	}
	else
	{
		UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
		const bool bPhysics = Body && Body->IsSimulatingPhysics();
		const FVector Linear = bPhysics ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
		const FVector Angular = bPhysics ? Body->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;

		Actor->SetActorLocationAndRotation(T.TransformPosition(Actor->GetActorLocation()), R * Actor->GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);

		if (bPhysics)
		{
			Body->SetPhysicsLinearVelocity(R.RotateVector(Linear));
			Body->SetPhysicsAngularVelocityInRadians(R.RotateVector(Angular));
		}
		if (UEgGravityComponent* Gravity = UEgGravityComponent::FindOn(Actor))
		{
			Gravity->RotateGravity(R);
		}
	}

	if (UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		Solver->NotifyPortalCrossing(Actor, Portal);
	}
}

AEgPortal* UEgPortalSubsystem::FindStraddledPortal(const AActor* Actor) const
{
	const FVector Centre = GetCentre(Actor);
	const float Radius = GetRadius(Actor);
	for (const TWeakObjectPtr<AEgPortal>& Weak : Portals)
	{
		AEgPortal* Portal = Weak.Get();
		if (!Portal || !Portal->CanPass())
		{
			continue;
		}
		const float Distance = Portal->GetSignedDistance(Centre);
		if (Distance >= 0.f && Distance < Radius && Portal->IsWithinOpening(Centre, Radius * 0.5f))
		{
			return Portal;
		}
	}
	return nullptr;
}

void UEgPortalSubsystem::UpdateGhost(FTraveller& Traveller)
{
	AActor* Actor = Traveller.Actor.Get();
	AEgPortal* Portal = Actor ? FindStraddledPortal(Actor) : nullptr;
	AEgPortalGhost* Ghost = Traveller.Ghost.Get();

	if (!Portal)
	{
		if (Ghost && !Ghost->IsHidden())
		{
			Ghost->SetActorHiddenInGame(true);
		}
		return;
	}

	if (!Ghost)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.ObjectFlags |= RF_Transient;
		Ghost = GetWorld()->SpawnActor<AEgPortalGhost>(Actor->GetActorLocation(), Actor->GetActorRotation(), Params);
		Traveller.Ghost = Ghost;
	}
	if (Ghost)
	{
		Ghost->SetActorHiddenInGame(false);
		Ghost->SyncFrom(Actor, Portal->GetTransformToPartner());
	}
}

// ------------------------------------------------------------------------------------------------
// Camera

AEgPortal* UEgPortalSubsystem::ResolveCameraView(const FVector& Pivot, FVector& InOutLocation, FQuat& InOutRotation, const AActor* IgnoreActor, float ProbeRadius) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EgPortalCamera), /*bTraceComplex*/ false, IgnoreActor);
	const FCollisionShape Probe = FCollisionShape::MakeSphere(ProbeRadius);
	FHitResult Hit;

	FVector Through;
	AEgPortal* Portal = FindPortalCrossed(Pivot, InOutLocation, &Through);
	if (!Portal)
	{
		// No doorway between body and camera: an ordinary spring-arm probe.
		if (World->SweepSingleByChannel(Hit, Pivot, InOutLocation, FQuat::Identity, ECC_Camera, Probe, Params))
		{
			InOutLocation = Hit.Location;
		}
		return nullptr;
	}

	// Up to the doorway on this side...
	if (World->SweepSingleByChannel(Hit, Pivot, Through, FQuat::Identity, ECC_Camera, Probe, Params))
	{
		InOutLocation = Hit.Location;
		return nullptr;
	}

	// ...then on through it, on the far side.
	const FTransform T = Portal->GetTransformToPartner();
	const FVector From = T.TransformPosition(Through);
	FVector To = T.TransformPosition(InOutLocation);
	if (World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Camera, Probe, Params) && !Hit.bStartPenetrating)
	{
		To = Hit.Location;
	}
	InOutLocation = To;
	InOutRotation = T.GetRotation() * InOutRotation;
	return Portal;
}

// ------------------------------------------------------------------------------------------------
// Tokens

void UEgPortalSubsystem::SetUpTokens()
{
	bTokensSetUp = true;

	// Both ends of a doorway share one state; the end met first decides.
	TSet<const AEgPortal*> Seen;
	TotalTokens = 0;
	for (const TWeakObjectPtr<AEgPortal>& Weak : Portals)
	{
		AEgPortal* Portal = Weak.Get();
		if (!Portal || Seen.Contains(Portal))
		{
			continue;
		}
		Seen.Add(Portal);
		if (AEgPortal* Partner = Portal->GetPartner())
		{
			Seen.Add(Partner);
			Portal->SetOpenState(Portal->IsOpen());
			if (Portal->IsOpen())
			{
				++TotalTokens;
			}
		}
	}
}

int32 UEgPortalSubsystem::CountOpenDoorways() const
{
	TSet<const AEgPortal*> Seen;
	int32 Open = 0;
	for (const TWeakObjectPtr<AEgPortal>& Weak : Portals)
	{
		const AEgPortal* Portal = Weak.Get();
		if (!Portal || Seen.Contains(Portal) || !Portal->GetPartner())
		{
			continue;
		}
		Seen.Add(Portal);
		Seen.Add(Portal->GetPartner());
		if (Portal->IsOpen())
		{
			++Open;
		}
	}
	return Open;
}

int32 UEgPortalSubsystem::GetTokensInHand() const
{
	return FMath::Max(TotalTokens - CountOpenDoorways(), 0);
}

bool UEgPortalSubsystem::CanClose(const AEgPortal* Portal, FString* OutReason) const
{
	if (!Portal)
	{
		return false;
	}
	const AEgPortal* Partner = Portal->GetPartner();

	if (const UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		if (Solver->IsPortalInUse(Portal))
		{
			if (OutReason)
			{
				*OutReason = TEXT("Something is held through this doorway. Let go first.");
			}
			return false;
		}
	}

	// Nothing may be in the opening, at either end.
	for (const FTraveller& Traveller : Travellers)
	{
		const AActor* Actor = Traveller.Actor.Get();
		if (!Actor)
		{
			continue;
		}
		const FVector Centre = GetCentre(Actor);
		const float Radius = GetRadius(Actor);
		for (const AEgPortal* End : { Portal, Partner })
		{
			if (End && FMath::Abs(End->GetSignedDistance(Centre)) < Radius && End->IsWithinOpening(Centre, Radius * 0.5f))
			{
				if (OutReason)
				{
					*OutReason = TEXT("Something is standing in the doorway.");
				}
				return false;
			}
		}
	}
	return true;
}

bool UEgPortalSubsystem::RequestToggle(AEgPortal* Portal)
{
	if (!Portal)
	{
		return false;
	}
	if (!bTokensSetUp)
	{
		SetUpTokens();
	}
	if (!Portal->GetPartner())
	{
		EgPortals::Say(TEXT("This doorway doesn't lead anywhere (it has no linked portal)."), FColor::Red);
		return false;
	}

	if (Portal->IsOpen())
	{
		FString Reason;
		if (!CanClose(Portal, &Reason))
		{
			EgPortals::Say(Reason, FColor::Red);
			return false;
		}
		Portal->SetOpenState(false);
		EgPortals::Say(FString::Printf(TEXT("Doorway closed. Tokens in hand: %d of %d"), GetTokensInHand(), TotalTokens));
		return true;
	}

	if (GetTokensInHand() <= 0)
	{
		EgPortals::Say(TEXT("No token to open this doorway. Close another doorway first."), FColor::Red);
		return false;
	}
	Portal->SetOpenState(true);
	EgPortals::Say(FString::Printf(TEXT("Doorway opened. Tokens in hand: %d of %d"), GetTokensInHand(), TotalTokens));
	return true;
}
