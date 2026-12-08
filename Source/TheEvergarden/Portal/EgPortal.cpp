// The Evergarden

#include "Portal/EgPortal.h"
#include "Engine/LocalPlayer.h"
#include "Portal/EgPortalSubsystem.h"
#include "Tether/EgHandleComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "Materials/Material.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#endif

namespace EgPortalLayout
{
	/** How deep the view surface reaches behind the opening (cm). More than the camera's near plane. */
	static constexpr float SurfaceDepth = 50.f;

	/** The view surface overlaps the frame by this much, so no seam shows at the edges (cm). */
	static constexpr float SurfaceOverlap = 3.f;

	static constexpr float PanelThickness = 8.f;
	static constexpr float KnobHeight = 110.f;
	static constexpr float KnobOut = 12.f;

	static const FName PortalTextureParam(TEXT("PortalTexture"));
	static const FName ColorParam(TEXT("Color"));
}

AEgPortal::AEgPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the camera has moved this frame (cameras update before PostUpdateWork), so the
	// view through the doorway is rendered from this frame's camera, not last frame's.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ShapeMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto MakeMesh = [this](const TCHAR* Name, UStaticMesh* Mesh, bool bCollide) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Root);
		Part->SetStaticMesh(Mesh);
		Part->SetCanEverAffectNavigation(false);
		Part->SetGenerateOverlapEvents(false);
		if (!bCollide)
		{
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return Part;
	};

	LeftPost = MakeMesh(TEXT("LeftPost"), CubeMesh.Object, true);
	RightPost = MakeMesh(TEXT("RightPost"), CubeMesh.Object, true);
	Lintel = MakeMesh(TEXT("Lintel"), CubeMesh.Object, true);

	Surface = MakeMesh(TEXT("Surface"), CubeMesh.Object, false);
	Surface->SetCastShadow(false);
	Surface->bVisibleInReflectionCaptures = false;

	DoorPanel = MakeMesh(TEXT("DoorPanel"), CubeMesh.Object, true);
	TokenMesh = MakeMesh(TEXT("TokenMesh"), SphereMesh.Object, false);
	TokenMesh->SetCastShadow(false);

	Knob = CreateDefaultSubobject<UEgHandleComponent>(TEXT("Knob"));
	Knob->SetupAttachment(Root);
	// Squeezing the knob works the door; it must never lift you onto the frame.
	Knob->bCanPressUp = false;
	KnobMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("KnobMesh"));
	KnobMesh->SetupAttachment(Knob);
	KnobMesh->SetStaticMesh(SphereMesh.Object);
	KnobMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KnobMesh->SetGenerateOverlapEvents(false);
	KnobMesh->SetCanEverAffectNavigation(false);
	KnobMesh->SetUsingAbsoluteScale(true);
	KnobMesh->SetRelativeScale3D(FVector(0.1f));

	if (ShapeMaterial.Succeeded())
	{
		for (UStaticMeshComponent* Part : { LeftPost.Get(), RightPost.Get(), Lintel.Get(), DoorPanel.Get(), TokenMesh.Get(), KnobMesh.Get() })
		{
			Part->SetMaterial(0, ShapeMaterial.Object);
		}
	}

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(Root);
	Capture->SetUsingAbsoluteLocation(true);
	Capture->SetUsingAbsoluteRotation(true);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->bEnableClipPlane = true;
}

#if WITH_EDITOR
void AEgPortal::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	// Linking one end links the other back (and unlinks whatever it was linked to before).
	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(AEgPortal, LinkedPortal))
	{
		if (LinkedPortal == this)
		{
			LinkedPortal = nullptr;
		}
		if (LinkedPortal && LinkedPortal->LinkedPortal != this)
		{
			if (AEgPortal* OldPartner = LinkedPortal->LinkedPortal)
			{
				OldPartner->Modify();
				OldPartner->LinkedPortal = nullptr;
			}
			LinkedPortal->Modify();
			LinkedPortal->LinkedPortal = this;
		}
	}
}
#endif

