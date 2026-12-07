// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgAnnexRoom.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A plain closed grey-box room: floor, four walls, ceiling and a light. No way in or out
 * except through doorways. The test room builds one away from itself for the doorway tests.
 *
 * Its origin is the middle of the floor's top surface.
 */
UCLASS()
class THEEVERGARDEN_API AEgAnnexRoom : public AActor
{
	GENERATED_BODY()

public:
	AEgAnnexRoom();

	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "300.0"))
	float RoomSize = 1600.f;

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "300.0"))
	float RoomHeight = 1000.f;

	UPROPERTY(EditAnywhere, Category = "Evergarden", meta = (ClampMin = "1.0"))
	float WallThickness = 20.f;

private:
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Floor;

	/** +X, -X, +Y, -Y. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TArray<TObjectPtr<UStaticMeshComponent>> Walls;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Ceiling;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UPointLightComponent> RoomLight;
};
