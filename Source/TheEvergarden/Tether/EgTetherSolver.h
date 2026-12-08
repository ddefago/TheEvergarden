// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Portal/EgPortalPath.h"
#include "EgTetherSolver.generated.h"

class AEgPortal;
class UEgHandleComponent;
class UPrimitiveComponent;
struct FCollisionQueryParams;

/**
 * One held hand: a point on a body (the shoulder) may not be farther than MaxLength from what
 * the hand holds. That is either a handle, or a point on a rope.
 *
 * This is "the grasp rule" from the architecture doc.
 */
USTRUCT()
struct FEgTether
{
	GENERATED_BODY()

	/** The thing being held back (for a hand: the character's capsule). */
	TWeakObjectPtr<USceneComponent> Body;

	/** Point on Body, in Body's local space (for a hand: the shoulder). */
	FVector BodyLocalOffset = FVector::ZeroVector;

	/** Set when holding a handle (static, or on a physics object). */
	TWeakObjectPtr<UEgHandleComponent> Handle;

	/** Set when holding a rope. */
	int32 RopeId = INDEX_NONE;

	/** Where on the rope the hand is: distance along the rope from its start (cm). */
	float RopeDistance = 0.f;

	/**
	 * Squeezed: the hand is fixed at RopeDistance and can pull along the rope.
	 * Not squeezed: the rope runs through the fingers. The hand only pulls along the rope once
	 * it has slid to an end.
	 */
	bool bRopePinned = false;

	/** Current allowed distance in cm. Hands shorten it to squeeze. */
	float MaxLength = 0.f;

	/**
	 * Doorways between the body (A) and what it holds (B), when one of them has gone through a
	 * doorway since the hand closed. The tether is measured straight through them.
	 */
	FEgPortalPath PortalPath;

	/**
	 * Rope grips only: how much shorter (cm) this hand's reach is treated by the heavy layer than
	 * MaxLength, because the rope can't actually get there. Learned from the rope particles each
	 * frame (the held point ending up farther than the arm allows: the rope wraps a post more
	 * tightly than the corners we measure, a doorway frame, ...) and slowly released. It keeps
	 * the character and the rope agreeing, so the rope is never asked to stretch.
	 */
	float RopeShortfall = 0.f;

	bool IsRopeGrip() const { return RopeId != INDEX_NONE; }
	bool IsValid() const { return Body.IsValid() && (Handle.IsValid() || IsRopeGrip()); }
	FVector GetBodyPoint() const;
};

/** One point of rope. Position-based: velocity is (Position - PrevPosition) / dt. */
USTRUCT()
struct FEgRopeParticle
{
	GENERATED_BODY()

	FVector Position = FVector::ZeroVector;
	FVector PrevPosition = FVector::ZeroVector;

	/** Gravity belongs to the thing: each particle carries its own (cm/s^2). */
	FVector Gravity = FVector(0.f, 0.f, -980.f);
};

UENUM(BlueprintType)
enum class EEgRopeEnd : uint8
{
	Start,
	End
};

/**
 * A rope: a chain of particles a fixed rest distance apart, owned and simulated by the solver.
 * Positions along the rope are measured as distance from the start (0 .. Length), in rest
 * length, so a hand's place on the rope doesn't drift when the rope sags.
 */
USTRUCT()
struct FEgRopeState
{
	GENERATED_BODY()

	TArray<FEgRopeParticle> Particles;

	/** Total rest length (cm). */
	float Length = 0.f;

	/** Rest distance between neighbouring particles (cm). */
	float SegmentLength = 0.f;

	/** Collision radius of each particle (cm). */
	float Radius = 2.5f;

	/** What each end is tied to, if anything. [0] = start, [1] = end. */
	TWeakObjectPtr<UEgHandleComponent> Ties[2];

	/** The actor that owns the rope (its collision is ignored by the particles). */
	TWeakObjectPtr<AActor> Owner;

