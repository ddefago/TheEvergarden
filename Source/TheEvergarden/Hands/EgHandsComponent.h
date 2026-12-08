// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EgHandsComponent.generated.h"

class UEgHandleComponent;
class UEgTetherSolver;
struct FEgRopeState;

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
	/** Reach input held: the hand stretches toward the best handle or rope in view. No constraint. */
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

	/** Reach button (L1/R1), 0 or 1. Held = reach out, and hold whatever the hand closes on. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float ReachInput = 0.f;

	/** Squeeze trigger (L2/R2), 0..1. Pulls a held handle toward the chest; analog depth = how far. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float SqueezeInput = 0.f;

	/** World-space hand position (for IK, visuals and grab checks). */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	FVector Location = FVector::ZeroVector;

	/** Handle the hand is stretching toward while reaching, and the point on it (edges are long). */
	UPROPERTY()
	TWeakObjectPtr<UEgHandleComponent> Target;
	FVector TargetLocation = FVector::ZeroVector;

	/** Rope the hand is stretching toward while reaching (INDEX_NONE if none), and where on it. */
	int32 TargetRopeId = INDEX_NONE;
	float TargetRopeDistance = 0.f;

	/** Handle the hand is closed on while holding. On an edge, this is the hand's EdgeGrip. */
	UPROPERTY()
	TWeakObjectPtr<UEgHandleComponent> Held;

	/** Edge (ledge lip, bar) the hand holds, if any. The hand's EdgeGrip rides along it. */
	UPROPERTY()
	TWeakObjectPtr<UEgHandleComponent> HeldEdge;

	/** This hand's grip point for edges: placed where the hand closes, slides while not squeezing. */
	UPROPERTY()
	TObjectPtr<UEgHandleComponent> EdgeGrip;

	/** Where on the body the tether pulls, in body space: the shoulder, or lower while pressing up. */
	FVector BodyAnchor = FVector::ZeroVector;

	/** Squeezing a handle at or below the shoulders: the pull has turned into a press (mantling). */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	bool bPressing = false;

	/** Rope the hand holds (INDEX_NONE if none). */
	int32 HeldRopeId = INDEX_NONE;

	/** Where the hand is on the held rope: distance from the rope's start (cm). */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float RopeDistance = 0.f;

	/** Squeezing a rope: the hand is fixed on it. Otherwise the rope runs through the fingers. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	bool bRopePinned = false;

	/** Just closed on a rope and still sliding along it to arm's length: -1 toward start, +1 toward end. */
	int32 RopeReachDirection = 0;
	bool bRopeReaching = false;

	/** Current tether length (cm) while holding. Squeezing shortens it. */
	UPROPERTY(BlueprintReadOnly, Category = "Hand")
	float Length = 0.f;

	/** Hand position relative to the shoulder when not holding, so it travels with the body. */
	FVector OffsetFromShoulder = FVector::ZeroVector;

	int32 TetherId = INDEX_NONE;

	/** A full squeeze on a held handle fires its OnSqueezed once; let go of the trigger to fire again. */
	bool bHandleSqueezeLatched = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FEgHandGripSignature, EEgHandSide, Side, UEgHandleComponent*, Handle);

