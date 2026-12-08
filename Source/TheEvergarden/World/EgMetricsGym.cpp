// The Evergarden

#include "World/EgMetricsGym.h"
#include "World/EgBlock.h"
#include "World/EgAnchor.h"
#include "World/EgCrate.h"
#include "World/EgRope.h"
#include "Portal/EgPortal.h"
#include "Core/EgMetrics.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextRenderActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "UObject/ConstructorHelpers.h"

namespace EgGymLayout
{
	using namespace EgMetrics;

	static constexpr float WallThickness = 20.f;

	// Ledges: front faces at X = LedgeFrontX, one lane per height, LaneSpacing apart along Y.
	static constexpr float LedgeFrontX = 500.f;
	static constexpr float LaneSpacing = 400.f;
	static constexpr int32 LaneWidthUnits = 6;   // 300 cm wide
	static constexpr int32 LedgeDepthUnits = 6;  // 300 cm deep
	static const int32 LedgeHeightUnits[] = { 1, 2, 3, 4, 5, 6, 7, 10 }; // 50 .. 500 cm

	// Gaps: a step, a 100 cm platform, a gap, a second platform, going -X.
	static constexpr float GapStepFrontX = -300.f;
	static const float GapWidths[] = { 100.f, 150.f, 200.f, 250.f, 300.f, 350.f, 400.f };
	static constexpr int32 PlatformDepthUnits = 8;  // 400 cm
	static constexpr int32 PlatformHeightUnits = 2; // 100 cm

	// Ladders: 500 cm walls at the ledge line, out to -Y.
	static const float LadderY[] = { -2200.f, -2600.f };
	static const float LadderSpacing[] = { 50.f, 60.f };
	static constexpr int32 LadderWallUnits = 10;
	static constexpr float FirstRungHeight = 190.f;
	static constexpr float RungInset = 8.f; // rungs this far in front of the wall face

	// Stairs: out to +Y.
	static constexpr float StraightStairY = 1900.f;
	static constexpr float DiagonalStairY = 2150.f; // corner stair footprint starts here, 500 cm square

	// Doorway: floor end behind and to the right, other end standing on the room's -X wall.
	static const FVector DoorwayFloorEnd(-300.f, -2400.f, 0.f);
	static constexpr float DoorwayWallY = -1000.f;
	static constexpr float DoorwayWallHeight = 700.f;

	static FLinearColor BandColor(float HeightCm)
	{
		// Walk: green. Hands: yellow to orange. Jump-grab: red. Needs help: purple.
		if (HeightCm <= StepHeight) return FLinearColor(0.35f, 0.6f, 0.35f);
		if (HeightCm <= 100.f) return FLinearColor(0.75f, 0.75f, 0.35f);
		if (HeightCm <= StandingReach) return FLinearColor(0.8f, 0.55f, 0.3f);
		if (HeightCm <= JumpReach) return FLinearColor(0.75f, 0.35f, 0.3f);
		return FLinearColor(0.5f, 0.35f, 0.65f);
	}

	static FString BandName(float HeightCm)
	{
		if (HeightCm <= StepHeight) return TEXT("walk");
		if (HeightCm <= 100.f) return TEXT("hop / pull over");
		if (HeightCm <= StandingReach) return TEXT("grab, squeeze up");
		if (HeightCm <= JumpReach) return TEXT("jump, grab");
		if (HeightCm <= JumpReach + CrateSize) return TEXT("crate");
		return TEXT("rope");
	}
}

AEgMetricsGym::AEgMetricsGym()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	auto MakePart = [this](const TCHAR* Name, UStaticMesh* PartMesh)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(GetRootComponent());
		Part->SetStaticMesh(PartMesh);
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
	RoomLight->Intensity = 2000.f;
	RoomLight->AttenuationRadius = 9000.f;
}

void AEgMetricsGym::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using namespace EgGymLayout;

	// Same construction as the test room: walls overlap at the corners, no gaps along any edge.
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

	RoomLight->SetRelativeLocation(FVector(0.f, 0.f, RoomHeight * 0.75f));
}

