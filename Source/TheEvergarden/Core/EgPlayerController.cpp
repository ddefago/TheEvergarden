// The Evergarden

#include "Core/EgPlayerController.h"
#include "Core/EgPlayerCameraManager.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Pawn.h"

AEgPlayerController::AEgPlayerController()
{
	PlayerCameraManagerClass = AEgPlayerCameraManager::StaticClass();
}

void AEgPlayerController::ApplyPortalRotation(const FQuat& Rotation)
{
	GravityBasis = (Rotation * GravityBasis).GetNormalized();
	SetControlRotation((GravityBasis * RelativeView.Quaternion()).Rotator());
	LastWrittenControlRotation = GetControlRotation();
	bHasWritten = true;
}

void AEgPlayerController::UpdateRotation(float DeltaTime)
{
	// 1. Follow the pawn's up by the smallest turn, so the view swings over with the body.
	const APawn* ControlledPawn = GetPawn();
	const FVector TargetUp = ControlledPawn ? ControlledPawn->GetActorUpVector() : FVector::UpVector;
	GravityBasis = (FQuat::FindBetweenNormals(GravityBasis.GetUpVector(), TargetUp) * GravityBasis).GetNormalized();

	// 2. Something else set the control rotation (spawn, possess, a script): take it as the new view.
	if (!bHasWritten || !GetControlRotation().Equals(LastWrittenControlRotation, 0.01f))
	{
		RelativeView = (GravityBasis.Inverse() * GetControlRotation().Quaternion()).Rotator();
		RelativeView.Roll = 0.f;
	}

	// 3. Look input works in gravity space exactly as the engine does with normal gravity
	//    (pitch limits, camera modifiers).
	FRotator DeltaRot(RotationInput);
	if (PlayerCameraManager)
	{
		PlayerCameraManager->ProcessViewRotation(DeltaTime, RelativeView, DeltaRot);
	}
	else
	{
		RelativeView += DeltaRot;
		RelativeView.Pitch = FMath::Clamp(FRotator::NormalizeAxis(RelativeView.Pitch), -89.f, 89.f);
	}
	RelativeView.Roll = 0.f;
	RelativeView.Yaw = FRotator::NormalizeAxis(RelativeView.Yaw);

	// 4. Back to world space for the camera, hands and everything else that reads control rotation.
	const FRotator WorldView = (GravityBasis * RelativeView.Quaternion()).Rotator();
	SetControlRotation(WorldView);
	LastWrittenControlRotation = GetControlRotation();
	bHasWritten = true;

	if (APawn* const P = GetPawnOrSpectator())
	{
		P->FaceRotation(WorldView, DeltaTime);
	}
}

void AEgPlayerController::GetGroundAxes(FVector& OutForward, FVector& OutRight) const
{
	const FQuat Yaw = GravityBasis * FRotator(0.f, RelativeView.Yaw, 0.f).Quaternion();
	OutForward = Yaw.GetForwardVector();
	OutRight = Yaw.GetRightVector();
}
