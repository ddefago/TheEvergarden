// The Evergarden

#include "World/EgTestRoom.h"
#include "World/EgAnchor.h"
#include "World/EgCrate.h"
#include "World/EgRope.h"
#include "World/EgAnnexRoom.h"
#include "World/EgTokenPickup.h"
#include "Portal/EgPortal.h"
#include "Tether/EgHandleComponent.h"
#include "Gravity/EgGravityComponent.h"
#include "Gravity/EgGravityPad.h"
#include "Components/PointLightComponent.h"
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

	// Milestone 3: a closed room with gravity pads, a crate on a wall, a rope from the ceiling.
	static constexpr float WallThickness = 20.f;
	static constexpr float PadLength = 300.f;                    // along the room edge
	static constexpr float PadDepth = 250.f;                     // away from the edge, across the face
	static constexpr float PadGapFromCentre = 50.f;              // the two pads of an edge sit either side of its middle
	static const FVector WallCrateLocation(-200.f, 0.f, 200.f);  // Y is replaced: resting on the -Y wall
	static const FVector CeilingRingXY(-100.f, -150.f, 0.f);
	static constexpr float CeilingRopeClearance = 150.f;         // rope end hangs this high above the floor

	// Milestone 4: doorways, and an annex room out past the +Y wall reachable only through them.
	static const FVector AnnexOffset(0.f, 3000.f, 0.f);          // annex floor centre, in room space
	static constexpr float AnnexSize = 1600.f;
	static constexpr float AnnexHeight = 1000.f;
	static const FVector AnnexCrateLocation(200.f, -200.f, 0.f);  // in annex space, between the doorways
	static const FVector RoomTokenLocation(100.f, 500.f, 70.f);   // loose tokens, floating at waist height
	static const FVector AnnexTokenLocation(-500.f, -500.f, 70.f); // (annex space)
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
		// Movable, like the root: static parts of a spawned room stayed at the world origin
		// instead of following the actor (Daniel, 2026-12-08). Grey box, so it costs nothing.
		Part->SetMobility(EComponentMobility::Movable);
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

	Walls.Add(MakePart(TEXT("WallPosX"), CubeMesh.Object, true));
	Walls.Add(MakePart(TEXT("WallNegX"), CubeMesh.Object, true));
	Walls.Add(MakePart(TEXT("WallPosY"), CubeMesh.Object, true));
	Walls.Add(MakePart(TEXT("WallNegY"), CubeMesh.Object, true));
	Ceiling = MakePart(TEXT("Ceiling"), CubeMesh.Object, true);

	RoomLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RoomLight"));
	RoomLight->SetupAttachment(GetRootComponent());
	RoomLight->SetMobility(EComponentMobility::Movable);
	RoomLight->IntensityUnits = ELightUnits::Candelas;
	RoomLight->Intensity = 300.f;
	RoomLight->AttenuationRadius = 4000.f;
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

	// Walls overlap at the corners and run from below the floor top to above the ceiling, so
	// there are no gaps along any edge.
	const float S = RoomSize * 0.5f;
	const float T = WallThickness;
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
	BuildMilestone3Props(Params);
	BuildMilestone4Props(Params);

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

void AEgTestRoom::TrackSpawned(AActor* Actor)
{
	if (Actor)
	{
#if WITH_EDITOR
		Actor->SetFolderPath(TEXT("TestRoom"));
#endif
		SpawnedActors.Add(Actor);
	}
}