void AEgMetricsGym::Track(AActor* Actor)
{
	if (Actor)
	{
#if WITH_EDITOR
		Actor->SetFolderPath(TEXT("MetricsGym"));
#endif
		SpawnedActors.Add(Actor);
	}
}

AEgBlock* AEgMetricsGym::SpawnBlock(const FVector& LocalFloorCentre, const FIntVector& SizeUnits, const FLinearColor& Color, bool bMarkTop)
{
	UWorld* World = GetWorld();
	const FTransform Spawn(GetActorQuat(), GetActorTransform().TransformPosition(LocalFloorCentre));
	AEgBlock* Block = World ? World->SpawnActorDeferred<AEgBlock>(AEgBlock::StaticClass(), Spawn, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn) : nullptr;
	if (Block)
	{
		Block->SizeUnits = SizeUnits;
		Block->Color = Color;
		Block->bMarkTopEdges = bMarkTop;
		Block->FinishSpawning(Spawn);
		Track(Block);
	}
	return Block;
}

void AEgMetricsGym::SpawnLabel(const FVector& LocalLocation, float LocalYaw, const FString& Text)
{
	UWorld* World = GetWorld();
	const FTransform Local(FRotator(0.f, LocalYaw, 0.f), LocalLocation);
	const FTransform WorldTransform = Local * GetActorTransform();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATextRenderActor* Label = World ? World->SpawnActor<ATextRenderActor>(WorldTransform.GetLocation(), WorldTransform.Rotator(), Params) : nullptr;
	if (Label && Label->GetTextRender())
	{
		UTextRenderComponent* TextRender = Label->GetTextRender();
		TextRender->SetText(FText::FromString(Text));
		TextRender->SetHorizontalAlignment(EHTA_Center);
		TextRender->SetVerticalAlignment(EVRTA_TextBottom);
		TextRender->SetWorldSize(28.f);
		TextRender->SetTextRenderColor(FColor(30, 30, 30));
		Track(Label);
	}
}

void AEgMetricsGym::BuildGym()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	Modify();
	for (AActor* Old : SpawnedActors)
	{
		if (IsValid(Old))
		{
			Old->Destroy();
		}
	}
	SpawnedActors.Reset();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	BuildLedges(Params);
	BuildGaps(Params);
	BuildLadders(Params);
	BuildStairs(Params);
	BuildDoorway(Params);

	bool bHasPlayerStart = false;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		bHasPlayerStart = true;
		break;
	}
	if (!bHasPlayerStart)
	{
		const FVector StartLocation = GetActorTransform().TransformPosition(FVector(0.f, 0.f, 100.f));
		Track(World->SpawnActor<APlayerStart>(StartLocation, GetActorRotation(), Params));
	}
}

