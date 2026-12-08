// The Evergarden

#include "Tether/EgTetherSolver.h"
#include "Tether/EgHandleComponent.h"
#include "Gravity/EgGravityComponent.h"
#include "Portal/EgPortal.h"
#include "Portal/EgPortalSubsystem.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "CoreGlobals.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarEgTetherDebug(
	TEXT("eg.Tether.Debug"),
	1,
	TEXT("Draw tethers and ropes. 0 = off, 1 = tethers, 2 = also every handle and rope particle."),
	ECVF_Cheat);

static TAutoConsoleVariable<float> CVarEgTetherMaxPushSpeed(
	TEXT("eg.Tether.MaxPushSpeed"),
	400.f,
	TEXT("Most speed (cm/s) a tether or rope may add to a physics object in one frame."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarEgRopeWrap(
	TEXT("eg.Rope.Wrap"),
	1,
	TEXT("Measure rope between holders around the corners it bends over (1), or in a straight line (0, the old behaviour)."),
	ECVF_Cheat);

static TAutoConsoleVariable<int32> CVarEgRopeSelfCollision(
	TEXT("eg.Rope.SelfCollision"),
	1,
	TEXT("Rope collides with itself (1) or passes through itself (0, the old behaviour)."),
	ECVF_Cheat);

namespace EgSolver
{
	/** Gauss-Seidel passes over the heavy constraints (hands, ropes between holders). */
	static constexpr int32 HeavyIterations = 8;

	/**
	 * Rope particles: substep length, cap on substeps, and passes per substep. The rope is the
	 * core mechanic and the rest of the game is light, so this is generous on purpose.
	 */
	static constexpr float RopeMaxSubstep = 1.f / 240.f;
	static constexpr int32 RopeMaxSubsteps = 8;
	static constexpr int32 RopeIterations = 20;

	/**
	 * After a substep, while any link is longer than its rest length by more than this (cm), run
	 * extra passes of links + contacts only (hands are soft, length is not), up to this many.
	 */
	static constexpr float RopeStretchTolerance = 0.05f;
	static constexpr int32 RopeStrictPasses = 6;

	/** Rope particles rest this far (cm) outside surfaces, so the next sweep starts clear of them. */
	static constexpr float RopeSkin = 0.1f;

	/**
	 * Each rope segment (the straight piece between two particles) is swept with a sphere this
	 * fraction of the rope radius, to catch corners the segment cuts between its particles.
	 * Slightly under 1 so a segment lying on a surface its particles rest on doesn't hit it.
	 */
	static constexpr float RopeSegmentSweepScale = 0.9f;

	/** A sleeping rope wakes when anything near it moves; it sleeps after this many quiet frames. */
	static constexpr int32 RopeSleepFrames = 30;
	static constexpr float RopeSleepSpeed = 1.f; // cm/s: slower than this counts as quiet

	/**
	 * Shortfall (see FEgTether::RopeShortfall): released at this rate (fraction per second) so a
	 * hand gets its full reach back once the rope can give it; never more than the cap (cm).
	 */
	static constexpr float RopeShortfallRelease = 1.5f;
	static constexpr float RopeShortfallMax = 60.f;

	/** Rope particles never move faster than this (cm/s): a last guard against a solver kick. */
	static constexpr float RopeMaxSpeed = 3000.f;

	/** Most corners one stretch of rope between two holders can bend around. */
	static constexpr int32 RopeMaxWrapPivots = 16;

	/** How close (as a fraction of a segment) a particle may get to its neighbour's neighbour. */
	static constexpr float RopeMinFoldRatio = 1.f;

	/** Fraction of rope particle velocity lost per substep (air drag, keeps it calm). */
	static constexpr float RopeDamping = 0.02f;

	/** Fraction of sliding velocity a rope particle loses when it touches something. */
	static constexpr float RopeFriction = 0.4f;

	/** A tether within this (cm) of its max length counts as pulled tight. */
	static constexpr float TautTolerance = 0.5f;

	/** A sliding hand within this (cm) of a rope end is holding the end, and can pull. */
	static constexpr float RopeEndTolerance = 1.f;

	/** Longest frame the solver will integrate in one go (s); hitches are slowed, not exploded. */
	static constexpr float MaxDeltaTime = 1.f / 20.f;
}

namespace EgGeometry
{
	/** Parameter (0..1) of the point on segment A-B closest to X. */
	static float ClosestParam(const FVector& A, const FVector& B, const FVector& X)
	{
		const FVector AB = B - A;
		const double LenSq = AB.SizeSquared();
		return LenSq > UE_KINDA_SMALL_NUMBER ? (float)FMath::Clamp(FVector::DotProduct(X - A, AB) / LenSq, 0.0, 1.0) : 0.f;
	}

	/** Closest points between segments P1-Q1 and P2-Q2 (Ericson, Real-Time Collision Detection 5.1.9). */
	static void ClosestPointsOnSegments(const FVector& P1, const FVector& Q1, const FVector& P2, const FVector& Q2,
		float& OutS, float& OutT, FVector& OutC1, FVector& OutC2)
	{
		const FVector D1 = Q1 - P1;
		const FVector D2 = Q2 - P2;
		const FVector R = P1 - P2;
		const double A = D1.SizeSquared();
		const double E = D2.SizeSquared();
		const double F = FVector::DotProduct(D2, R);
		constexpr double Eps = 1e-8;

		double S = 0.0;
		double T = 0.0;
		if (A <= Eps && E <= Eps)
		{
			// Both are points.
		}
		else if (A <= Eps)
		{
			T = FMath::Clamp(F / E, 0.0, 1.0);
		}
		else
		{
			const double C = FVector::DotProduct(D1, R);
			if (E <= Eps)
			{
				S = FMath::Clamp(-C / A, 0.0, 1.0);
			}
			else
			{
				const double B = FVector::DotProduct(D1, D2);
				const double Denominator = A * E - B * B;
				S = Denominator > Eps ? FMath::Clamp((B * F - C * E) / Denominator, 0.0, 1.0) : 0.0;
				T = (B * S + F) / E;
				if (T < 0.0)
				{
					T = 0.0;
					S = FMath::Clamp(-C / A, 0.0, 1.0);
				}
				else if (T > 1.0)
				{
					T = 1.0;
					S = FMath::Clamp((B - C) / A, 0.0, 1.0);
				}
			}
		}

		OutS = (float)S;
		OutT = (float)T;
		OutC1 = P1 + D1 * S;
		OutC2 = P2 + D2 * T;
	}
}

// ------------------------------------------------------------------------------------------------
// Small types

FVector FEgTether::GetBodyPoint() const
{
	const USceneComponent* B = Body.Get();
	return B ? B->GetComponentTransform().TransformPosition(BodyLocalOffset) : FVector::ZeroVector;
}

FVector FEgRopeState::GetPoint(float Distance) const
{
	const int32 Num = Particles.Num();
	if (Num == 0)
	{
		return FVector::ZeroVector;
	}
	if (Num == 1 || SegmentLength <= UE_KINDA_SMALL_NUMBER)
	{
		return Particles[0].Position;
	}

	const float F = FMath::Clamp(Distance, 0.f, Length) / SegmentLength;
	const int32 I = FMath::Clamp(FMath::FloorToInt(F), 0, Num - 2);
	const float T = FMath::Clamp(F - I, 0.f, 1.f);
	// Both ends of the segment on particle I's side of any doorway between them.
	const FVector B = HasPortals() ? GetSegmentBToA(I).TransformPosition(Particles[I + 1].Position) : Particles[I + 1].Position;
	return FMath::Lerp(Particles[I].Position, B, T);
}

float FEgRopeState::FindNearestDistance(const FVector& Point, float AroundDistance, float Window) const
{
	const int32 Num = Particles.Num();
	if (Num < 2 || SegmentLength <= UE_KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	int32 First = 0;
	int32 Last = Num - 2;
	if (Window > 0.f)
	{
		First = FMath::Clamp(FMath::FloorToInt((AroundDistance - Window) / SegmentLength), 0, Num - 2);
		Last = FMath::Clamp(FMath::FloorToInt((AroundDistance + Window) / SegmentLength), 0, Num - 2);
	}

	float BestDistSq = TNumericLimits<float>::Max();
	float BestS = AroundDistance;
	for (int32 I = First; I <= Last; ++I)
	{
		const FVector A = Particles[I].Position;
		const FVector B = HasPortals() ? GetSegmentBToA(I).TransformPosition(Particles[I + 1].Position) : Particles[I + 1].Position;
		const FVector AB = B - A;
		const float LenSq = AB.SizeSquared();
		const float T = LenSq > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Point - A, AB) / LenSq, 0.f, 1.f) : 0.f;
		const float DistSq = FVector::DistSquared(Point, A + AB * T);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestS = (I + T) * SegmentLength;
		}
	}
	return FMath::Clamp(BestS, 0.f, Length);
}

float FEgRopeState::FindNearestDistanceInRopeSpace(const FVector& RootPoint, float AroundDistance, float Window) const
{
	const int32 Num = Particles.Num();
	if (Num < 2 || SegmentLength <= UE_KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	int32 First = 0;
	int32 Last = Num - 2;
	if (Window > 0.f)
	{
		First = FMath::Clamp(FMath::FloorToInt((AroundDistance - Window) / SegmentLength), 0, Num - 2);
		Last = FMath::Clamp(FMath::FloorToInt((AroundDistance + Window) / SegmentLength), 0, Num - 2);
	}

	float BestDistSq = TNumericLimits<float>::Max();
	float BestS = AroundDistance;
	for (int32 I = First; I <= Last; ++I)
	{
		const FVector A = GetParticleToRoot(I).TransformPosition(Particles[I].Position);
		const FVector B = GetParticleToRoot(I + 1).TransformPosition(Particles[I + 1].Position);
		const FVector AB = B - A;
		const float LenSq = AB.SizeSquared();
		const float T = LenSq > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(RootPoint - A, AB) / LenSq, 0.f, 1.f) : 0.f;
		const float DistSq = FVector::DistSquared(RootPoint, A + AB * T);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestS = (I + T) * SegmentLength;
		}
	}
	return FMath::Clamp(BestS, 0.f, Length);
}

FTransform FEgRopeState::GetSegmentBToA(int32 I) const
{
	if (!HasPortals() || !ParticleToRoot.IsValidIndex(I + 1))
	{
		return FTransform::Identity;
	}
	// (X * Y applies X first): from I+1's side to the root, then from the root to I's side.
	return ParticleToRoot[I + 1] * ParticleToRoot[I].Inverse();
}

int32 FEgRopeState::GetSpaceIndex(float Distance) const
{
	const int32 Num = Particles.Num();
	if (Num < 2 || SegmentLength <= UE_KINDA_SMALL_NUMBER)
	{
		return 0;
	}
	return FMath::Clamp(FMath::FloorToInt(FMath::Clamp(Distance, 0.f, Length) / SegmentLength), 0, Num - 2);
}

