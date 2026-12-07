// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EgPortalGhost.generated.h"

class UStaticMeshComponent;

/**
 * A look-alike of something that is half-way through a doorway, shown on the other side.
 *
 * While you step through, the half of you past the opening is hidden behind the doorway's
 * view surface. The ghost is your copy on the far side, placed through the doorway's transform,
 * so anyone watching from there (or through the doorway) sees you come out as you go in.
 *
 * Copies only static meshes (the grey-box shapes everything is made of). No collision.
 */
UCLASS(NotPlaceable, Transient)
class THEEVERGARDEN_API AEgPortalGhost : public AActor
{
	GENERATED_BODY()

public:
	AEgPortalGhost();

	/** Match Source's visible static meshes, each carried through Through. */
	void SyncFrom(const AActor* Source, const FTransform& Through);

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;
};