void AEgMetricsGym::BuildLedges(const FActorSpawnParameters& Params)
{
	using namespace EgGymLayout;

	UWorld* World = GetWorld();
	const FTransform Room = GetActorTransform();
	const int32 Count = UE_ARRAY_COUNT(LedgeHeightUnits);
	const float DepthCm = LedgeDepthUnits * Unit;

	for (int32 I = 0; I < Count; ++I)
	{
		const float Y = (I - (Count - 1) * 0.5f) * LaneSpacing;
		const float HeightCm = LedgeHeightUnits[I] * Unit;
		SpawnBlock(FVector(LedgeFrontX + DepthCm * 0.5f, Y, 0.f), FIntVector(LedgeDepthUnits, LaneWidthUnits, LedgeHeightUnits[I]), BandColor(HeightCm), true);

		// Label on the floor side of the face, readable from the start.
		SpawnLabel(FVector(LedgeFrontX - 2.f, Y, FMath::Min(HeightCm, 200.f) * 0.5f), 180.f,
			FString::Printf(TEXT("%d cm\n%s"), FMath::RoundToInt(HeightCm), *BandName(HeightCm)));

		// Crates by the ledges you can't reach alone.
		if (HeightCm > JumpReach)
		{
			const FVector CrateLocal(LedgeFrontX - 250.f, Y, CrateSize * 0.5f + 1.f);
			Track(World->SpawnActor<AEgCrate>(Room.TransformPosition(CrateLocal), GetActorRotation(), Params));
		}

		// The two-storey ledge: a ring on top, the rope tied to it, over the lip and down the face.
		if (I == Count - 1)
		{
			const FVector RingLocal(LedgeFrontX + 40.f, Y + 100.f, HeightCm + 12.f);
			AEgAnchor* Ring = World->SpawnActor<AEgAnchor>(Room.TransformPosition(RingLocal), GetActorRotation(), Params);
			Track(Ring);

			const FTransform RopeTransform(GetActorQuat(), Room.TransformPosition(RingLocal));
			AEgRope* Rope = World->SpawnActorDeferred<AEgRope>(AEgRope::StaticClass(), RopeTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Rope)
			{
				const FVector Scale = Room.GetScale3D().Reciprocal();
				Rope->Length = RopeLength;
				Rope->TieStartTo = Ring;
				Rope->Waypoints.Add((FVector(LedgeFrontX - 8.f, Y + 100.f, HeightCm + 8.f) - RingLocal) * Scale);
				Rope->Waypoints.Add((FVector(LedgeFrontX - 8.f, Y + 100.f, 8.f) - RingLocal) * Scale);
				Rope->FreeEndLocation = (FVector(LedgeFrontX - 200.f, Y + 100.f, 8.f) - RingLocal) * Scale;
				Rope->FinishSpawning(RopeTransform);
				Track(Rope);
			}
		}
	}
}

void AEgMetricsGym::BuildGaps(const FActorSpawnParameters& Params)
{
	using namespace EgGymLayout;

	const int32 Count = UE_ARRAY_COUNT(GapWidths);
	const float PlatformDepth = PlatformDepthUnits * Unit;
	const float PlatformHeight = PlatformHeightUnits * Unit;
	const float StepDepth = 2.f * Unit;
	const FLinearColor PlatformColor(0.5f, 0.55f, 0.6f);

	for (int32 I = 0; I < Count; ++I)
	{
		const float Y = (I - (Count - 1) * 0.5f) * LaneSpacing;
		const float Gap = GapWidths[I];

		// Going -X: a 50 cm step, the take-off platform, the gap, the landing platform.
		const float StepCentreX = GapStepFrontX - StepDepth * 0.5f;
		const float TakeOffFrontX = GapStepFrontX - StepDepth;
		const float TakeOffCentreX = TakeOffFrontX - PlatformDepth * 0.5f;
		const float LandingCentreX = TakeOffFrontX - PlatformDepth - Gap - PlatformDepth * 0.5f;

		SpawnBlock(FVector(StepCentreX, Y, 0.f), FIntVector(2, LaneWidthUnits, 1), BandColor(Unit), false);
		SpawnBlock(FVector(TakeOffCentreX, Y, 0.f), FIntVector(PlatformDepthUnits, LaneWidthUnits, PlatformHeightUnits), PlatformColor, true);
		SpawnBlock(FVector(LandingCentreX, Y, 0.f), FIntVector(PlatformDepthUnits, LaneWidthUnits, PlatformHeightUnits), PlatformColor, true);

		SpawnLabel(FVector(GapStepFrontX + 2.f, Y, PlatformHeight + 40.f), 0.f,
			FString::Printf(TEXT("gap %d cm"), FMath::RoundToInt(Gap)));
	}
}

void AEgMetricsGym::BuildLadders(const FActorSpawnParameters& Params)
{
	using namespace EgGymLayout;

	UWorld* World = GetWorld();
	const FTransform Room = GetActorTransform();
	const float WallHeight = LadderWallUnits * Unit;
	const float DepthCm = 4.f * Unit;

	const int32 LadderCount = UE_ARRAY_COUNT(LadderY);
	for (int32 I = 0; I < LadderCount; ++I)
	{
		const float Y = LadderY[I];
		const float Spacing = LadderSpacing[I];
		SpawnBlock(FVector(LedgeFrontX + DepthCm * 0.5f, Y, 0.f), FIntVector(4, LaneWidthUnits, LadderWallUnits), BandColor(WallHeight), true);

		for (float Z = FirstRungHeight; Z < WallHeight - Spacing * 0.5f; Z += Spacing)
		{
			Track(World->SpawnActor<AEgAnchor>(Room.TransformPosition(FVector(LedgeFrontX - RungInset, Y, Z)), GetActorRotation(), Params));
		}

		SpawnLabel(FVector(LedgeFrontX - 2.f, Y + 100.f, 100.f), 180.f, FString::Printf(TEXT("rungs every %d cm"), FMath::RoundToInt(Spacing)));
	}
}

