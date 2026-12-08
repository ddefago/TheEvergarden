// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "EgPortal.generated.h"

class APlayerController;
class UEgHandleComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneCaptureComponent2D;
class UStaticMeshComponent;
class UTextureRenderTarget2D;

/**
 * One end of a doorway. Two portals linked to each other make a doorway: walk into the front of
 * one and you come out of the front of the other, wherever it is and whichever way it faces.
 *
 * Everything that crosses goes through one transform T (GetTransformToPartner): it changes
 * location AND orientation. Gravity belongs to the thing that crosses, so its own down turns
 * with it. Step through a doorway on the floor and out of one standing on a wall, and the wall
 * is your floor now.
 *
 * Layout, in the actor's local space: the opening is in the YZ plane at X = 0, its bottom edge
 * on the actor's origin. +X (the arrow) is the front: you walk in against it. The back of a
 * portal is just the back of a door frame; walking through from behind does nothing.
 *
 * Rendering: a scene capture looks out of the partner from where your camera would be, and the
 * opening shows that picture (screen-space). Nothing to set up: the material is built in code
 * when playing in the editor. Set Surface Material to use your own instead (one texture
 * parameter named PortalTexture, sampled with screen-position UVs, unlit).
 *
 * Doorway tokens (see UEgPortalSubsystem): a doorway is closed (a panel fills it), open and
 * holding a token (gold ball on the lintel: close it to take the token), or stuck open (no
 * ball; it can never close). Opening a closed doorway costs a token. Both ends of a doorway
 * open and close together. Squeeze the knob on the frame (hold it with R1/L1, squeeze fully with R2/L2) to open
 * or close it. A doorway that something runs through (a hand holding something on the other
 * side, a body half-way through) refuses to close.
 */
UCLASS()
class THEEVERGARDEN_API AEgPortal : public AActor
{
	GENERATED_BODY()

public:
	AEgPortal();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	/** The other end of this doorway. Setting it here links the other end back to this one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal")
	TObjectPtr<AEgPortal> LinkedPortal;

	/** Opening width (cm). Both ends of a doorway should match. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", meta = (ClampMin = "50.0"))
	float Width = 200.f;

	/** Opening height (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", meta = (ClampMin = "50.0"))
	float Height = 260.f;

	/** Door frame post and lintel thickness (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", meta = (ClampMin = "1.0"))
	float FrameThickness = 20.f;

	/** Door frame depth, front to back (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", meta = (ClampMin = "1.0"))
	float FrameDepth = 30.f;

	/**
	 * Open when play starts, holding a token (close it to take the token). The doorway's two
	 * ends should agree; if they don't, the one that starts play first decides.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal")
	bool bStartsOpen = true;

	/** Always open, holds no token, can never be closed. Set on either end. Overrides Starts Open. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal")
	bool bStuckOpen = false;

	/** Stop rendering the view through the doorway past this distance from the camera (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", meta = (ClampMin = "500.0"))
	float MaxRenderDistance = 8000.f;

	/** Optional: your own surface material (texture parameter "PortalTexture", screen-position UVs, unlit). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", AdvancedDisplay)
	TObjectPtr<UMaterialInterface> SurfaceMaterial;

	/**
	 * What the doorway's camera records. Scene Color HDR lets the main camera's exposure and
	 * tone curve apply once, which should match best. If the view through looks brighter or
	 * darker than the room, try Final Color (LDR) or Final Color (HDR).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Portal", AdvancedDisplay)
	TEnumAsByte<ESceneCaptureSource> CaptureSource = SCS_SceneColorHDR;

	// ---- Geometry ----------------------------------------------------------------------------

	/** The linked portal, if the link goes both ways. */
	AEgPortal* GetPartner() const;

	/** Actor transform without scale: the portal's frame of reference. */
	FTransform GetPortalTransform() const;

	/** Front direction (unit, world). */
	FVector GetFront() const;

	/** Carries anything from this portal's side to the partner's side (location and orientation). */
	FTransform GetTransformToPartner() const;

	/** Distance in front of the opening's plane (negative behind it). */
	float GetSignedDistance(const FVector& WorldPoint) const;

	/** Is the point, projected onto the opening's plane, inside the opening (grown by Margin)? */
	bool IsWithinOpening(const FVector& WorldPoint, float Margin = 0.f) const;

	/**
	 * Does moving from From to To pass through the opening, front to back? OutHit is where it
	 * crosses the plane.
	 */
	bool CrossesFrontToBack(const FVector& From, const FVector& To, FVector* OutHit = nullptr) const;

	// ---- Door --------------------------------------------------------------------------------

	bool IsOpen() const { return bOpen; }

	/** Can never close (either end says so). */
	bool IsStuckOpen() const;

	/** Open and linked: things can go through. */
	bool CanPass() const { return bOpen && GetPartner() != nullptr; }

	/**
	 * Open or close this doorway (both ends), paying or returning a token.
	 * Returns false, and says why on screen, if it can't.
	 */
	UFUNCTION(BlueprintCallable, Category = "Evergarden|Portal")
	bool ToggleDoor();

	/** Set both ends' state with no token bookkeeping (used by the token keeper). */
	void SetOpenState(bool bNewOpen);

	UEgHandleComponent* GetKnob() const { return Knob; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ApplyDoorVisuals();
	void UpdateView();
	float GetEffectiveHorizontalFOV(const struct FMinimalViewInfo& View, const APlayerController* PC) const;
	void EnsureRenderTarget();
	UMaterialInterface* GetOrBuildSurfaceMaterial();
	void HandleKnobSqueezed(UEgHandleComponent* Handle);

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> LeftPost;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> RightPost;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Lintel;

	/** Shows the view through the doorway. A shallow box behind the opening, so the camera's near plane never cuts it away. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Surface;

	/** Fills the opening while the doorway is closed. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> DoorPanel;

	/** The token sitting in the lintel of an open doorway. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> TokenMesh;

	/** Hold and squeeze to open or close the doorway. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UEgHandleComponent> Knob;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> KnobMesh;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<USceneCaptureComponent2D> Capture;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> RenderTarget;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SurfaceInstance;

	bool bOpen = true;
};