	/** Worst link stretch after the last solve (cm past its rest length). Should stay ~0. */
	float MaxStretch = 0.f;

	/** As FEgTether::RopeShortfall, for the rope between two ties (no hands): learned from link stretch. */
	float TieShortfall = 0.f;

	/** Total link stretch (cm, summed over the rope) after the last solve. Feeds TieShortfall. */
	float ChainExcess = 0.f;

	/** Frames in a row the rope has barely moved. Past a threshold it sleeps (no queries, no cost). */
	int32 QuietFrames = 0;

	/**
	 * Ropes through doorways. Every particle sits where it really is (its own side of any
	 * doorway). SegmentPaths[I] holds the doorways between particle I and I+1; empty arrays mean
	 * the whole rope is on one side. ParticleToRoot[I] carries positions from particle I's side
	 * to particle 0's side ("rope space"): there the rope is one unbroken chain, and that is where
	 * its constraints are solved. Collision is always checked on each particle's own side.
	 */
	TArray<FEgPortalPath> SegmentPaths;
	TArray<FTransform> ParticleToRoot;

	bool HasPortals() const { return ParticleToRoot.Num() > 0; }
	FTransform GetParticleToRoot(int32 I) const { return HasPortals() && ParticleToRoot.IsValidIndex(I) ? ParticleToRoot[I] : FTransform::Identity; }

	/** Carries particle I+1's side to particle I's side. */
	FTransform GetSegmentBToA(int32 I) const;

	/** Which particle's side a point at Distance is on: the first particle of its segment. */
	int32 GetSpaceIndex(float Distance) const;

	/** Particle I went in through Portal: move it (and its own gravity) to the far side. */
	void OnParticleCrossed(int32 I, AEgPortal* Portal);

	/** Recompute ParticleToRoot from SegmentPaths (clears both when no doorway is left). */
	void RebuildPortalTransforms();

	/** Does any part of the rope run through this doorway? */
	bool UsesPortal(const AEgPortal* Portal) const;

	/** Does the rope between these distances run through any doorway? */
	bool HasPortalsBetween(float From, float To) const;

	float GetEndDistance(EEgRopeEnd End) const { return End == EEgRopeEnd::Start ? 0.f : Length; }
	UEgHandleComponent* GetTie(EEgRopeEnd End) const { return Ties[End == EEgRopeEnd::Start ? 0 : 1].Get(); }
	bool IsTied(EEgRopeEnd End) const { return GetTie(End) != nullptr; }

	/** World point at a distance along the rope (clamped to the ends), on particle GetSpaceIndex(Distance)'s side. */
	FVector GetPoint(float Distance) const;

	/**
	 * Closest point on the rope to Point. Searches every segment, or only segments near
	 * AroundDistance if Window > 0. Each segment is checked on its own side of any doorway.
	 */
	float FindNearestDistance(const FVector& Point, float AroundDistance = 0.f, float Window = 0.f) const;

	/** As FindNearestDistance, with Point given in rope space (particle 0's side). */
	float FindNearestDistanceInRopeSpace(const FVector& RootPoint, float AroundDistance, float Window) const;
};

/** A hand on a rope, as the rope particles see it: the rope must come within MaxLength of Anchor. */
struct FEgLightGrip
{
	int32 RopeId = INDEX_NONE;
	float Distance = 0.f;
	FVector Anchor = FVector::ZeroVector;
	float MaxLength = 0.f;

	/** Carries Anchor (the shoulder) to the side of any doorway where the held rope point is. */
	FTransform AnchorToRopePoint = FTransform::Identity;

	/** The hand's tether. */
	int32 TetherId = INDEX_NONE;
};

/**
 * A corner a rope bends around between two holders, found by line of sight along its particles.
 * Component is what it bends around: static geometry, or a physics object (which then gets pushed).
 */
