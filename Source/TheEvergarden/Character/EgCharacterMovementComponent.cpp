// The Evergarden

#include "Character/EgCharacterMovementComponent.h"
#include "Tether/EgTetherSolver.h"

UEgCharacterMovementComponent::UEgCharacterMovementComponent()
{
	// Grey-box defaults; tune in the Blueprint subclass or the details panel.
	MaxWalkSpeed = 350.f;
	JumpZVelocity = 420.f;
	AirControl = 0.3f;
	bOrientRotationToMovement = true;
	RotationRate = FRotator(0.f, 540.f, 0.f);

	// Used by the tether solver to split pulls between you and what you hold (a 40 kg crate
	// moves more than you do; a static anchor doesn't move at all).
	Mass = 70.f;
}

void UEgCharacterMovementComponent::OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity)
{
	Super::OnMovementUpdated(DeltaSeconds, OldLocation, OldVelocity);
	LastTetherDeltaTime = DeltaSeconds;
	ApplyTethers();
}

void UEgCharacterMovementComponent::ApplyTethers()
{
	bTetherTaut = false;

	UEgTetherSolver* Solver = UEgTetherSolver::Get(this);
	if (!Solver || !UpdatedComponent)
	{
		return;
	}

	// Solve the whole tether world now (hands, crates, ropes), right after this frame's move, so
	// the correction lands inside the same movement step. Only the first call per frame runs.
	Solver->Step(LastTetherDeltaTime);

	FVector Correction = Solver->ConsumeBodyCorrection(UpdatedComponent);
	const FVector Up = -GetGravityDirection();

	if (!Correction.IsNearlyZero(0.01f))
	{
		if (IsMovingOnGround())
		{
			const float UpAmount = FVector::DotProduct(Correction, Up);
			if (UpAmount > TetherLiftThreshold)
			{
				// Pulled up harder than the floor can ignore: leave the ground and hang.
				SetMovementMode(MOVE_Falling);
			}
			else
			{
				// The floor holds us up; only the sideways part of the pull matters.
				Correction -= Up * UpAmount;
			}
		}

		if (!Correction.IsNearlyZero(0.01f))
		{
			FHitResult Hit;
			SafeMoveUpdatedComponent(Correction, UpdatedComponent->GetComponentQuat(), /*bSweep*/ true, Hit);
			if (Hit.IsValidBlockingHit())
			{
				// Let the pull slide along walls and ledge lips instead of sticking.
				SlideAlongSurface(Correction, 1.f - Hit.Time, Hit.Normal, Hit, /*bHandleImpact*/ false);
			}
		}
	}

	// Remove velocity that would stretch any taut tether. This is what turns a fall into a swing.
	// Against a moving crate, only the part faster than the crate is removed, so you can drag it.
	TArray<FEgTautLink> TautLinks;
	Solver->GetTautLinks(UpdatedComponent, TautLinks);

	bTetherTaut = TautLinks.Num() > 0;

	for (const FEgTautLink& Link : TautLinks)
	{
		FVector Dir = Link.Direction;
		if (IsMovingOnGround())
		{
			// Walking velocity lives in the floor plane; keep it there.
			Dir = FVector::VectorPlaneProject(Dir, Up).GetSafeNormal();
			if (Dir.IsNearlyZero())
			{
				continue;
			}
		}

		const float Outward = FVector::DotProduct(Velocity - Link.PartnerVelocity, Dir);
		if (Outward < 0.f)
		{
			Velocity -= Dir * Outward;
		}
	}
}
