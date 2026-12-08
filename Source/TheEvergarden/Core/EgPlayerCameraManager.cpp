// The Evergarden

#include "Core/EgPlayerCameraManager.h"
#include "Character/EgCharacter.h"
#include "Portal/EgPortalSubsystem.h"
#include "GameFramework/SpringArmComponent.h"

void AEgPlayerCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);

	const AEgCharacter* Character = Cast<AEgCharacter>(OutVT.Target);
	if (!Character)
	{
		return;
	}

	// The spring arm starts at the body. Follow the line from there to where the camera wants to be.
	const USpringArmComponent* Boom = Character->GetCameraBoom();
	const FVector Pivot = Boom ? Boom->GetComponentLocation() : Character->GetActorLocation();

	FVector Location = OutVT.POV.Location;
	FQuat Rotation = OutVT.POV.Rotation.Quaternion();
	if (const UEgPortalSubsystem* Portals = UEgPortalSubsystem::Get(this))
	{
		Portals->ResolveCameraView(Pivot, Location, Rotation, Character, CameraProbeRadius);
	}
	OutVT.POV.Location = Location;
	OutVT.POV.Rotation = Rotation.Rotator();
}
