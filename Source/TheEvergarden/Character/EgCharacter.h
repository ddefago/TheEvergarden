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
struct FInputActionValue;

/**
 * The player: a CharacterMovement capsule with an over-the-shoulder camera and two hands.
 *
 * Milestone 1 has no skeletal mesh yet. The body is a grey cylinder, the hands are small
 * spheres, and debug lines show the arms and tethers.
 *
 * Input is built in code (see UEgInputConfig) so the project needs no input assets yet:
 *   Gamepad: left stick move, right stick look, A jump,
 *            R1 reach and grab right, R2 squeeze right, L1 / L2 the same for left,
 *            Y tie / untie a rope end (stand-in).
 *   Keyboard/mouse fallback: WASD, mouse look, Space jump,
 *            right / left mouse reach and grab, E / Q squeeze right / left, F tie / untie.
 */
UCLASS()
class THEEVERGARDEN_API AEgCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AEgCharacter(const FObjectInitializer& ObjectInitializer);

	UEgHandsComponent* GetHands() const { return Hands; }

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
	void TieOrUntie();

	UPROPERTY(Transient)
	TObjectPtr<UEgInputConfig> InputConfig;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UEgHandsComponent> Hands;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> NoseMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> LeftHandMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> RightHandMesh;
};