void AEgPortal::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	using namespace EgPortalLayout;

	// Engine basic shapes are 100 cm and centred on their origin.
	const float T = FrameThickness;
	const float PostHeight = Height + T;
	LeftPost->SetRelativeLocation(FVector(0.f, -(Width + T) * 0.5f, PostHeight * 0.5f));
	LeftPost->SetRelativeScale3D(FVector(FrameDepth, T, PostHeight) / 100.f);
	RightPost->SetRelativeLocation(FVector(0.f, (Width + T) * 0.5f, PostHeight * 0.5f));
	RightPost->SetRelativeScale3D(FVector(FrameDepth, T, PostHeight) / 100.f);
	Lintel->SetRelativeLocation(FVector(0.f, 0.f, Height + T * 0.5f));
	Lintel->SetRelativeScale3D(FVector(FrameDepth, Width + 2.f * T, T) / 100.f);

	Surface->SetRelativeLocation(FVector(-SurfaceDepth * 0.5f, 0.f, (Height + SurfaceOverlap) * 0.5f));
	Surface->SetRelativeScale3D(FVector(SurfaceDepth, Width + 2.f * SurfaceOverlap, Height + SurfaceOverlap) / 100.f);

	DoorPanel->SetRelativeLocation(FVector(0.f, 0.f, Height * 0.5f));
	DoorPanel->SetRelativeScale3D(FVector(PanelThickness, Width, Height) / 100.f);

	TokenMesh->SetRelativeLocation(FVector(FrameDepth * 0.5f + 6.f, 0.f, Height + T * 0.5f));
	TokenMesh->SetRelativeScale3D(FVector(0.16f));

	// Knob on the front of the right post, at hand height.
	Knob->SetRelativeLocation(FVector(FrameDepth * 0.5f + KnobOut, (Width + T) * 0.5f, KnobHeight));

	bOpen = bStartsOpen || bStuckOpen;
	ApplyDoorVisuals();
}

void AEgPortal::BeginPlay()
{
	Super::BeginPlay();

	if (UMaterialInterface* Material = GetOrBuildSurfaceMaterial())
	{
		SurfaceInstance = UMaterialInstanceDynamic::Create(Material, this);
		Surface->SetMaterial(0, SurfaceInstance);
	}
	EnsureRenderTarget();

	if (UMaterialInstanceDynamic* TokenMaterial = TokenMesh->CreateDynamicMaterialInstance(0))
	{
		TokenMaterial->SetVectorParameterValue(EgPortalLayout::ColorParam, FLinearColor(1.f, 0.75f, 0.15f));
	}

	if (Knob)
	{
		Knob->OnSqueezed.AddUObject(this, &AEgPortal::HandleKnobSqueezed);
	}

	if (UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this))
	{
		Portals->RegisterPortal(this);
	}
}

void AEgPortal::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Knob)
	{
		Knob->OnSqueezed.RemoveAll(this);
	}
	if (UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this))
	{
		Portals->UnregisterPortal(this);
	}
	Super::EndPlay(EndPlayReason);
}

// ------------------------------------------------------------------------------------------------
// Geometry

AEgPortal* AEgPortal::GetPartner() const
{
	AEgPortal* Partner = LinkedPortal.Get();
	return Partner && Partner != this && Partner->LinkedPortal.Get() == this ? Partner : nullptr;
}

FTransform AEgPortal::GetPortalTransform() const
{
	return FTransform(GetActorQuat(), GetActorLocation());
}

FVector AEgPortal::GetFront() const
{
	return GetActorQuat().GetForwardVector();
}

FTransform AEgPortal::GetTransformToPartner() const
{
	const AEgPortal* Partner = GetPartner();
	if (!Partner)
	{
		return FTransform::Identity;
	}
	// Into this portal's space, turn around (in through the front, out through the partner's
	// front), then out of the partner's space. (X * Y applies X first.)
	const FTransform TurnAround(FQuat(FVector::UpVector, PI));
	return GetPortalTransform().Inverse() * TurnAround * Partner->GetPortalTransform();
}

float AEgPortal::GetSignedDistance(const FVector& WorldPoint) const
{
	return FVector::DotProduct(WorldPoint - GetActorLocation(), GetFront());
}

bool AEgPortal::IsWithinOpening(const FVector& WorldPoint, float Margin) const
{
	const FVector Local = GetPortalTransform().InverseTransformPosition(WorldPoint);
	return FMath::Abs(Local.Y) <= Width * 0.5f + Margin && Local.Z >= -Margin && Local.Z <= Height + Margin;
}

