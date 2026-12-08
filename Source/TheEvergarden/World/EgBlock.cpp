// The Evergarden

#include "World/EgBlock.h"
#include "Core/EgMetrics.h"
#include "Tether/EgHandleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"

namespace EgBlockLayout
{
	static const FName ColorParam(TEXT("Color"));

	/** Edge handles stop this short of each corner, so two edges never meet in one point. */
	static constexpr float CornerInset = 5.f;

	/** Edge grip points sit this far out from the corner, so reach traces don't hit the block. */
	static constexpr float EdgeStandOff = 2.f;

	static constexpr float LipMarkThickness = 6.f;
	static const FLinearColor LipMarkColor(0.08f, 0.06f, 0.05f);
}

AEgBlock::AEgBlock()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	GetRootComponent()->SetMobility(EComponentMobility::Movable);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(GetRootComponent());
	Mesh->SetStaticMesh(CubeMesh.Object);
	Mesh->SetMobility(EComponentMobility::Movable);
	// Level geometry, not a dynamic prop.
	Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	if (ShapeMaterial.Succeeded())
	{
		Mesh->SetMaterial(0, ShapeMaterial.Object);
	}

	for (int32 I = 0; I < 12; ++I)
	{
		UEgHandleComponent* Edge = CreateDefaultSubobject<UEgHandleComponent>(*FString::Printf(TEXT("Edge%02d"), I));
		Edge->SetupAttachment(GetRootComponent());
		Edges.Add(Edge);
	}

	for (int32 I = 0; I < 4; ++I)
	{
		UStaticMeshComponent* Mark = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("LipMark%d"), I));
		Mark->SetupAttachment(GetRootComponent());
		Mark->SetStaticMesh(CubeMesh.Object);
		Mark->SetMobility(EComponentMobility::Movable);
		Mark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mark->SetGenerateOverlapEvents(false);
		Mark->SetCanEverAffectNavigation(false);
		Mark->SetCastShadow(false);
		if (ShapeMaterial.Succeeded())
		{
			Mark->SetMaterial(0, ShapeMaterial.Object);
		}
		LipMarks.Add(Mark);
	}
}

void AEgBlock::GetEdgeFrame(int32 Index, FVector& OutAlong, FVector& OutNormalB, FVector& OutNormalC)
{
	// Edges 0-3 run along X, 4-7 along Y, 8-11 along Z; the corner bits pick the signs.
	const int32 Axis = FMath::Clamp(Index / 4, 0, 2);
	const int32 Corner = Index % 4;
	const int32 B = (Axis + 1) % 3;
	const int32 C = (Axis + 2) % 3;
	OutAlong = FVector::ZeroVector;
	OutAlong[Axis] = 1.f;
	OutNormalB = FVector::ZeroVector;
	OutNormalB[B] = (Corner & 1) ? 1.f : -1.f;
	OutNormalC = FVector::ZeroVector;
	OutNormalC[C] = (Corner & 2) ? 1.f : -1.f;
}

FVector AEgBlock::GetSizeCm() const
{
	return FVector(FMath::Max(SizeUnits.X, 1), FMath::Max(SizeUnits.Y, 1), FMath::Max(SizeUnits.Z, 1)) * EgMetrics::Unit;
}

void AEgBlock::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using namespace EgBlockLayout;

	const FVector Size = GetSizeCm();
	const FVector Half = Size * 0.5f;
	const FVector Centre(0.f, 0.f, Half.Z);

	// Engine basic shapes are 100 cm across and centred on their origin.
	Mesh->SetRelativeLocation(Centre);
	Mesh->SetRelativeScale3D(Size / 100.f);
	if (UMaterialInstanceDynamic* Material = Mesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		Material->SetVectorParameterValue(ColorParam, Color);
	}

	// Twelve edges: for each axis, the four edges running along it.
	int32 EdgeIndex = 0;
	int32 MarkIndex = 0;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const int32 B = (Axis + 1) % 3;
		const int32 C = (Axis + 2) % 3;
		FVector Along = FVector::ZeroVector;
		Along[Axis] = 1.f;

		for (int32 Corner = 0; Corner < 4; ++Corner)
		{
			const float SignB = (Corner & 1) ? 1.f : -1.f;
			const float SignC = (Corner & 2) ? 1.f : -1.f;
			FVector Out = FVector::ZeroVector;
			Out[B] = SignB;
			Out[C] = SignC;

			FVector EdgeCentre = Centre;
			EdgeCentre[B] += SignB * (Half[B] + EdgeStandOff);
			EdgeCentre[C] += SignC * (Half[C] + EdgeStandOff);

			UEgHandleComponent* Edge = Edges.IsValidIndex(EdgeIndex) ? Edges[EdgeIndex].Get() : nullptr;
			++EdgeIndex;
			if (!Edge)
			{
				continue;
			}

			// The edge runs along the handle's local Y.
			Edge->SetRelativeLocationAndRotation(EdgeCentre, FRotationMatrix::MakeFromY(Along).Rotator());
			Edge->EdgeLength = FMath::Max(Size[Axis] - 2.f * CornerInset, 1.f);
			Edge->bEnabled = !bSheer;

			// Top edges: horizontal, on the top face (+Z).
			const bool bTop = Axis != 2 && Out.Z > 0.5f;
			Edge->bMarked = bTop && bMarkTopEdges;

			if (bTop && LipMarks.IsValidIndex(MarkIndex))
			{
				UStaticMeshComponent* Mark = LipMarks[MarkIndex++];
				FVector MarkCentre = Centre;
				MarkCentre[B] += SignB * Half[B];
				MarkCentre[C] += SignC * Half[C];
				FVector MarkScale(LipMarkThickness / 100.f);
				MarkScale[Axis] = Size[Axis] / 100.f;
				Mark->SetRelativeLocation(MarkCentre);
				Mark->SetRelativeScale3D(MarkScale);
				Mark->SetVisibility(bMarkTopEdges && !bSheer);
				if (UMaterialInstanceDynamic* MarkMaterial = Mark->CreateAndSetMaterialInstanceDynamic(0))
				{
					MarkMaterial->SetVectorParameterValue(ColorParam, LipMarkColor);
				}
			}
		}
	}
}

