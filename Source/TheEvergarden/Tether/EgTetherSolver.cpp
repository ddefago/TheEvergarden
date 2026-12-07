// The Evergarden

#include "Tether/EgTetherSolver.h"
#include "Tether/EgHandleComponent.h"
#include "Gravity/EgGravityComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "CollisionQueryParams.h"
#include "CoreGlobals.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarEgTetherDebug(
	TEXT("eg.Tether.Debug"),
	1,
	TEXT("Draw tethers and ropes. 0 = off, 1 = tethers, 2 = also every handle and rope particle."),
	ECVF_Cheat);

namespace EgSolver
{
	/** Gauss-Seidel passes over the heavy constraints (hands, ropes between holders). */
	static constexpr int32 HeavyIterations = 8;

	/** Rope particles: substep length, cap on substeps, and passes per substep. */
	static constexpr float RopeMaxSubstep = 1.f / 120.f;
	static constexpr int32 RopeMaxSubsteps = 4;
	static constexpr int32 RopeIterations = 12;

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
	return FMath::Lerp(Particles[I].Position, Particles[I + 1].Position, T);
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
		const FVector AB = Particles[I + 1].Position - A;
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

void UEgTetherSolver::SetRopeGrip(int32 TetherId, float RopeDistance, bool bPinned)
{
	FEgTether* Tether = Tethers.Find(TetherId);
	const FEgRopeState* Rope = Tether ? Ropes.Find(Tether->RopeId) : nullptr;
	if (Rope)
	{
		Tether->RopeDistance = FMath::Clamp(RopeDistance, 0.f, Rope->Length);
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
		for (FEgRopeParticle& Particle : Rope->Particles)
		{
			Particle.Gravity = Gravity;
		}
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
		float MaxLength = 0.f;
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
	};

	for (const TPair<int32, FEgRopeState>& RopePair : Ropes)
	{
		const FEgRopeState& Rope = RopePair.Value;
		TArray<FLoadPoint, TInlineAllocator<6>> Loads;

		for (const EEgRopeEnd End : { EEgRopeEnd::Start, EEgRopeEnd::End })
		{
			if (UEgHandleComponent* Tie = Rope.GetTie(End))
			{
				FLoadPoint Load;
				Load.Distance = Rope.GetEndDistance(End);
				Load.Point = MakePoint(Tie, Tie->GetGripLocation());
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
				Load.Reach = Tether.MaxLength;
				Load.Holder = Tether.Body.Get();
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
			FLink Link;
			Link.A = A.Point;
			Link.B = B.Point;
			Link.MaxLength = A.Reach + B.Reach + (B.Distance - A.Distance);
			Links.Add(Link);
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
			if (Below)
			{
				// Rope can run out toward the end (or toward the next holder above).
				const float Free = (Above ? Above->Distance : Rope.Length) - Below->Distance;
				FLink Link;
				Link.A = Below->Point;
				Link.B = Shoulder;
				Link.MaxLength = Below->Reach + Tether.MaxLength + Free;
				Links.Add(Link);
			}
			if (Above)
			{
				const float Free = Above->Distance - (Below ? Below->Distance : 0.f);
				FLink Link;
				Link.A = Above->Point;
				Link.B = Shoulder;
				Link.MaxLength = Above->Reach + Tether.MaxLength + Free;
				Links.Add(Link);
			}
		}
	}

	// Gauss-Seidel: project each stretched link in turn, split by inverse mass.
	for (int32 Iter = 0; Iter < HeavyIterations; ++Iter)
	{
		bool bAnyStretched = false;
		for (const FLink& Link : Links)
		{
			const FVector Delta = PointPosition(Link.B) - PointPosition(Link.A);
			const float Dist = Delta.Size();
			if (Dist <= Link.MaxLength + UE_KINDA_SMALL_NUMBER)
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
			MovePoint(Link.B, -Correction * WB);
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
			const FVector Impulse = (Body.Delta / Dt) / Body.InvMass;
			Body.Physics->WakeAllRigidBodies();
			Body.Physics->AddImpulseAtLocation(Impulse, Body.Now);
		}
		else if (Body.bCharacter)
		{
			BodyResults.FindOrAdd(Body.Key).Correction = Body.Delta;
		}
	}

	// Record taut links on characters so their movement can drop velocity that would stretch them.
	for (const FLink& Link : Links)
	{
		const FVector Delta = PointPosition(Link.B) - PointPosition(Link.A);
		const float Dist = Delta.Size();
		if (Dist < Link.MaxLength - TautTolerance || Dist <= UE_KINDA_SMALL_NUMBER)
		{
			continue;
		}

		auto Record = [&](const FPoint& Self, const FPoint& Other, const FVector& Dir)
		{
			if (Self.Body == INDEX_NONE || !Bodies[Self.Body].bCharacter)
			{
				return;
			}
			FEgTautLink Taut;
			Taut.Direction = Dir;
			if (Other.Body != INDEX_NONE && Bodies[Other.Body].Physics)
			{
				Taut.PartnerVelocity = Bodies[Other.Body].Velocity + Bodies[Other.Body].Delta / Dt;
			}
			BodyResults.FindOrAdd(Bodies[Self.Body].Key).TautLinks.Add(Taut);
		};

		Record(Link.A, Link.B, Delta / Dist);
		Record(Link.B, Link.A, -Delta / Dist);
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
				Grips.Add(Grip);
			}
		}

		SolveRope(Rope, RopePair.Key, Dt, Grips, TiePositions);
	}
}

