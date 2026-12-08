// The Evergarden

#include "Character/EgCharacter.h"
#include "Character/EgCharacterMovementComponent.h"
#include "Core/EgInputConfig.h"
#include "Core/EgPlayerController.h"
#include "Gravity/EgGravityComponent.h"
#include "Portal/EgPortal.h"
#include "Portal/EgPortalSubsystem.h"
#include "Tether/EgTetherSolver.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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
	// The camera manager keeps the camera out of walls instead, because it can see through doorways.
	CameraBoom->bDoCollisionTest = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	Hands = CreateDefaultSubobject<UEgHandsComponent>(TEXT("Hands"));
	Gravity = CreateDefaultSubobject<UEgGravityComponent>(TEXT("Gravity"));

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

	Input->BindAction(Config->GravityToLookedAtSurface, ETriggerEvent::Started, this, &AEgCharacter::GravityToLookedAtSurface);
	Input->BindAction(Config->GravityShareWithLookedAt, ETriggerEvent::Started, this, &AEgCharacter::GravityShareWithLookedAt);
	Input->BindAction(Config->GravityResetMine, ETriggerEvent::Started, this, &AEgCharacter::GravityResetMine);
	Input->BindAction(Config->GravityResetAll, ETriggerEvent::Started, this, &AEgCharacter::GravityResetAll);
	Input->BindAction(Config->ToggleDoorway, ETriggerEvent::Started, this, &AEgCharacter::ToggleLookedAtDoorway);
}

void AEgCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}

	// Walking only (Daniel, 2026-12-08): hanging, falling or jumping, the stick does nothing.
	// In the air, only hands and momentum move you.
	if (!GetCharacterMovement() || !GetCharacterMovement()->IsMovingOnGround())
	{
		return;
	}

	// Camera-relative, flat on our own floor (whatever way our gravity points).
	FVector Forward;
	FVector Right;
	if (const AEgPlayerController* PC = Cast<AEgPlayerController>(Controller))
	{
		PC->GetGroundAxes(Forward, Right);
	}
	else
	{
		const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
		Forward = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X);
		Right = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	}
	AddMovementInput(Forward, Axis.Y);
	AddMovementInput(Right, Axis.X);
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

void AEgCharacter::StopReachLeft()  { Hands->SetReachInput(EEgHandSide::Left, 0.f); }
void AEgCharacter::StopReachRight() { Hands->SetReachInput(EEgHandSide::Right, 0.f); }
void AEgCharacter::StopSqueezeLeft()  { Hands->SetSqueezeInput(EEgHandSide::Left, 0.f); }
void AEgCharacter::StopSqueezeRight() { Hands->SetSqueezeInput(EEgHandSide::Right, 0.f); }

// ------------------------------------------------------------------------------------------------
// Gravity test tools. Stand-ins for portals: they only call SetGravityDirection on a thing's
// own gravity, which is all a portal crossing will do.

namespace EgGravityTools
{
	/** A rope counts as looked at if the view passes this close to it (cm). */
	static constexpr float RopePickRadius = 40.f;

	static void Say(const FString& Message)
	{
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 3.f, FColor::Cyan, Message);
		}
		UE_LOG(LogTemp, Log, TEXT("%s"), *Message);
	}
}

bool AEgCharacter::TraceView(FHitResult& OutHit, FVector& OutStart, FVector& OutEnd) const
{
	const UWorld* World = GetWorld();
	if (!World || !Camera)
	{
		return false;
	}
	OutStart = Camera->GetComponentLocation();
	OutEnd = OutStart + GetControlRotation().Vector() * GravityToolRange;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EgGravityTool), /*bTraceComplex*/ false, this);
	return World->LineTraceSingleByChannel(OutHit, OutStart, OutEnd, ECC_Visibility, Params);
}

void AEgCharacter::GravityToLookedAtSurface()
{
	FHitResult Hit;
	FVector Start;
	FVector End;
	if (!Gravity || !TraceView(Hit, Start, End))
	{
		EgGravityTools::Say(TEXT("Gravity: no surface in view"));
		return;
	}
	Gravity->SetGravityDirection(-Hit.ImpactNormal);
	EgGravityTools::Say(FString::Printf(TEXT("Gravity: my down is now into %s"), *GetNameSafe(Hit.GetActor())));
}

