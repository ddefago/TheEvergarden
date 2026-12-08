// The Evergarden

#include "Portal/EgPortalGhost.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"

AEgPortalGhost::AEgPortalGhost()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	SetActorEnableCollision(false);
}

void AEgPortalGhost::SyncFrom(const AActor* Source, const FTransform& Through)
{
	if (!Source)
	{
		return;
	}

	TArray<UStaticMeshComponent*> SourceParts;
	Source->GetComponents<UStaticMeshComponent>(SourceParts);
	SourceParts.RemoveAll([](const UStaticMeshComponent* Part)
	{
		return !Part || Part->IsA<UInstancedStaticMeshComponent>() || !Part->IsVisible() || !Part->GetStaticMesh();
	});

	// One copy per source part, made on first use.
	while (Parts.Num() < SourceParts.Num())
	{
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Part->SetupAttachment(GetRootComponent());
		Part->SetUsingAbsoluteLocation(true);
		Part->SetUsingAbsoluteRotation(true);
		Part->SetUsingAbsoluteScale(true);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->RegisterComponent();
		Parts.Add(Part);
	}

	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		UStaticMeshComponent* Part = Parts[I];
		if (!Part)
		{
			continue;
		}
		if (!SourceParts.IsValidIndex(I))
		{
			Part->SetVisibility(false);
			continue;
		}

		const UStaticMeshComponent* From = SourceParts[I];
		if (Part->GetStaticMesh() != From->GetStaticMesh())
		{
			Part->SetStaticMesh(From->GetStaticMesh());
		}
		for (int32 M = 0; M < From->GetNumMaterials(); ++M)
		{
			if (Part->GetMaterial(M) != From->GetMaterial(M))
			{
				Part->SetMaterial(M, From->GetMaterial(M));
			}
		}
		Part->SetVisibility(true);
		Part->SetWorldTransform(From->GetComponentTransform() * Through, false, nullptr, ETeleportType::TeleportPhysics);
	}
}
