// The Evergarden

#include "World/EgTestRoom.h"
#include "World/EgAnchor.h"
#include "World/EgCrate.h"
#include "World/EgRope.h"
#include "Tether/EgHandleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "UObject/ConstructorHelpers.h"

namespace EgTestRoomLayout
{
	static const FVector TetherPostLocation(-300.f, -400.f, 0.f);
	static constexpr float TetherPostHeight = 100.f;
	static constexpr float WallRungInset = 8.f;   // rungs sit this far in front of the ledge face
	static constexpr float SwingRingY = 300.f;    // lip ring for the swing test, away from the ladder
	static constexpr int32 PostRungCount = 3;

	// Milestone 2: crates and ropes.
	static const FVector DragCrateLocation(-300.f, 300.f, 0.f);  // on the floor, for dragging
	static const FVector LooseRopeStart(-650.f, -150.f, 4.f);    // a loose rope lying on the floor
	static const FVector LooseRopeEnd(-650.f, 300.f, 4.f);
	static constexpr float LooseRopeLength = 450.f;
	static constexpr float ClimbRopeY = -350.f;                   // rope tied on the ledge, hanging down the face
	static constexpr float ClimbRopeLength = 600.f;
	static constexpr float HaulY = -750.f;                        // crate below the ledge, rope up to the top
	static constexpr float HaulRopeLength = 700.f;
}

AEgTestRoom::AEgTestRoom()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	auto MakePart = [this](const TCHAR* Name, UStaticMesh* PartMesh, bool bCollide)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(GetRootComponent());
		Part->SetStaticMesh(PartMesh);
		Part->SetMobility(EComponentMobility::Static);
		if (!bCollide)
		{
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return Part;
	};

	Floor = MakePart(TEXT("Floor"), CubeMesh.Object, true);
	Ledge = MakePart(TEXT("Ledge"), CubeMesh.Object, true);
	ClimbPost = MakePart(TEXT("ClimbPost"), CylinderMesh.Object, false);
	TetherPost = MakePart(TEXT("TetherPost"), CylinderMesh.Object, true);
}

void AEgTestRoom::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using namespace EgTestRoomLayout;

	// Engine basic shapes are 100 cm across and centred on their origin.
	Floor->SetRelativeLocation(FVector(0.f, 0.f, -10.f));
	Floor->SetRelativeScale3D(FVector(RoomSize / 100.f, RoomSize / 100.f, 0.2f));

	const float FrontX = GetLedgeFrontX();
	Ledge->SetRelativeLocation(FVector(FrontX + LedgeDepth * 0.5f, 0.f, LedgeHeight * 0.5f));
	Ledge->SetRelativeScale3D(FVector(LedgeDepth / 100.f, RoomSize / 100.f, LedgeHeight / 100.f));

	const float PostHeight = RungSpacing * (PostRungCount + 1);
	ClimbPost->SetRelativeLocation(FVector(FrontX + PostSetback + 6.f, 0.f, LedgeHeight + PostHeight * 0.5f));
	ClimbPost->SetRelativeScale3D(FVector(0.08f, 0.08f, PostHeight / 100.f));

	TetherPost->SetRelativeLocation(TetherPostLocation + FVector(0.f, 0.f, TetherPostHeight * 0.5f));
	TetherPost->SetRelativeScale3D(FVector(0.2f, 0.2f, TetherPostHeight / 100.f));
}

void AEgTestRoom::BuildTestAnchors()
{
	using namespace EgTestRoomLayout;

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

	const float FrontX = GetLedgeFrontX();
	TArray<FVector> Local;

	// Ladder up the ledge face (Y = 0), skipping any rung that would crowd the lip ring.
	for (float Z = FirstRungHeight; Z < LedgeHeight - RungSpacing * 0.5f; Z += RungSpacing)
	{
		Local.Add(FVector(FrontX - WallRungInset, 0.f, Z));
	}
	// Lip ring at the top of the ladder.
	Local.Add(FVector(FrontX - WallRungInset, 0.f, LedgeHeight + 4.f));
	// Rungs up the post, to haul yourself over the lip.
	for (int32 i = 1; i <= PostRungCount; ++i)
	{
		Local.Add(FVector(FrontX + PostSetback, 0.f, LedgeHeight + RungSpacing * i));
	}
	// Lip ring away from the ladder: hold it and step off the ledge to swing.
	Local.Add(FVector(FrontX - WallRungInset, SwingRingY, LedgeHeight + 4.f));
	// Ring on the short post: hold it and walk around to test the tether.
	Local.Add(TetherPostLocation + FVector(0.f, 0.f, TetherPostHeight + 5.f));

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const FTransform RoomTransform = GetActorTransform();
	for (const FVector& L : Local)
	{
		const FVector WorldLocation = RoomTransform.TransformPosition(L);
		if (AEgAnchor* Anchor = World->SpawnActor<AEgAnchor>(WorldLocation, GetActorRotation(), Params))
		{
#if WITH_EDITOR
			Anchor->SetFolderPath(TEXT("TestRoom"));
#endif
			SpawnedActors.Add(Anchor);
		}
	}

	BuildMilestone2Props(Params);

	// A Player Start on the floor facing the ledge, unless the level already has one.
	bool bHasPlayerStart = false;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		bHasPlayerStart = true;
		break;
	}
	if (!bHasPlayerStart)
	{
		const FVector StartLocation = RoomTransform.TransformPosition(FVector(FrontX - 300.f, 0.f, 100.f));
		if (APlayerStart* Start = World->SpawnActor<APlayerStart>(StartLocation, GetActorRotation(), Params))
		{
#if WITH_EDITOR
			Start->SetFolderPath(TEXT("TestRoom"));
#endif
			SpawnedActors.Add(Start);
		}
	}
}

