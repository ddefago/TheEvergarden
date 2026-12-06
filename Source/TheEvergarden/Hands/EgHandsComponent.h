// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EgHandsComponent.generated.h"

class UEgHandleComponent;
class UEgTetherSolver;

UENUM(BlueprintType)
enum class EEgHandSide : uint8
{
	Left,
	Right
};

UENUM(BlueprintType)
enum class EEgHandState : uint8
{
	/** Arm at rest. No constraint. */
	Idle,
	/** Reach input held: the hand stretches toward the best handle in view. No constraint. */
	Reaching,
	/** Closed on a handle: one tether from the shoulder to the handle. */
	Holding
};

/** Runtime state of one hand. Both hands run the same rules, independently. */
USTRUCT(BlueprintType)
struct FEgHand
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	EEgHandSide Side = EEgHandSide::Right;

	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	EEgHandState State = EEgHandState::Idle;

	/** Reach button (L1/R1), 0 or 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float ReachInput = 0.f;

	/** Grasp trigger (L2/R2), 0..1. Light press holds, deeper press squeezes. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float GraspInput = 0.f;

	/** World-space hand position (for IK, visuals and grab checks). */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	FVector Location = FVector::ZeroVector;

	/** Handle the hand is stretching toward while reaching. */
	UPROPERTY()
	TWeakObjectPtr<UEgHandleComponent> Target;

	/** Handle the hand is closed on while holding. */
	UPROPERTY()
	TWeakObjectPtr<UEgHandleComponent> Held;

	/** Current tether length (cm) while holding. Squeezing shortens it. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float Length = 0.f;

	/** Hand position relative to the shoulder when not holding, so it travels with the body. */
	FVector OffsetFromShoulder = FVector::ZeroVector;

	int32 TetherId = INDEX_NONE;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FEgHandGripSignature, EEgHandSide, Side, UEgHandleComponent*, Handle);

/**
 * Two independent hands that reach for and grasp UEgHandleComponents.
 *
 * Everything the hands can do comes from one rule: a held hand is a max-length tether from the
 * shoulder to the handle (see UEgTetherSolver). This component only decides when a tether exists
 * and how long it is; UEgCharacterMovementComponent makes the body obey it.
 *
 * Input per hand: reach (button) and grasp (analog trigger).
 *  - Hold reach: the hand stretches toward the best handle in front of the camera.
 *  - Press grasp when the hand is on the handle: it closes. Holding grasp while reaching
 *    catches the handle as soon as the hand arrives.
 *  - Press grasp deeper: squeeze, the tether shortens toward MinLength. Ease off and it relaxes
 *    back to ArmLength.
 *  - Let go of grasp: release.
 */
UCLASS(ClassGroup = (Evergarden), meta = (BlueprintSpawnableComponent))
class THEEVERGARDEN_API UEgHandsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEgHandsComponent();

	// Input, called by the character.

	UFUNCTION(BlueprintCallable, Category = "Evergarden|Hands")
	void SetReachInput(EEgHandSide Side, float Value);

	UFUNCTION(BlueprintCallable, Category = "Evergarden|Hands")
	void SetGraspInput(EEgHandSide Side, float Value);

	UFUNCTION(BlueprintCallable, Category = "Evergarden|Hands")
	void ReleaseAll();

	// Queries

	UFUNCTION(BlueprintPure, Category = "Evergarden|Hands")
	const FEgHand& GetHand(EEgHandSide Side) const { return Side == EEgHandSide::Left ? LeftHand : RightHand; }

	UFUNCTION(BlueprintPure, Category = "Evergarden|Hands")
	FVector GetShoulderLocation(EEgHandSide Side) const;

	UFUNCTION(BlueprintPure, Category = "Evergarden|Hands")
	bool IsHoldingAnything() const;

	// Tuning. No stats or stamina: these are body proportions and feel, nothing more.

	/** Longest tether a hand can hold, and how far it can reach (cm, shoulder to grip). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "10.0"))
	float ArmLength = 95.f;

	/** Shortest tether a full squeeze pulls to (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.0"))
	float MinLength = 20.f;

	/** How fast the tether shortens or relaxes (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "1.0"))
	float SqueezeSpeed = 120.f;

	/** How fast a hand travels while reaching or returning (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "1.0"))
	float ReachSpeed = 450.f;

	/** Grasp trigger value at which the hand closes and holds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float GripThreshold = 0.1f;

	/** Grasp trigger value where squeezing starts. Between GripThreshold and this, the hand just holds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float SqueezeStart = 0.4f;

	/** Half-angle (degrees) of the cone in front of the camera searched for handles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "1.0", ClampMax = "180.0"))
	float ReachConeHalfAngle = 70.f;

	/** Shoulder positions relative to the actor (X forward, Y right, Z up). Left uses -Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands")
	FVector RightShoulderOffset = FVector(0.f, 22.f, 55.f);

	/** Where an idle hand hangs, relative to its shoulder in actor space. Left mirrors Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands")
	FVector RestOffset = FVector(10.f, 5.f, -60.f);

	/** Optional visuals moved to each hand's location every frame (set by the character). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands")
	TObjectPtr<USceneComponent> LeftHandVisual;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands")
	TObjectPtr<USceneComponent> RightHandVisual;

	UPROPERTY(BlueprintAssignable, Category = "Evergarden|Hands")
	FEgHandGripSignature OnGrip;

	UPROPERTY(BlueprintAssignable, Category = "Evergarden|Hands")
	FEgHandGripSignature OnRelease;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	FEgHand& GetHandMutable(EEgHandSide Side) { return Side == EEgHandSide::Left ? LeftHand : RightHand; }
	const FEgHand& GetOtherHand(EEgHandSide Side) const { return Side == EEgHandSide::Left ? RightHand : LeftHand; }

	FVector GetShoulderLocalOffset(EEgHandSide Side) const;
	FVector GetRestLocation(EEgHandSide Side) const;
	FVector GetAimDirection() const;
	USceneComponent* GetBody() const;

	void TickHand(FEgHand& Hand, float DeltaTime);
	UEgHandleComponent* FindBestHandle(const FEgHand& Hand) const;
	void Grab(FEgHand& Hand, UEgHandleComponent* Handle);
	void Release(FEgHand& Hand);
	void DrawDebugHand(const FEgHand& Hand) const;

	UPROPERTY(Transient)
	FEgHand LeftHand;

	UPROPERTY(Transient)
	FEgHand RightHand;

	TWeakObjectPtr<UEgTetherSolver> Solver;
};
