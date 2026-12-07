// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgTokenPickup.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPrimitiveComponent;
struct FHitResult;

/**
 * A loose doorway token lying around. Walk into it to pick it up: it goes to the tokens in
 * hand (UEgPortalSubsystem), ready to open a closed doorway. Grey-box placeholder: a gold ball,
 * floating and turning slowly so it reads as something to find.
 */
UCLASS()
class THEEVERGARDEN_API AEgTokenPickup : public AActor
{
	GENERATED_BODY()

public:
	AEgTokenPickup();

	virtual void Tick(float DeltaSeconds) override;

	/** How close you must come to pick it up (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Token", meta = (ClampMin = "10.0"))
	float PickupRadius = 60.f;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<USphereComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Mesh;

	float Age = 0.f;
	bool bTaken = false;
};
