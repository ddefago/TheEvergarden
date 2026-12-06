// The Evergarden

#include "Hands/EgHandsComponent.h"
#include "Tether/EgHandleComponent.h"
#include "Tether/EgTetherSolver.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarEgHandsDebug(
	TEXT("eg.Hands.Debug"),
	1,
	TEXT("Draw arms, hands and reach targets. 0 = off, 1 = on."),
	ECVF_Cheat);

UEgHandsComponent::UEgHandsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	LeftHand.Side = EEgHandSide::Left;
	RightHand.Side = EEgHandSide::Right;
}

void UEgHandsComponent::BeginPlay()
{
	Super::BeginPlay();

	Solver = UEgTetherSolver::Get(this);

	// Run after the character has moved this frame, so hands follow the body without lag.
	if (const ACharacter* Character = Cast<ACharacter>(GetOwner()))
	{
		if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
		{
			AddTickPrerequisiteComponent(Movement);
		}
	}

	for (FEgHand* Hand : { &LeftHand, &RightHand })
	{
		Hand->OffsetFromShoulder = GetRestLocation(Hand->Side) - GetShoulderLocation(Hand->Side);
		Hand->Location = GetRestLocation(Hand->Side);
	}
}

void UEgHandsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseAll();
	Super::EndPlay(EndPlayReason);
}

void UEgHandsComponent::SetReachInput(EEgHandSide Side, float Value)
{
	GetHandMutable(Side).ReachInput = FMath::Clamp(Value, 0.f, 1.f);
}

void UEgHandsComponent::SetGraspInput(EEgHandSide Side, float Value)
{
	GetHandMutable(Side).GraspInput = FMath::Clamp(Value, 0.f, 1.f);
}

void UEgHandsComponent::ReleaseAll()
{
	Release(LeftHand);
	Release(RightHand);
}

bool UEgHandsComponent::IsHoldingAnything() const
{
	return LeftHand.State == EEgHandState::Holding || RightHand.State == EEgHandState::Holding;
}

USceneComponent* UEgHandsComponent::GetBody() const
{
	return GetOwner() ? GetOwner()->GetRootComponent() : nullptr;
}

FVector UEgHandsComponent::GetShoulderLocalOffset(EEgHandSide Side) const
{
	FVector Offset = RightShoulderOffset;
	if (Side == EEgHandSide::Left)
	{
		Offset.Y = -Offset.Y;
	}
	return Offset;
}

FVector UEgHandsComponent::GetShoulderLocation(EEgHandSide Side) const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorTransform().TransformPosition(GetShoulderLocalOffset(Side)) : FVector::ZeroVector;
}

FVector UEgHandsComponent::GetRestLocation(EEgHandSide Side) const
{
	FVector Offset = RestOffset;
	if (Side == EEgHandSide::Left)
	{
		Offset.Y = -Offset.Y;
	}
	const AActor* Owner = GetOwner();
	return GetShoulderLocation(Side) + (Owner ? Owner->GetActorQuat().RotateVector(Offset) : Offset);
}

FVector UEgHandsComponent::GetAimDirection() const
{
	if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		return Pawn->GetControlRotation().Vector();
	}
	return GetOwner() ? GetOwner()->GetActorForwardVector() : FVector::ForwardVector;
}

void UEgHandsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	TickHand(LeftHand, DeltaTime);
	TickHand(RightHand, DeltaTime);

	if (LeftHandVisual)
	{
		LeftHandVisual->SetWorldLocation(LeftHand.Location);
	}
	if (RightHandVisual)
	{
		RightHandVisual->SetWorldLocation(RightHand.Location);
	}

	if (CVarEgHandsDebug.GetValueOnGameThread() > 0)
	{
		DrawDebugHand(LeftHand);
		DrawDebugHand(RightHand);
	}
}

void UEgHandsComponent::TickHand(FEgHand& Hand, float DeltaTime)
{
	const FVector Shoulder = GetShoulderLocation(Hand.Side);

	// Holding: the only decisions are "still holding?" and "how long is the tether?".
	if (Hand.State == EEgHandState::Holding)
	{
		const UEgHandleComponent* Handle = Hand.Held.Get();
		if (!Handle || !Handle->bEnabled || Hand.GraspInput < GripThreshold)
		{
			Release(Hand);
		}
		else
		{
			const float SqueezeRange = FMath::Max(1.f - SqueezeStart, UE_KINDA_SMALL_NUMBER);
			const float Squeeze = FMath::Clamp((Hand.GraspInput - SqueezeStart) / SqueezeRange, 0.f, 1.f);
			const float TargetLength = FMath::Lerp(ArmLength, MinLength, Squeeze);

			Hand.Length = FMath::FInterpConstantTo(Hand.Length, TargetLength, DeltaTime, SqueezeSpeed);
			if (UEgTetherSolver* S = Solver.Get())
			{
				S->SetMaxLength(Hand.TetherId, Hand.Length);
			}
			Hand.Location = Handle->GetGripLocation();
			return;
		}
	}

	// Not holding: reach toward a handle, or rest.
	const bool bReaching = Hand.ReachInput > 0.5f;
	Hand.State = bReaching ? EEgHandState::Reaching : EEgHandState::Idle;

	FVector Goal;
	if (bReaching)
	{
		UEgHandleComponent* Best = FindBestHandle(Hand);
		Hand.Target = Best;
		Goal = Best ? Best->GetGripLocation() : Shoulder + GetAimDirection() * ArmLength;
	}
	else
	{
		Hand.Target = nullptr;
		Goal = GetRestLocation(Hand.Side);
	}

	const FVector GoalOffset = (Goal - Shoulder).GetClampedToMaxSize(ArmLength);
	Hand.OffsetFromShoulder = FMath::VInterpConstantTo(Hand.OffsetFromShoulder, GoalOffset, DeltaTime, ReachSpeed).GetClampedToMaxSize(ArmLength);
	Hand.Location = Shoulder + Hand.OffsetFromShoulder;

	// Close on the handle once the hand is on it and grasp is pressed. Holding grasp while
	// reaching catches the handle as soon as the hand arrives (useful while falling).
	if (UEgHandleComponent* Target = Hand.Target.Get())
	{
		if (Hand.GraspInput >= GripThreshold && FVector::Dist(Hand.Location, Target->GetGripLocation()) <= Target->GripRadius)
		{
			Grab(Hand, Target);
		}
	}
}