/**
 * Two independent hands that reach for and hold handles (UEgHandleComponent) and ropes (AEgRope).
 *
 * Everything the hands can do comes from one rule: a held hand is a max-length tether from the
 * shoulder to the handle (see UEgTetherSolver). This component only decides when a tether exists
 * and how long it is; UEgCharacterMovementComponent makes the body obey it.
 *
 * Input per hand: reach (button) and squeeze (analog trigger).
 *  - Hold reach: the hand stretches toward the best handle in front of the camera and grabs it
 *    as soon as it arrives. Keep holding reach to keep holding the handle.
 *  - Squeeze while holding: the tether shortens toward MinLength (deeper press = shorter). Ease
 *    off and it relaxes back to ArmLength.
 *  - Let go of reach: release.
 *  - Squeeze fixed handles with both hands once they're about level with the shoulders or
 *    lower, and the pull becomes a press: the point it pulls on the body slides down toward the feet, so the body is
 *    lifted up and over the handle. That is mantling, with no mantle move.
 *
 * Edges (ledge lips, bars: handles with an EdgeLength) are straight handles:
 *  - Reach goes to the nearest point of the edge, and the hand stays there (ledges have friction).
 *  - Shimmy: one hand squeezed, the other holding the same edge unsqueezed reaches along it
 *    (see TickEdgeShimmy). Alternate the squeezes to travel.
 *  - Squeezing pulls; both hands squeezing presses up.
 *
 * Ropes are a continuous handle:
 *  - Reach goes to the closest point of the rope, then slides along it as far as the arm allows:
 *    not at all on a loose rope, toward the tied end if one end is tied, and toward where you
 *    look (preferring the longer side) if both are.
 *  - Holding without squeezing, the rope runs through the fingers: the hand stays where the arm
 *    puts it and slides along the rope, until it reaches an end and pulls.
 *  - Squeezing fixes the hand on the rope (and pulls, like on a handle). Binary for now.
 *  - Tying: hold a rope end in one hand and a handle in the other, then squeeze both fully.
 *    The end is tied to that handle. The same gesture on a knot (the tied end and its handle)
 *    unties it.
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
	void SetSqueezeInput(EEgHandSide Side, float Value);

	UFUNCTION(BlueprintCallable, Category = "Evergarden|Hands")
	void ReleaseAll();

	/**
	 * The body just went through a doorway and turned by Rotation. Hands keep holding handles and
	 * ropes: the tether (and the rope) now runs through the doorway.
	 */
	void OnOwnerCrossedPortal(const FQuat& Rotation);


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

	/** Trigger values below this are ignored, so a resting finger doesn't squeeze. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float SqueezeDeadZone = 0.05f;

	/** Half-angle (degrees) of the cone in front of the camera searched for handles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "1.0", ClampMax = "180.0"))
	float ReachConeHalfAngle = 70.f;

	/** How close (cm) a reaching hand must get to a rope to close on it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "1.0"))
	float RopeGripRadius = 12.f;

	/**
	 * Extra reach (cm) toward anything below you (a rope, a ring on the floor, the lip you stand
	 * on), standing in for crouching to pick it up. Full extra straight down, none level.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.0"))
	float StoopReach = 70.f;

	/** When both rope ends are tied, how much the reach prefers the longer side over where you look (0 = only look). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "0.0"))
	float RopeLongerSideBias = 0.5f;

	/** How far along the rope (cm) a sliding hand looks for the rope each frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "10.0"))
	float RopeSlideWindow = 60.f;

	/** A hand within this distance (cm) of a rope end counts as holding the end, for tying. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "0.0"))
	float TieEndTolerance = 60.f;

	/**
	 * Tying: both squeezes at least this deep (0..1) ties or unties. Then it can't fire again
	 * until a squeeze drops below TieGestureRelease, so a trigger wobbling near the threshold
	 * can't tie and immediately untie.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TieGestureSqueeze = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TieGestureRelease = 0.25f;

	/** A squeeze at least this deep (0..1) works a handle (a doorway knob). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TieSqueezeThreshold = 0.9f;

	/** Pressing starts once the grip is no more than this far (cm) above the shoulder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Press", meta = (ClampMin = "0.0"))
	float PressStartAbove = 15.f;

	/** While pressing, the body is pulled at a point this far (cm) below the grip, down to the feet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Press", meta = (ClampMin = "0.0"))
	float PressDepth = 60.f;

	/** How fast (cm/s) the pulled point slides down the body: roughly how fast a press lifts you. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Press", meta = (ClampMin = "1.0"))
	float PressSpeed = 150.f;

	/** How fast (cm/s) a hand reaches along a ledge while shimmying. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "1.0"))
	float EdgeShimmySpeed = 150.f;

	/** A following hand stops this far (cm) short of the other hand on the ledge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.0"))
	float ShimmyHandGap = 25.f;

	/** Hang without squeezing this long (s) and the shimmy direction is forgotten. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.0"))
	float ShimmyResetTime = 0.5f;

	/** Both hands must squeeze this long (s) before the press starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Press", meta = (ClampMin = "0.0"))
	float PressDelay = 0.3f;

	/** Shortest a squeeze pulls a loose thing (a crate handle) to the shoulder (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands", meta = (ClampMin = "0.0"))
	float MinLengthOnLoose = 55.f;

	/** After tying, the rope hand holds this far (cm) along the rope from the knot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Hands|Rope", meta = (ClampMin = "0.0"))
	float KnotHandGap = 20.f;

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

	/** Something a hand could close on: a handle, or a point on a rope. */
	struct FGripTarget
	{
		UEgHandleComponent* Handle = nullptr;
		int32 RopeId = INDEX_NONE;
		float RopeDistance = 0.f;
		FVector Location = FVector::ZeroVector;
		float Radius = 0.f;
		float MaxReach = 0.f;
		bool IsSet() const { return Handle || RopeId != INDEX_NONE; }
	};

	void TickHand(FEgHand& Hand, float DeltaTime);
	bool TickRopeHold(FEgHand& Hand, float DeltaTime);
	float GetSqueezeAmount(const FEgHand& Hand) const;
	FGripTarget FindBestGrip(const FEgHand& Hand) const;
	void Grab(FEgHand& Hand, UEgHandleComponent* Handle, const FVector& GripLocation);
	void TickEdgeShimmy(FEgHand& Hand, const UEgHandleComponent& Edge, const FVector& Shoulder, float DeltaTime);
	void UpdatePress(FEgHand& Hand, const UEgHandleComponent* Handle, bool bCanPress, float Squeeze, float DeltaTime);
	float GetFeetLocalZ() const;
	void GrabRope(FEgHand& Hand, int32 RopeId, float RopeDistance);
	int32 ChooseRopeReachDirection(const FEgRopeState& Rope, float RopeDistance) const;
	void Release(FEgHand& Hand);
	void UpdateTieGesture();
	void DrawDebugHand(const FEgHand& Hand) const;

	UPROPERTY(Transient)
	FEgHand LeftHand;

	UPROPERTY(Transient)
	FEgHand RightHand;

	TWeakObjectPtr<UEgTetherSolver> Solver;

	/** Way along the shared ledge for shimmying: +1 / -1 along the edge, 0 = not chosen yet. */
	int32 ShimmyDirection = 0;

	/** How long both hands have been squeezing (s). */
	float BothSqueezeTime = 0.f;

	/** How long neither hand has been squeezing (s). */
	float FreeHangTime = 0.f;

	/** The tie gesture fires once per full double squeeze; let go of a trigger to do it again. */
	bool bTieGestureLatched = false;
};
