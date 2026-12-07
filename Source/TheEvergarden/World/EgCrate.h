// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgCrate.generated.h"

class UEgHandleComponent;
class UEgGravityComponent;
class UStaticMeshComponent;

/**
 * A movable box with a handle on each side. Grey-box placeholder for real props.
 *
 * It is an ordinary Chaos physics body. Nothing about holding it is special: a hand on one of its
 * handles is the same tether as a hand on an anchor, and the tether solver shares each pull
 * between you and the crate by weight (see UEgTetherSolver). Walk away and it follows; squeeze
 * and it comes to you; tie a rope to it and haul.
 *
 * It falls its own way (its Gravity component). Set Gravity > Direction in the Details panel to
 * place a crate that rests on a wall or the ceiling.
 */
UCLASS()
class THEEVERGARDEN_API AEgCrate : public AActor
{
	GENERATED_BODY()

public:
	AEgCrate();

	virtual void OnConstruction(const FTransform& Transform) override;

	/** The handle closest to a world point (for tying a rope to the nearest side). */
	UEgHandleComponent* FindNearestHandle(const FVector& WorldPoint) const;

	UEgGravityComponent* GetGravityComponent() const { return Gravity; }

	/** Edge length of the cube (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden", meta = (ClampMin = "20.0"))
	float Size = 100.f;

	/** Weight (kg). The character is 70 kg (Mass on its movement component). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden", meta = (ClampMin = "1.0"))
	float MassKg = 40.f;

	/** Height of the handles above the crate's bottom, as a fraction of Size. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HandleHeight = 0.8f;

	/** How far the handles stick out from the faces (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Evergarden", meta = (ClampMin = "0.0"))
	float HandleOut = 6.f;

protected:
	/** The physics body, and the actor's root. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** One per side: +X, -X, +Y, -Y. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evergarden")
	TArray<TObjectPtr<UEgHandleComponent>> Handles;

	/** This crate's own down. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evergarden")
	TObjectPtr<UEgGravityComponent> Gravity;

	/** Little knobs so you can see the handles. Visual only. */
	UPROPERTY(VisibleAnywhere, Category = "Evergarden")
	TArray<TObjectPtr<UStaticMeshComponent>> Knobs;
};
