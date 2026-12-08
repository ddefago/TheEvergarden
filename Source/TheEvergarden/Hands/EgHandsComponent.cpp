// The Evergarden

#include "Hands/EgHandsComponent.h"
#include "Tether/EgHandleComponent.h"
#include "Tether/EgTetherSolver.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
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
		Hand->BodyAnchor = GetShoulderLocalOffset(Hand->Side);

		// Each hand's grip point for edges. Hands never reach for it; it's attached to an edge
		// while the hand holds one.
		if (AActor* Owner = GetOwner())
		{
			const FName GripName = Hand->Side == EEgHandSide::Left ? TEXT("LeftEdgeGrip") : TEXT("RightEdgeGrip");
			UEgHandleComponent* Grip = NewObject<UEgHandleComponent>(Owner, GripName);
			Grip->bReachable = false;
			Grip->bIsEdgeGripPoint = true;
			Grip->SetWorldLocation(Hand->Location);
			Grip->RegisterComponent();
			Hand->EdgeGrip = Grip;
		}
	}
}

namespace
{
	/** Does the handle sit on something fixed (not on a physics object)? Only fixed handles press. */
	bool IsOnFixedThing(const UEgHandleComponent* Handle)
	{
		for (const USceneComponent* C = Handle; C; C = C->GetAttachParent())
		{
			if (const UPrimitiveComponent* Prim = Cast<UPrimitiveComponent>(C))
			{
				if (Prim->IsSimulatingPhysics())
				{
					return false;
				}
			}
		}
		return true;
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

void UEgHandsComponent::SetSqueezeInput(EEgHandSide Side, float Value)
{
	GetHandMutable(Side).SqueezeInput = FMath::Clamp(Value, 0.f, 1.f);
}

void UEgHandsComponent::ReleaseAll()
{
	Release(LeftHand);
	Release(RightHand);
}

void UEgHandsComponent::OnOwnerCrossedPortal(const FQuat& Rotation)
{
	for (FEgHand* Hand : { &LeftHand, &RightHand })
	{
		// Offsets are kept in world space: turn them with the body so a free hand stays put.
		Hand->OffsetFromShoulder = Rotation.RotateVector(Hand->OffsetFromShoulder);
	}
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

	// Both hands squeezing for a moment = press up. Passing the squeeze from one hand to the
	// other (shimmying) overlaps briefly, and mustn't start a mantle.
	BothSqueezeTime = GetSqueezeAmount(LeftHand) > 0.f && GetSqueezeAmount(RightHand) > 0.f ? BothSqueezeTime + DeltaTime : 0.f;

	// The shimmy way lasts while both hands stay on one ledge, until you hang freely (no squeeze
	// on either hand) for ShimmyResetTime; then the next reach picks the way again.
	const bool bNoSqueeze = GetSqueezeAmount(LeftHand) <= 0.f && GetSqueezeAmount(RightHand) <= 0.f;
	FreeHangTime = bNoSqueeze ? FreeHangTime + DeltaTime : 0.f;
	const UEgHandleComponent* LeftEdge = LeftHand.HeldEdge.Get();
	if (!LeftEdge || LeftEdge != RightHand.HeldEdge.Get() || FreeHangTime >= ShimmyResetTime)
	{
		ShimmyDirection = 0;
	}

	TickHand(LeftHand, DeltaTime);
	TickHand(RightHand, DeltaTime);
	UpdateTieGesture();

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

float UEgHandsComponent::GetSqueezeAmount(const FEgHand& Hand) const
{
	const float SqueezeRange = FMath::Max(1.f - SqueezeDeadZone, UE_KINDA_SMALL_NUMBER);
	return FMath::Clamp((Hand.SqueezeInput - SqueezeDeadZone) / SqueezeRange, 0.f, 1.f);
}

void UEgHandsComponent::TickHand(FEgHand& Hand, float DeltaTime)
{
	const FVector Shoulder = GetShoulderLocation(Hand.Side);

	// Holding: the only decisions are "still holding?" and "how long is the tether?".
	if (Hand.State == EEgHandState::Holding)
	{
		if (Hand.HeldRopeId != INDEX_NONE)
		{
			if (TickRopeHold(Hand, DeltaTime))
			{
				return;
			}
			Release(Hand);
		}
		else
		{
			UEgHandleComponent* Handle = Hand.Held.Get();
			const bool bOnEdge = Handle && Handle == Hand.EdgeGrip;
			const UEgHandleComponent* Edge = Hand.HeldEdge.Get();
			const bool bEdgeLost = bOnEdge && (!Edge || !Edge->bEnabled || !Edge->IsEdgeGrippable());
			if (!Handle || !Handle->bEnabled || Hand.ReachInput < 0.5f || bEdgeLost)
			{
				Release(Hand);
			}
			else
			{
				const float Squeeze = GetSqueezeAmount(Hand);

				// Ledges have friction: a hand on an edge stays where it closed, and the body's
				// momentum swings it instead (Daniel, 2026-12-08). It only moves to shimmy.
				if (bOnEdge && Squeeze <= 0.f)
				{
					TickEdgeShimmy(Hand, *Edge, Shoulder, DeltaTime);
				}

				// Something loose (a crate) is only pulled in to arm's bend, never into the body,
				// where the two collide and fling each other about.
				const float MinHere = IsOnFixedThing(Handle) ? MinLength : FMath::Max(MinLength, MinLengthOnLoose);
				const float TargetLength = FMath::Lerp(ArmLength, MinHere, Squeeze);
				Hand.Length = FMath::FInterpConstantTo(Hand.Length, TargetLength, DeltaTime, SqueezeSpeed);
				if (UEgTetherSolver* S = Solver.Get())
				{
					S->SetMaxLength(Hand.TetherId, Hand.Length);
				}
				const UEgHandleComponent* Pressed = bOnEdge ? Edge : Handle;
				UpdatePress(Hand, Handle, Pressed->bCanPressUp && IsOnFixedThing(Handle), Squeeze, DeltaTime);
				Hand.Location = Handle->GetGripLocation();

				// A full squeeze works the handle (a doorway knob opens or closes its doorway).
				const bool bFullSqueeze = Squeeze >= TieSqueezeThreshold && !bOnEdge;
				if (bFullSqueeze && !Hand.bHandleSqueezeLatched)
				{
					Hand.bHandleSqueezeLatched = true;
					if (UEgHandleComponent* Squeezed = Hand.Held.Get())
					{
						Squeezed->OnSqueezed.Broadcast(Squeezed);
					}
				}
				else if (!bFullSqueeze)
				{
					Hand.bHandleSqueezeLatched = false;
				}
				return;
			}
		}
	}

	// Not holding: reach toward a handle or rope, or rest.
	const bool bReaching = Hand.ReachInput > 0.5f;
	Hand.State = bReaching ? EEgHandState::Reaching : EEgHandState::Idle;

	FGripTarget Best;
	FVector Goal;
	float MaxReach = ArmLength;
	if (bReaching)
	{
		Best = FindBestGrip(Hand);
		Goal = Best.IsSet() ? Best.Location : Shoulder + GetAimDirection() * ArmLength;
		if (Best.IsSet())
		{
			MaxReach = Best.MaxReach;
		}
	}
	else
	{
		Goal = GetRestLocation(Hand.Side);
	}
	Hand.Target = Best.Handle;
	Hand.TargetLocation = Best.Location;
	Hand.TargetRopeId = Best.RopeId;
	Hand.TargetRopeDistance = Best.RopeDistance;

	const FVector GoalOffset = (Goal - Shoulder).GetClampedToMaxSize(MaxReach);
	Hand.OffsetFromShoulder = FMath::VInterpConstantTo(Hand.OffsetFromShoulder, GoalOffset, DeltaTime, ReachSpeed).GetClampedToMaxSize(MaxReach);
	Hand.Location = Shoulder + Hand.OffsetFromShoulder;

	// Reaching and grabbing are one action: the hand closes as soon as it arrives.
	if (Best.IsSet() && FVector::Dist(Hand.Location, Best.Location) <= Best.Radius)
	{
		if (Best.Handle)
		{
			Grab(Hand, Best.Handle, Best.Location);
		}
		else
		{
			GrabRope(Hand, Best.RopeId, Best.RopeDistance);
		}
	}
}

bool UEgHandsComponent::TickRopeHold(FEgHand& Hand, float DeltaTime)
{
	UEgTetherSolver* S = Solver.Get();
	const FEgRopeState* Rope = S ? S->FindRope(Hand.HeldRopeId) : nullptr;
	if (!Rope || Hand.ReachInput < 0.5f || !S->FindTether(Hand.TetherId))
	{
		return false;
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);

	// Squeeze is binary on a rope for now: any squeeze fixes the hand. Its depth still pulls,
	// exactly as on a handle.
	const float Squeeze = GetSqueezeAmount(Hand);
	const bool bPinned = Squeeze > 0.f;
	const float TargetLength = FMath::Lerp(ArmLength, MinLength, Squeeze);
	Hand.Length = FMath::FInterpConstantTo(Hand.Length, TargetLength, DeltaTime, SqueezeSpeed);

	if (bPinned)
	{
		Hand.bRopeReaching = false;
	}
	else if (Hand.bRopePinned)
	{
		// Just unclenched: the hand picks up its reach again and stretches along the rope, as
		// when it first closed on it (Daniel, 2026-12-08). Climbing = squeeze to pull up, let go
		// to reach higher, without letting go of the rope.
		Hand.RopeReachDirection = ChooseRopeReachDirection(*Rope, Hand.RopeDistance);
		Hand.bRopeReaching = Hand.RopeReachDirection != 0;
	}

	if (Hand.bRopeReaching)
	{
		// Just closed on the rope: keep reaching along it until the arm is straight or the rope ends.
		const float Next = FMath::Clamp(Hand.RopeDistance + Hand.RopeReachDirection * ReachSpeed * DeltaTime, 0.f, Rope->Length);
		if (Next != Hand.RopeDistance && FVector::Dist(Shoulder, S->GetRopePointForTether(Hand.TetherId, Next)) <= ArmLength)
		{
			Hand.RopeDistance = Next;
		}
		else
		{
			Hand.bRopeReaching = false;
		}
	}
	else if (!bPinned)
	{
		// The rope runs through the fingers: the hand stays where the arm holds it, and finds
		// the rope there. Fall, and the hand slides up the rope until it reaches the end.
		const FVector Desired = Shoulder + Hand.OffsetFromShoulder;
		float NewDistance = S->FindNearestRopeDistanceForTether(Hand.TetherId, Desired, Hand.RopeDistance, RopeSlideWindow);

		// And when you walk away from a knot, the rope is pulled through your hand: there must
		// always be at least enough rope between the knot and your hand to reach your shoulder.
		// This is what slides the hand to the end, where it starts to pull.
		// (Knots measured on the body's side of any doorway the rope runs through.)
		const float MinFromStart = Rope->IsTied(EEgRopeEnd::Start)
			? FVector::Dist(Shoulder, S->GetRopePointForTether(Hand.TetherId, 0.f)) - Hand.Length : 0.f;
		const float MinFromEnd = Rope->IsTied(EEgRopeEnd::End)
			? FVector::Dist(Shoulder, S->GetRopePointForTether(Hand.TetherId, Rope->Length)) - Hand.Length : 0.f;
		if (MinFromStart + MinFromEnd <= Rope->Length)
		{
			NewDistance = FMath::Clamp(NewDistance, FMath::Max(MinFromStart, 0.f), Rope->Length - FMath::Max(MinFromEnd, 0.f));
		}
		Hand.RopeDistance = FMath::Clamp(NewDistance, 0.f, Rope->Length);
	}

	Hand.bRopePinned = bPinned;
	S->SetRopeGrip(Hand.TetherId, Hand.RopeDistance, bPinned);
	S->SetMaxLength(Hand.TetherId, Hand.Length);

	Hand.Location = S->GetRopePointForTether(Hand.TetherId, Hand.RopeDistance);
	Hand.OffsetFromShoulder = (Hand.Location - Shoulder).GetClampedToMaxSize(ArmLength);
	return true;
}

UEgHandsComponent::FGripTarget UEgHandsComponent::FindBestGrip(const FEgHand& Hand) const
{
	FGripTarget Best;

	const UEgTetherSolver* S = Solver.Get();
	const UWorld* World = GetWorld();
	if (!S || !World)
	{
		return Best;
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);
	const FVector Aim = GetAimDirection();
	const FVector Up = GetOwner() ? GetOwner()->GetActorUpVector() : FVector::UpVector;
	const float CosCone = FMath::Cos(FMath::DegreesToRadians(ReachConeHalfAngle));
	const FEgHand& Other = GetOtherHand(Hand.Side);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EgHandReach), /*bTraceComplex*/ false, GetOwner());

	float BestScore = TNumericLimits<float>::Max();

	// Scores one candidate; returns false if it can't be reached at all.
	// CandidateOwner: an actor the reach may pass through to get there (a ring's own mesh). Edges
	// pass none, so a hand never reaches a block's far edge through the block.
	auto Consider = [&](const FGripTarget& Candidate, const AActor* CandidateOwner, float ExtraScore)
	{
		const FVector ToGrip = Candidate.Location - Shoulder;
		const float Dist = ToGrip.Size();
		if (Dist > Candidate.MaxReach + Candidate.Radius)
		{
			return;
		}

		// Must be roughly where the player is looking (anything very close is always fine).
		const FVector Dir = Dist > UE_KINDA_SMALL_NUMBER ? ToGrip / Dist : Aim;
		const float CosAngle = FVector::DotProduct(Dir, Aim);
		if (Dist > 30.f && CosAngle < CosCone)
		{
			return;
		}

		// No reaching through walls.
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Shoulder, Candidate.Location, ECC_Visibility, Params))
		{
			const bool bHitOwner = CandidateOwner && Hit.GetActor() == CandidateOwner;
			if (!bHitOwner && Hit.Distance < Dist - Candidate.Radius)
			{
				return;
			}
		}