void FEgRopeState::OnParticleCrossed(int32 I, AEgPortal* Portal)
{
	if (!Portal || !Particles.IsValidIndex(I) || !Portal->GetPartner())
	{
		return;
	}

	const FTransform T = Portal->GetTransformToPartner();
	FEgRopeParticle& Particle = Particles[I];
	Particle.Position = T.TransformPosition(Particle.Position);
	Particle.PrevPosition = T.TransformPosition(Particle.PrevPosition);
	Particle.Gravity = T.TransformVectorNoScale(Particle.Gravity);

	const int32 NumSegments = Particles.Num() - 1;
	if (SegmentPaths.Num() != NumSegments)
	{
		SegmentPaths.SetNum(NumSegments);
	}
	if (I > 0)
	{
		SegmentPaths[I - 1].OnBCrossed(Portal);
	}
	if (I < NumSegments)
	{
		SegmentPaths[I].OnACrossed(Portal);
	}
	RebuildPortalTransforms();
}

void FEgRopeState::RebuildPortalTransforms()
{
	bool bAny = false;
	for (const FEgPortalPath& Path : SegmentPaths)
	{
		bAny |= !Path.IsEmpty();
	}
	if (!bAny)
	{
		SegmentPaths.Reset();
		ParticleToRoot.Reset();
		return;
	}

	const int32 Num = Particles.Num();
	ParticleToRoot.SetNum(Num);
	ParticleToRoot[0] = FTransform::Identity;
	for (int32 I = 0; I + 1 < Num; ++I)
	{
		// From I+1's side back to I's side, then on to the root.
		const FTransform BToA = SegmentPaths.IsValidIndex(I) ? SegmentPaths[I].GetBToA() : FTransform::Identity;
		ParticleToRoot[I + 1] = BToA * ParticleToRoot[I];
	}
}

bool FEgRopeState::UsesPortal(const AEgPortal* Portal) const
{
	for (const FEgPortalPath& Path : SegmentPaths)
	{
		if (Path.Uses(Portal))
		{
			return true;
		}
	}
	return false;
}

bool FEgRopeState::HasPortalsBetween(float From, float To) const
{
	if (!HasPortals() || SegmentLength <= UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	const int32 A = FMath::Clamp(FMath::FloorToInt(FMath::Min(From, To) / SegmentLength) - 1, 0, SegmentPaths.Num() - 1);
	const int32 B = FMath::Clamp(FMath::CeilToInt(FMath::Max(From, To) / SegmentLength), 0, SegmentPaths.Num() - 1);
	for (int32 I = A; I <= B; ++I)
	{
		if (!SegmentPaths[I].IsEmpty())
		{
			return true;
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------
// Subsystem plumbing

UEgTetherSolver* UEgTetherSolver::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UEgTetherSolver>() : nullptr;
}

TStatId UEgTetherSolver::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEgTetherSolver, STATGROUP_Tickables);
}

bool UEgTetherSolver::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UEgTetherSolver::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Normally the character's movement update already ran Step() this frame (so its correction
	// lands inside its own move). This catches frames where nothing did, e.g. no player yet.
	Step(DeltaTime);

	DrawDebug();
}

