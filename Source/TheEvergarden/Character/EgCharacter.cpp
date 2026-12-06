// The Evergarden

#include "Character/EgCharacter.h"
#include "Character/EgCharacterMovementComponent.h"
#include "Core/EgInputConfig.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "UObject/ConstructorHelpers.h"

AEgCharacter::AEgCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UEgCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = false;

	GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);

	// The body turns toward where it walks; the camera is free.
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	// Over-the-shoulder camera.
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetRootComponent());
	CameraBoom->TargetArmLength = 260.f;
	CameraBoom->SocketOffset = FVector(0.f, 55.f, 55.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 12.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	Hands = CreateDefaultSubobject<UEgHandsComponent>(TEXT("Hands"));

	// Grey-box body: engine basic shapes, no collision (the capsule collides).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	auto MakeShape = [this](const TCHAR* Name, UStaticMesh* ShapeMesh, const FVector& Location, const FVector& Scale)
	{
		UStaticMeshComponent* Shape = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Shape->SetupAttachment(GetRootComponent());
		Shape->SetStaticMesh(ShapeMesh);
		Shape->SetRelativeLocation(Location);
		Shape->SetRelativeScale3D(Scale);
		Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Shape->SetGenerateOverlapEvents(false);
		Shape->SetCanEverAffectNavigation(false);
		return Shape;
	};

	// Basic shapes are 100 cm across: the cylinder becomes 60 cm wide and 170 cm tall.
	BodyMesh = MakeShape(TEXT("BodyMesh"), CylinderMesh.Object, FVector(0.f, 0.f, -5.f), FVector(0.6f, 0.6f, 1.7f));
	NoseMesh = MakeShape(TEXT("NoseMesh"), CubeMesh.Object, FVector(30.f, 0.f, 50.f), FVector(0.15f, 0.15f, 0.15f));

	// Hands are positioned in world space by UEgHandsComponent every frame.
	LeftHandMesh = MakeShape(TEXT("LeftHandMesh"), SphereMesh.Object, FVector::ZeroVector, FVector(0.12f));
	RightHandMesh = MakeShape(TEXT("RightHandMesh"), SphereMesh.Object, FVector::ZeroVector, FVector(0.12f));
	LeftHandMesh->SetUsingAbsoluteLocation(true);
	RightHandMesh->SetUsingAbsoluteLocation(true);
	Hands->LeftHandVisual = LeftHandMesh;
	Hands->RightHandVisual = RightHandMesh;
}

UEgInputConfig* AEgCharacter::GetInputConfig()
{
	if (!InputConfig)
	{
		InputConfig = UEgInputConfig::Create(this);
	}
	return InputConfig;
}

void AEgCharacter::PawnClientRestart()
{
	Super::PawnClientRestart();

	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(GetInputConfig()->Mapping, 0);
		}
	}
}

void AEgCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogTemp, Error, TEXT("AEgCharacter needs Enhanced Input. Check Project Settings > Input > Default Input Component Class."));
		return;
	}

	const UEgInputConfig* Config = GetInputConfig();

	Input->BindAction(Config->Move, ETriggerEvent::Triggered, this, &AEgCharacter::Move);
	Input->BindAction(Config->Look, ETriggerEvent::Triggered, this, &AEgCharacter::Look);
	Input->BindAction(Config->Jump, ETriggerEvent::Started, this, &ACharacter::Jump);
	Input->BindAction(Config->Jump, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

	// Hands get their value every frame it is held, and zero when released.
	Input->BindAction(Config->ReachLeft, ETriggerEvent::Triggered, this, &AEgCharacter::ReachLeft);
	Input->BindAction(Config->ReachLeft, ETriggerEvent::Completed, this, &AEgCharacter::StopReachLeft);
	Input->BindAction(Config->ReachRight, ETriggerEvent::Triggered, this, &AEgCharacter::ReachRight);
	Input->BindAction(Config->ReachRight, ETriggerEvent::Completed, this, &AEgCharacter::StopReachRight);
	Input->BindAction(Config->SqueezeLeft, ETriggerEvent::Triggered, this, &AEgCharacter::SqueezeLeft);
	Input->BindAction(Config->SqueezeLeft, ETriggerEvent::Completed, this, &AEgCharacter::StopSqueezeLeft);
	Input->BindAction(Config->SqueezeRight, ETriggerEvent::Triggered, this, &AEgCharacter::SqueezeRight);
	Input->BindAction(Config->SqueezeRight, ETriggerEvent::Completed, this, &AEgCharacter::StopSqueezeRight);
	Input->BindAction(Config->Tie, ETriggerEvent::Started, this, &AEgCharacter::TieOrUntie);
}

void AEgCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}

	// Camera-relative, flattened onto the ground. Milestone 2 makes this gravity-relative.
	const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void AEgCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertLookY ? -Axis.Y : Axis.Y);
}

void AEgCharacter::ReachLeft(const FInputActionValue& Value)  { Hands->SetReachInput(EEgHandSide::Left, Value.Get<bool>() ? 1.f : 0.f); }
void AEgCharacter::ReachRight(const FInputActionValue& Value) { Hands->SetReachInput(EEgHandSide::Right, Value.Get<bool>() ? 1.f : 0.f); }
void AEgCharacter::SqueezeLeft(const FInputActionValue& Value)  { Hands->SetSqueezeInput(EEgHandSide::Left, Value.Get<float>()); }
void AEgCharacter::SqueezeRight(const FInputActionValue& Value) { Hands->SetSqueezeInput(EEgHandSide::Right, Value.Get<float>()); }

void AEgCharacter::TieOrUntie() { Hands->TieOrUntie(); }

void AEgCharacter::StopReachLeft()  { Hands->SetReachInput(EEgHandSide::Left, 0.f); }
void AEgCharacter::StopReachRight() { Hands->SetReachInput(EEgHandSide::Right, 0.f); }
void AEgCharacter::StopSqueezeLeft()  { Hands->SetSqueezeInput(EEgHandSide::Left, 0.f); }
void AEgCharacter::StopSqueezeRight() { Hands->SetSqueezeInput(EEgHandSide::Right, 0.f); }