		// Prefer close and centred.
		const float Angle = FMath::Acos(FMath::Clamp(CosAngle, -1.f, 1.f));
		const float Score = Dist / ArmLength + Angle / FMath::DegreesToRadians(ReachConeHalfAngle) + ExtraScore;
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	};

	for (const TWeakObjectPtr<UEgHandleComponent>& WeakHandle : S->GetHandles())
	{
		UEgHandleComponent* Handle = WeakHandle.Get();
		if (!Handle || !Handle->bEnabled || !Handle->bReachable || !Handle->IsEdgeGrippable() || !Handle->ServesUp(Up))
		{
			continue;
		}

		FGripTarget Candidate;
		Candidate.Handle = Handle;
		Candidate.Location = Handle->GetClosestGripLocation(Shoulder);
		Candidate.Radius = Handle->GripRadius;

		// Things below you can be reached a bit further, standing in for crouching to pick them
		// up: a ring on the floor, the lip you're standing on.
		const float HandleBelow = FMath::Max(0.f, -FVector::DotProduct((Candidate.Location - Shoulder).GetSafeNormal(), Up));
		Candidate.MaxReach = ArmLength + StoopReach * HandleBelow;

		// Prefer handles the other hand isn't already holding, so alternating hands naturally
		// picks the next rung. (Both hands on one edge is normal: hanging from a lip.)
		const bool bOtherHolds = Other.State == EEgHandState::Holding && Other.Held.Get() == Handle;
		Consider(Candidate, Handle->IsEdge() ? nullptr : Handle->GetOwner(), bOtherHolds ? 1.f : 0.f);
	}

	// Ropes: the closest point of each rope. A rope below you can be reached a bit further,
	// standing in for bending down to pick it up.
	for (const TPair<int32, FEgRopeState>& Pair : S->GetRopes())
	{
		const FEgRopeState& Rope = Pair.Value;
		if (Rope.Particles.Num() < 2)
		{
			continue;
		}

		FGripTarget Candidate;
		Candidate.RopeId = Pair.Key;
		Candidate.RopeDistance = Rope.FindNearestDistance(Shoulder);
		Candidate.Location = Rope.GetPoint(Candidate.RopeDistance);
		Candidate.Radius = RopeGripRadius;

		const FVector Dir = (Candidate.Location - Shoulder).GetSafeNormal();
		const float Below = FMath::Max(0.f, -FVector::DotProduct(Dir, Up));
		Candidate.MaxReach = ArmLength + StoopReach * Below;

		Consider(Candidate, Rope.Owner.Get(), 0.f);
	}

	return Best;
}