struct FEgWrapPivot
{
	FVector Location = FVector::ZeroVector;
	UPrimitiveComponent* Component = nullptr;
};

/** A tether on a character that is pulled tight, for removing velocity that would stretch it. */
struct FEgTautLink
{
	/** Unit direction from the body's point toward what holds it. */
	FVector Direction = FVector::ZeroVector;

	/** Velocity of what holds it (zero for static anchors). */
	FVector PartnerVelocity = FVector::ZeroVector;
};

/**
 * The one place max-length constraints live and are solved.
 *
 * Two layers, solved once per frame by Step():
 *
 *  1. Heavy things: characters, physics objects (crates) and static anchors. Constraints between
 *     them are hand tethers, and the rope between any two things that hold it. A rope of length
 *     D between two holders is just a tether of length D, so a hand on a rope tied to a crate
 *     pulls the crate exactly like a very long arm. Corrections are split by inverse mass:
 *     anchors don't move, crates take most, characters take what's left.
 *     Rope between two holders is measured the way it actually runs: around the corners it
 *     bends over (found by line of sight along its particles). A corner on a physics object is
 *     itself pushed by the tension, so a rope pulled over a crate drags or lifts it.
 *
 *  2. Light things: the rope particles. They fall, collide, and are pulled into place by the
 *     heavy things (ties and hands), but are too light to push them back. Their job is the rope's
 *     shape and where it can be grabbed.
 *     Links are hard: solved last, then re-solved until no link is longer than its rest length.
 *     Particles and the segments between them are swept against the world every substep, and
 *     segments keep a rope's width from each other (self-collision). Still ropes sleep.
 *
 * The character's share is not applied here: UEgCharacterMovementComponent calls Step() from its
 * own movement update and applies the correction with a sweep, so walls still block.
 * Physics objects get theirs as an impulse at the handle.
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

	/** Solve everything for this frame. Safe to call more than once a frame; only the first call runs. */
	void Step(float DeltaTime);

	// Handles

	void RegisterHandle(UEgHandleComponent* Handle);
	void UnregisterHandle(UEgHandleComponent* Handle);
	const TArray<TWeakObjectPtr<UEgHandleComponent>>& GetHandles() const { return Handles; }

	// Tethers (held hands)

	/** Hold a handle. Returns the tether id (INDEX_NONE on failure). */
	int32 AddTether(USceneComponent* Body, const FVector& BodyLocalOffset, UEgHandleComponent* Handle, float MaxLength);

	/** Hold a rope at a distance along it. Returns the tether id (INDEX_NONE on failure). */
	int32 AddRopeTether(USceneComponent* Body, const FVector& BodyLocalOffset, int32 RopeId, float RopeDistance, float MaxLength);

	void RemoveTether(int32 TetherId);
	void SetMaxLength(int32 TetherId, float MaxLength);

	/** Move the point on the body the tether pulls (the shoulder, or lower while pressing up). */
	void SetBodyOffset(int32 TetherId, const FVector& BodyLocalOffset);
	void SetRopeGrip(int32 TetherId, float RopeDistance, bool bPinned);
	const FEgTether* FindTether(int32 TetherId) const { return Tethers.Find(TetherId); }

	// Ropes

	/**
	 * Create a rope laid along Path (world points, at least one). If the path is longer than the
	 * rope, the rope stops short; if shorter, the rest carries on in the path's last direction.
	 */
	int32 CreateRope(AActor* Owner, const TArray<FVector>& Path, float Length, float ParticleSpacing, float Radius);
	void DestroyRope(int32 RopeId);
	const FEgRopeState* FindRope(int32 RopeId) const { return Ropes.Find(RopeId); }
	const TMap<int32, FEgRopeState>& GetRopes() const { return Ropes; }

	/** Set the gravity (cm/s^2) of every particle of a rope. Ropes start with their owner's gravity. */
	void SetRopeGravity(int32 RopeId, const FVector& Gravity);

	/** Tie a rope end to a handle (nullptr unties). The end snaps to the handle. */
	void TieRope(int32 RopeId, EEgRopeEnd End, UEgHandleComponent* Handle);

	// Results for characters, read by UEgCharacterMovementComponent right after Step().

	/** How far Body must move to satisfy its tethers. Returns it once, then zero until the next Step. */
	FVector ConsumeBodyCorrection(const USceneComponent* Body);

	/** Tethers on Body that ended this frame's solve pulled tight. */
	void GetTautLinks(const USceneComponent* Body, TArray<FEgTautLink>& OutLinks) const;

	// Doorways

	/** An actor just went through Portal: tethers held by it, or holding onto it, now run through that doorway. */
	void NotifyPortalCrossing(const AActor* Actor, AEgPortal* Portal);

	/** The rope point at Distance, on the holding body's side of any doorway (for hands). */
	FVector GetRopePointForTether(int32 TetherId, float Distance) const;

	/** Nearest rope distance to a point given on the holding body's side (for a sliding hand). */
	float FindNearestRopeDistanceForTether(int32 TetherId, const FVector& BodyPoint, float AroundDistance, float Window) const;

	/** Does any tether or rope run through this doorway (either end)? A doorway can't close on it. */
	bool IsPortalInUse(const AEgPortal* Portal) const;

	/** Is a rope tied to one of this actor's handles? Such things don't go through doorways yet. */
	bool IsTiedToRope(const AActor* Actor) const;

	/** Points every Spacing cm along a polyline (continuing straight past its end). Used for rope layout and previews. */
	static void LayOutAlongPath(const TArray<FVector>& Path, float Spacing, int32 Segments, TArray<FVector>& OutPoints);

	/** The physics body a handle moves with, or nullptr if it is fixed. */
	static UPrimitiveComponent* FindPhysicsBody(const USceneComponent* Component);