void AEgTestRoom::BuildMilestone2Props(const FActorSpawnParameters& Params)
{
	using namespace EgTestRoomLayout;

	UWorld* World = GetWorld();
	const FTransform RoomTransform = GetActorTransform();
	const FRotator RoomRotation = GetActorRotation();
	const float FrontX = GetLedgeFrontX();

	auto Track = [this](AActor* Actor)
	{
		if (Actor)
		{
#if WITH_EDITOR
			Actor->SetFolderPath(TEXT("TestRoom"));
#endif
			SpawnedActors.Add(Actor);
		}
	};

	auto SpawnCrate = [&](const FVector& LocalFloorPoint) -> AEgCrate*
	{
		const float HalfSize = GetDefault<AEgCrate>()->Size * 0.5f;
		const FVector Location = RoomTransform.TransformPosition(LocalFloorPoint + FVector(0.f, 0.f, HalfSize + 1.f));
		AEgCrate* Crate = World->SpawnActor<AEgCrate>(Location, RoomRotation, Params);
		Track(Crate);
		return Crate;
	};

	// Spawns a rope whose start is at LocalPath[0], running through the rest of LocalPath.
	auto SpawnRope = [&](const TArray<FVector>& LocalPath, float RopeLength, AActor* TieStart, AActor* TieEnd) -> AEgRope*
	{
		const FTransform RopeTransform(RoomRotation, RoomTransform.TransformPosition(LocalPath[0]));
		AEgRope* Rope = World->SpawnActorDeferred<AEgRope>(AEgRope::StaticClass(), RopeTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Rope)
		{
			return nullptr;
		}
		// Waypoints and free end are relative to the rope actor, which shares the room's rotation.
		const FVector Origin = LocalPath[0];
		Rope->Length = RopeLength;
		Rope->TieStartTo = TieStart;
		Rope->TieEndTo = TieEnd;
		for (int32 I = 1; I < LocalPath.Num() - 1; ++I)
		{
			Rope->Waypoints.Add((LocalPath[I] - Origin) * RoomTransform.GetScale3D().Reciprocal());
		}
		Rope->FreeEndLocation = (LocalPath.Last() - Origin) * RoomTransform.GetScale3D().Reciprocal();
		Rope->FinishSpawning(RopeTransform);
		Track(Rope);
		return Rope;
	};

	// 1. A crate on the floor to drag around (and to tie the loose rope to).
	SpawnCrate(DragCrateLocation);

	// 2. A loose rope on the floor: pick it up, drag it, tie it between the post ring and the crate.
	SpawnRope({ LooseRopeStart, LooseRopeEnd }, LooseRopeLength, nullptr, nullptr);

	// 3. A rope tied to a ring on the ledge top, draped over the lip and down to the floor:
	//    climb it up, slide down it, swing on it.
	const FVector ClimbRingLocal(FrontX + 40.f, ClimbRopeY, LedgeHeight + 12.f);
	AEgAnchor* ClimbRing = World->SpawnActor<AEgAnchor>(RoomTransform.TransformPosition(ClimbRingLocal), RoomRotation, Params);
	Track(ClimbRing);
	SpawnRope({
			ClimbRingLocal,
			FVector(FrontX - 8.f, ClimbRopeY, LedgeHeight + 8.f),   // just over the lip
			FVector(FrontX - 8.f, ClimbRopeY, 8.f),                 // down the face
			FVector(FrontX - 300.f, ClimbRopeY, 8.f) },             // along the floor
		ClimbRopeLength, ClimbRing, nullptr);

	// 4. A crate on the floor below the ledge with a rope tied to it, its free end lying on the
	//    ledge top: climb up, pick up the end, haul the crate up.
	AEgCrate* HaulCrate = SpawnCrate(FVector(FrontX - 220.f, HaulY, 0.f));
	if (HaulCrate)
	{
		const UEgHandleComponent* Handle = HaulCrate->FindNearestHandle(RoomTransform.TransformPosition(FVector(FrontX, HaulY, 0.f)));
		const FVector HandleLocal = Handle ? RoomTransform.InverseTransformPosition(Handle->GetGripLocation()) : FVector(FrontX - 160.f, HaulY, 80.f);
		SpawnRope({
				HandleLocal,
				FVector(FrontX - 8.f, HaulY, LedgeHeight + 8.f),     // up to the lip
				FVector(FrontX + 200.f, HaulY, LedgeHeight + 5.f) },  // and onto the ledge top
			HaulRopeLength, HaulCrate, nullptr);
	}
}
