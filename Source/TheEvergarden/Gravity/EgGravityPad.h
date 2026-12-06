// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgGravityPad.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/**
 * Test stand-in for portals: a coloured panel lying on a surface. Whatever touches it and carries
 * its own gravity (player, crates) gets "down = into this surface". The gravity stays with the
 * thing after it walks away: the pad is a one-off nudge, not a gravity volume. Portals will do the
 * same nudge when something crosses them.
 *
 * Place it flat on any surface with its up arrow (+Z) pointing out of the surface.
 */
UCLASS()
class THEEVERGARDEN_API AEgGravityPad : public AActor
{
	GENERATED_BODY()

public:
	AEgGravityPad();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** Panel size on the surface (cm): X by Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity Pad")
	FVector2D Size = FVector2D(300.f, 250.f);

	/** How far off the surface the pad notices things (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity Pad", meta = (ClampMin = "1.0"))
	float Reach = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity Pad")
	bool bAffectsCharacters = true;

	/** Crates and other physics things with their own gravity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity Pad")
	bool bAffectsProps = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden|Gravity Pad")
	FLinearColor Color = FLinearColor(0.1f, 0.8f, 0.7f);

	/** The down this pad gives: into the surface it lies on. */
	FVector GetPadDown() const { return -GetActorUpVector(); }

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void OnPadBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Panel;
};