UPrimitiveComponent* UEgTetherSolver::FindPhysicsBody(const USceneComponent* Component)
{
	for (const USceneComponent* C = Component; C; C = C->GetAttachParent())
	{
		if (const UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(C))
		{
			if (Primitive->IsSimulatingPhysics())
			{
				return const_cast<UPrimitiveComponent*>(Primitive);
			}
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------
// Handles and tethers

void UEgTetherSolver::RegisterHandle(UEgHandleComponent* Handle)
{
	if (Handle)
	{
		Handles.AddUnique(Handle);
	}
}

void UEgTetherSolver::UnregisterHandle(UEgHandleComponent* Handle)
{
	Handles.Remove(Handle);
}

int32 UEgTetherSolver::AddTether(USceneComponent* Body, const FVector& BodyLocalOffset, UEgHandleComponent* Handle, float MaxLength)
{
	if (!Body || !Handle)
	{
		return INDEX_NONE;
	}

	FEgTether Tether;
	Tether.Body = Body;
	Tether.BodyLocalOffset = BodyLocalOffset;
	Tether.Handle = Handle;
	Tether.MaxLength = FMath::Max(0.f, MaxLength);

	const int32 Id = NextTetherId++;
	Tethers.Add(Id, Tether);
	return Id;
}

int32 UEgTetherSolver::AddRopeTether(USceneComponent* Body, const FVector& BodyLocalOffset, int32 RopeId, float RopeDistance, float MaxLength)
{
	const FEgRopeState* Rope = Ropes.Find(RopeId);
	if (!Body || !Rope)
	{
		return INDEX_NONE;
	}

	FEgTether Tether;
	Tether.Body = Body;
	Tether.BodyLocalOffset = BodyLocalOffset;
	Tether.RopeId = RopeId;
	Tether.RopeDistance = FMath::Clamp(RopeDistance, 0.f, Rope->Length);
	Tether.MaxLength = FMath::Max(0.f, MaxLength);

	const int32 Id = NextTetherId++;
	Tethers.Add(Id, Tether);
	return Id;
}

void UEgTetherSolver::RemoveTether(int32 TetherId)
{
	Tethers.Remove(TetherId);
}

void UEgTetherSolver::SetMaxLength(int32 TetherId, float MaxLength)
{
	if (FEgTether* Tether = Tethers.Find(TetherId))
	{
		Tether->MaxLength = FMath::Max(0.f, MaxLength);
	}
}

void UEgTetherSolver::SetBodyOffset(int32 TetherId, const FVector& BodyLocalOffset)
{
	if (FEgTether* Tether = Tethers.Find(TetherId))
	{
		Tether->BodyLocalOffset = BodyLocalOffset;
	}
}

void UEgTetherSolver::SetRopeGrip(int32 TetherId, float RopeDistance, bool bPinned)
{
	FEgTether* Tether = Tethers.Find(TetherId);
	const FEgRopeState* Rope = Tether ? Ropes.Find(Tether->RopeId) : nullptr;
	if (Rope)
	{
		const float NewDistance = FMath::Clamp(RopeDistance, 0.f, Rope->Length);

		// Sliding along the rope over a doorway: the held point is now on the far side of it.
		if (Rope->HasPortals())
		{
			const int32 From = Rope->GetSpaceIndex(Tether->RopeDistance);
			const int32 To = Rope->GetSpaceIndex(NewDistance);
			for (int32 K = From; K < To; ++K)
			{
				for (const TWeakObjectPtr<AEgPortal>& Entry : Rope->SegmentPaths[K].Entries)
				{
					Tether->PortalPath.OnBCrossed(Entry.Get());
				}
			}
			for (int32 K = From - 1; K >= To; --K)
			{
				const auto& Entries = Rope->SegmentPaths[K].Entries;
				for (int32 E = Entries.Num() - 1; E >= 0; --E)
				{
					if (AEgPortal* Entered = Entries[E].Get())
					{
						Tether->PortalPath.OnBCrossed(Entered->GetPartner());
					}
				}
			}
		}

		Tether->RopeDistance = NewDistance;
		Tether->bRopePinned = bPinned;
	}
}

// ------------------------------------------------------------------------------------------------
// Ropes

int32 UEgTetherSolver::CreateRope(AActor* Owner, const TArray<FVector>& Path, float Length, float ParticleSpacing, float Radius)
{
	FEgRopeState Rope;
	Rope.Owner = Owner;
	Rope.Length = FMath::Max(Length, 10.f);
	Rope.Radius = FMath::Max(Radius, 0.5f);

	const int32 Segments = FMath::Clamp(FMath::CeilToInt(Rope.Length / FMath::Max(ParticleSpacing, 5.f)), 1, 512);
	Rope.SegmentLength = Rope.Length / Segments;

	// Gravity belongs to the thing: the rope falls the way its owner does.
	const FVector Gravity = Owner ? UEgGravityComponent::GetGravityFor(Owner) : UEgGravityComponent::GetWorldGravity(this);

	TArray<FVector> Points;
	LayOutAlongPath(Path, Rope.SegmentLength, Segments, Points);

	Rope.Particles.SetNum(Points.Num());
	for (int32 I = 0; I < Points.Num(); ++I)
	{
		FEgRopeParticle& P = Rope.Particles[I];
		P.Position = Points[I];
		P.PrevPosition = Points[I];
		P.Gravity = Gravity;
	}

	const int32 Id = NextRopeId++;
	Ropes.Add(Id, MoveTemp(Rope));
	return Id;
}

void UEgTetherSolver::SetRopeGravity(int32 RopeId, const FVector& Gravity)
{
	if (FEgRopeState* Rope = Ropes.Find(RopeId))
	{
		// The rope's down is given on particle 0's side; past a doorway it turns with the doorway.
		for (int32 I = 0; I < Rope->Particles.Num(); ++I)
		{
			Rope->Particles[I].Gravity = Rope->GetParticleToRoot(I).InverseTransformVectorNoScale(Gravity);
		}
		Rope->QuietFrames = 0; // a sleeping rope must notice its new down
	}
}

void UEgTetherSolver::LayOutAlongPath(const TArray<FVector>& Path, float Spacing, int32 Segments, TArray<FVector>& OutPoints)
{
	OutPoints.Reset(Segments + 1);
	if (Path.Num() == 0)
	{
		OutPoints.Init(FVector::ZeroVector, Segments + 1);
		return;
	}

	int32 Leg = 0;          // current path segment
	float LegStart = 0.f;   // distance along the path where it starts
	FVector LastDir = FVector(0.f, 0.f, -1.f);

	for (int32 I = 0; I <= Segments; ++I)
	{
		const float D = I * Spacing;

		// Advance to the path segment containing D.
		while (Leg < Path.Num() - 1 && D > LegStart + FVector::Dist(Path[Leg], Path[Leg + 1]))
		{
			LegStart += FVector::Dist(Path[Leg], Path[Leg + 1]);
			LastDir = (Path[Leg + 1] - Path[Leg]).GetSafeNormal(UE_SMALL_NUMBER, LastDir);
			++Leg;
		}

		if (Leg < Path.Num() - 1)
		{
			const FVector A = Path[Leg];
			const FVector B = Path[Leg + 1];
			const float LegLength = FVector::Dist(A, B);
			const float T = LegLength > UE_KINDA_SMALL_NUMBER ? (D - LegStart) / LegLength : 0.f;
			OutPoints.Add(FMath::Lerp(A, B, FMath::Clamp(T, 0.f, 1.f)));
		}
		else
		{
			// Past the end of the path: keep going the way it was heading.
			OutPoints.Add(Path.Last() + LastDir * (D - LegStart));
		}
	}
}

void UEgTetherSolver::DestroyRope(int32 RopeId)
{
	Ropes.Remove(RopeId);
	for (auto It = Tethers.CreateIterator(); It; ++It)
	{
		if (It.Value().RopeId == RopeId)
		{
			It.RemoveCurrent();
		}
	}
}

void UEgTetherSolver::TieRope(int32 RopeId, EEgRopeEnd End, UEgHandleComponent* Handle)
{
	FEgRopeState* Rope = Ropes.Find(RopeId);
	if (!Rope || Rope->Particles.Num() == 0)
	{
		return;
	}

	const int32 TieIndex = End == EEgRopeEnd::Start ? 0 : 1;
	Rope->Ties[TieIndex] = Handle;
	Rope->QuietFrames = 0;

	if (Handle)
	{
		FEgRopeParticle& P = End == EEgRopeEnd::Start ? Rope->Particles[0] : Rope->Particles.Last();
		P.Position = Handle->GetGripLocation();
		P.PrevPosition = P.Position;
	}
}

// ------------------------------------------------------------------------------------------------
// Results

FVector UEgTetherSolver::ConsumeBodyCorrection(const USceneComponent* Body)
{
	if (FBodyResult* Result = BodyResults.Find(Body))
	{
		const FVector Correction = Result->Correction;
		Result->Correction = FVector::ZeroVector;
		return Correction;
	}
	return FVector::ZeroVector;
}

void UEgTetherSolver::GetTautLinks(const USceneComponent* Body, TArray<FEgTautLink>& OutLinks) const
{
	OutLinks.Reset();
	if (const FBodyResult* Result = BodyResults.Find(Body))
	{
		OutLinks = Result->TautLinks;
	}
}

// ------------------------------------------------------------------------------------------------
// The solve

void UEgTetherSolver::Step(float DeltaTime)
{
	using namespace EgSolver;

	if (LastStepFrame == GFrameCounter)
	{
		return;
	}
	LastStepFrame = GFrameCounter;

	PruneInvalid();
	BodyResults.Reset();

	if (DeltaTime <= 0.f)
	{
		return; // paused
	}
	const float Dt = FMath::Min(DeltaTime, MaxDeltaTime);

	// ---- Heavy layer: characters, physics objects, static anchors ----------------------------

	// Something that can be moved by a correction. Static things aren't bodies at all.
	struct FBody
	{
		USceneComponent* Key = nullptr;          // capsule for characters, handle for physics points
		UPrimitiveComponent* Physics = nullptr;  // set for points on physics objects
		bool bCharacter = false;
		bool bGrounded = false;
		FVector Up = FVector::UpVector;
		float InvMass = 0.f;
		FVector Now = FVector::ZeroVector;       // physics: the point's location before prediction
		FVector Velocity = FVector::ZeroVector;  // physics: the point's velocity before the solve
		FVector Delta = FVector::ZeroVector;     // accumulated correction
	};

	struct FPoint
	{
		int32 Body = INDEX_NONE;                 // INDEX_NONE = fixed in the world
		FVector Start = FVector::ZeroVector;     // world location this frame (predicted for physics)
	};

	struct FLink
	{
		FPoint A;
		FPoint B;

		/**
		 * Corners the rope bends around on its way from A to B, in order. Empty for a straight
		 * link. With corners, the constraint is on the whole bent path: |A-C1| + |C1-C2| + ... +
		 * |Cn-B| <= MaxLength. Corners on physics objects are pushed by the rope's tension.
		 */
		TArray<FPoint, TInlineAllocator<4>> Via;

		float MaxLength = 0.f;

		/**
		 * For a hand holding something on the other side of a doorway: carries B's position to
		 * A's side, so the link is measured straight through the doorway. Never set with Via.
		 */
		FTransform BToA = FTransform::Identity;
		bool bThroughPortal = false;

		/** Exactly MaxLength, never shorter either: two points on the same rigid physics object. */
		bool bRigid = false;

		int32 NumPoints() const { return Via.Num() + 2; }
		const FPoint& GetPoint(int32 K) const { return K == 0 ? A : (K == Via.Num() + 1 ? B : Via[K - 1]); }
	};

	TArray<FBody> Bodies;
	TMap<const USceneComponent*, int32> BodyIndex;

	// Turn "a point on this component" into a solver point, creating its body on first use.
	auto MakePoint = [&](USceneComponent* Component, const FVector& WorldPoint) -> FPoint
	{
		FPoint Point;
		Point.Start = WorldPoint;
		if (!Component)
		{
			return Point;
		}

		// Characters: the whole capsule moves as one, translation only.
		if (const ACharacter* Character = Cast<ACharacter>(Component->GetOwner()))
		{
			if (Character->GetRootComponent() == Component)
			{
				if (const int32* Found = BodyIndex.Find(Component))
				{
					Point.Body = *Found;
					return Point;
				}
				const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
				FBody Body;
				Body.Key = Component;
				Body.bCharacter = true;
				Body.InvMass = 1.f / FMath::Max(Movement ? Movement->Mass : 70.f, 1.f);
				Body.bGrounded = Movement && Movement->IsMovingOnGround();
				Body.Up = Movement ? -Movement->GetGravityDirection() : FVector::UpVector;
				Point.Body = Bodies.Add(Body);
				BodyIndex.Add(Component, Point.Body);
				return Point;
			}
		}

		// Points on physics objects: each point gets its own effective mass, which folds in how
		// easily the object turns about that point. Two handles on one crate are solved as two
		// separate points; Chaos puts them back together.
		if (UPrimitiveComponent* Physics = FindPhysicsBody(Component))
		{
			const FVector Velocity = Physics->GetPhysicsLinearVelocityAtPoint(WorldPoint);
			Point.Start = WorldPoint + Velocity * Dt;
			if (const int32* Found = BodyIndex.Find(Component))
			{
				Point.Body = *Found;
				return Point;
			}

			const float Mass = FMath::Max(Physics->GetMass(), 0.01f);
			const FVector Inertia = Physics->GetInertiaTensor();
			const float MinInertia = FMath::Max(FMath::Min3(Inertia.X, Inertia.Y, Inertia.Z), UE_KINDA_SMALL_NUMBER);
			const float Lever = FVector::Dist(WorldPoint, Physics->GetCenterOfMass());

			FBody Body;
			Body.Key = Component;
			Body.Physics = Physics;
			Body.InvMass = 1.f / Mass + (Lever * Lever) / MinInertia;
			Body.Now = WorldPoint;
			Body.Velocity = Velocity;
			Point.Body = Bodies.Add(Body);
			BodyIndex.Add(Component, Point.Body);
			return Point;
		}

		return Point; // fixed
	};

	auto PointPosition = [&Bodies](const FPoint& P)
	{
		return P.Body == INDEX_NONE ? P.Start : P.Start + Bodies[P.Body].Delta;
	};

	auto PointInvMass = [&Bodies](const FPoint& P)
	{
		return P.Body == INDEX_NONE ? 0.f : Bodies[P.Body].InvMass;
	};

	auto MovePoint = [&Bodies](const FPoint& P, FVector D)
	{
		if (P.Body == INDEX_NONE)
		{
			return;
		}
		FBody& Body = Bodies[P.Body];
		if (Body.bGrounded)
		{
			// The floor holds a walking character up: it can't be pushed down into it.
			const float Down = FVector::DotProduct(D, Body.Up);
			if (Down < 0.f)
			{
				D -= Body.Up * Down;
			}
		}
		Body.Delta += D;
	};

	TArray<FLink> Links;

	// Hands on handles.
	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		const FEgTether& Tether = Pair.Value;
		if (Tether.IsRopeGrip())
		{
			continue;
		}
		UEgHandleComponent* Handle = Tether.Handle.Get();
		FLink Link;
		Link.A = MakePoint(Tether.Body.Get(), Tether.GetBodyPoint());
		Link.B = MakePoint(Handle, Handle->GetGripLocation());
		Link.MaxLength = Tether.MaxLength;
		if (!Tether.PortalPath.IsEmpty())
		{
			Link.BToA = Tether.PortalPath.GetBToA();
			Link.bThroughPortal = true;
		}
		Links.Add(Link);
	}

	// Ropes between holders. Everything that can pull on a rope (a tie, a squeezing hand, a hand
	// that has slid to an end) is a load point. Neighbouring load points can't be farther apart
	// than the rope between them, plus the arms holding it.
	struct FLoadPoint
	{
		float Distance = 0.f;
		FPoint Point;
		float Reach = 0.f;
		const USceneComponent* Holder = nullptr;

		/** Carries this holder's position to rope space (particle 0's side of any doorway). */
		FTransform ToRoot = FTransform::Identity;
	};

	const bool bWrap = CVarEgRopeWrap.GetValueOnGameThread() != 0;

	// A hand's reach on a rope as the heavy layer sees it: the arm, less what the rope couldn't
	// give last frame (it never asks the rope to stretch).
	auto HeavyReach = [](const FEgTether& Tether)
	{
		return FMath::Max(Tether.MaxLength - Tether.RopeShortfall, 0.f);
	};
	TArray<FEgWrapPivot> Pivots;

	for (const TPair<int32, FEgRopeState>& RopePair : Ropes)
	{
		const FEgRopeState& Rope = RopePair.Value;
		TArray<FLoadPoint, TInlineAllocator<6>> Loads;

		// Line of sight along the rope ignores the rope itself and everything holding it (a
		// rope can't bend around the crate it is tied to, or the character holding it).
		FCollisionQueryParams WrapParams(SCENE_QUERY_STAT(EgRopeWrap), /*bTraceComplex*/ false, Rope.Owner.Get());
		for (const EEgRopeEnd End : { EEgRopeEnd::Start, EEgRopeEnd::End })
		{
			if (const UEgHandleComponent* Tie = Rope.GetTie(End))
			{
				WrapParams.AddIgnoredActor(Tie->GetOwner());
			}
		}
		for (const TPair<int32, FEgTether>& Pair : Tethers)
		{
			if (Pair.Value.RopeId == RopePair.Key && Pair.Value.Body.IsValid())
			{
				WrapParams.AddIgnoredActor(Pair.Value.Body->GetOwner());
			}
		}

		// A link between whatever holds the rope at distance From (A) and at distance To (B).
		// The rope between them may bend around corners; the link then follows the bends, so
		// pulling a rope over a ledge or around a pillar measures it the way it actually runs.
		// Through a doorway, the link is measured straight through it (no corner wrapping yet).
		auto AddRopeLink = [&](const FPoint& A, const FPoint& B, float MaxLength, float From, float To, const FTransform& AToRoot, const FTransform& BToRoot)
		{
			FLink Link;
			Link.A = A;
			Link.B = B;
			Link.MaxLength = MaxLength;
			const bool bThroughDoorway = Rope.HasPortalsBetween(From, To) || !AToRoot.Equals(BToRoot, 0.01f);
			if (bThroughDoorway)
			{
				Link.BToA = BToRoot * AToRoot.Inverse();
				Link.bThroughPortal = true;
			}
			else if (bWrap)
			{
				FindWrapPivots(Rope, From, To, WrapParams, Pivots);
				for (const FEgWrapPivot& Pivot : Pivots)
				{
					Link.Via.Add(MakePoint(Pivot.Component, Pivot.Location));
				}
			}
			Links.Add(MoveTemp(Link));
		};

		// A hand's shoulder, carried to the side of the rope point it holds, then to rope space.
		auto HandToRoot = [&Rope](const FEgTether& Tether)
		{
			return Tether.PortalPath.GetAToB() * Rope.GetParticleToRoot(Rope.GetSpaceIndex(Tether.RopeDistance));
		};

		for (const EEgRopeEnd End : { EEgRopeEnd::Start, EEgRopeEnd::End })
		{
			if (UEgHandleComponent* Tie = Rope.GetTie(End))
			{
				FLoadPoint Load;
				Load.Distance = Rope.GetEndDistance(End);
				Load.Point = MakePoint(Tie, Tie->GetGripLocation());
				Load.ToRoot = Rope.GetParticleToRoot(End == EEgRopeEnd::Start ? 0 : Rope.Particles.Num() - 1);
				Loads.Add(Load);
			}
		}

		for (const TPair<int32, FEgTether>& Pair : Tethers)
		{
			const FEgTether& Tether = Pair.Value;
			if (Tether.RopeId != RopePair.Key)
			{
				continue;
			}
			const bool bAtEnd = Tether.RopeDistance <= RopeEndTolerance || Tether.RopeDistance >= Rope.Length - RopeEndTolerance;
			if (Tether.bRopePinned || bAtEnd)
			{
				FLoadPoint Load;
				Load.Distance = Tether.RopeDistance;
				Load.Point = MakePoint(Tether.Body.Get(), Tether.GetBodyPoint());
				Load.Reach = HeavyReach(Tether);
				Load.Holder = Tether.Body.Get();
				Load.ToRoot = HandToRoot(Tether);
				Loads.Add(Load);
			}
		}

		Loads.Sort([](const FLoadPoint& A, const FLoadPoint& B) { return A.Distance < B.Distance; });

		for (int32 I = 1; I < Loads.Num(); ++I)
		{
			const FLoadPoint& A = Loads[I - 1];
			const FLoadPoint& B = Loads[I];
			if (A.Holder && A.Holder == B.Holder)
			{
				continue; // both hands of the same body: the rope between them pulls on nothing
			}
			// Between two knots (no hands), what the rope particles couldn't reach is learned on the rope.
			const float Shortfall = !A.Holder && !B.Holder ? Rope.TieShortfall : 0.f;
			AddRopeLink(A.Point, B.Point, FMath::Max(A.Reach + B.Reach + (B.Distance - A.Distance) - Shortfall, 0.f), A.Distance, B.Distance, A.ToRoot, B.ToRoot);
		}

		// Hands letting the rope run through their fingers. The rope can slide until the hand
		// reaches the far end, so such a hand can be at most "arm + all the rope beyond the
		// holder" away from whatever holds the rope. Walk past that and you pull, exactly as if
		// you had slid to the end and gripped it.
		for (const TPair<int32, FEgTether>& Pair : Tethers)
		{
			const FEgTether& Tether = Pair.Value;
			if (Tether.RopeId != RopePair.Key || Tether.bRopePinned)
			{
				continue;
			}
			const float S = Tether.RopeDistance;
			if (S <= RopeEndTolerance || S >= Rope.Length - RopeEndTolerance)
			{
				continue; // at an end: already a load point above
			}

			const FLoadPoint* Below = nullptr;
			const FLoadPoint* Above = nullptr;
			for (const FLoadPoint& Load : Loads)
			{
				if (Load.Holder == Tether.Body.Get())
				{
					continue; // your other hand doesn't hold you back
				}
				if (Load.Distance < S)
				{
					Below = &Load; // sorted, so the last one below is the nearest
				}
				else if (!Above)
				{
					Above = &Load;
				}
			}

			const FPoint Shoulder = MakePoint(Tether.Body.Get(), Tether.GetBodyPoint());
			const FTransform ShoulderToRoot = HandToRoot(Tether);
			if (Below)
			{
				// Rope can run out toward the end (or toward the next holder above).
				// It bends around whatever the rope between the holder and the hand bends around.
				const float Free = (Above ? Above->Distance : Rope.Length) - Below->Distance;
				AddRopeLink(Below->Point, Shoulder, Below->Reach + HeavyReach(Tether) + Free, Below->Distance, S, Below->ToRoot, ShoulderToRoot);
			}
			if (Above)
			{
				const float Free = Above->Distance - (Below ? Below->Distance : 0.f);
				AddRopeLink(Shoulder, Above->Point, Above->Reach + HeavyReach(Tether) + Free, S, Above->Distance, ShoulderToRoot, Above->ToRoot);
			}
		}
	}

	// Path of a link this iteration: total length, and the unit direction of each straight piece.
	// A link's point K, on A's side of any doorway the link runs through.
	auto LinkPointPosition = [&](const FLink& Link, int32 K) -> FVector
	{
		const FVector P = PointPosition(Link.GetPoint(K));
		return Link.bThroughPortal && K == Link.NumPoints() - 1 ? Link.BToA.TransformPosition(P) : P;
	};

	auto MeasureLink = [&](const FLink& Link, TArray<FVector, TInlineAllocator<8>>& OutDirs) -> float
	{
		OutDirs.Reset();
		float Length = 0.f;
		FVector Prev = PointPosition(Link.A);
		for (int32 K = 1; K < Link.NumPoints(); ++K)
		{
			const FVector Next = LinkPointPosition(Link, K);
			const FVector D = Next - Prev;
			const float Len = D.Size();
			OutDirs.Add(Len > UE_KINDA_SMALL_NUMBER ? D / Len : FVector::ZeroVector);
			Length += Len;
			Prev = Next;
		}
		return Length;
	};
	TArray<FVector, TInlineAllocator<8>> Dirs;
	TArray<FVector, TInlineAllocator<8>> Gradients;

	// Points on the same physics object (a crate held by one handle and tied by another) are
	// solved as separate points, so join them rigidly: whatever holds one end of the crate is
	// held back by whatever holds the other. Without this, holding a rope-tied crate and walking
	// away dragged it past the rope's length (Daniel, 2026-12-08).
	for (int32 I = 0; I < Bodies.Num(); ++I)
	{
		for (int32 J = I + 1; J < Bodies.Num(); ++J)
		{
			if (!Bodies[I].Physics || Bodies[I].Physics != Bodies[J].Physics)
			{
				continue;
			}
			FLink Link;
			Link.A.Body = I;
			Link.A.Start = Bodies[I].Now + Bodies[I].Velocity * Dt;
			Link.B.Body = J;
			Link.B.Start = Bodies[J].Now + Bodies[J].Velocity * Dt;
			Link.MaxLength = FVector::Dist(Bodies[I].Now, Bodies[J].Now);
			Link.bRigid = true;
			Links.Add(Link);
		}
	}

	// Gauss-Seidel: project each stretched link in turn, split by inverse mass.
	for (int32 Iter = 0; Iter < HeavyIterations; ++Iter)
	{
		bool bAnyStretched = false;
		for (const FLink& Link : Links)
		{
			if (Link.Via.Num() > 0)
			{
				// Bent link. The gradient of the path length at each point is the difference of
				// the directions of the pieces either side of it: ends are pulled toward their
				// nearest corner, a movable corner is pushed along the bisector of the bend.
				const float Length = MeasureLink(Link, Dirs);
				if (Length <= Link.MaxLength + UE_KINDA_SMALL_NUMBER)
				{
					continue;
				}
				const int32 Count = Link.NumPoints();
				Gradients.Reset();
				float Denominator = 0.f;
				for (int32 K = 0; K < Count; ++K)
				{
					const FVector G = (K > 0 ? Dirs[K - 1] : FVector::ZeroVector) - (K < Count - 1 ? Dirs[K] : FVector::ZeroVector);
					Gradients.Add(G);
					Denominator += PointInvMass(Link.GetPoint(K)) * G.SizeSquared();
				}
				if (Denominator <= UE_KINDA_SMALL_NUMBER)
				{
					continue;
				}
				const float Lambda = (Length - Link.MaxLength) / Denominator;
				for (int32 K = 0; K < Count; ++K)
				{
					const FPoint& Point = Link.GetPoint(K);
					MovePoint(Point, -Gradients[K] * (Lambda * PointInvMass(Point)));
				}
				bAnyStretched = true;
				continue;
			}

			const FVector Delta = LinkPointPosition(Link, 1) - PointPosition(Link.A);
			const float Dist = Delta.Size();
			if (Link.bRigid ? (Dist < UE_KINDA_SMALL_NUMBER || FMath::IsNearlyEqual(Dist, Link.MaxLength, 0.1f))
				: Dist <= Link.MaxLength + UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const float WA = PointInvMass(Link.A);
			const float WB = PointInvMass(Link.B);
			const float W = WA + WB;
			if (W <= 0.f)
			{
				continue;
			}
			const FVector Correction = Delta * ((Dist - Link.MaxLength) / Dist / W);
			MovePoint(Link.A, Correction * WA);
			// Through a doorway, B's share is turned back to B's own side.
			MovePoint(Link.B, Link.BToA.InverseTransformVectorNoScale(-Correction * WB));
			bAnyStretched = true;
		}
		if (!bAnyStretched)
		{
			break;
		}
	}

	// Physics objects: turn the position correction into a velocity change, as an impulse at
	// the handle so they also turn. Characters: hand the correction to their movement component.
	for (FBody& Body : Bodies)
	{
		if (Body.Physics && !Body.Delta.IsNearlyZero(0.01f) && Body.InvMass > 0.f)
		{
			// Capped: a constraint that can't be met (a box pulled into a wall by a taut rope)
			// otherwise pumps in more speed every frame until the box jitters, spins and
			// finally tunnels out through the wall (Daniel's gym playtest, 2026-12-08).
			const float MaxSpeed = FMath::Max(CVarEgTetherMaxPushSpeed.GetValueOnGameThread(), 1.f);
			const FVector SpeedChange = (Body.Delta / Dt).GetClampedToMaxSize(MaxSpeed);
			const FVector Impulse = SpeedChange / Body.InvMass;
			Body.Physics->WakeAllRigidBodies();
			Body.Physics->AddImpulseAtLocation(Impulse, Body.Now);
		}
		else if (Body.bCharacter)
		{
			BodyResults.FindOrAdd(Body.Key).Correction = Body.Delta;
		}
	}

	// Record taut links on characters so their movement can drop velocity that would stretch them.
	DebugWrapPaths.Reset();
	for (const FLink& Link : Links)
	{
		if (Link.Via.Num() > 0)
		{
			TArray<FVector>& Path = DebugWrapPaths.AddDefaulted_GetRef();
			for (int32 K = 0; K < Link.NumPoints(); ++K)
			{
				Path.Add(PointPosition(Link.GetPoint(K)));
			}
		}

		const float Dist = MeasureLink(Link, Dirs);
		if (Dist < Link.MaxLength - TautTolerance || Dist <= UE_KINDA_SMALL_NUMBER || Dirs.Num() == 0)
		{
			continue;
		}

		// OtherToSelf turns the partner's velocity onto this end's side of any doorway between them.
		auto Record = [&](const FPoint& Self, const FPoint& Other, const FVector& Dir, const FQuat& OtherToSelf)
		{
			if (Self.Body == INDEX_NONE || !Bodies[Self.Body].bCharacter)
			{
				return;
			}
			FEgTautLink Taut;
			Taut.Direction = Dir;
			if (Other.Body != INDEX_NONE && Bodies[Other.Body].Physics)
			{
				Taut.PartnerVelocity = OtherToSelf.RotateVector(Bodies[Other.Body].Velocity + Bodies[Other.Body].Delta / Dt);
			}
			BodyResults.FindOrAdd(Bodies[Self.Body].Key).TautLinks.Add(Taut);
		};

		// Each end is held back toward its neighbour on the path (the nearest corner, if bent).
		// Directions are measured on A's side; B's is turned back to its own side of a doorway.
		const FQuat BToARotation = Link.BToA.GetRotation();
		Record(Link.A, Link.GetPoint(1), Dirs[0], Link.NumPoints() == 2 ? BToARotation : FQuat::Identity);
		Record(Link.B, Link.GetPoint(Link.NumPoints() - 2), BToARotation.Inverse().RotateVector(-Dirs.Last()),
			Link.NumPoints() == 2 ? BToARotation.Inverse() : FQuat::Identity);
	}

	// ---- Light layer: rope particles -----------------------------------------------------------

	for (TPair<int32, FEgRopeState>& RopePair : Ropes)
	{
		FEgRopeState& Rope = RopePair.Value;

		TOptional<FVector> TiePositions[2];
		for (const EEgRopeEnd End : { EEgRopeEnd::Start, EEgRopeEnd::End })
		{
			if (UEgHandleComponent* Tie = Rope.GetTie(End))
			{
				TiePositions[End == EEgRopeEnd::Start ? 0 : 1] = PointPosition(MakePoint(Tie, Tie->GetGripLocation()));
			}
		}

		TArray<FEgLightGrip> Grips;
		for (const TPair<int32, FEgTether>& Pair : Tethers)
		{
			const FEgTether& Tether = Pair.Value;
			if (Tether.RopeId == RopePair.Key)
			{
				FEgLightGrip Grip;
				Grip.RopeId = RopePair.Key;
				Grip.Distance = Tether.RopeDistance;
				Grip.Anchor = PointPosition(MakePoint(Tether.Body.Get(), Tether.GetBodyPoint()));
				Grip.MaxLength = Tether.MaxLength;
				Grip.AnchorToRopePoint = Tether.PortalPath.GetAToB();
				Grip.TetherId = Pair.Key;
				Grips.Add(Grip);
			}
		}

		// A rope that has been still sleeps until something could move it: a hand, a tie that
		// moved (a crate it's tied to), or a moving object nearby.
		if (Rope.QuietFrames >= RopeSleepFrames && Grips.Num() == 0)
		{
			bool bWake = false;
			for (int32 TieIndex = 0; TieIndex < 2 && !bWake && Rope.Particles.Num() > 0; ++TieIndex)
			{
				const FVector& EndPosition = TieIndex == 0 ? Rope.Particles[0].Position : Rope.Particles.Last().Position;
				bWake = TiePositions[TieIndex].IsSet() && FVector::DistSquared(TiePositions[TieIndex].GetValue(), EndPosition) > 0.01f;
			}
			if (!bWake && !IsRopeDisturbed(Rope))
			{
				continue;
			}
			Rope.QuietFrames = 0;
		}

		TArray<TPair<int32, AEgPortal*>> Crossings;
		TArray<float> GripExcess;
		SolveRope(Rope, RopePair.Key, Dt, Grips, TiePositions, Crossings, GripExcess);

		// Where the rope particles couldn't reach what the character and crates were allowed to
		// do, learn it, so next frame they are held back by that much instead of the rope stretching.
		const float Release = FMath::Exp(-RopeShortfallRelease * Dt);
		for (int32 G = 0; G < Grips.Num() && G < GripExcess.Num(); ++G)
		{
			if (FEgTether* Tether = Tethers.Find(Grips[G].TetherId))
			{
				Tether->RopeShortfall = FMath::Clamp(Tether->RopeShortfall * Release + GripExcess[G], 0.f, RopeShortfallMax);
			}
		}
		Rope.TieShortfall = FMath::Clamp(Rope.TieShortfall * Release + Rope.ChainExcess, 0.f, RopeShortfallMax);

		for (const TPair<int32, AEgPortal*>& Crossing : Crossings)
		{
			CrossRopeParticle(RopePair.Key, Crossing.Key, Crossing.Value);
		}
	}
}

void UEgTetherSolver::CrossRopeParticle(int32 RopeId, int32 ParticleIndex, AEgPortal* Portal)
{
	FEgRopeState* Rope = Ropes.Find(RopeId);
	if (!Rope || !Portal)
	{
		return;
	}
	Rope->OnParticleCrossed(ParticleIndex, Portal);

	// A hand holding the segment that starts at this particle now holds it on the far side.
	for (TPair<int32, FEgTether>& Pair : Tethers)
	{
		FEgTether& Tether = Pair.Value;
		if (Tether.RopeId == RopeId && Rope->GetSpaceIndex(Tether.RopeDistance) == ParticleIndex)
		{
			Tether.PortalPath.OnBCrossed(Portal);
		}
	}
}

void UEgTetherSolver::SolveRope(FEgRopeState& Rope, int32 RopeId, float DeltaTime, const TArray<FEgLightGrip>& InGrips, const TOptional<FVector>* InTiePositions, TArray<TPair<int32, AEgPortal*>>& OutCrossings, TArray<float>& OutGripExcess) const
{
	OutGripExcess.Init(0.f, InGrips.Num());
	Rope.ChainExcess = 0.f;

	using namespace EgSolver;
	using namespace EgGeometry;
	TRACE_CPUPROFILER_EVENT_SCOPE(EgTetherSolver_SolveRope);

	TArray<FEgRopeParticle>& P = Rope.Particles;
	const int32 Num = P.Num();
	UWorld* World = GetWorld();
	if (Num < 2 || !World)
	{
		return;
	}

	const int32 Last = Num - 1;
	const float Seg = Rope.SegmentLength;
	const float Radius = Rope.Radius;
	auto InvMass = [&](int32 I) -> float
	{
		return (I == 0 && InTiePositions[0].IsSet()) || (I == Last && InTiePositions[1].IsSet()) ? 0.f : 1.f;
	};

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EgRope), /*bTraceComplex*/ false, Rope.Owner.Get());
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Radius);
	const FCollisionShape SegmentSphere = FCollisionShape::MakeSphere(Radius * RopeSegmentSweepScale);

	// Self-collision: segments keep a rope's width apart. Segments this close along the rope are
	// skipped (they're neighbours; the bend limit keeps them apart).
	const bool bSelfCollide = CVarEgRopeSelfCollision.GetValueOnGameThread() != 0;
	const float Thickness = 2.f * Radius;
	const int32 SelfMinGap = 2 + FMath::CeilToInt(2.f * Thickness / FMath::Max(Seg, 1.f));

	const int32 Substeps = FMath::Clamp(FMath::CeilToInt(DeltaTime / RopeMaxSubstep), 1, RopeMaxSubsteps);
	const float H = DeltaTime / Substeps;

	TArray<FVector, TInlineAllocator<64>> FrameStart;     // for deciding whether the rope can sleep
	TArray<FVector, TInlineAllocator<64>> SubstepStart;   // where each particle began this substep
	TArray<FVector, TInlineAllocator<64>> Safe;           // last position known to be outside every solid
	TArray<FVector, TInlineAllocator<64>> ContactNormals; // sum of contact normals this substep (for friction)
	FrameStart.SetNumUninitialized(Num);
	SubstepStart.SetNumUninitialized(Num);
	Safe.SetNumUninitialized(Num);
	ContactNormals.SetNumUninitialized(Num);
	for (int32 I = 0; I < Num; ++I)
	{
		FrameStart[I] = P[I].Position;
	}

	// ---- Rope space -----------------------------------------------------------------------------
	// A rope running through a doorway is solved as one unbroken chain on particle 0's side
	// ("rope space"): every particle, tie and hand is carried there first, and back afterwards.
	// Collision is still checked where each particle really is (see Sweep below).
	const bool bPortals = Rope.HasPortals();
	const TArray<FTransform> ToRoot = bPortals ? Rope.ParticleToRoot : TArray<FTransform>();
	if (bPortals)
	{
		for (int32 I = 0; I < Num; ++I)
		{
			P[I].Position = ToRoot[I].TransformPosition(P[I].Position);
			P[I].PrevPosition = ToRoot[I].TransformPosition(P[I].PrevPosition);
			P[I].Gravity = ToRoot[I].TransformVectorNoScale(P[I].Gravity);
		}
	}

	TOptional<FVector> TiePositions[2] = { InTiePositions[0], InTiePositions[1] };
	if (bPortals)
	{
		if (TiePositions[0].IsSet())
		{
			TiePositions[0] = ToRoot[0].TransformPosition(TiePositions[0].GetValue());
		}
		if (TiePositions[1].IsSet())
		{
			TiePositions[1] = ToRoot[Num - 1].TransformPosition(TiePositions[1].GetValue());
		}
	}

	TArray<FEgLightGrip> Grips = InGrips;
	for (FEgLightGrip& Grip : Grips)
	{
		// The shoulder, on the held point's side of any doorway, then in rope space.
		const FVector OnRopeSide = Grip.AnchorToRopePoint.TransformPosition(Grip.Anchor);
		Grip.Anchor = bPortals ? ToRoot[Rope.GetSpaceIndex(Grip.Distance)].TransformPosition(OnRopeSide) : OnRopeSide;
	}

	// Sweep a shape on particle Space's own side of any doorway; the hit comes back in rope space.
	auto Sweep = [&](int32 Space, const FVector& From, const FVector& To, const FCollisionShape& Shape, FHitResult& Hit) -> bool
	{
		if (!bPortals)
		{
			return World->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, ObjectParams, Shape, QueryParams);
		}
		const FTransform& X = ToRoot[Space];
		if (!World->SweepSingleByObjectType(Hit, X.InverseTransformPosition(From), X.InverseTransformPosition(To), FQuat::Identity, ObjectParams, Shape, QueryParams))
		{
			return false;
		}
		Hit.Location = X.TransformPosition(Hit.Location);
		Hit.ImpactPoint = X.TransformPosition(Hit.ImpactPoint);
		Hit.Normal = X.TransformVectorNoScale(Hit.Normal);
		Hit.ImpactNormal = X.TransformVectorNoScale(Hit.ImpactNormal);
		return true;
	};

	/**
	 * A contact found by a sweep, kept as a constraint for the rest of the substep so it is solved
	 * together with the links instead of fighting them afterwards.
	 *  - Particle contact (B == INDEX_NONE): particle A stays on the outside of the plane (Point, Normal).
	 *  - Corner contact: the segment A-B stays at least Offset from the corner Point, measured along Normal.
	 */
	struct FContact
	{
		int32 A = 0;
		int32 B = INDEX_NONE;
		FVector Point = FVector::ZeroVector;
		FVector Normal = FVector::ZeroVector;
		float Offset = 0.f;
	};
	TArray<FContact> Contacts;

	/** Two segments of the rope near each other, and which side of each other they started the substep on. */
	struct FSelfPair
	{
		int32 I = 0;
		int32 J = 0;
		FVector StartNormal = FVector::ZeroVector;
		float StartDistance = 0.f;
	};
	TArray<FSelfPair> SelfPairs;

	// ---- Constraints ----------------------------------------------------------------------------

	// Hands: the rope point each hand holds must stay within the arm's length of its shoulder.
	// Soft: they come first, so links and contacts win any disagreement.
	auto SolveGrips = [&]()
	{
		for (const FEgLightGrip& Grip : Grips)
		{
			const float F = FMath::Clamp(Grip.Distance, 0.f, Rope.Length) / Seg;
			const int32 I = FMath::Clamp(FMath::FloorToInt(F), 0, Last - 1);
			const float T = FMath::Clamp(F - I, 0.f, 1.f);
			const FVector Point = FMath::Lerp(P[I].Position, P[I + 1].Position, T);
			const FVector D = Point - Grip.Anchor;
			const float Len = D.Size();
			if (Len <= Grip.MaxLength || Len <= UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const float WA = (1.f - T) * InvMass(I);
			const float WB = T * InvMass(I + 1);
			const float Denominator = (1.f - T) * WA + T * WB;
			if (Denominator <= UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const FVector N = D / Len;
			const float Lambda = (Len - Grip.MaxLength) / Denominator;
			P[I].Position -= N * (Lambda * WA);
			P[I + 1].Position -= N * (Lambda * WB);
		}
	};

	// No hairpins: a particle and its neighbour's neighbour stay at least most of a segment apart,
	// so the rope bends but can't fold flat onto itself.
	auto SolveFolds = [&]()
	{
		for (int32 I = 0; I + 2 < Num; ++I)
		{
			const float WA = InvMass(I);
			const float WB = InvMass(I + 2);
			const FVector D = P[I + 2].Position - P[I].Position;
			const float Len = D.Size();
			const float MinLen = Seg * RopeMinFoldRatio;
			if (Len >= MinLen || Len <= UE_KINDA_SMALL_NUMBER || WA + WB <= 0.f)
			{
				continue;
			}
			const FVector Correction = D * ((Len - MinLen) / Len / (WA + WB));
			P[I].Position += Correction * WA;
			P[I + 2].Position -= Correction * WB;
		}
	};

	// Links: neighbours no farther apart than one segment (slack is fine, stretch is not).
	// Swept forward then backward so a pull travels the whole rope in one pass either way.
	auto SolveLinks = [&]()
	{
		auto SolveLink = [&](int32 I)
		{
			const float WA = InvMass(I);
			const float WB = InvMass(I + 1);
			const FVector D = P[I + 1].Position - P[I].Position;
			const float Len = D.Size();
			if (Len <= Seg || WA + WB <= 0.f)
			{
				return;
			}
			const FVector Correction = D * ((Len - Seg) / Len / (WA + WB));
			P[I].Position += Correction * WA;
			P[I + 1].Position -= Correction * WB;
		};
		for (int32 I = 0; I < Last; ++I)
		{
			SolveLink(I);
		}
		for (int32 I = Last - 1; I >= 0; --I)
		{
			SolveLink(I);
		}
	};

	// Long-range limits from each tie: no particle farther from the tie than the rope between
	// them. Stops a long hanging rope from sagging longer than it is.
	auto SolveTieRanges = [&]()
	{
		for (int32 TieIndex = 0; TieIndex < 2; ++TieIndex)
		{
			if (!TiePositions[TieIndex].IsSet())
			{
				continue;
			}
			const int32 EndIndex = TieIndex == 0 ? 0 : Last;
			const FVector TiePoint = P[EndIndex].Position;
			for (int32 I = 0; I < Num; ++I)
			{
				if (InvMass(I) == 0.f)
				{
					continue;
				}
				const float MaxDist = FMath::Abs(I - EndIndex) * Seg;
				const FVector D = P[I].Position - TiePoint;
				const float DistSq = D.SizeSquared();
				if (DistSq > MaxDist * MaxDist)
				{
					P[I].Position = TiePoint + D * (MaxDist / FMath::Sqrt(DistSq));
				}
			}
		}
	};

	auto SolveContacts = [&]()
	{
		for (const FContact& C : Contacts)
		{
			if (C.B == INDEX_NONE)
			{
				if (InvMass(C.A) == 0.f)
				{
					continue;
				}
				const float Depth = FVector::DotProduct(P[C.A].Position - C.Point, C.Normal);
				if (Depth < 0.f)
				{
					P[C.A].Position -= C.Normal * Depth;
				}
				continue;
			}

			const float T = ClosestParam(P[C.A].Position, P[C.B].Position, C.Point);
			const FVector Closest = FMath::Lerp(P[C.A].Position, P[C.B].Position, T);
			const float Gap = FVector::DotProduct(Closest - C.Point, C.Normal) - C.Offset;
			if (Gap >= 0.f)
			{
				continue;
			}
			const float WA = (1.f - T) * InvMass(C.A);
			const float WB = T * InvMass(C.B);
			const float Denominator = (1.f - T) * WA + T * WB;
			if (Denominator <= UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const float Lambda = -Gap / Denominator;
			P[C.A].Position += C.Normal * (Lambda * WA);
			P[C.B].Position += C.Normal * (Lambda * WB);
		}
	};

	auto SolveSelf = [&]()
	{
		for (const FSelfPair& Pair : SelfPairs)
		{
			const int32 I = Pair.I;
			const int32 J = Pair.J;
			float S = 0.f;
			float T = 0.f;
			FVector CA, CB;
			ClosestPointsOnSegments(P[I].Position, P[I + 1].Position, P[J].Position, P[J + 1].Position, S, T, CA, CB);
			const FVector D = CA - CB;
			const float Dist = D.Size();

			// If they started this substep close and are now on opposite sides of each other, one
			// passed through the other: push it back the way it came, not out the far side.
			FVector N = FVector::ZeroVector;
			float Separation = 0.f;
			const bool bCrossed = !Pair.StartNormal.IsZero() && Pair.StartDistance < Thickness * 2.f
				&& (Dist <= UE_KINDA_SMALL_NUMBER || FVector::DotProduct(D, Pair.StartNormal) < 0.f);
			if (bCrossed)
			{
				N = Pair.StartNormal;
				Separation = FVector::DotProduct(D, N);
			}
			else if (Dist > UE_KINDA_SMALL_NUMBER)
			{
				N = D / Dist;
				Separation = Dist;
			}
			else
			{
				continue;
			}
			if (Separation >= Thickness)
			{
				continue;
			}

			const float WA0 = (1.f - S) * InvMass(I);
			const float WA1 = S * InvMass(I + 1);
			const float WB0 = (1.f - T) * InvMass(J);
			const float WB1 = T * InvMass(J + 1);
			const float Denominator = (1.f - S) * WA0 + S * WA1 + (1.f - T) * WB0 + T * WB1;
			if (Denominator <= UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const float Lambda = (Thickness - Separation) / Denominator;
			P[I].Position += N * (Lambda * WA0);
			P[I + 1].Position += N * (Lambda * WA1);
			P[J].Position -= N * (Lambda * WB0);
			P[J + 1].Position -= N * (Lambda * WB1);
		}
	};

	// ---- Collision queries ----------------------------------------------------------------------

	auto AddParticleContact = [&](int32 I, const FVector& Point, const FVector& Normal)
	{
		FContact Contact;
		Contact.A = I;
		Contact.Point = Point;
		Contact.Normal = Normal;
		Contacts.Add(Contact);
		ContactNormals[I] += Normal;
	};

	// Sweep every particle from its last safe position to where it is now. With bClamp, a
	// particle that hits something stops there: that is the guarantee nothing ever ends a
	// substep inside or past a solid. Without it, the hit only becomes a contact plane, so the
	// particle can still slide along the surface when the constraints are solved.
	auto SweepParticles = [&](bool bClamp)
	{
		for (int32 I = 0; I < Num; ++I)
		{
			FEgRopeParticle& Particle = P[I];
			if (InvMass(I) == 0.f)
			{
				Safe[I] = Particle.Position;
				continue;
			}
			if (Particle.Position.ContainsNaN())
			{
				Particle.Position = Safe[I];
				Particle.PrevPosition = Safe[I];
				continue;
			}

			FHitResult Hit;
			if (!Sweep(I, Safe[I], Particle.Position, Sphere, Hit))
			{
				if (bClamp)
				{
					Safe[I] = Particle.Position;
				}
				continue;
			}

			if (Hit.bStartPenetrating)
			{
				// Something moved into the rope (a crate): push the particle out of it.
				// Keep the velocity it had: being pushed out must not fling it.
				const FVector Out = Safe[I] + Hit.Normal * (Hit.PenetrationDepth + RopeSkin);
				Particle.PrevPosition = Out - (Particle.Position - Particle.PrevPosition);
				Particle.Position = Out;
				Safe[I] = Out;
				AddParticleContact(I, Out, Hit.Normal);
				continue;
			}

			const FVector Stop = Hit.Location + Hit.Normal * RopeSkin;
			AddParticleContact(I, Stop, Hit.Normal);
			if (bClamp)
			{
				Particle.Position = Stop;
				Safe[I] = Stop;
			}
		}
	};

	// Sweep along every segment: a straight piece between two particles that rest on either side
	// of a corner would otherwise cut through it. Each hit becomes a corner contact.
	auto SweepSegments = [&]()
	{
		for (int32 I = 0; I < Last; ++I)
		{
			const FVector A = P[I].Position;
			const FVector B = P[I + 1].Position;
			if (FVector::DistSquared(A, B) < FMath::Square(Radius))
			{
				continue; // too short to reach past what its particles already touch
			}
			FHitResult Hit;
			if (!Sweep(I, A, B, SegmentSphere, Hit) || Hit.bStartPenetrating)
			{
				continue;
			}

			// Push the segment off the corner sideways (perpendicular to the segment). Prefer the
			// side the segment was on at the start of the substep, so a segment that swept
			// across a thin post goes back, not through.
			const FVector Corner = Hit.ImpactPoint;
			const FVector Axis = (B - A).GetSafeNormal();
			auto Sideways = [&Axis](const FVector& V) { return (V - Axis * FVector::DotProduct(V, Axis)).GetSafeNormal(); };
			const FVector HitSide = Sideways(Hit.Normal);
			const FVector StartClosest = FMath::Lerp(SubstepStart[I], SubstepStart[I + 1], ClosestParam(SubstepStart[I], SubstepStart[I + 1], Corner));
			const FVector StartSide = Sideways(StartClosest - Corner);
			FVector N = HitSide;
			if (N.IsZero() || (!StartSide.IsZero() && FVector::DotProduct(N, StartSide) < 0.f))
			{
				N = StartSide;
			}
			if (N.IsZero())
			{
				continue;
			}

			FContact Contact;
			Contact.A = I;
			Contact.B = I + 1;
			Contact.Point = Corner;
			Contact.Normal = N;
			Contact.Offset = Radius + RopeSkin;
			Contacts.Add(Contact);
			ContactNormals[I] += N;
			ContactNormals[I + 1] += N;
		}
	};

	// Broad phase for self-collision, once per substep: sort segment boxes along X and sweep.
	// Boxes are padded by half a segment so pairs that drift together during the solve are kept.
	auto FindSelfPairs = [&]()
	{
		SelfPairs.Reset();
		if (!bSelfCollide || Last <= SelfMinGap)
		{
			return;
		}

		struct FSegmentBox
		{
			FBox Box;
			int32 I = 0;
		};
		TArray<FSegmentBox, TInlineAllocator<64>> Boxes;
		const float Pad = Thickness * 0.5f + Seg * 0.5f;
		for (int32 I = 0; I < Last; ++I)
		{
			FBox Box(ForceInit);
			Box += P[I].Position;
			Box += P[I + 1].Position;
			FSegmentBox& Entry = Boxes.AddDefaulted_GetRef();
			Entry.Box = Box.ExpandBy(Pad);
			Entry.I = I;
		}
		Boxes.Sort([](const FSegmentBox& L, const FSegmentBox& R) { return L.Box.Min.X < R.Box.Min.X; });

		for (int32 X = 0; X < Boxes.Num(); ++X)
		{
			for (int32 Y = X + 1; Y < Boxes.Num() && Boxes[Y].Box.Min.X <= Boxes[X].Box.Max.X; ++Y)
			{
				const int32 I = FMath::Min(Boxes[X].I, Boxes[Y].I);
				const int32 J = FMath::Max(Boxes[X].I, Boxes[Y].I);
				if (J - I < SelfMinGap || !Boxes[X].Box.Intersect(Boxes[Y].Box))
				{
					continue;
				}
				FSelfPair Pair;
				Pair.I = I;
				Pair.J = J;
				float S = 0.f;
				float T = 0.f;
				FVector CA, CB;
				ClosestPointsOnSegments(SubstepStart[I], SubstepStart[I + 1], SubstepStart[J], SubstepStart[J + 1], S, T, CA, CB);
				const FVector D = CA - CB;
				Pair.StartDistance = D.Size();
				Pair.StartNormal = Pair.StartDistance > UE_KINDA_SMALL_NUMBER ? D / Pair.StartDistance : FVector::ZeroVector;
				SelfPairs.Add(Pair);
			}
		}
	};

	auto MeasureStretch = [&]() -> float
	{
		float Worst = 0.f;
		for (int32 I = 0; I < Last; ++I)
		{
			Worst = FMath::Max(Worst, FVector::Dist(P[I].Position, P[I + 1].Position) - Seg);
		}
		return Worst;
	};

	// ---- Substeps -------------------------------------------------------------------------------

	float WorstStretch = 0.f;
	for (int32 Sub = 0; Sub < Substeps; ++Sub)
	{
		Contacts.Reset();

		// Integrate. Tied ends glide to where their handle will be by the end of the frame.
		for (int32 I = 0; I < Num; ++I)
		{
			FEgRopeParticle& Particle = P[I];
			SubstepStart[I] = Particle.Position;
			Safe[I] = Particle.Position;
			ContactNormals[I] = FVector::ZeroVector;
			if (InvMass(I) == 0.f)
			{
				const FVector& Target = I == 0 ? TiePositions[0].GetValue() : TiePositions[1].GetValue();
				Particle.Position = FMath::Lerp(Particle.Position, Target, 1.f / float(Substeps - Sub));
				Particle.PrevPosition = Particle.Position;
			}
			else
			{
				const FVector Velocity = (Particle.Position - Particle.PrevPosition) * (1.f - RopeDamping);
				Particle.PrevPosition = Particle.Position;
				Particle.Position += Velocity + Particle.Gravity * (H * H);
			}
		}

		// Find what the rope is about to touch, then solve everything together.
		FindSelfPairs();
		SweepParticles(/*bClamp*/ false);
		SweepSegments();

		for (int32 Iter = 0; Iter < RopeIterations; ++Iter)
		{
			SolveGrips();
			SolveTieRanges();
			SolveFolds();
			SolveSelf();
			SolveContacts();
			SolveLinks();
		}

		// Guard: nothing ends the substep inside or past a solid.
		SweepParticles(/*bClamp*/ true);

		// Strict length: if any link is still stretched (a hand pulling, a guard stop), keep
		// solving length against the contacts alone until it isn't. Hands give way; the rope doesn't.
		for (int32 Pass = 0; Pass < RopeStrictPasses && MeasureStretch() > RopeStretchTolerance; ++Pass)
		{
			for (int32 Iter = 0; Iter < RopeIterations / 2; ++Iter)
			{
				SolveTieRanges();
				SolveSelf();
				SolveContacts();
				SolveLinks();
			}
			SweepParticles(/*bClamp*/ true);
		}
		WorstStretch = FMath::Max(WorstStretch, MeasureStretch());

		// Friction: particles that touched something keep the sliding part of their motion
		// (minus friction) and lose the part going into the surface.
		for (int32 I = 0; I < Num; ++I)
		{
			FEgRopeParticle& Particle = P[I];
			const FVector Normal = ContactNormals[I].GetSafeNormal();
			if (InvMass(I) == 0.f || Normal.IsZero())
			{
				continue;
			}
			const FVector Velocity = Particle.Position - Particle.PrevPosition;
			const float IntoSurface = FVector::DotProduct(Velocity, Normal);
			const FVector Tangential = Velocity - Normal * IntoSurface;
			const FVector Kept = Tangential * (1.f - RopeFriction) + Normal * FMath::Max(IntoSurface, 0.f);
			Particle.PrevPosition = Particle.Position - Kept;
		}

		// Speed limit: constraint fights (a rope pinched between things) can't fling it.
		const float MaxStep = RopeMaxSpeed * H;
		for (int32 I = 0; I < Num; ++I)
		{
			FEgRopeParticle& Particle = P[I];
			const FVector Step = Particle.Position - Particle.PrevPosition;
			if (Step.SizeSquared() > MaxStep * MaxStep)
			{
				Particle.PrevPosition = Particle.Position - Step.GetClampedToMaxSize(MaxStep);
			}
		}
	}

	Rope.MaxStretch = WorstStretch;

	// What the rope couldn't give: each hand's held point beyond its arm, and total link stretch.
	// The heavy layer holds things back by this much next frame (see RopeShortfall).
	for (int32 G = 0; G < Grips.Num(); ++G)
	{
		const FEgLightGrip& Grip = Grips[G];
		const float F = FMath::Clamp(Grip.Distance, 0.f, Rope.Length) / Seg;
		const int32 I = FMath::Clamp(FMath::FloorToInt(F), 0, Last - 1);
		const float T = FMath::Clamp(F - I, 0.f, 1.f);
		const FVector Held = FMath::Lerp(P[I].Position, P[I + 1].Position, T);
		OutGripExcess[G] = FMath::Max(0.f, (float)FVector::Dist(Held, Grip.Anchor) - Grip.MaxLength - RopeStretchTolerance);
	}
	// (Only once some link is really stretched: the tiny leftovers the solver tolerates on every
	// link would otherwise add up along a long rope.)
	if (WorstStretch > 2.f * RopeStretchTolerance)
	{
		for (int32 I = 0; I < Last; ++I)
		{
			Rope.ChainExcess += FMath::Max(0.f, (float)FVector::Dist(P[I].Position, P[I + 1].Position) - Seg);
		}
	}

	// Back from rope space to where each particle really is.
	if (bPortals)
	{
		for (int32 I = 0; I < Num; ++I)
		{
			P[I].Position = ToRoot[I].InverseTransformPosition(P[I].Position);
			P[I].PrevPosition = ToRoot[I].InverseTransformPosition(P[I].PrevPosition);
			P[I].Gravity = ToRoot[I].InverseTransformVectorNoScale(P[I].Gravity);
		}
	}

	// Free particles that went in through the front of an open doorway this frame (moved by the caller).
	if (const UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this))
	{
		if (Portals->GetPortals().Num() > 0)
		{
			for (int32 I = 0; I < Num; ++I)
			{
				if (InvMass(I) == 0.f)
				{
					continue;
				}
				if (AEgPortal* Portal = Portals->FindPortalCrossed(FrameStart[I], P[I].Position))
				{
					OutCrossings.Emplace(I, Portal);
				}
			}
		}
	}

	// Sleep once the rope has been still for a while: it stops costing anything until touched.
	float MaxMoveSq = 0.f;
	for (int32 I = 0; I < Num; ++I)
	{
		MaxMoveSq = FMath::Max(MaxMoveSq, (float)FVector::DistSquared(P[I].Position, FrameStart[I]));
	}
	const float QuietMove = RopeSleepSpeed * DeltaTime;
	if (MaxMoveSq < QuietMove * QuietMove)
	{
		++Rope.QuietFrames;
		if (Rope.QuietFrames >= RopeSleepFrames)
		{
			for (FEgRopeParticle& Particle : P)
			{
				Particle.PrevPosition = Particle.Position; // wake up at rest
			}
		}
	}
	else
	{
		Rope.QuietFrames = 0;
	}
}

void UEgTetherSolver::FindWrapPivots(const FEgRopeState& Rope, float From, float To, const FCollisionQueryParams& QueryParams, TArray<FEgWrapPivot>& OutPivots) const
{
	using namespace EgSolver;

	OutPivots.Reset();
	UWorld* World = GetWorld();
	const int32 Num = Rope.Particles.Num();
	const float Seg = Rope.SegmentLength;
	if (!World || Num < 2 || Seg <= UE_KINDA_SMALL_NUMBER || To - From <= Seg)
	{
		return;
	}

	// The rope from From to To: its end points, and every particle in between.
	TArray<FVector, TInlineAllocator<64>> Points;
	Points.Add(Rope.GetPoint(From));
	const int32 First = FMath::Clamp(FMath::FloorToInt(From / Seg) + 1, 0, Num - 1);
	const int32 Final = FMath::Clamp(FMath::CeilToInt(To / Seg) - 1, 0, Num - 1);
	for (int32 I = First; I <= Final; ++I)
	{
		Points.Add(Rope.Particles[I].Position);
	}
	Points.Add(Rope.GetPoint(To));

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);

	// Particles rest a rope radius off surfaces, so a clear line between two of them passes no
	// closer than that. Hits right at either end are the end touching what it lies on.
	constexpr float EndSlack = 0.5f;

	int32 Pivot = 0;
	for (int32 K = Pivot + 2; K < Points.Num(); ++K)
	{
		const FVector& A = Points[Pivot];
		const FVector& B = Points[K];
		const float Len = FVector::Dist(A, B);
		FHitResult Hit;
		if (Len <= EndSlack * 2.f
			|| !World->LineTraceSingleByObjectType(Hit, A, B, ObjectParams, QueryParams)
			|| Hit.bStartPenetrating || Hit.Distance < EndSlack || Hit.Distance > Len - EndSlack)
		{
			continue;
		}

		// The line from the last corner to here is blocked: the last point that could still be
		// seen is where the rope bends around what blocks it.
		Pivot = K - 1;
		FEgWrapPivot& Found = OutPivots.AddDefaulted_GetRef();
		Found.Location = Points[Pivot];
		Found.Component = Hit.GetComponent();
		if (OutPivots.Num() >= RopeMaxWrapPivots)
		{
			break;
		}
	}
}

bool UEgTetherSolver::IsRopeDisturbed(const FEgRopeState& Rope) const
{
	UWorld* World = GetWorld();
	if (!World || Rope.Particles.Num() == 0)
	{
		return false;
	}

	FBox Bounds(ForceInit);
	for (const FEgRopeParticle& Particle : Rope.Particles)
	{
		Bounds += Particle.Position;
	}
	Bounds = Bounds.ExpandBy(Rope.Radius + 20.f);

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EgRopeWake), /*bTraceComplex*/ false, Rope.Owner.Get());

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, Bounds.GetCenter(), FQuat::Identity, ObjectParams, FCollisionShape::MakeBox(Bounds.GetExtent()), QueryParams);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!Component)
		{
			continue;
		}
		if (Component->IsSimulatingPhysics())
		{
			if (Component->GetPhysicsLinearVelocity().SizeSquared() > 1.f || Component->GetPhysicsAngularVelocityInDegrees().SizeSquared() > 1.f)
			{
				return true;
			}
		}
		else if (!Component->GetComponentVelocity().IsNearlyZero(1.f))
		{
			return true; // a moving platform or door
		}
	}
	return false;
}

