// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgTestRoom.generated.h"

class AEgAnchor;
struct FActorSpawnParameters;
class UStaticMeshComponent;
class UPointLightComponent;

/**
 * Grey-box test room: a floor, a ledge, a ladder of anchors up the ledge face and onto a
 * post, a ring on the lip to swing from, and a short post with a ring for tether walking.
 * Milestone 2 adds a crate to drag, a loose rope on the floor, a rope tied on the ledge and
 * hanging down the face, and a crate below the ledge with a rope up to the top for hauling.
 *
 * Drop one into an empty level, then press "Build Test Anchors" in its Details panel. That
 * spawns the anchors, crates and ropes (and a Player Start if the level has none) as normal
 * level actors, so you can move them around and save them with the map.
 *
 * Milestone 3 (per-object gravity) closes the room with four walls and a ceiling, so every
 * surface can be a floor, and adds gravity pads at both sides of every edge of the room (walk
 * into one and its surface becomes your floor), a crate resting on a wall with its own sideways
 * gravity, and a rope hanging from the ceiling.
 *
 * Milestone 4 (doorways) builds a second, closed room (an EgAnnexRoom) out past the +Y wall,
 * reachable only through doorways, and four doorways (pairs of EgPortals):
 *  - Main: from the main room floor (by the -X wall) into the annex floor.
 *  - Wall: from the annex floor out of a doorway standing on the annex's +Y wall.
 *  - Ceiling: from the annex floor out of a doorway hanging upside down from its ceiling.
 *  - Shortcut: from the annex floor out onto the main room's ledge.
 * Main and Wall start open (2 tokens); Ceiling and Shortcut start closed.
 *
 * Layout, in the room's local space (cm): floor top at Z=0 centred on the origin; walls at
 * X, Y = +-RoomSize/2; ceiling at Z = RoomHeight; ledge along the +X wall, its front face at
 * X = RoomSize/2 - LedgeDepth.
 */
UCLASS()
class THEEVERGARDEN_API AEgTestRoom : public AActor
{
	GENERATED_BODY()

public:
	AEgTestRoom();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Spawn (or respawn) the test anchors, crates, ropes and a Player Start. */
	UFUNCTION(CallInEditor, Category = "Evergarden")
	void BuildTestAnchors();

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "500.0"))
	float RoomSize = 2000.f;

	/** Floor to ceiling. */
	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "300.0"))
	float RoomHeight = 1200.f;

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "50.0"))
	float LedgeHeight = 400.f;

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "100.0"))
	float LedgeDepth = 600.f;

	/** Vertical gap between ladder anchors. Must stay under the hands' reach (ArmLength). */
	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "20.0"))
	float RungSpacing = 60.f;

	/** How far back from the ledge front the climbing post stands. */
	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "0.0"))
	float PostSetback = 20.f;

	/** Height of the lowest wall rung above the floor. */
	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "0.0"))
	float FirstRungHeight = 190.f;

private:
	void BuildMilestone2Props(const FActorSpawnParameters& Params);
	void BuildMilestone3Props(const FActorSpawnParameters& Params);
	void BuildMilestone4Props(const FActorSpawnParameters& Params);
	void TrackSpawned(AActor* Actor);
	float GetLedgeFrontX() const { return RoomSize * 0.5f - LedgeDepth; }

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Floor;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Ledge;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> ClimbPost;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> TetherPost;

	/** +X, -X, +Y, -Y. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TArray<TObjectPtr<UStaticMeshComponent>> Walls;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Ceiling;

	/** The ceiling shuts out the sun, so the room brings its own light. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UPointLightComponent> RoomLight;

	/** Actors spawned by BuildTestAnchors, so a rebuild replaces them. */
	UPROPERTY()
	TArray<TObjectPtr<AActor>> SpawnedActors;
};