void UEgHandsComponent::Grab(FEgHand& Hand, UEgHandleComponent* Handle, const FVector& GripLocation)
{
	UEgTetherSolver* S = Solver.Get();
	USceneComponent* Body = GetBody();
	if (!S || !Body || !Handle)
	{
		return;
	}

	// An edge is held through this hand's grip point, placed where the hand closed.
	UEgHandleComponent* Held = Handle;
	if (Handle->IsEdge())
	{
		Held = Hand.EdgeGrip;
		if (!Held)
		{
			return;
		}
		Held->AttachToComponent(Handle, FAttachmentTransformRules::KeepWorldTransform);
		Held->SetWorldLocation(GripLocation);
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);
	Hand.BodyAnchor = GetShoulderLocalOffset(Hand.Side);
	Hand.bPressing = false;
	// Picked up from low down: the tether starts as long as the crouch reached, and eases back
	// to arm's length (lifting a light thing, or pulling you down to a lip you hang from).
	Hand.Length = FMath::Min(FVector::Dist(Shoulder, Held->GetGripLocation()), ArmLength + StoopReach);
	Hand.TetherId = S->AddTether(Body, Hand.BodyAnchor, Held, Hand.Length);
	if (Hand.TetherId == INDEX_NONE)
	{
		if (Held != Handle)
		{
			Held->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		}
		return;
	}

	Hand.Held = Held;
	Hand.HeldEdge = Handle->IsEdge() ? Handle : nullptr;
	Hand.Target = nullptr;
	Hand.State = EEgHandState::Holding;
	Hand.Location = Held->GetGripLocation();

	OnGrip.Broadcast(Hand.Side, Handle);
}