UEgHandleComponent* UEgHandsComponent::FindBestHandle(const FEgHand& Hand) const
{
	const UEgTetherSolver* S = Solver.Get();
	const UWorld* World = GetWorld();
	if (!S || !World)
	{
		return nullptr;
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);
	const FVector Aim = GetAimDirection();
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(ReachConeHalfAngle));
	const FEgHand& Other = GetOtherHand(Hand.Side);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EgHandReach), /*bTraceComplex*/ false, GetOwner());

	UEgHandleComponent* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();

	for (const TWeakObjectPtr<UEgHandleComponent>& WeakHandle : S->GetHandles())
	{
		UEgHandleComponent* Handle = WeakHandle.Get();
		if (!Handle || !Handle->bEnabled)
		{
			continue;
		}

		const FVector Grip = Handle->GetGripLocation();
		const FVector ToHandle = Grip - Shoulder;
		const float Dist = ToHandle.Size();
		if (Dist > ArmLength + Handle->GripRadius)
		{
			continue;
		}

		// Must be roughly where the player is looking (anything very close is always fine).
		const FVector Dir = Dist > UE_KINDA_SMALL_NUMBER ? ToHandle / Dist : Aim;
		const float CosAngle = FVector::DotProduct(Dir, Aim);
		if (Dist > 30.f && CosAngle < CosCone)
		{
			continue;
		}

		// No reaching through walls.
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Shoulder, Grip, ECC_Visibility, Params))
		{
			const bool bHitHandleOwner = Hit.GetActor() && Hit.GetActor() == Handle->GetOwner();
			if (!bHitHandleOwner && Hit.Distance < Dist - Handle->GripRadius)
			{
				continue;
			}
		}

		// Prefer close and centred; prefer handles the other hand isn't already holding, so
		// alternating hands naturally picks the next rung.
		const float Angle = FMath::Acos(FMath::Clamp(CosAngle, -1.f, 1.f));
		float Score = Dist / ArmLength + Angle / FMath::DegreesToRadians(ReachConeHalfAngle);
		if (Other.State == EEgHandState::Holding && Other.Held.Get() == Handle)
		{
			Score += 1.f;
		}

		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Handle;
		}
	}

	return Best;
}

void UEgHandsComponent::Grab(FEgHand& Hand, UEgHandleComponent* Handle)
{
	UEgTetherSolver* S = Solver.Get();
	USceneComponent* Body = GetBody();
	if (!S || !Body || !Handle)
	{
		return;
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);
	Hand.Length = FMath::Min(FVector::Dist(Shoulder, Handle->GetGripLocation()), ArmLength);
	Hand.TetherId = S->AddTether(Body, GetShoulderLocalOffset(Hand.Side), Handle, Hand.Length);
	if (Hand.TetherId == INDEX_NONE)
	{
		return;
	}

	Hand.Held = Handle;
	Hand.Target = nullptr;
	Hand.State = EEgHandState::Holding;
	Hand.Location = Handle->GetGripLocation();

	OnGrip.Broadcast(Hand.Side, Handle);
}

void UEgHandsComponent::Release(FEgHand& Hand)
{
	if (Hand.State != EEgHandState::Holding)
	{
		return;
	}

	UEgHandleComponent* Handle = Hand.Held.Get();

	if (UEgTetherSolver* S = Solver.Get())
	{
		S->RemoveTether(Hand.TetherId);
	}

	Hand.TetherId = INDEX_NONE;
	Hand.Held = nullptr;
	Hand.State = EEgHandState::Idle;
	Hand.OffsetFromShoulder = (Hand.Location - GetShoulderLocation(Hand.Side)).GetClampedToMaxSize(ArmLength);

	OnRelease.Broadcast(Hand.Side, Handle);
}

void UEgHandsComponent::DrawDebugHand(const FEgHand& Hand) const
{
#if ENABLE_DRAW_DEBUG
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);
	FColor Color = FColor(160, 160, 160);
	if (Hand.State == EEgHandState::Reaching)
	{
		Color = FColor::Yellow;
	}
	else if (Hand.State == EEgHandState::Holding)
	{
		Color = Hand.Length < ArmLength - 1.f ? FColor::Orange : FColor::Green;
	}

	DrawDebugLine(World, Shoulder, Hand.Location, Color, false, -1.f, SDPG_Foreground, 2.f);

	if (const UEgHandleComponent* Target = Hand.Target.Get())
	{
		DrawDebugSphere(World, Target->GetGripLocation(), Target->GripRadius, 8, FColor::Yellow, false, -1.f, SDPG_Foreground, 1.f);
	}
#endif
}
