// The Evergarden

#include "World/EgAnnexRoom.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AEgAnnexRoom::AEgAnnexRoom()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	auto MakePart = [this](const TCHAR* Name, UStaticMesh* PartMesh)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(GetRootComponent());
		Part->SetStaticMesh(PartMesh);
		// Movable, like the root: static parts of a spawned room stayed at the world origin
		// instead of following the actor (Daniel, 2026-12-08). Grey box, so it costs nothing.
		Part->SetMobility(EComponentMobility::Movable);
		return Part;
	};

	Floor = MakePart(TEXT("Floor"), CubeMesh.Object);
	Walls.Add(MakePart(TEXT("WallPosX"), CubeMesh.Object));
	Walls.Add(MakePart(TEXT("WallNegX"), CubeMesh.Object));
	Walls.Add(MakePart(TEXT("WallPosY"), CubeMesh.Object));
	Walls.Add(MakePart(TEXT("WallNegY"), CubeMesh.Object));
	Ceiling = MakePart(TEXT("Ceiling"), CubeMesh.Object);

	RoomLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RoomLight"));
	RoomLight->SetupAttachment(GetRootComponent());
	RoomLight->SetMobility(EComponentMobility::Movable);
	RoomLight->IntensityUnits = ELightUnits::Candelas;
	RoomLight->Intensity = 300.f;
	RoomLight->AttenuationRadius = 4000.f;
}

void AEgAnnexRoom::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Same build as the test room: engine cubes are 100 cm and centred; walls overlap at the
	// corners and run past floor and ceiling so no edge has a gap.
	const float S = RoomSize * 0.5f;
	const float T = WallThickness;

	Floor->SetRelativeLocation(FVector(0.f, 0.f, -T * 0.5f));
	Floor->SetRelativeScale3D(FVector(RoomSize / 100.f, RoomSize / 100.f, T / 100.f));

	const float WallTall = (RoomHeight + 2.f * T) / 100.f;
	const float WallLong = (RoomSize + 2.f * T) / 100.f;
	const FVector WallLocations[4] = {
		FVector(S + T * 0.5f, 0.f, RoomHeight * 0.5f), FVector(-S - T * 0.5f, 0.f, RoomHeight * 0.5f),
		FVector(0.f, S + T * 0.5f, RoomHeight * 0.5f), FVector(0.f, -S - T * 0.5f, RoomHeight * 0.5f) };
	for (int32 I = 0; I < Walls.Num(); ++I)
	{
		if (Walls[I])
		{
			const bool bAcrossX = I < 2;
			Walls[I]->SetRelativeLocation(WallLocations[I]);
			Walls[I]->SetRelativeScale3D(bAcrossX ? FVector(T / 100.f, WallLong, WallTall) : FVector(WallLong, T / 100.f, WallTall));
		}
	}
	Ceiling->SetRelativeLocation(FVector(0.f, 0.f, RoomHeight + T * 0.5f));
	Ceiling->SetRelativeScale3D(FVector(RoomSize / 100.f, RoomSize / 100.f, T / 100.f));

	RoomLight->SetRelativeLocation(FVector(0.f, 0.f, RoomHeight * 0.6f));
}