void AEgTestRoom::BuildMilestone3Props(const FActorSpawnParameters& Params)
{
	using namespace EgTestRoomLayout;

	UWorld* World = GetWorld();
	const FTransform RoomTransform = GetActorTransform();
	const float S = RoomSize * 0.5f;
	const float FrontX = GetLedgeFrontX();

	// ---- Gravity pads: two on every edge of the room, one on each side ----------------------
	// Off (Daniel, 2026-12-08): gravity only changes through doorways. The pads also changed the
	// gravity of crates dragged or sliding across them, which looked like gravity changing by
	// itself. The class (AEgGravityPad) is kept; flip this to bring them back for a test.
	constexpr bool bBuildGravityPads = false;
	// Walking (or sliding a crate) from one surface into the next touches the next surface's
	// pad, and that surface becomes your floor. Each face's pads share a colour.

	struct FFace
	{
		FVector Normal;      // pointing into the room
		FLinearColor Color;
	};
	const FFace Faces[6] = {
		{ FVector(0, 0, 1),  FLinearColor(1.0f, 0.45f, 0.1f) },  // floor: orange
		{ FVector(0, 0, -1), FLinearColor(0.2f, 0.5f, 1.0f) },   // ceiling: blue
		{ FVector(-1, 0, 0), FLinearColor(0.2f, 0.8f, 0.3f) },   // +X wall (behind the ledge): green
		{ FVector(1, 0, 0),  FLinearColor(0.8f, 0.2f, 0.7f) },   // -X wall: pink
		{ FVector(0, -1, 0), FLinearColor(0.9f, 0.8f, 0.1f) },   // +Y wall: yellow
		{ FVector(0, 1, 0),  FLinearColor(0.1f, 0.8f, 0.8f) },   // -Y wall: teal
	};

	const FVector Centre(0.f, 0.f, RoomHeight * 0.5f);
	const FVector Half(S, S, RoomHeight * 0.5f);
	auto FaceOffset = [&Half](const FVector& Normal)
	{
		return Normal * FMath::Abs(FVector::DotProduct(Normal, Half));
	};

	// The ledge fills the bottom of the +X side; pads there would be buried in it.
	const FBox LedgeBox(FVector(FrontX - 5.f, -S - 5.f, -5.f), FVector(S + 5.f, S + 5.f, LedgeHeight + 5.f));

	for (int32 A = 0; bBuildGravityPads && A < 6; ++A)
	{
		for (int32 B = A + 1; B < 6; ++B)
		{
			const FVector NA = Faces[A].Normal;
			const FVector NB = Faces[B].Normal;
			if (FMath::Abs(FVector::DotProduct(NA, NB)) > 0.5f)
			{
				continue; // opposite faces share no edge
			}

			const FVector Along = FVector::CrossProduct(NA, NB);
			const FVector EdgeMiddle = Centre - FaceOffset(NA) - FaceOffset(NB);
			const float EdgeHalfLength = FMath::Abs(FVector::DotProduct(Along, Half));
			const float Shift = FMath::Min(PadLength * 0.5f + PadGapFromCentre, FMath::Max(EdgeHalfLength - PadLength * 0.5f, 0.f));

			// Pad on face F, next to the edge it shares with face G, shifted Sign along the edge.
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector NF = Side == 0 ? NA : NB;
				const FVector NG = Side == 0 ? NB : NA;
				const FLinearColor Color = Side == 0 ? Faces[A].Color : Faces[B].Color;
				const float Sign = Side == 0 ? 1.f : -1.f;

				const FVector LocalCentre = EdgeMiddle + NG * (PadDepth * 0.5f) + Along * (Shift * Sign);
				const AEgGravityPad* PadDefaults = GetDefault<AEgGravityPad>();
				const FVector Extent = Along.GetAbs() * (PadLength * 0.5f) + NG.GetAbs() * (PadDepth * 0.5f) + NF.GetAbs() * PadDefaults->Reach;
				if (LedgeBox.Intersect(FBox(LocalCentre - Extent, LocalCentre + Extent)))
				{
					continue;
				}

				const FQuat LocalRotation = FRotationMatrix::MakeFromXZ(Along, NF).ToQuat();
				const FTransform PadTransform(RoomTransform.TransformRotation(LocalRotation), RoomTransform.TransformPosition(LocalCentre));
				AEgGravityPad* Pad = World->SpawnActorDeferred<AEgGravityPad>(AEgGravityPad::StaticClass(), PadTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				if (Pad)
				{
					Pad->Size = FVector2D(PadLength, PadDepth);
					Pad->Color = Color;
					Pad->FinishSpawning(PadTransform);
					TrackSpawned(Pad);
				}
			}
		}
	}

	// ---- A crate resting on the -Y wall, falling into it ------------------------------------
	// Pull it off the wall by a handle and it falls back sideways. Stand on the wall and it is
	// an ordinary crate on your floor.
	{
		const float HalfSize = GetDefault<AEgCrate>()->Size * 0.5f;
		const FVector LocalCentre(WallCrateLocation.X, -S + HalfSize + 1.f, WallCrateLocation.Z);
		const FVector LocalDown(0.f, -1.f, 0.f);
		const FQuat LocalRotation = FRotationMatrix::MakeFromZX(-LocalDown, FVector(1.f, 0.f, 0.f)).ToQuat();
		const FTransform CrateTransform(RoomTransform.TransformRotation(LocalRotation), RoomTransform.TransformPosition(LocalCentre));
		AEgCrate* Crate = World->SpawnActorDeferred<AEgCrate>(AEgCrate::StaticClass(), CrateTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Crate)
		{
			if (UEgGravityComponent* CrateGravity = Crate->GetGravityComponent())
			{
				CrateGravity->Direction = RoomTransform.TransformVectorNoScale(LocalDown);
			}
			Crate->FinishSpawning(CrateTransform);
			TrackSpawned(Crate);
		}
	}

	// ---- A rope hanging from a ring on the ceiling ------------------------------------------
	// It keeps normal gravity: climb it to the ceiling, then stand up there and it hangs "up".
	{
		const FVector RingLocal(CeilingRingXY.X, CeilingRingXY.Y, RoomHeight - 12.f);
		AEgAnchor* Ring = World->SpawnActor<AEgAnchor>(RoomTransform.TransformPosition(RingLocal), GetActorRotation(), Params);
		TrackSpawned(Ring);

		const FTransform RopeTransform(GetActorRotation(), RoomTransform.TransformPosition(RingLocal));
		AEgRope* Rope = World->SpawnActorDeferred<AEgRope>(AEgRope::StaticClass(), RopeTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Rope)
		{
			const float Drop = RingLocal.Z - CeilingRopeClearance;
			Rope->Length = Drop;
			Rope->TieStartTo = Ring;
			Rope->FreeEndLocation = FVector(0.f, 0.f, -Drop) * RoomTransform.GetScale3D().Reciprocal();
			Rope->FinishSpawning(RopeTransform);
			TrackSpawned(Rope);
		}
	}
}

