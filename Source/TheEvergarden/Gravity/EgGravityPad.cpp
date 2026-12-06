// The Evergarden

#include "Gravity/EgGravityPad.h"
#include "Gravity/EgGravityComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AEgGravityPad::AEgGravityPad()
{
	PrimaryActorTick.bCanEverTick = false;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	Trigger->SetupAttachment(GetRootComponent());
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	// Rope particles sweep against world/physics object types and would bump into a
	// WorldDynamic box. Typed as a pawn it is invisible to them and still overlaps everything.
	Trigger->SetCollisionObjectType(ECC_Pawn);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	Panel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Panel"));
	Panel->SetupAttachment(GetRootComponent());
	Panel->SetStaticMesh(CubeMesh.Object);
	if (ShapeMaterial.Succeeded())
	{
		Panel->SetMaterial(0, ShapeMaterial.Object);
	}
	Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Panel->SetGenerateOverlapEvents(false);
	Panel->SetCanEverAffectNavigation(false);
	Panel->SetCastShadow(false);
}

void AEgGravityPad::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// A thin slab just proud of the surface (the engine cube is 100 cm and centred).
	constexpr float Thickness = 2.f;
	Panel->SetRelativeLocation(FVector(0.f, 0.f, Thickness * 0.5f));
	Panel->SetRelativeScale3D(FVector(Size.X / 100.f, Size.Y / 100.f, Thickness / 100.f));
	if (UMaterialInstanceDynamic* Material = Panel->CreateDynamicMaterialInstance(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}

	Trigger->SetRelativeLocation(FVector(0.f, 0.f, Reach * 0.5f));
	Trigger->SetBoxExtent(FVector(Size.X * 0.5f, Size.Y * 0.5f, Reach * 0.5f));
}

void AEgGravityPad::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AEgGravityPad::OnPadBeginOverlap);
}

void AEgGravityPad::OnPadBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	UEgGravityComponent* Gravity = UEgGravityComponent::FindOn(OtherActor);
	if (!Gravity)
	{
		return;
	}

	const bool bIsCharacter = OtherActor->IsA<APawn>();
	if ((bIsCharacter && !bAffectsCharacters) || (!bIsCharacter && !bAffectsProps))
	{
		return;
	}

	Gravity->SetGravityDirection(GetPadDown());
}
