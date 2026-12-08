// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "EgHandleComponent.generated.h"

class UEgHandleComponent;

/** A hand holding this handle squeezed it all the way (fires once per full squeeze). */
DECLARE_MULTICAST_DELEGATE_OneParam(FEgHandleSqueezedSignature, UEgHandleComponent* /*Handle*/);

/**
 * An attachment point a hand can grasp.
 *
 * Place it on anything: a static anchor (ring, rung, ledge lip) or, later, a movable object.
 * The component's world location is the grip point. Handles register themselves with the
 * world's UEgTetherSolver so hands can find them.
 *
 * Milestone 1 treats every handle as an immovable anchor. Movable handles (dragging a crate)
 * arrive with two-way Chaos coupling in milestone 1b.
 */
UCLASS(ClassGroup = (Evergarden), meta = (BlueprintSpawnableComponent))
class THEEVERGARDEN_API UEgHandleComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UEgHandleComponent();

	/** How close (cm) a reaching hand must get to the grip point before it can close on it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle", meta = (ClampMin = "1.0"))
	float GripRadius = 15.f;

	/** Disabled handles are ignored by hands and drop any hand holding them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle")
	bool bEnabled = true;

	/**
	 * Length (cm) of a straight edge along the component's local Y axis, centred on it. 0 = a
	 * point handle (a ring, a rung end, a knob). An edge is a ledge lip or a bar: a hand closes on
	 * the nearest point of it and slides along it, like along a rope, until it squeezes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle", meta = (ClampMin = "0.0"))
	float EdgeLength = 0.f;

	/**
	 * A marked lip: visibly meant to be grabbed. With eg.Edges.All 0 only marked edges can be
	 * grabbed; with 1 (default) every edge can. Point handles ignore it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle")
	bool bMarked = false;

	/**
	 * Squeezing this handle when it's about level with the shoulders or lower turns the pull into
	 * a press: the body is pushed up over it (mantling). Off for knobs and levers.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle")
	bool bCanPressUp = true;

	/** Hands look for this handle when reaching. Off for the grip points hands place on edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle")
	bool bReachable = true;

	/** A grip point a hand placed on an edge: can't be tied to, and isn't drawn as a handle. */
	bool bIsEdgeGripPoint = false;

	bool IsEdge() const { return EdgeLength > 0.f; }

	/**
	 * Edges only: the directions (in this component's space) that count as "up" for this lip,
	 * one per adjacent face that's a real top: open above, open beside, with a drop under it.
	 * An edge serves at most the two orientations whose floor is one of its faces. Filled by
	 * whoever owns the edge (EgBlock looks at its surroundings on BeginPlay); until then, with
	 * bLipsKnown false, the edge works from any orientation.
	 */
	TArray<FVector> LipUps;
	bool bLipsKnown = false;

	/** Can a body whose up is WorldUp grip this edge? Always true for point handles. */
	bool ServesUp(const FVector& WorldUp) const;

	/**
	 * The actor this handle is part of, for doorway crossings. An edge grip point is created by
	 * the hand (so the character owns it) but sits on the edge's actor.
	 */
	AActor* GetHeldActor() const;

	FVector GetGripLocation() const { return GetComponentLocation(); }

	/** The edge's two ends in world space (both the grip location for a point handle). */
	void GetEdgeEnds(FVector& OutStart, FVector& OutEnd) const;

	/** Nearest grip point to WorldPoint: on the edge for an edge, the grip location for a point. */
	FVector GetClosestGripLocation(const FVector& WorldPoint) const;

	/** Is grabbing this edge allowed under the current edge mode (eg.Edges.All)? */
	bool IsEdgeGrippable() const;

	/**
	 * A hand holding this handle squeezed it fully. Lets a handle be a lever or a knob: doorway
	 * knobs open and close their doorway this way.
	 */
	FEgHandleSqueezedSignature OnSqueezed;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
