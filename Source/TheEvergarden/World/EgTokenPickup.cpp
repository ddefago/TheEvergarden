// The Evergarden

#include "World/EgTokenPickup.h"
#include "Character/EgCharacter.h"
#include "Portal/EgPortalSubsystem.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AEgTokenPickup::AEgTokenPickup()
{
	PrimaryActorTick.bCanEverTick = true;

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	SetRootComponent(Trigger);
	Trigger->InitSphereRadius(PickupRadius);
	Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger->SetCollisionObjectType(ECC_WorldDynamic);
	Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Trigger);
	Mesh->SetStaticMesh(SphereMesh.Object);
	if (ShapeMaterial.Succeeded())
	{
		Mesh->SetMaterial(0, ShapeMaterial.Object);
	}
	Mesh->SetRelativeScale3D(FVector(0.2f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCanEverAffectNavigation(false);
}

void AEgTokenPickup::BeginPlay()
{
	Super::BeginPlay();

	Trigger->SetSphereRadius(PickupRadius);
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AEgTokenPickup::HandleOverlap);

	if (UMaterialInstanceDynamic* Material = Mesh->CreateDynamicMaterialInstance(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.75f, 0.15f)); // same gold as a doorway's token
	}
}

void AEgTokenPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Bob and turn (the mesh only; the trigger stays put).
	Age += DeltaSeconds;
	Mesh->SetRelativeLocationAndRotation(FVector(0.f, 0.f, 8.f * FMath::Sin(Age * 2.f)), FRotator(0.f, Age * 60.f, 0.f));
}

void AEgTokenPickup::HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (bTaken || !Cast<AEgCharacter>(OtherActor))
	{
		return;
	}
	if (UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this))
	{
		bTaken = true;
		Portals->AddTokenToHand();
		Destroy();
	}
}