private:
	struct FBodyResult
	{
		FVector Correction = FVector::ZeroVector;
		TArray<FEgTautLink> TautLinks;
	};

	void PruneInvalid();
	/**
	 * Solves one rope. Particles that went in through a doorway are listed in OutCrossings (not yet
	 * moved). OutGripExcess[I] is how far (cm) grip I's rope point ended up beyond its arm's reach.
	 */
	void SolveRope(FEgRopeState& Rope, int32 RopeId, float DeltaTime, const TArray<FEgLightGrip>& InGrips, const TOptional<FVector>* InTiePositions, TArray<TPair<int32, AEgPortal*>>& OutCrossings, TArray<float>& OutGripExcess) const;

	/** Move a rope particle through a doorway, and keep the paths of hands holding next to it right. */
	void CrossRopeParticle(int32 RopeId, int32 ParticleIndex, AEgPortal* Portal);

	/**
	 * Corners the rope bends around between two distances along it, in order from From to To.
	 * Walks the particles keeping line of sight from the last corner; where it breaks, the last
	 * visible particle is a corner. Empty when the rope between them runs free.
	 */
	void FindWrapPivots(const FEgRopeState& Rope, float From, float To, const FCollisionQueryParams& QueryParams, TArray<FEgWrapPivot>& OutPivots) const;

	/** Whether a moving physics object is near a sleeping rope (and so might push it). */
	bool IsRopeDisturbed(const FEgRopeState& Rope) const;

	void DrawDebug() const;

	TArray<TWeakObjectPtr<UEgHandleComponent>> Handles;
	TMap<int32, FEgTether> Tethers;
	TMap<int32, FEgRopeState> Ropes;
	TMap<const USceneComponent*, FBodyResult> BodyResults;

	/** Rope links that bend around corners this frame (holder, corners..., holder), for debug drawing. */
	TArray<TArray<FVector>> DebugWrapPaths;

	int32 NextTetherId = 1;
	int32 NextRopeId = 1;
	uint64 LastStepFrame = MAX_uint64;
};
