// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "EgPlayerCameraManager.generated.h"

/**
 * The camera, crossing doorways on its own.
 *
 * The over-the-shoulder camera trails the body. When the body steps through a doorway, the
 * camera is still behind it, on the near side; it goes through only when the line from the body
 * to the camera does. So the view never jumps: for a moment you see your body through the
 * doorway, then the camera follows it in.
 *
 * This also replaces the spring arm's own wall probe (switched off on the character), because
 * that one can't see through doorways.
 */
UCLASS()
class THEEVERGARDEN_API AEgPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	/** Radius of the probe that keeps the camera out of walls (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Camera", meta = (ClampMin = "1.0"))
	float CameraProbeRadius = 12.f;

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
};
