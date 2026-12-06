// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EgCharacterMovementComponent.generated.h"

/**
 * Character movement that respects hand tethers.
 *
 * After the engine's normal walking/falling step, this asks UEgTetherSolver how far the capsule
 * must move to satisfy every held hand, moves it there (sweeping, so walls still block), and
 * removes the part of the velocity that would stretch a taut tether. That is all it takes for:
 *  - walking at arm's length to slide around an anchor,
 *  - stepping off a ledge to become a swing,
 *  - squeezing to haul the body up.
 *
 * Hanging uses the engine's Falling mode for now (gravity + constraint = pendulum). A dedicated
 * Hanging mode from the architecture doc is deferred until play-testing shows it is needed.
 * Gravity is read from GetGravityDirection(), so it keeps working when milestone 2 tilts it.
 */
UCLASS()
class THEEVERGARDEN_API UEgCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UEgCharacterMovementComponent();

	/**
	 * While walking, a tether that needs to lift the body by more than this (cm) in one step
	 * switches the character to falling, so it can hang. Smaller upward pulls are ignored and
	 * downward pulls are left to the floor.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Tether", meta = (ClampMin = "0.0"))
	float TetherLiftThreshold = 2.f;

	/** Solver passes per step when more than one hand holds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Tether", meta = (ClampMin = "1", ClampMax = "16"))
	int32 TetherIterations = 4;

	/** Is at least one tether on this character pulled tight right now? */
	UFUNCTION(BlueprintPure, Category = "Evergarden|Tether")
	bool IsTethered() const { return bTetherTaut; }

protected:
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;

private:
	void ApplyTethers();

	bool bTetherTaut = false;
};