// ------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
// Doorways

void UEgTetherSolver::NotifyPortalCrossing(const AActor* Actor, AEgPortal* Portal)
{
	if (!Actor || !Portal)
	{
		return;
	}
	for (TPair<int32, FEgTether>& Pair : Tethers)
	{
		FEgTether& Tether = Pair.Value;
		const USceneComponent* Body = Tether.Body.Get();
		const UEgHandleComponent* Handle = Tether.Handle.Get();
		if (Body && Body->GetOwner() == Actor)
		{
			Tether.PortalPath.OnACrossed(Portal);
		}
		if (Handle && Handle->GetHeldActor() == Actor)
		{
			Tether.PortalPath.OnBCrossed(Portal);
		}
	}

	// A rope end tied to the thing goes through with it.
	TArray<TPair<int32, int32>> TiedEnds;
	for (const TPair<int32, FEgRopeState>& Pair : Ropes)
	{
		for (const EEgRopeEnd End : { EEgRopeEnd::Start, EEgRopeEnd::End })
		{
			const UEgHandleComponent* Tie = Pair.Value.GetTie(End);
			if (Tie && Tie->GetOwner() == Actor && Pair.Value.Particles.Num() > 0)
			{
				TiedEnds.Emplace(Pair.Key, End == EEgRopeEnd::Start ? 0 : Pair.Value.Particles.Num() - 1);
			}
		}
	}
	for (const TPair<int32, int32>& TiedEnd : TiedEnds)
	{
		CrossRopeParticle(TiedEnd.Key, TiedEnd.Value, Portal);
		if (FEgRopeState* Rope = Ropes.Find(TiedEnd.Key))
		{
			Rope->QuietFrames = 0;
		}
	}
}