void AEgCharacter::GravityShareWithLookedAt()
{
	if (!Gravity)
	{
		return;
	}

	FHitResult Hit;
	FVector Start;
	FVector End;
	const bool bHit = TraceView(Hit, Start, End);
	if (bHit)
	{
		End = Hit.ImpactPoint;
	}

	// Ropes have no collision, so look for the one the view passes closest to (before any wall).
	UEgGravityComponent* Target = nullptr;
	float BestDist = EgGravityTools::RopePickRadius;
	if (const UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		for (const TPair<int32, FEgRopeState>& Pair : Solver->GetRopes())
		{
			const TArray<FEgRopeParticle>& P = Pair.Value.Particles;
			UEgGravityComponent* RopeGravity = UEgGravityComponent::FindOn(Pair.Value.Owner.Get());
			if (!RopeGravity)
			{
				continue;
			}
			for (int32 I = 0; I + 1 < P.Num(); ++I)
			{
				FVector OnView;
				FVector OnRope;
				FMath::SegmentDistToSegmentSafe(Start, End, P[I].Position, P[I + 1].Position, OnView, OnRope);
				const float Dist = FVector::Dist(OnView, OnRope);
				if (Dist < BestDist)
				{
					BestDist = Dist;
					Target = RopeGravity;
				}
			}
		}
	}

	if (!Target && bHit)
	{
		Target = UEgGravityComponent::FindOn(Hit.GetActor());
	}

	if (!Target || Target == Gravity)
	{
		EgGravityTools::Say(TEXT("Gravity: nothing with its own gravity in view"));
		return;
	}
	Target->SetGravityDirection(Gravity->GetGravityDirection());
	EgGravityTools::Say(FString::Printf(TEXT("Gravity: %s now falls my way"), *GetNameSafe(Target->GetOwner())));
}

void AEgCharacter::GravityResetMine()
{
	if (Gravity)
	{
		Gravity->SetGravityDirection(UEgGravityComponent::GetWorldGravity(this));
		EgGravityTools::Say(TEXT("Gravity: my down is back to normal"));
	}
}

void AEgCharacter::GravityResetAll()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector Down = UEgGravityComponent::GetWorldGravity(this);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UEgGravityComponent* ThingGravity = UEgGravityComponent::FindOn(*It))
		{
			ThingGravity->SetGravityDirection(Down);
		}
	}
	EgGravityTools::Say(TEXT("Gravity: everything's down is back to normal"));
}

// ------------------------------------------------------------------------------------------------
// Doorways

void AEgCharacter::CrossPortal(const FTransform& T)
{
	const FQuat R = T.GetRotation();

	// Hands first: free hands turn with the body, rope hands let go (ropes don't cross yet).
	if (Hands)
	{
		Hands->OnOwnerCrossedPortal(R);
	}

	// The camera's lag remembers where it was: carry that memory through too, so the camera
	// glides on from where it is instead of sweeping across the world.
	if (CameraBoom)
	{
		CameraBoom->PreviousDesiredLoc = T.TransformPosition(CameraBoom->PreviousDesiredLoc);
		CameraBoom->PreviousArmOrigin = T.TransformPosition(CameraBoom->PreviousArmOrigin);
		CameraBoom->PreviousDesiredRot = (R * CameraBoom->PreviousDesiredRot.Quaternion()).Rotator();
	}

	SetActorLocationAndRotation(T.TransformPosition(GetActorLocation()), R * GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);

	// Your own down turns with you, so the floor you walk onto is still your floor.
	if (Gravity)
	{
		Gravity->RotateGravity(R);
	}

	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->Velocity = R.RotateVector(Movement->Velocity);
		Movement->OnTeleported();
	}

	if (AEgPlayerController* PC = Cast<AEgPlayerController>(GetController()))
	{
		PC->ApplyPortalRotation(R);
	}
}

void AEgCharacter::ToggleLookedAtDoorway()
{
	FHitResult Hit;
	FVector Start;
	FVector End;
	const bool bHit = TraceView(Hit, Start, End);
	if (bHit)
	{
		End = Hit.ImpactPoint;
	}

	// Looking at the frame or the closed panel, or through the open opening.
	AEgPortal* Portal = bHit ? Cast<AEgPortal>(Hit.GetActor()) : nullptr;
	if (!Portal)
	{
		if (UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this))
		{
			Portal = Portals->FindPortalCrossed(Start, End);
		}
	}
	if (!Portal)
	{
		EgGravityTools::Say(TEXT("Doorway: no doorway in view"));
		return;
	}
	Portal->ToggleDoor();
}
