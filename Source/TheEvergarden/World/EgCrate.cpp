// The Evergarden

#include "World/EgCrate.h"
#include "Tether/EgHandleComponent.h"
#include "Gravity/EgGravityComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace EgCrateLayout
{
	// Side directions for the four handles, in the crate's local space.
	static const FVector Sides[4] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0) };
	static const TCHAR* HandleNames[4] = { TEXT("HandleFront"), TEXT("HandleBack"), TEXT("HandleRight"), TEXT("HandleLeft") };
	static const TCHAR* KnobNames[4] = { TEXT("KnobFront"), TEXT("KnobBack"), TEXT("KnobRight"), TEXT("KnobLeft") };
}

AEgCrate::AEgCrate()
{
	PrimaryActorTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	SetRootComponent(Mesh);
	Mesh->SetStaticMesh(CubeMesh.Object);
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	Mesh->SetSimulatePhysics(true);
	Mesh->SetLinearDamping(0.2f);
	Mesh->SetAngularDamping(2.f);
	// Fast pulls from a rope or hand must not carry the crate through a wall.
	Mesh->BodyInstance.bUseCCD = true;
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetGenerateOverlapEvents(true); // so gravity pads notice it

	Gravity = CreateDefaultSubobject<UEgGravityComponent>(TEXT("Gravity"));

	for (int32 I = 0; I < 4; ++I)
	{
		UEgHandleComponent* Handle = CreateDefaultSubobject<UEgHandleComponent>(EgCrateLayout::HandleNames[I]);
		Handle->SetupAttachment(Mesh);
		Handles.Add(Handle);

		UStaticMeshComponent* Knob = CreateDefaultSubobject<UStaticMeshComponent>(EgCrateLayout::KnobNames[I]);
		Knob->SetupAttachment(Handle);
		Knob->SetStaticMesh(SphereMesh.Object);
		Knob->SetUsingAbsoluteScale(true);
		Knob->SetRelativeScale3D(FVector(0.1f));
		Knob->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Knob->SetGenerateOverlapEvents(false);
		Knob->SetCanEverAffectNavigation(false);
		Knobs.Add(Knob);
	}
}

void AEgCrate::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// The engine cube is 100 cm and centred, so the mesh's local units are "percent of Size".
	const float Scale = Size / 100.f;
	Mesh->SetRelativeScale3D(FVector(Scale));
	Mesh->SetMassOverrideInKg(NAME_None, MassKg, true);

	// Handles are children of the scaled mesh, so their offsets are given in unscaled units.
	const float LocalOut = 50.f + HandleOut / Scale;
	const float LocalZ = (HandleHeight - 0.5f) * 100.f;
	for (int32 I = 0; I < Handles.Num(); ++I)
	{
		if (Handles[I])
		{
			Handles[I]->SetRelativeLocation(EgCrateLayout::Sides[I] * LocalOut + FVector(0.f, 0.f, LocalZ));
		}
	}
}

UEgHandleComponent* AEgCrate::FindNearestHandle(const FVector& WorldPoint) const
{
	UEgHandleComponent* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (UEgHandleComponent* Handle : Handles)
	{
		if (Handle)
		{
			const float DistSq = FVector::DistSquared(Handle->GetGripLocation(), WorldPoint);
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				Best = Handle;
			}
		}
	}
	return Best;
}
