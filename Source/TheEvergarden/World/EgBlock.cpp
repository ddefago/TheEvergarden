// The Evergarden

#include "World/EgBlock.h"
#include "Core/EgMetrics.h"
#include "Tether/EgHandleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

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
