// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Hands/EgHandsComponent.h"
#include "EgCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UInputAction;
class UInputMappingContext;
class UEgInputConfig;
class UEgGravityComponent;
struct FInputActionValue;

/**
 * The player: a CharacterMovement capsule with an over-the-shoulder camera and two hands.
 *
 * Milestone 1 has no skeletal mesh yet. The body is a grey cylinder, the hands are small
 * spheres, and debug lines show the arms and tethers.
 *
 * Input is built in code (see UEgInputConfig) so the project needs no input assets yet:
 *   Gamepad: left stick move, right stick look, A jump,
 *            R1 reach and grab right, R2 squeeze right, L1 / L2 the same for left.
 *   Keyboard/mouse fallback: WASD, mouse look, Space jump,
 *            right / left mouse reach and grab, E / Q squeeze right / left.
 *
 * Gravity test tools (stand-ins until portals; see Docs/Milestone3-Testing.md):
 *   D-pad up / G     my down becomes "into the surface I'm looking at"
 *   D-pad right / H  the thing I'm looking at (crate, rope) takes my down
 *   D-pad down / R   my down back to normal
 *   D-pad left / T   everything's down back to normal
 *
 * Doorways (Docs/Milestone4-Testing.md): walk through. Y / F opens or closes the doorway you
 * look at (a stand-in for squeezing its knob).
 */
UCLASS()
class THEEVERGARDEN_API AEgCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AEgCharacter(const FObjectInitializer& ObjectInitializer);

	UEgHandsComponent* GetHands() const { return Hands; }
	UEgGravityComponent* GetGravityComponent() const { return Gravity; }
	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }

	/**
	 * Go through a doorway: T carries location and facing to the far side. Velocity, your own
	 * down, the view and the camera's lag all turn with you; hands keep what they hold.
	 */
	void CrossPortal(const FTransform& T);

	/** How far the gravity test tools look for a surface or thing (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity", meta = (ClampMin = "100.0"))
	float GravityToolRange = 3000.f;

	/** Flip vertical look if it feels upside down on your setup. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Input")
	bool bInvertLookY = false;

protected:
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;

private:
	UEgInputConfig* GetInputConfig();

	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void ReachLeft(const FInputActionValue& Value);
	void ReachRight(const FInputActionValue& Value);
	void SqueezeLeft(const FInputActionValue& Value);
	void SqueezeRight(const FInputActionValue& Value);
	void StopReachLeft();
	void StopReachRight();
	void StopSqueezeLeft();
	void StopSqueezeRight();

	void GravityToLookedAtSurface();
	void GravityShareWithLookedAt();
	void GravityResetMine();
	void GravityResetAll();
	void ToggleLookedAtDoorway();

	/** Trace from the camera along the view. */
	bool TraceView(FHitResult& OutHit, FVector& OutStart, FVector& OutEnd) const;

	UPROPERTY(Transient)
	TObjectPtr<UEgInputConfig> InputConfig;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UEgHandsComponent> Hands;

	/** This character's own down. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UEgGravityComponent> Gravity;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> NoseMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> LeftHandMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> RightHandMesh;
};
