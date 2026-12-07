// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EgCharacterMovementComponent.generated.h"

/**
 * Character movement that respects hand tethers.
 *
 * After the engine's normal walking/falling step, this runs UEgTetherSolver for the frame, asks
 * how far the capsule must move to satisfy every held hand (on anchors, crates or ropes), moves
 * it there (sweeping, so walls still block), and
 * removes the part of the velocity that would stretch a taut tether. That is all it takes for:
 *  - walking at arm's length to slide around an anchor,
 *  - stepping off a ledge to become a swing,
 *  - squeezing to haul the body up.
 *
 * Hanging uses the engine's Falling mode for now (gravity + constraint = pendulum). A dedicated
 * Hanging mode from the architecture doc is deferred until play-testing shows it is needed.
 *
 * Gravity is the character's own (UEgGravityComponent sets GetGravityDirection()). When it
 * changes, the capsule leans to the new up at GravityAlignRate, turning about the shortest way
 * (head over heels about the body's right side for a full flip). The camera follows the capsule.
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

	/**
	 * How fast the body turns to stand up in a new gravity (degrees per second). A quarter turn
	 * onto a wall takes 90 / rate seconds.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity", meta = (ClampMin = "1.0"))
	float GravityAlignRate = 540.f;

	/** Is at least one tether on this character pulled tight right now? */
	UFUNCTION(BlueprintPure, Category = "Evergarden|Tether")
	bool IsTethered() const { return bTetherTaut; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnMovementUpdated(float DeltaSeconds, const FVector& OldLocation, const FVector& OldVelocity) override;

private:
	void ApplyTethers();
	void AlignToGravity(float DeltaTime);

	bool bTetherTaut = false;
	float LastTetherDeltaTime = 0.f;
};
