// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgMetricsGym.generated.h"

class UStaticMeshComponent;
class UPointLightComponent;
struct FActorSpawnParameters;

/**
 * The metrics gym: a closed grey room of test stations built from EgMetrics, to feel the
 * labyrinth's numbers before any kit piece or layout is made. Everything is on the 50 cm grid.
 *
 * Drop one into an empty level and press "Build Gym" in its Details panel. That spawns the
 * stations as normal level actors (EgBlocks, anchors, crates, a rope, a doorway pair, labels, and
 * a Player Start if the level has none), so they can be moved and saved with the map.
 *
 * Stations, as seen from the Player Start (room centre, facing +X):
 *  - Ahead (+X): ledges at every height band, 50 to 500 cm, top lips marked. A crate sits by
 *    the 350 and 500 cm ledges; the 500 cm one has a rope tied on top, hanging down its face.
 *  - Behind (-X): jumps. A step, a 100 cm platform, then gaps of 100 to 400 cm to a second one.
 *  - Right (-Y), ahead: rung ladders up a 500 cm wall, 50 cm and 60 cm apart.
 *  - Left (+Y), ahead: a straight stair and a corner stair (climbs along X, Y or diagonally),
 *    both in 50 cm steps, to 250 cm.
 *  - Right (-Y), behind: a square 200 cm doorway, stuck open, onto the room's -X wall.
 *
 * eg.Edges.All 1 (default): every block edge is grippable. eg.Edges.All 0: only marked lips.
 */
UCLASS()
class THEEVERGARDEN_API AEgMetricsGym : public AActor
{
	GENERATED_BODY()

public:
	AEgMetricsGym();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Spawn (or respawn) the stations. */
	UFUNCTION(CallInEditor, Category = "Evergarden")
	void BuildGym();

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "2000.0"))
	float RoomSize = 6000.f;

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "750.0"))
	float RoomHeight = 1500.f;

private:
	void BuildLedges(const FActorSpawnParameters& Params);
	void BuildGaps(const FActorSpawnParameters& Params);
	void BuildLadders(const FActorSpawnParameters& Params);
	void BuildStairs(const FActorSpawnParameters& Params);
	void BuildDoorway(const FActorSpawnParameters& Params);

	/** A block, from its footprint centre on the floor and its size in grid units. */
	class AEgBlock* SpawnBlock(const FVector& LocalFloorCentre, const FIntVector& SizeUnits, const FLinearColor& Color, bool bMarkTop);
	void SpawnLabel(const FVector& LocalLocation, float LocalYaw, const FString& Text);
	void Track(AActor* Actor);

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Floor;

	/** +X, -X, +Y, -Y. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TArray<TObjectPtr<UStaticMeshComponent>> Walls;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Ceiling;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UPointLightComponent> RoomLight;

	/** Actors spawned by BuildGym, so a rebuild replaces them. */
	UPROPERTY()
	TArray<TObjectPtr<AActor>> SpawnedActors;
};