bool AEgPortal::CrossesFrontToBack(const FVector& From, const FVector& To, FVector* OutHit) const
{
	const float D0 = GetSignedDistance(From);
	const float D1 = GetSignedDistance(To);
	if (D0 < 0.f || D1 >= 0.f)
	{
		return false;
	}
	const float Alpha = D0 / FMath::Max(D0 - D1, UE_SMALL_NUMBER);
	const FVector Hit = FMath::Lerp(From, To, Alpha);
	if (!IsWithinOpening(Hit))
	{
		return false;
	}
	if (OutHit)
	{
		*OutHit = Hit;
	}
	return true;
}

// ------------------------------------------------------------------------------------------------
// Door

bool AEgPortal::ToggleDoor()
{
	UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this);
	return Portals ? Portals->RequestToggle(this) : false;
}

bool AEgPortal::IsStuckOpen() const
{
	const AEgPortal* Partner = GetPartner();
	return bStuckOpen || (Partner && Partner->bStuckOpen);
}

void AEgPortal::SetOpenState(bool bNewOpen)
{
	bOpen = bNewOpen;
	ApplyDoorVisuals();
	if (AEgPortal* Partner = GetPartner())
	{
		Partner->bOpen = bNewOpen;
		Partner->ApplyDoorVisuals();
	}
}

void AEgPortal::HandleKnobSqueezed(UEgHandleComponent* Handle)
{
	ToggleDoor();
}

void AEgPortal::ApplyDoorVisuals()
{
	const bool bPassable = bOpen && GetPartner() != nullptr;
	DoorPanel->SetVisibility(!bOpen);
	DoorPanel->SetCollisionEnabled(bOpen ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	TokenMesh->SetVisibility(bOpen && !IsStuckOpen()); // a stuck doorway holds no token
	if (!bPassable)
	{
		Surface->SetVisibility(false);
	}
}

// ------------------------------------------------------------------------------------------------
// View through the doorway

UMaterialInterface* AEgPortal::GetOrBuildSurfaceMaterial()
{
	if (SurfaceMaterial)
	{
		return SurfaceMaterial;
	}

#if WITH_EDITOR
	// Built once per editor session: an unlit, two-sided material showing PortalTexture at the
	// pixel's own screen position. Two-sided because the camera can be inside the surface box.
	static TWeakObjectPtr<UMaterial> Generated;
	if (Generated.IsValid())
	{
		return Generated.Get();
	}

	UMaterial* Material = NewObject<UMaterial>(GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UMaterial::StaticClass(), TEXT("M_EgPortal")), RF_Transient);
	Material->SetShadingModel(MSM_Unlit);
	Material->TwoSided = true;

	UMaterialExpressionTextureSampleParameter2D* Sample = NewObject<UMaterialExpressionTextureSampleParameter2D>(Material);
	Sample->ParameterName = EgPortalLayout::PortalTextureParam;
	Sample->SetDefaultTexture();

	// The screen-position node isn't exported from the engine module, so it is made by class name.
	if (UClass* ScreenPositionClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.MaterialExpressionScreenPosition")))
	{
		UMaterialExpression* ScreenPosition = NewObject<UMaterialExpression>(Material, ScreenPositionClass);
		Material->GetExpressionCollection().AddExpression(ScreenPosition);
		Sample->Coordinates.Expression = ScreenPosition;
		Sample->Coordinates.OutputIndex = 0; // ViewportUV
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("EgPortal: couldn't find the ScreenPosition material node; the view through doorways will be wrong."));
	}
	Material->GetExpressionCollection().AddExpression(Sample);

	if (UMaterialEditorOnlyData* EditorData = Material->GetEditorOnlyData())
	{
		EditorData->EmissiveColor.Expression = Sample;
		EditorData->EmissiveColor.OutputIndex = 0;
	}

	Material->PreEditChange(nullptr);
	Material->PostEditChange();
	Generated = Material;
	return Material;
#else
	UE_LOG(LogTemp, Warning, TEXT("EgPortal %s has no Surface Material; outside the editor it must be set."), *GetName());
	return nullptr;
#endif
}