void UEgHandsComponent::TickEdgeShimmy(FEgHand& Hand, const UEgHandleComponent& Edge, const FVector& Shoulder, float DeltaTime)
{
	// Shimmy (Daniel, 2026-12-08): with one hand squeezed on a ledge, the other hand, holding
	// the same ledge without squeezing, reaches along it. The first hand to reach sets the way
	// (away from the squeezed hand); after that, whichever hand is let go of follows the same
	// way, stopping short of the other. Squeeze R + reach L: L goes left. Squeeze L + reach R: R
	// follows left. Start with the other hand and you travel right. Letting go resets it.
	const FEgHand& Other = GetOtherHand(Hand.Side);
	const UEgHandleComponent* OtherGrip = Other.Held.Get();
	if (!OtherGrip || Other.HeldEdge.Get() != &Edge || GetSqueezeAmount(Other) <= 0.f || !Hand.Held.IsValid())
	{
		return;
	}

	FVector Start, End;
	Edge.GetEdgeEnds(Start, End);
	const FVector Along = (End - Start).GetSafeNormal();
	if (Along.IsNearlyZero())
	{
		return;
	}

	UEgHandleComponent* Grip = Hand.Held.Get();
	const FVector Here = Grip->GetComponentLocation();
	const float OtherAhead = FVector::DotProduct(OtherGrip->GetComponentLocation() - Here, Along);
	if (ShimmyDirection == 0)
	{
		ShimmyDirection = OtherAhead > 0.f ? -1 : 1;
	}

	const FVector Dir = Along * float(ShimmyDirection);
	float Step = EdgeShimmySpeed * DeltaTime;
	const float Ahead = OtherAhead * float(ShimmyDirection);
	if (Ahead > 0.f)
	{
		Step = FMath::Min(Step, FMath::Max(Ahead - ShimmyHandGap, 0.f)); // following: don't pass the other hand
	}
	const FVector Next = Edge.GetClosestGripLocation(Here + Dir * Step);
	if (FVector::Dist(Shoulder, Next) <= ArmLength)
	{
		Grip->SetWorldLocation(Next);
	}
}

