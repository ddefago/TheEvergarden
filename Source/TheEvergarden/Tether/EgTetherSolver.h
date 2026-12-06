// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EgTetherSolver.generated.h"

class UEgHandleComponent;

/**
 * One max-length constraint: a point on a body may not be farther than MaxLength from a handle.
 *
 * This is "the grasp rule" from the architecture doc. A held hand is one of these, with the
 * shoulder as the body point. Rope links will be these too.
 */
USTRUCT()
struct FEgTether
{
	GENERATED_BODY()

	/** The thing being held back (for a hand: the character's capsule). */
	TWeakObjectPtr<USceneComponent> Body;

	/** Point on Body, in Body's local space (for a hand: the shoulder). */
	FVector BodyLocalOffset = FVector::ZeroVector;

	/** The other end. In milestone 1 it is always treated as immovable. */
	TWeakObjectPtr<UEgHandleComponent> Handle;

	/** Current allowed distance in cm. Hands shorten it to squeeze. */
	float MaxLength = 0.f;

	bool IsValid() const { return Body.IsValid() && Handle.IsValid(); }
	FVector GetBodyPoint() const;
	FVector GetHandlePoint() const;
};

/**
 * The one place max-length constraints live and are solved.
 *
 * Milestone 1 scope: tethers between a character body and immovable handles, solved for the
 * character by UEgCharacterMovementComponent through ComputeBodyCorrection(). The solver also
 * keeps the list of handles so hands can search them.
 *
 * Later milestones add particles (rope links) and inverse-mass splitting with Chaos bodies;
 * those will be solved in Tick().
 */
UCLASS()
class THEEVERGARDEN_API UEgTetherSolver : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UEgTetherSolver* Get(const UObject* WorldContext);

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	// Handles

	void RegisterHandle(UEgHandleComponent* Handle);
	void UnregisterHandle(UEgHandleComponent* Handle);
	const TArray<TWeakObjectPtr<UEgHandleComponent>>& GetHandles() const { return Handles; }

	// Tethers

	/** Creates a tether and returns its id (never INDEX_NONE on success). */
	int32 AddTether(USceneComponent* Body, const FVector& BodyLocalOffset, UEgHandleComponent* Handle, float MaxLength);
	void RemoveTether(int32 TetherId);
	void SetMaxLength(int32 TetherId, float MaxLength);
	const FEgTether* FindTether(int32 TetherId) const { return Tethers.Find(TetherId); }

	/** Is this handle held by any tether? Used to break ties between hands. */
	bool IsHandleTethered(const UEgHandleComponent* Handle, const USceneComponent* IgnoringBody = nullptr) const;

	/**
	 * How far Body must translate so that every tether on it is satisfied.
	 * Several tethers on one body (two hands) are relaxed together over a few iterations.
	 * Returns zero if nothing is stretched.
	 */
	FVector ComputeBodyCorrection(const USceneComponent* Body, int32 Iterations = 4) const;

	/**
	 * Unit directions from body point toward handle for every tether on Body that is taut
	 * (within Tolerance of its MaxLength). Used to remove velocity that would stretch them.
	 */
	void GetTautDirections(const USceneComponent* Body, float Tolerance, TArray<FVector>& OutDirections) const;

private:
	void PruneInvalid();
	void DrawDebug() const;

	TArray<TWeakObjectPtr<UEgHandleComponent>> Handles;
	TMap<int32, FEgTether> Tethers;
	int32 NextTetherId = 1;
};