FVector UEgTetherSolver::GetRopePointForTether(int32 TetherId, float Distance) const
{
	const FEgTether* Tether = Tethers.Find(TetherId);
	const FEgRopeState* Rope = Tether ? Ropes.Find(Tether->RopeId) : nullptr;
	if (!Rope)
	{
		return FVector::ZeroVector;
	}
	// On its own segment's side -> rope space -> the held point's side -> the body's side.
	const FVector Point = Rope->GetPoint(Distance);
	if (!Rope->HasPortals() && Tether->PortalPath.IsEmpty())
	{
		return Point;
	}
	const FVector Root = Rope->GetParticleToRoot(Rope->GetSpaceIndex(Distance)).TransformPosition(Point);
	const FVector OnHeldSide = Rope->GetParticleToRoot(Rope->GetSpaceIndex(Tether->RopeDistance)).InverseTransformPosition(Root);
	return Tether->PortalPath.GetBToA().TransformPosition(OnHeldSide);
}

float UEgTetherSolver::FindNearestRopeDistanceForTether(int32 TetherId, const FVector& BodyPoint, float AroundDistance, float Window) const
{
	const FEgTether* Tether = Tethers.Find(TetherId);
	const FEgRopeState* Rope = Tether ? Ropes.Find(Tether->RopeId) : nullptr;
	if (!Rope)
	{
		return AroundDistance;
	}
	if (!Rope->HasPortals() && Tether->PortalPath.IsEmpty())
	{
		return Rope->FindNearestDistance(BodyPoint, AroundDistance, Window);
	}
	const FVector OnHeldSide = Tether->PortalPath.GetAToB().TransformPosition(BodyPoint);
	const FVector Root = Rope->GetParticleToRoot(Rope->GetSpaceIndex(Tether->RopeDistance)).TransformPosition(OnHeldSide);
	return Rope->FindNearestDistanceInRopeSpace(Root, AroundDistance, Window);
}