float UEgHandsComponent::GetFeetLocalZ() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	return Capsule ? -Capsule->GetScaledCapsuleHalfHeight() + 5.f : -85.f;
}

void UEgHandsComponent::UpdatePress(FEgHand& Hand, const UEgHandleComponent* Handle, bool bCanPress, float Squeeze, float DeltaTime)
{
	UEgTetherSolver* S = Solver.Get();
	const AActor* Owner = GetOwner();
	if (!S || !Owner || !Handle)
	{
		return;
	}

	// Pulling: the tether pulls the shoulder toward the grip. Once the grip is about level with
	// the shoulder or lower, keep squeezing and the pulled point slides down the body, always a
	// little below the grip: the body is lifted until the feet come up to the handle, which puts
	// you on top of a ledge. As the body rises the grip sinks in body space, so the press carries
	// itself through as long as you squeeze.
	// Only with both hands (Daniel, 2026-12-08): one squeezing hand pulls, two press up. The
	// other hand must hold something fixed (not a rope) and be squeezing too.
	const FEgHand& Other = GetOtherHand(Hand.Side);
	const UEgHandleComponent* OtherHeld = Other.Held.Get();
	const bool bOtherSqueezes = Other.State == EEgHandState::Holding && Other.HeldRopeId == INDEX_NONE
		&& OtherHeld && GetSqueezeAmount(Other) > 0.f;

	FVector Desired = GetShoulderLocalOffset(Hand.Side);
	Hand.bPressing = false;
	if (bCanPress && Squeeze > 0.f && bOtherSqueezes && BothSqueezeTime >= PressDelay)
	{
		const FVector GripLocal = Owner->GetActorTransform().InverseTransformPosition(Handle->GetGripLocation());
		if (GripLocal.Z < Desired.Z + PressStartAbove)
		{
			Desired.Z = FMath::Max(FMath::Min(GripLocal.Z - PressDepth, Hand.BodyAnchor.Z), GetFeetLocalZ());
			Hand.bPressing = true;
		}
	}

	Hand.BodyAnchor = FMath::VInterpConstantTo(Hand.BodyAnchor, Desired, DeltaTime, PressSpeed);
	S->SetBodyOffset(Hand.TetherId, Hand.BodyAnchor);
}