void AEgBlock::BeginPlay()
{
	Super::BeginPlay();
	FindLips();
}

void AEgBlock::FindLips()
{
	using namespace EgBlockLayout;

	UWorld* World = GetWorld();
	if (!World || bSheer)
	{
		return;
	}

	// Probes only see level geometry (blocks, walls, floors), never crates (PhysicsBody) or
	// characters (Pawn). Both static and dynamic world objects: meshes made in C++ default to the
	// BlockAllDynamic profile (WorldDynamic), which a WorldStatic-only probe never saw, so every
	// stair and low block passed as a lip (Daniel, 2026-12-08).
	FCollisionObjectQueryParams Statics;
	Statics.AddObjectTypesToQuery(ECC_WorldStatic);
	Statics.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EgBlockLips), /*bTraceComplex*/ false);
	const FCollisionShape Probe = FCollisionShape::MakeSphere(3.f);
	constexpr float Out = 8.f;     // how far outside a face the probes sit
	constexpr float In = 15.f;     // how far along a face, away from the edge
	const float StepDrop = EgMetrics::StepHeight + 10.f;

	auto IsEmpty = [&](const FVector& Point)
	{
		return !World->OverlapAnyTestByObjectType(Point, FQuat::Identity, Statics, Probe, Params);
	};

	// Is the edge a lip at this point, standing on face Top, with face Side going down from it?
	auto IsLipAt = [&](const FVector& Corner, const FVector& Top, const FVector& Side)
	{
		return IsEmpty(Corner + Top * Out - Side * In)          // open above the floor face
			&& IsEmpty(Corner + Side * Out - Top * In)           // open beside the drop face (no seam)
			&& IsEmpty(Corner + Side * Out + Top * Out)          // nothing out past the corner
			&& !World->LineTraceTestByObjectType(                // more than a step's drop (no stairs)
				Corner + Side * Out - Top * 2.f, Corner + Side * Out - Top * StepDrop, Statics, Params);
	};

	const FTransform BlockTransform = GetActorTransform();
	for (int32 I = 0; I < Edges.Num(); ++I)
	{
		UEgHandleComponent* Edge = Edges[I];
		if (!Edge)
		{
			continue;
		}

		FVector Along, NB, NC;
		GetEdgeFrame(I, Along, NB, NC);
		const FVector WAlong = BlockTransform.TransformVectorNoScale(Along);
		const FVector WB = BlockTransform.TransformVectorNoScale(NB);
		const FVector WC = BlockTransform.TransformVectorNoScale(NC);
		const FVector Middle = Edge->GetComponentLocation() - (WB + WC) * EdgeStandOff;

		// Check the middle and both ends: a lip has to be a lip all the way along.
		const float Reach = Edge->EdgeLength * 0.4f;
		const FVector Samples[3] = { Middle, Middle - WAlong * Reach, Middle + WAlong * Reach };

		Edge->LipUps.Reset();
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const FVector Top = Pass == 0 ? WB : WC;
			const FVector Side = Pass == 0 ? WC : WB;
			bool bLip = true;
			for (const FVector& Sample : Samples)
			{
				bLip = bLip && IsLipAt(Sample, Top, Side);
			}
			if (bLip)
			{
				Edge->LipUps.Add(Edge->GetComponentQuat().UnrotateVector(Top));
			}
		}
		Edge->bLipsKnown = true;
		Edge->bEnabled = Edge->LipUps.Num() > 0;
	}
}
