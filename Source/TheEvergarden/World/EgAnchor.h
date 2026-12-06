// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgAnchor.generated.h"

class UEgHandleComponent;
class UStaticMeshComponent;

/**
 * A fixed thing to hold: ring, rung, peg. Grey-box placeholder for the real art.
 * The handle is the root, so the actor's location is the grip point.
 */
UCLASS()
class THEEVERGARDEN_API AEgAnchor : public AActor
{
	GENERATED_BODY()

public:
	AEgAnchor();

	UEgHandleComponent* GetHandle() const { return Handle; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evergarden")
	TObjectPtr<UEgHandleComponent> Handle;

	/** Visual only. No collision, so anchors never snag the capsule. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evergarden")
	TObjectPtr<UStaticMeshComponent> Mesh;
};