void UEgHandsComponent::GrabRope(FEgHand& Hand, int32 RopeId, float RopeDistance)
{
	UEgTetherSolver* S = Solver.Get();
	USceneComponent* Body = GetBody();
	const FEgRopeState* Rope = S ? S->FindRope(RopeId) : nullptr;
	if (!Rope || !Body)
	{
		return;
	}

	const FVector Shoulder = GetShoulderLocation(Hand.Side);
	Hand.Length = FMath::Min(FVector::Dist(Shoulder, Rope->GetPoint(RopeDistance)), ArmLength);
	Hand.TetherId = S->AddRopeTether(Body, GetShoulderLocalOffset(Hand.Side), RopeId, RopeDistance, Hand.Length);
	if (Hand.TetherId == INDEX_NONE)
	{
		return;
	}

	Hand.HeldRopeId = RopeId;
	Hand.RopeDistance = RopeDistance;
	Hand.bRopePinned = false;
	Hand.RopeReachDirection = ChooseRopeReachDirection(*Rope, RopeDistance);
	Hand.bRopeReaching = Hand.RopeReachDirection != 0;
	Hand.Target = nullptr;
	Hand.TargetRopeId = INDEX_NONE;
	Hand.State = EEgHandState::Holding;
	Hand.Location = Rope->GetPoint(RopeDistance);
	Hand.OffsetFromShoulder = (Hand.Location - Shoulder).GetClampedToMaxSize(ArmLength);

	OnGrip.Broadcast(Hand.Side, nullptr);
}

