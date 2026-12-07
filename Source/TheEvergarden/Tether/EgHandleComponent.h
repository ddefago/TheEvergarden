// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "EgHandleComponent.generated.h"

class UEgHandleComponent;

/** A hand holding this handle squeezed it all the way (fires once per full squeeze). */
DECLARE_MULTICAST_DELEGATE_OneParam(FEgHandleSqueezedSignature, UEgHandleComponent* /*Handle*/);

/**
 * An attachment point a hand can grasp.
 *
 * Place it on anything: a static anchor (ring, rung, ledge lip) or, later, a movable object.
 * The component's world location is the grip point. Handles register themselves with the
 * world's UEgTetherSolver so hands can find them.
 *
 * Milestone 1 treats every handle as an immovable anchor. Movable handles (dragging a crate)
 * arrive with two-way Chaos coupling in milestone 1b.
 */
UCLASS(ClassGroup = (Evergarden), meta = (BlueprintSpawnableComponent))
class THEEVERGARDEN_API UEgHandleComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UEgHandleComponent();

	/** How close (cm) a reaching hand must get to the grip point before it can close on it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle", meta = (ClampMin = "1.0"))
	float GripRadius = 15.f;

	/** Disabled handles are ignored by hands and drop any hand holding them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Handle")
	bool bEnabled = true;

	FVector GetGripLocation() const { return GetComponentLocation(); }

	/**
	 * A hand holding this handle squeezed it fully. Lets a handle be a lever or a knob: doorway
	 * knobs open and close their doorway this way.
	 */
	FEgHandleSqueezedSignature OnSqueezed;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};
