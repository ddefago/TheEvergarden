// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "EgPlayerController.generated.h"

/**
 * Player controller: looking around under any gravity.
 *
 * The engine's control rotation is world-space yaw/pitch, which only works while up is +Z. Here
 * the view is kept as yaw/pitch relative to the pawn's own up (its "gravity space"), and turned
 * into a world rotation (roll included) for the camera every frame:
 *
 *   world view = GravityBasis * RelativeView
 *
 * GravityBasis follows the pawn's capsule up by the smallest turn each frame. The capsule leans
 * into a new gravity smoothly (UEgCharacterMovementComponent), so the camera swings over with
 * the body instead of snapping, and stick-up always means "look toward my sky".
 */
UCLASS()
class THEEVERGARDEN_API AEgPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AEgPlayerController();

	virtual void UpdateRotation(float DeltaTime) override;

	/**
	 * The pawn just went through a doorway and turned by Rotation: turn the view with it, so
	 * you keep looking the same way relative to your body.
	 */
	void ApplyPortalRotation(const FQuat& Rotation);

	/** Rotation from gravity space to world space. Its up axis is the pawn's up. */
	FQuat GetGravityBasis() const { return GravityBasis; }

	/** The view as yaw and pitch about the pawn's own up (roll is always zero). */
	FRotator GetGravityRelativeViewRotation() const { return RelativeView; }

	/** Camera-relative directions for walking: forward and right, flat on the pawn's floor. */
	void GetGroundAxes(FVector& OutForward, FVector& OutRight) const;

private:
	FQuat GravityBasis = FQuat::Identity;
	FRotator RelativeView = FRotator::ZeroRotator;

	/** The last control rotation written here, to notice when something else sets it (spawning, possessing). */
	FRotator LastWrittenControlRotation = FRotator::ZeroRotator;
	bool bHasWritten = false;
};