int32 UEgHandsComponent::ChooseRopeReachDirection(const FEgRopeState& Rope, float RopeDistance) const
{
	const bool bStartTied = Rope.IsTied(EEgRopeEnd::Start);
	const bool bEndTied = Rope.IsTied(EEgRopeEnd::End);

	// Loose rope: stay where you touched it.
	if (!bStartTied && !bEndTied)
	{
		return 0;
	}

	// One end tied: reach toward it.
	if (bStartTied != bEndTied)
	{
		return bStartTied ? -1 : 1;
	}

	// Both tied: toward where you look, preferring the side with more rope.
	const FVector Here = Rope.GetPoint(RopeDistance);
	const FVector TowardStart = (Rope.GetPoint(RopeDistance - Rope.SegmentLength) - Here).GetSafeNormal();
	const FVector TowardEnd = (Rope.GetPoint(RopeDistance + Rope.SegmentLength) - Here).GetSafeNormal();
	const FVector Aim = GetAimDirection();
	const float StartSideLonger = Rope.Length > 0.f ? (2.f * RopeDistance - Rope.Length) / Rope.Length : 0.f; // -1..1

	const float StartScore = FVector::DotProduct(Aim, TowardStart) + RopeLongerSideBias * StartSideLonger;
	const float EndScore = FVector::DotProduct(Aim, TowardEnd) - RopeLongerSideBias * StartSideLonger;
	return StartScore > EndScore ? -1 : 1;
}