void UEgTetherSolver::SolveRope(FEgRopeState& Rope, int32 RopeId, float DeltaTime, const TArray<FEgLightGrip>& Grips, const TOptional<FVector>* TiePositions) const
{
	using namespace EgSolver;

	TArray<FEgRopeParticle>& P = Rope.Particles;
	const int32 Num = P.Num();
	UWorld* World = GetWorld();
	if (Num < 2 || !World)
	{
		return;
	}

	const int32 Last = Num - 1;
	const float Seg = Rope.SegmentLength;
	auto InvMass = [&](int32 I) -> float
	{
		return (I == 0 && TiePositions[0].IsSet()) || (I == Last && TiePositions[1].IsSet()) ? 0.f : 1.f;
	};

	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EgRope), /*bTraceComplex*/ false, Rope.Owner.Get());
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Rope.Radius);

	const int32 Substeps = FMath::Clamp(FMath::CeilToInt(DeltaTime / RopeMaxSubstep), 1, RopeMaxSubsteps);
	const float H = DeltaTime / Substeps;

	TArray<FVector, TInlineAllocator<64>> SubstepStart;
	SubstepStart.SetNumUninitialized(Num);

	for (int32 Sub = 0; Sub < Substeps; ++Sub)
	{
		// Integrate. Tied ends glide to where their handle will be by the end of the frame.
		for (int32 I = 0; I < Num; ++I)
		{
			FEgRopeParticle& Particle = P[I];
			SubstepStart[I] = Particle.Position;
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

		for (int32 Iter = 0; Iter < RopeIterations; ++Iter)
		{
			// Hands: the rope point each hand holds must stay within the arm's length of its shoulder.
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

			// No hairpins: a particle and its neighbour's neighbour stay at least most of a
			// segment apart, so the rope bends but can't fold flat onto itself.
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

			// Links: neighbours no farther apart than one segment (slack is fine, stretch is not).
			for (int32 I = 0; I < Last; ++I)
			{
				const float WA = InvMass(I);
				const float WB = InvMass(I + 1);
				const FVector D = P[I + 1].Position - P[I].Position;
				const float Len = D.Size();
				if (Len <= Seg || WA + WB <= 0.f)
				{
					continue;
				}
				const FVector Correction = D * ((Len - Seg) / Len / (WA + WB));
				P[I].Position += Correction * WA;
				P[I + 1].Position -= Correction * WB;
			}

			// Long-range limits from each tie: no particle farther from the tie than the rope
			// between them. Stops a long hanging rope from sagging longer than it is.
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
		}

		// Collide with the world: sweep each particle along this substep's path.
		for (int32 I = 0; I < Num; ++I)
		{
			FEgRopeParticle& Particle = P[I];
			if (InvMass(I) == 0.f)
			{
				continue;
			}
			if (Particle.Position.ContainsNaN())
			{
				Particle.Position = SubstepStart[I];
				Particle.PrevPosition = SubstepStart[I];
				continue;
			}

			FHitResult Hit;
			if (!World->SweepSingleByObjectType(Hit, SubstepStart[I], Particle.Position, FQuat::Identity, ObjectParams, Sphere, QueryParams))
			{
				continue;
			}

			const FVector Normal = Hit.Normal;
			if (Hit.bStartPenetrating)
			{
				Particle.Position = SubstepStart[I] + Normal * (Hit.PenetrationDepth + 0.1f);
			}
			else
			{
				Particle.Position = Hit.Location + Normal * 0.1f;
			}

			// Keep the sliding part of the motion (minus friction), drop the part into the surface.
			const FVector Velocity = Particle.Position - Particle.PrevPosition;
			const float IntoSurface = FVector::DotProduct(Velocity, Normal);
			const FVector Tangential = Velocity - Normal * IntoSurface;
			const FVector Kept = Tangential * (1.f - RopeFriction) + Normal * FMath::Max(IntoSurface, 0.f);
			Particle.PrevPosition = Particle.Position - Kept;
		}
	}
}

// ------------------------------------------------------------------------------------------------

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
		if (!Tether.IsValid() || (Tether.IsRopeGrip() && !Ropes.Contains(Tether.RopeId)))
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
			B = Handle->GetGripLocation();
		}
		else if (const FEgRopeState* Rope = Ropes.Find(Tether.RopeId))
		{
			B = Rope->GetPoint(Tether.RopeDistance);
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

	if (Mode >= 2)
	{
		for (const TWeakObjectPtr<UEgHandleComponent>& Handle : Handles)
		{
			if (const UEgHandleComponent* H = Handle.Get())
			{
				DrawDebugSphere(World, H->GetGripLocation(), H->GripRadius, 8, H->bEnabled ? FColor::Cyan : FColor::Silver, false, -1.f, SDPG_Foreground, 0.5f);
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