void AEgTestRoom::BuildMilestone4Props(const FActorSpawnParameters& Params)
{
	using namespace EgTestRoomLayout;

	UWorld* World = GetWorld();
	const FTransform RoomTransform = GetActorTransform();

	// ---- The annex: a closed room with no way in but doorways ----------------------------------
	const FTransform AnnexTransform(GetActorQuat(), RoomTransform.TransformPosition(AnnexOffset));
	AEgAnnexRoom* Annex = World->SpawnActorDeferred<AEgAnnexRoom>(AEgAnnexRoom::StaticClass(), AnnexTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Annex)
	{
		Annex->RoomSize = AnnexSize;
		Annex->RoomHeight = AnnexHeight;
		Annex->FinishSpawning(AnnexTransform);
		TrackSpawned(Annex);
	}

	// A doorway end: where its bottom edge sits, which way its front faces, which way is its up
	// (the floor it stands on is under it). All in room space, or annex space with bInAnnex.
	struct FEnd
	{
		FVector Location;
		FVector Front;
		FVector Up;
		bool bInAnnex;
	};

	enum class EDoor { Closed, Open, Stuck };

	auto SpawnEnd = [&](const FEnd& End, EDoor Door) -> AEgPortal*
	{
		const FTransform& Space = End.bInAnnex ? AnnexTransform : RoomTransform;
		const FQuat LocalRotation = FRotationMatrix::MakeFromXZ(End.Front, End.Up).ToQuat();
		const FTransform PortalTransform(Space.TransformRotation(LocalRotation), Space.TransformPosition(End.Location));
		AEgPortal* Portal = World->SpawnActorDeferred<AEgPortal>(AEgPortal::StaticClass(), PortalTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Portal)
		{
			Portal->bStartsOpen = Door != EDoor::Closed;
			Portal->bStuckOpen = Door == EDoor::Stuck;
			Portal->FinishSpawning(PortalTransform);
			TrackSpawned(Portal);
		}
		return Portal;
	};

	auto SpawnDoorway = [&](const FEnd& A, const FEnd& B, EDoor Door)
	{
		AEgPortal* PortalA = SpawnEnd(A, Door);
		AEgPortal* PortalB = SpawnEnd(B, Door);
		if (PortalA && PortalB)
		{
			PortalA->LinkedPortal = PortalB;
			PortalB->LinkedPortal = PortalA;
		}
	};

	const FVector Up(0.f, 0.f, 1.f);
	const float AnnexHalf = AnnexSize * 0.5f;

	// The annex's four floor doorways stand around its middle, all facing the middle.

	// You start with no tokens. Main is stuck open (always a way in and out), Wall holds a token
	// (close it to take it), Ceiling and Shortcut are closed. Two loose tokens lie around.

	// 1. Main: main room floor by the -X wall (walk in going -X) <-> annex floor (come out going +X).
	SpawnDoorway(
		{ FVector(-700.f, -600.f, 0.f), FVector(1.f, 0.f, 0.f), Up, false },
		{ FVector(-450.f, 0.f, 0.f), FVector(1.f, 0.f, 0.f), Up, true },
		EDoor::Stuck);

	// 2. Wall: annex floor (walk in going +Y) <-> standing on the annex's +Y wall, facing +X.
	SpawnDoorway(
		{ FVector(0.f, 450.f, 0.f), FVector(0.f, -1.f, 0.f), Up, true },
		{ FVector(-200.f, AnnexHalf, 500.f), FVector(1.f, 0.f, 0.f), FVector(0.f, -1.f, 0.f), true },
		EDoor::Open);

	// 3. Ceiling: annex floor (walk in going +X) <-> hanging upside down from the annex ceiling.
	SpawnDoorway(
		{ FVector(450.f, 0.f, 0.f), FVector(-1.f, 0.f, 0.f), Up, true },
		{ FVector(-300.f, 300.f, AnnexHeight), FVector(1.f, 0.f, 0.f), FVector(0.f, 0.f, -1.f), true },
		EDoor::Closed);

	// 4. Shortcut: annex floor (walk in going -Y) <-> the main room's ledge top, facing the room.
	SpawnDoorway(
		{ FVector(0.f, -450.f, 0.f), FVector(0.f, 1.f, 0.f), Up, true },
		{ FVector(700.f, 650.f, LedgeHeight), FVector(-1.f, 0.f, 0.f), Up, false },
		EDoor::Closed);

	// Loose tokens: one in the main room, one in the annex.
	const FVector TokenLocations[] = {
		RoomTransform.TransformPosition(RoomTokenLocation),
		AnnexTransform.TransformPosition(AnnexTokenLocation) };
	for (const FVector& Location : TokenLocations)
	{
		if (AEgTokenPickup* Token = World->SpawnActor<AEgTokenPickup>(Location, GetActorRotation(), Params))
		{
			TrackSpawned(Token);
		}
	}

	// A rope tied to a floor ring near the Main doorway, lying on the floor: carry its free end
	// through the doorway into the annex (and tie it to the annex crate to haul the crate back).
	{
		const FVector RingLocal(-450.f, -850.f, 12.f);
		AEgAnchor* Ring = World->SpawnActor<AEgAnchor>(RoomTransform.TransformPosition(RingLocal), GetActorRotation(), Params);
		TrackSpawned(Ring);

		const FTransform RopeTransform(GetActorRotation(), RoomTransform.TransformPosition(RingLocal));
		AEgRope* Rope = World->SpawnActorDeferred<AEgRope>(AEgRope::StaticClass(), RopeTransform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (Rope)
		{
			const FVector Scale = RoomTransform.GetScale3D().Reciprocal();
			Rope->Length = 850.f;
			Rope->TieStartTo = Ring;
			Rope->Waypoints.Add((FVector(-450.f, -250.f, 4.f) - RingLocal) * Scale);
			Rope->FreeEndLocation = (FVector(-200.f, -250.f, 4.f) - RingLocal) * Scale;
			Rope->FinishSpawning(RopeTransform);
			TrackSpawned(Rope);
		}
	}

	// A crate in the annex to drag through the wall doorway.
	{
		const float HalfSize = GetDefault<AEgCrate>()->Size * 0.5f;
		const FVector Location = AnnexTransform.TransformPosition(AnnexCrateLocation + FVector(0.f, 0.f, HalfSize + 1.f));
		if (AEgCrate* Crate = World->SpawnActor<AEgCrate>(Location, GetActorRotation(), Params))
		{
			TrackSpawned(Crate);
		}
	}
}
