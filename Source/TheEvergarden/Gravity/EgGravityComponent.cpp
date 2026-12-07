// The Evergarden

#include "Gravity/EgGravityComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace EgGravity
{
	static constexpr float DefaultStrength = 980.f;

	/** Directions closer than this (dot product) count as the same down. */
	static constexpr float SameDirectionDot = 0.99999f;
}

UEgGravityComponent::UEgGravityComponent()
{
	// Physics bodies need a push before every physics step.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

UEgGravityComponent* UEgGravityComponent::FindOn(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UEgGravityComponent>() : nullptr;
}

FVector UEgGravityComponent::GetWorldGravity(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return FVector(0.f, 0.f, World ? World->GetGravityZ() : -EgGravity::DefaultStrength);
}

FVector UEgGravityComponent::GetGravityFor(const AActor* Actor)
{
	if (const UEgGravityComponent* Gravity = FindOn(Actor))
	{
		return Gravity->GetGravity();
	}
	return GetWorldGravity(Actor);
}

FVector UEgGravityComponent::GetGravityDirection() const
{
	return Direction.GetSafeNormal(UE_SMALL_NUMBER, FVector(0.f, 0.f, -1.f));
}

float UEgGravityComponent::GetStrength() const
{
	if (Strength > 0.f)
	{
		return Strength;
	}
	const float WorldStrength = FMath::Abs(GetWorldGravity(this).Z);
	return WorldStrength > UE_KINDA_SMALL_NUMBER ? WorldStrength : EgGravity::DefaultStrength;
}

FVector UEgGravityComponent::GetGravity() const
{
	return GetGravityDirection() * GetStrength();
}

void UEgGravityComponent::SetGravityDirection(const FVector& NewDirection)
{
	const FVector NewDir = NewDirection.GetSafeNormal();
	if (NewDir.IsNearlyZero())
	{
		return;
	}

	const bool bChanged = FVector::DotProduct(NewDir, GetGravityDirection()) < EgGravity::SameDirectionDot;
	Direction = NewDir;

	if (HasBegunPlay())
	{
		Apply(bChanged);
		if (bChanged)
		{
			OnGravityChanged.Broadcast(this, GetGravity());
		}
	}
}

void UEgGravityComponent::RotateGravity(const FQuat& Rotation)
{
	const FVector NewDir = Rotation.RotateVector(GetGravityDirection()).GetSafeNormal();
	if (NewDir.IsNearlyZero())
	{
		return;
	}

	const bool bChanged = FVector::DotProduct(NewDir, GetGravityDirection()) < EgGravity::SameDirectionDot;
	Direction = NewDir;

	if (HasBegunPlay())
	{
		Apply(bChanged, /*bKeepFooting*/ true);
		if (bChanged)
		{
			OnGravityChanged.Broadcast(this, GetGravity());
		}
	}
}

void UEgGravityComponent::BeginPlay()
{
	Super::BeginPlay();
	Direction = GetGravityDirection();
	Apply(/*bDirectionChanged*/ false);

	// Characters fall through CharacterMovement and need no per-frame push.
	SetComponentTickEnabled(!GetOwner() || !GetOwner()->IsA<ACharacter>());

	OnGravityChanged.Broadcast(this, GetGravity());
}

UPrimitiveComponent* UEgGravityComponent::GetSimulatingRoot() const
{
	const AActor* Owner = GetOwner();
	UPrimitiveComponent* Root = Owner ? Cast<UPrimitiveComponent>(Owner->GetRootComponent()) : nullptr;
	return Root && Root->IsSimulatingPhysics() ? Root : nullptr;
}

void UEgGravityComponent::Apply(bool bDirectionChanged, bool bKeepFooting)
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	// Characters: CharacterMovement has per-character gravity built in.
	if (const ACharacter* Character = Cast<ACharacter>(Owner))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			Movement->SetGravityDirection(GetGravityDirection());
			if (Strength > 0.f)
			{
				Movement->GravityScale = Strength / FMath::Max(FMath::Abs(GetWorldGravity(this).Z), 1.f);
			}
			// The old floor isn't under us any more: fall toward the new one.
			if (bDirectionChanged && !bKeepFooting && Movement->IsMovingOnGround())
			{
				Movement->SetMovementMode(MOVE_Falling);
			}
		}
		return;
	}

	// Physics objects: keep the engine's gravity when it is the same as ours (it is exact and
	// lets bodies sleep cleanly); otherwise switch it off and push the body ourselves (Tick).
	if (UPrimitiveComponent* Body = GetSimulatingRoot())
	{
		Body->SetEnableGravity(MatchesWorldGravity());
		if (bDirectionChanged)
		{
			Body->WakeAllRigidBodies();
		}
	}
}

bool UEgGravityComponent::MatchesWorldGravity() const
{
	return GetGravity().Equals(GetWorldGravity(this), 0.1f);
}

void UEgGravityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UPrimitiveComponent* Body = GetSimulatingRoot();
	if (!Body || MatchesWorldGravity())
	{
		return;
	}

	// Checked every frame so a body that starts simulating later still falls our way.
	if (Body->IsGravityEnabled())
	{
		Body->SetEnableGravity(false);
	}

	// A sleeping body resting on its floor stays asleep; anything that wakes it wakes gravity too.
	if (Body->RigidBodyIsAwake())
	{
		Body->AddForce(GetGravity(), NAME_None, /*bAccelChange*/ true);
	}
}
