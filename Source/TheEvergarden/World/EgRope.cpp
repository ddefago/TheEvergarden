// The Evergarden

#include "World/EgRope.h"
#include "Tether/EgHandleComponent.h"
#include "Gravity/EgGravityComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

AEgRope::AEgRope()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // draw after the solver has stepped

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// One stretched cylinder per segment, placed in world space every frame.
	Segments = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Segments"));
	Segments->SetupAttachment(GetRootComponent());
	Segments->SetStaticMesh(CylinderMesh.Object);
	Segments->SetMobility(EComponentMobility::Movable);
	Segments->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Segments->SetGenerateOverlapEvents(false);
	Segments->SetCanEverAffectNavigation(false);
	Segments->SetCastShadow(true);

	Gravity = CreateDefaultSubobject<UEgGravityComponent>(TEXT("Gravity"));
}

UEgHandleComponent* AEgRope::FindNearestHandleOn(const AActor* Actor, const FVector& WorldPoint)
{
	if (!Actor)
	{
		return nullptr;
	}

	TArray<UEgHandleComponent*> Candidates;
	Actor->GetComponents<UEgHandleComponent>(Candidates);

	UEgHandleComponent* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (UEgHandleComponent* Handle : Candidates)
	{
		const float DistSq = FVector::DistSquared(Handle->GetGripLocation(), WorldPoint);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Handle;
		}
	}
	return Best;
}

void AEgRope::GetLayout(TArray<FVector>& OutPath, UEgHandleComponent*& OutStartTie, UEgHandleComponent*& OutEndTie) const
{
	const FTransform& Transform = GetActorTransform();

	FVector Start = GetActorLocation();
	FVector End = Transform.TransformPosition(FreeEndLocation);

	OutStartTie = FindNearestHandleOn(TieStartTo, Start);
	OutEndTie = FindNearestHandleOn(TieEndTo, End);
	if (OutStartTie)
	{
		Start = OutStartTie->GetGripLocation();
	}
	if (OutEndTie)
	{
		End = OutEndTie->GetGripLocation();
	}

	OutPath.Reset();
	OutPath.Add(Start);
	for (const FVector& Waypoint : Waypoints)
	{
		OutPath.Add(Transform.TransformPosition(Waypoint));
	}
	OutPath.Add(End);
}

int32 AEgRope::GetSegmentCount() const
{
	return FMath::Clamp(FMath::CeilToInt(Length / FMath::Max(ParticleSpacing, 5.f)), 1, 512);
}

void AEgRope::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Editor preview: the rope laid along its path (it sags and settles once play starts).
	TArray<FVector> Path;
	UEgHandleComponent* StartTie = nullptr;
	UEgHandleComponent* EndTie = nullptr;
	GetLayout(Path, StartTie, EndTie);

	const int32 Count = GetSegmentCount();
	TArray<FVector> Points;
	UEgTetherSolver::LayOutAlongPath(Path, Length / Count, Count, Points);
	DrawSegments(Points);
}

void AEgRope::BeginPlay()
{
	Super::BeginPlay();

	UEgTetherSolver* Solver = UEgTetherSolver::Get(this);
	if (!Solver)
	{
		return;
	}

	TArray<FVector> Path;
	UEgHandleComponent* StartTie = nullptr;
	UEgHandleComponent* EndTie = nullptr;
	GetLayout(Path, StartTie, EndTie);

	RopeId = Solver->CreateRope(this, Path, Length, ParticleSpacing, Radius);
	Solver->TieRope(RopeId, EEgRopeEnd::Start, StartTie);
	Solver->TieRope(RopeId, EEgRopeEnd::End, EndTie);

	// CreateRope already read our gravity; keep the particles in step when it changes.
	if (Gravity)
	{
		Gravity->OnGravityChanged.AddUObject(this, &AEgRope::HandleGravityChanged);
	}
}

void AEgRope::HandleGravityChanged(UEgGravityComponent* ChangedGravity, const FVector& NewGravity)
{
	if (UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		Solver->SetRopeGravity(RopeId, NewGravity);
	}
}

void AEgRope::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Gravity)
	{
		Gravity->OnGravityChanged.RemoveAll(this);
	}
	if (UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		Solver->DestroyRope(RopeId);
	}
	RopeId = INDEX_NONE;

	Super::EndPlay(EndPlayReason);
}

void AEgRope::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const UEgTetherSolver* Solver = UEgTetherSolver::Get(this);
	const FEgRopeState* Rope = Solver ? Solver->FindRope(RopeId) : nullptr;
	if (!Rope)
	{
		return;
	}

	// A link through a doorway is drawn twice, once on each side: from each particle to where
	// its neighbour would be on this side. The doorway's view clips the half that pokes past
	// the opening, and each half lines up with the other through it.
	const TArray<FEgRopeParticle>& Particles = Rope->Particles;
	TArray<FVector> Pieces;
	Pieces.Reserve(FMath::Max(Particles.Num() - 1, 0) * 2 + 8);
	for (int32 I = 0; I + 1 < Particles.Num(); ++I)
	{
		const FVector A = Particles[I].Position;
		const FVector B = Particles[I + 1].Position;
		if (Rope->HasPortals() && Rope->SegmentPaths.IsValidIndex(I) && !Rope->SegmentPaths[I].IsEmpty())
		{
			const FTransform BToA = Rope->GetSegmentBToA(I);
			Pieces.Add(A);
			Pieces.Add(BToA.TransformPosition(B));
			Pieces.Add(BToA.InverseTransformPosition(A));
			Pieces.Add(B);
		}
		else
		{
			Pieces.Add(A);
			Pieces.Add(B);
		}
	}
	DrawPieces(Pieces);
}

void AEgRope::DrawSegments(const TArray<FVector>& Points)
{
	TArray<FVector> Pieces;
	Pieces.Reserve(FMath::Max(Points.Num() - 1, 0) * 2);
	for (int32 I = 0; I + 1 < Points.Num(); ++I)
	{
		Pieces.Add(Points[I]);
		Pieces.Add(Points[I + 1]);
	}
	DrawPieces(Pieces);
}

void AEgRope::DrawPieces(const TArray<FVector>& Pieces)
{
	if (!Segments)
	{
		return;
	}

	const int32 Count = Pieces.Num() / 2;
	const float Thickness = Radius * 2.f / 100.f; // the engine cylinder is 100 cm wide and tall

	TArray<FTransform> Transforms;
	Transforms.Reserve(Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector A = Pieces[I * 2];
		const FVector B = Pieces[I * 2 + 1];
		const FVector AB = B - A;
		const float Len = AB.Size();
		const FQuat Rotation = Len > UE_KINDA_SMALL_NUMBER ? FRotationMatrix::MakeFromZ(AB / Len).ToQuat() : FQuat::Identity;
		// A little longer than the gap, so joints overlap instead of showing seams.
		Transforms.Add(FTransform(Rotation, (A + B) * 0.5f, FVector(Thickness, Thickness, (Len + Radius) / 100.f)));
	}

	if (Segments->GetInstanceCount() != Count)
	{
		Segments->ClearInstances();
		for (const FTransform& T : Transforms)
		{
			Segments->AddInstance(T, /*bWorldSpace*/ true);
		}
	}
	else if (Count > 0)
	{
		Segments->BatchUpdateInstancesTransforms(0, Transforms, /*bWorldSpace*/ true, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
	}
}