void AEgPortal::EnsureRenderTarget()
{
	FIntPoint Size(1280, 720);
	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		const FIntPoint ViewportSize = GEngine->GameViewport->Viewport->GetSizeXY();
		if (ViewportSize.X > 8 && ViewportSize.Y > 8)
		{
			Size = ViewportSize;
		}
	}

	if (!RenderTarget)
	{
		RenderTarget = NewObject<UTextureRenderTarget2D>(this, NAME_None, RF_Transient);
		RenderTarget->RenderTargetFormat = RTF_RGBA16f;
		RenderTarget->ClearColor = FLinearColor::Black;
		RenderTarget->bAutoGenerateMips = false;
		RenderTarget->InitAutoFormat(Size.X, Size.Y);
		RenderTarget->UpdateResourceImmediate(true);
		Capture->TextureTarget = RenderTarget;
		if (SurfaceInstance)
		{
			SurfaceInstance->SetTextureParameterValue(EgPortalLayout::PortalTextureParam, RenderTarget);
		}
	}
	else if (RenderTarget->SizeX != Size.X || RenderTarget->SizeY != Size.Y)
	{
		RenderTarget->ResizeTarget(Size.X, Size.Y);
	}
}

void AEgPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateView();
}

float AEgPortal::GetEffectiveHorizontalFOV(const FMinimalViewInfo& View, const APlayerController* PC) const
{
	// The view's FOV is horizontal for the camera's own aspect ratio (16:9 by default). Unless the
	// project keeps the horizontal FOV fixed, the engine keeps the vertical FOV instead, so in a
	// viewport of another shape the real horizontal FOV differs, and the picture through the
	// doorway would be scaled wrong (FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle).
	if (View.bConstrainAspectRatio || !RenderTarget || RenderTarget->SizeX <= 0 || RenderTarget->SizeY <= 0 || View.AspectRatio <= 0.f)
	{
		return View.FOV;
	}
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const EAspectRatioAxisConstraint Constraint = View.AspectRatioAxisConstraint.Get(
		LocalPlayer ? LocalPlayer->AspectRatioAxisConstraint.GetValue() : AspectRatio_MaintainXFOV);
	const float SizeX = RenderTarget->SizeX;
	const float SizeY = RenderTarget->SizeY;
	const bool bMaintainXFOV = (SizeX > SizeY && Constraint == AspectRatio_MajorAxisFOV) || Constraint == AspectRatio_MaintainXFOV;
	if (bMaintainXFOV)
	{
		return View.FOV;
	}
	const float HalfX = FMath::DegreesToRadians(FMath::Max(0.001f, View.FOV) * 0.5f);
	const float HalfY = FMath::Atan(FMath::Tan(HalfX) / View.AspectRatio);
	return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(HalfY) * SizeX / SizeY));
}

void AEgPortal::UpdateView()
{
	const AEgPortal* Partner = GetPartner();
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APlayerCameraManager* CameraManager = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!CanPass() || !Partner || !CameraManager)
	{
		Surface->SetVisibility(false);
		return;
	}

	const FMinimalViewInfo& View = CameraManager->GetCameraCacheView();
	const float CameraDistance = GetSignedDistance(View.Location);

	// From behind, a doorway is just a frame: you see straight through it.
	const bool bShow = CameraDistance > 0.f && FVector::Dist(View.Location, GetActorLocation()) < MaxRenderDistance;
	Surface->SetVisibility(bShow);
	if (!bShow)
	{
		return;
	}

	EnsureRenderTarget();

	// Where the camera would be if this doorway were a hole into the partner's side.
	const FTransform ToPartner = GetTransformToPartner();
	const FTransform CameraTransform(View.Rotation.Quaternion(), View.Location);
	const FTransform Virtual = CameraTransform * ToPartner;

	Capture->SetWorldLocationAndRotation(Virtual.GetLocation(), Virtual.GetRotation());
	Capture->FOVAngle = GetEffectiveHorizontalFOV(View, PC);
	Capture->CaptureSource = CaptureSource;

	// Only what is in front of the partner is "through" the doorway. The clip plane only works
	// with Project Settings > Rendering > "Support global clip plane for Planar Reflections" on.
	Capture->ClipPlaneBase = Partner->GetActorLocation();
	Capture->ClipPlaneNormal = Partner->GetFront();

	// The partner's own view surface sits right behind its opening, between the capture and
	// the view: never draw it into this picture (even if the clip plane is off).
	Capture->HideComponent(Partner->Surface.Get()); // adds it once

	// Rendered with this frame's camera, before the frame is drawn.
	Capture->CaptureSceneDeferred();
}