void AEgMetricsGym::BuildStairs(const FActorSpawnParameters& Params)
{
	using namespace EgGymLayout;

	const FLinearColor StairColor(0.6f, 0.6f, 0.55f);

	// Straight stair: five 50 cm steps, 50 cm deep, then a landing at 250 cm.
	for (int32 Step = 0; Step < 5; ++Step)
	{
		SpawnBlock(FVector(LedgeFrontX + Unit * (Step + 0.5f), StraightStairY, 0.f), FIntVector(1, LaneWidthUnits, Step + 1), StairColor, false);
	}
	SpawnBlock(FVector(LedgeFrontX + 5.f * Unit + 3.f * Unit, StraightStairY, 0.f), FIntVector(6, LaneWidthUnits, 5), StairColor, true);
	SpawnLabel(FVector(LedgeFrontX - 2.f, StraightStairY, 120.f), 180.f, TEXT("50 cm steps"));

	// Corner stair (like the "Corner Staircase" in Daniel's blockout): nested squares, each 50 cm
	// higher and 100 cm smaller, so it climbs straight along X, along Y, or diagonally, to 250 cm.
	const float Column = 2.f * Unit;
	for (int32 Step = 0; Step < 5; ++Step)
	{
		const int32 SideUnits = (5 - Step) * 2;
		const float Offset = Column * Step + SideUnits * Unit * 0.5f;
		SpawnBlock(FVector(LedgeFrontX + Offset, DiagonalStairY + Offset, 0.f), FIntVector(SideUnits, SideUnits, Step + 1), StairColor, Step == 4);
	}
	SpawnLabel(FVector(LedgeFrontX - 2.f, DiagonalStairY + 250.f, 80.f), 180.f, TEXT("corner stair"));
}

void AEgMetricsGym::BuildDoorway(const FActorSpawnParameters& Params)
{
	using namespace EgGymLayout;

	UWorld* World = GetWorld();
	const FTransform Room = GetActorTransform();
	const float S = RoomSize * 0.5f;

	auto SpawnEnd = [&](const FVector& Location, const FVector& Front, const FVector& Up) -> AEgPortal*
	{
		const FQuat LocalRotation = FRotationMatrix::MakeFromXZ(Front, Up).ToQuat();
		const FTransform PortalTransform(Room.TransformRotation(LocalRotation), Room.TransformPosition(Location));
		AEgPortal* Portal = World->SpawnActorDeferred<AEgPortal>(AEgPortal::StaticClass(), PortalTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Portal)
		{
			// The proposed square opening, the same shape after the 90-degree turn.
			Portal->Width = DoorwaySize;
			Portal->Height = DoorwaySize;
			Portal->bStartsOpen = true;
			Portal->bStuckOpen = true;
			Portal->FinishSpawning(PortalTransform);
			Track(Portal);
		}
		return Portal;
	};

	// Walk in going -X on the floor; come out standing on the -X wall, going -Y.
	AEgPortal* A = SpawnEnd(DoorwayFloorEnd, FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, 1.f));
	AEgPortal* B = SpawnEnd(FVector(-S, DoorwayWallY, DoorwayWallHeight), FVector(0.f, 1.f, 0.f), FVector(1.f, 0.f, 0.f));
	if (A && B)
	{
		A->LinkedPortal = B;
		B->LinkedPortal = A;
	}

	SpawnLabel(DoorwayFloorEnd + FVector(2.f, 0.f, 230.f), 0.f, TEXT("200 cm square doorway"));
}
