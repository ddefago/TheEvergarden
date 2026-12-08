// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Tether/EgTetherSolver.h"
#include "EgRope.generated.h"

class UEgHandleComponent;
class UEgGravityComponent;
class UInstancedStaticMeshComponent;

/**
 * The rope: a continuous, curved handle.
 *
 * Its particles live in UEgTetherSolver, the same solver as hands and handles; this actor only
 * sets the rope up, ties its ends, and draws it. Hands find ropes through the solver and can
 * hold anywhere along them (see UEgHandsComponent).
 *
 * Placing one: the actor's location is the start of the rope, and the diamond widgets are
 * where it runs when play starts: through each Waypoint, then to Free End Location. Set
 * Tie Start To / Tie End To to an anchor or crate to tie that end to its nearest handle.
 *
 * The rope falls its own way (its Gravity component), whatever the hands holding it do.
 */
UCLASS()
class THEEVERGARDEN_API AEgRope : public AActor
{
	GENERATED_BODY()

public:
	AEgRope();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

	/** The solver's id for this rope (INDEX_NONE before BeginPlay). */
	int32 GetRopeId() const { return RopeId; }

	UEgGravityComponent* GetGravityComponent() const { return Gravity; }

	/** Rest length (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope", meta = (ClampMin = "20.0"))
	float Length = 600.f;

	/** Distance between particles (cm). Smaller = smoother and slower. Small enough to wrap a 20 cm post snugly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope", meta = (ClampMin = "5.0"))
	float ParticleSpacing = 8.f;

	/** Rope radius (cm), for drawing and collision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope", meta = (ClampMin = "0.5"))
	float Radius = 2.5f;

	/** Where the end of the rope lies at the start of play, relative to the actor. Ignored if the end is tied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope", meta = (MakeEditWidget = "true"))
	FVector FreeEndLocation = FVector(300.f, 0.f, 0.f);

	/** Points the rope passes through on its way to the free end, relative to the actor (drape it over things). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope", meta = (MakeEditWidget = "true"))
	TArray<FVector> Waypoints;

	/** Tie the start of the rope to this actor's nearest handle (an anchor, a crate...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope")
	TObjectPtr<AActor> TieStartTo;

	/** Tie the end of the rope to this actor's nearest handle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Rope")
	TObjectPtr<AActor> TieEndTo;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	static UEgHandleComponent* FindNearestHandleOn(const AActor* Actor, const FVector& WorldPoint);
	void GetLayout(TArray<FVector>& OutPath, UEgHandleComponent*& OutStartTie, UEgHandleComponent*& OutEndTie) const;
	int32 GetSegmentCount() const;
	/** Draw a chain of points as one piece of rope per neighbouring pair. */
	void DrawSegments(const TArray<FVector>& Points);
	/** Draw one piece of rope per (start, end) pair: Pieces holds 2 points per piece. */
	void DrawPieces(const TArray<FVector>& Pieces);
	void HandleGravityChanged(UEgGravityComponent* ChangedGravity, const FVector& NewGravity);

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UInstancedStaticMeshComponent> Segments;

	/** This rope's own down. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UEgGravityComponent> Gravity;

	int32 RopeId = INDEX_NONE;
};