bool UEgTetherSolver::IsPortalInUse(const AEgPortal* Portal) const
{
	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		if (Pair.Value.PortalPath.Uses(Portal))
		{
			return true;
		}
	}
	for (const TPair<int32, FEgRopeState>& Pair : Ropes)
	{
		if (Pair.Value.UsesPortal(Portal))
		{
			return true;
		}
	}
	return false;
}

bool UEgTetherSolver::IsTiedToRope(const AActor* Actor) const
{
	if (!Actor)
	{
		return false;
	}
	for (const TPair<int32, FEgRopeState>& Pair : Ropes)
	{
		for (const EEgRopeEnd End : { EEgRopeEnd::Start, EEgRopeEnd::End })
		{
			const UEgHandleComponent* Tie = Pair.Value.GetTie(End);
			if (Tie && Tie->GetOwner() == Actor)
			{
				return true;
			}
		}
	}
	return false;
}

void UEgTetherSolver::PruneInvalid()
{
	Handles.RemoveAll([](const TWeakObjectPtr<UEgHandleComponent>& H) { return !H.IsValid(); });

	for (auto It = Ropes.CreateIterator(); It; ++It)
	{
		if (!It.Value().Owner.IsValid())
		{
			It.RemoveCurrent();
		}
	}

	for (auto It = Tethers.CreateIterator(); It; ++It)
	{
		const FEgTether& Tether = It.Value();
		if (!Tether.IsValid() || (Tether.IsRopeGrip() && !Ropes.Contains(Tether.RopeId)) || !Tether.PortalPath.IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void UEgTetherSolver::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	const int32 Mode = CVarEgTetherDebug.GetValueOnGameThread();
	const UWorld* World = GetWorld();
	if (Mode <= 0 || !World)
	{
		return;
	}

	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		const FEgTether& Tether = Pair.Value;
		const FVector A = Tether.GetBodyPoint();
		FVector B = FVector::ZeroVector;
		if (const UEgHandleComponent* Handle = Tether.Handle.Get())
		{
			// Through a doorway: draw it where it would be on the body's side.
			B = Tether.PortalPath.IsEmpty() ? Handle->GetGripLocation() : Tether.PortalPath.GetBToA().TransformPosition(Handle->GetGripLocation());
		}
		else if (Ropes.Contains(Tether.RopeId))
		{
			B = GetRopePointForTether(Pair.Key, Tether.RopeDistance);
		}
		else
		{
			continue;
		}
		const bool bTaut = FVector::Dist(A, B) >= Tether.MaxLength - 1.f;
		const FColor LineColor = bTaut ? FColor::Red : (Tether.IsRopeGrip() && !Tether.bRopePinned ? FColor::Cyan : FColor::Green);
		DrawDebugLine(World, A, B, LineColor, false, -1.f, SDPG_Foreground, 1.5f);
		if (!Tether.IsRopeGrip())
		{
			DrawDebugSphere(World, B, Tether.MaxLength, 16, bTaut ? FColor(255, 80, 80, 40) : FColor(80, 255, 80, 40), false, -1.f, SDPG_World, 0.f);
		}
	}

	// Rope between holders that bends around corners: the path it is measured along, in yellow,
	// with a dot at each corner.
	for (const TArray<FVector>& Path : DebugWrapPaths)
	{
		for (int32 K = 1; K < Path.Num(); ++K)
		{
			DrawDebugLine(World, Path[K - 1], Path[K], FColor::Yellow, false, -1.f, SDPG_Foreground, 1.f);
			if (K < Path.Num() - 1)
			{
				DrawDebugPoint(World, Path[K], 10.f, FColor::Yellow, false, -1.f, SDPG_Foreground);
			}
		}
	}

	// One line per rope: worst stretch of any link (should read 0.00) and whether it sleeps.
	if (GEngine)
	{
		int32 Line = 0;
		for (const TPair<int32, FEgRopeState>& Pair : Ropes)
		{
			const FEgRopeState& Rope = Pair.Value;
			const bool bAsleep = Rope.QuietFrames >= EgSolver::RopeSleepFrames;
			// "Held back": how much shorter than the rope's own length the character and crates
			// are being kept, because the rope wraps something more tightly than measured.
			float HeldBack = Rope.TieShortfall;
			for (const TPair<int32, FEgTether>& TetherPair : Tethers)
			{
				if (TetherPair.Value.RopeId == Pair.Key)
				{
					HeldBack = FMath::Max(HeldBack, TetherPair.Value.RopeShortfall);
				}
			}
			GEngine->AddOnScreenDebugMessage(int32(0x4567000) + Line++, 0.f, Rope.MaxStretch > 0.5f ? FColor::Red : FColor::Silver,
				FString::Printf(TEXT("Rope %d: worst link stretch %.2f cm, held back %.1f cm%s"), Pair.Key, Rope.MaxStretch, HeldBack, bAsleep ? TEXT(" (asleep)") : TEXT("")));
		}
	}

	if (Mode >= 2)
	{
		for (const TWeakObjectPtr<UEgHandleComponent>& Handle : Handles)
		{
			if (const UEgHandleComponent* H = Handle.Get())
			{
				if (H->IsEdge())
				{
					FVector EdgeStart, EdgeEnd;
					H->GetEdgeEnds(EdgeStart, EdgeEnd);
					const bool bGrippable = H->bEnabled && H->IsEdgeGrippable();
					DrawDebugLine(World, EdgeStart, EdgeEnd, bGrippable ? (H->bMarked ? FColor::Yellow : FColor::Cyan) : FColor::Silver, false, -1.f, SDPG_Foreground, 0.5f);
				}
				else
				{
					DrawDebugSphere(World, H->GetGripLocation(), H->GripRadius, 8, H->bEnabled ? FColor::Cyan : FColor::Silver, false, -1.f, SDPG_Foreground, 0.5f);
				}
			}
		}

		for (const TPair<int32, FEgRopeState>& Pair : Ropes)
		{
			for (const FEgRopeParticle& Particle : Pair.Value.Particles)
			{
				DrawDebugPoint(World, Particle.Position, 4.f, FColor::Magenta, false, -1.f, SDPG_Foreground);
			}
		}
	}
#endif
}