void UEgHandsComponent::UpdateTieGesture()
{
	// Are the hands set up to tie (or untie)? One hand holds a rope near an end (the nearer end,
	// if both are near), the other holds a handle.
	auto FindTie = [this](const FEgHand*& OutRopeHand, EEgRopeEnd& OutEnd, UEgHandleComponent*& OutHandle) -> bool
	{
		const UEgTetherSolver* S = Solver.Get();
		if (!S || LeftHand.State != EEgHandState::Holding || RightHand.State != EEgHandState::Holding)
		{
			return false;
		}

		for (const FEgHand* RopeHand : { &LeftHand, &RightHand })
		{
			const FEgHand& HandleHand = GetOtherHand(RopeHand->Side);
			UEgHandleComponent* Handle = HandleHand.Held.Get();
			const FEgRopeState* Rope = S->FindRope(RopeHand->HeldRopeId);
			// Not to a lip or bar yet: the knot would ride on the hand's grip point.
			if (!Rope || !Handle || Handle->bIsEdgeGripPoint)
			{
				continue;
			}

			// The nearer end along the rope, if it's within reach of the hand's grip.
			const float FromStart = RopeHand->RopeDistance;
			const float FromEnd = Rope->Length - RopeHand->RopeDistance;
			const EEgRopeEnd End = FromStart <= FromEnd ? EEgRopeEnd::Start : EEgRopeEnd::End;
			if (FMath::Min(FromStart, FromEnd) > TieEndTolerance)
			{
				continue;
			}

			// Tie a free end, or untie a knot on this very handle. (An end tied elsewhere is left alone.)
			const UEgHandleComponent* CurrentTie = Rope->GetTie(End);
			if (CurrentTie && CurrentTie != Handle)
			{
				continue;
			}

			OutRopeHand = RopeHand;
			OutEnd = End;
			OutHandle = Handle;
			return true;
		}
		return false;
	};

	const FEgHand* RopeHand = nullptr;
	EEgRopeEnd End = EEgRopeEnd::Start;
	UEgHandleComponent* Handle = nullptr;
	const bool bReady = FindTie(RopeHand, End, Handle);

	const float Squeeze = FMath::Min(GetSqueezeAmount(LeftHand), GetSqueezeAmount(RightHand));
	if (!bReady || Squeeze < TieGestureRelease)
	{
		bTieGestureLatched = false;
	}

	UEgTetherSolver* S = Solver.Get();
	const FEgRopeState* Rope = bReady && S ? S->FindRope(RopeHand->HeldRopeId) : nullptr;
	if (!Rope)
	{
		return;
	}
	const bool bUntie = Rope->GetTie(End) == Handle;

#if ENABLE_DRAW_DEBUG
	// Ready to tie: a line from the rope end to the handle shows what a double squeeze will do
	// (green: tie, orange: untie).
	if (!bTieGestureLatched)
	{
		DrawDebugLine(GetWorld(), Rope->GetPoint(Rope->GetEndDistance(End)), Handle->GetGripLocation(),
			bUntie ? FColor::Orange : FColor::Green, false, -1.f, SDPG_Foreground, 1.5f);
	}
#endif

	if (bTieGestureLatched || Squeeze < TieGestureSqueeze)
	{
		return;
	}
	bTieGestureLatched = true;

	const int32 RopeId = RopeHand->HeldRopeId;
	const int32 TetherId = RopeHand->TetherId;
	const bool bPinned = RopeHand->bRopePinned;
	if (bUntie)
	{
		S->TieRope(RopeId, End, nullptr);
	}
	else
	{
		const float EndDistance = Rope->GetEndDistance(End);
		S->TieRope(RopeId, End, Handle);
		// The rope hand keeps hold just past the knot. Right on it, hand and knot pinned the same
		// rope point in two places and everything flung about until the squeeze was let go.
		FEgHand& MutableRopeHand = RopeHand == &LeftHand ? LeftHand : RightHand;
		const float HoldDistance = FMath::Clamp(End == EEgRopeEnd::Start ? EndDistance + KnotHandGap : EndDistance - KnotHandGap, 0.f, Rope->Length);
		MutableRopeHand.RopeDistance = HoldDistance;
		S->SetRopeGrip(TetherId, HoldDistance, bPinned);
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 2.f, bUntie ? FColor::Orange : FColor::Green, bUntie ? TEXT("Untied") : TEXT("Tied"));
	}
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

	if (Hand.EdgeGrip && Hand.Held.Get() == Hand.EdgeGrip)
	{
		Hand.EdgeGrip->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	}

	Hand.TetherId = INDEX_NONE;
	Hand.Held = nullptr;
	Hand.HeldEdge = nullptr;
	Hand.bPressing = false;
	Hand.BodyAnchor = GetShoulderLocalOffset(Hand.Side);
	Hand.HeldRopeId = INDEX_NONE;
	Hand.bRopePinned = false;
	Hand.bRopeReaching = false;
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
		if (Hand.HeldRopeId != INDEX_NONE && !Hand.bRopePinned)
		{
			Color = FColor::Cyan; // rope running through the fingers
		}
	}

	DrawDebugLine(World, Shoulder, Hand.Location, Color, false, -1.f, SDPG_Foreground, 2.f);

	// Pressing: a magenta line from the point being pulled (sliding down the body) to the grip.
	if (Hand.bPressing && GetOwner())
	{
		const FVector Anchor = GetOwner()->GetActorTransform().TransformPosition(Hand.BodyAnchor);
		DrawDebugLine(World, Anchor, Hand.Location, FColor::Magenta, false, -1.f, SDPG_Foreground, 2.f);
	}

	if (const UEgHandleComponent* Target = Hand.Target.Get())
	{
		DrawDebugSphere(World, Hand.TargetLocation, Target->GripRadius, 8, FColor::Yellow, false, -1.f, SDPG_Foreground, 1.f);
	}
	else if (const UEgTetherSolver* S = Solver.Get())
	{
		if (const FEgRopeState* Rope = S->FindRope(Hand.TargetRopeId))
		{
			DrawDebugSphere(World, Rope->GetPoint(Hand.TargetRopeDistance), RopeGripRadius, 8, FColor::Yellow, false, -1.f, SDPG_Foreground, 1.f);
		}
	}
#endif
}
