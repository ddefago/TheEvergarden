// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "EgGravityComponent.generated.h"

class UEgGravityComponent;
class UPrimitiveComponent;

/** Fired when a thing's gravity changes. Passes the new gravity (direction * strength, cm/s^2). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FEgGravityChangedSignature, UEgGravityComponent* /*Gravity*/, const FVector& /*NewGravity*/);

/**
 * The thing's own gravity. Daniel's ruling: gravity belongs to each thing, never to the room.
 * There are no gravity volumes. Things with different downs share rooms and still interact.
 *
 * Put one on any actor that should fall its own way:
 *  - Characters: drives CharacterMovementComponent::SetGravityDirection. The capsule then leans
 *    to the new up (UEgCharacterMovementComponent) and the camera follows (AEgPlayerController).
 *  - Physics objects (crates): the engine's gravity is switched off for the root body and this
 *    component pushes it along its own gravity every frame instead.
 *  - Ropes: AEgRope listens to OnGravityChanged and hands the new gravity to its particles.
 *
 * Something without this component falls the engine's way (world -Z), like before.
 * Change it at runtime with SetGravityDirection (portals will, later; for now test pads and
 * debug keys do). Set Direction in the Details panel to place a thing that already falls sideways.
 */
UCLASS(ClassGroup = (Evergarden), meta = (BlueprintSpawnableComponent))
class THEEVERGARDEN_API UEgGravityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEgGravityComponent();

	/** Which way this thing falls, in world space. Normalized when play starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Gravity")
	FVector Direction = FVector(0.f, 0.f, -1.f);

	/** How hard it falls (cm/s^2). 0 = the world's strength (980 by default). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evergarden|Gravity", meta = (ClampMin = "0.0"))
	float Strength = 0.f;

	/** Point this thing's gravity a new way (any length; zero is ignored). */
	UFUNCTION(BlueprintCallable, Category = "Evergarden|Gravity")
	void SetGravityDirection(const FVector& NewDirection);

	/**
	 * Turn this thing's down along with the thing itself, as a doorway crossing does. Unlike
	 * SetGravityDirection, a walking character keeps its footing: its floor turned with it.
	 */
	void RotateGravity(const FQuat& Rotation);

	/** Unit direction this thing falls. */
	UFUNCTION(BlueprintPure, Category = "Evergarden|Gravity")
	FVector GetGravityDirection() const;

	/** Gravity acceleration (cm/s^2): direction * strength. */
	UFUNCTION(BlueprintPure, Category = "Evergarden|Gravity")
	FVector GetGravity() const;

	UFUNCTION(BlueprintPure, Category = "Evergarden|Gravity")
	float GetStrength() const;

	FEgGravityChangedSignature OnGravityChanged;

	/** The gravity component on an actor, if it has one. */
	static UEgGravityComponent* FindOn(const AActor* Actor);

	/** An actor's gravity (cm/s^2): its own if it has one, else the world's. */
	static FVector GetGravityFor(const AActor* Actor);

	/** The engine's gravity, for things that don't carry their own. */
	static FVector GetWorldGravity(const UObject* WorldContext);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Push the current gravity into whatever the owner uses to fall. */
	void Apply(bool bDirectionChanged, bool bKeepFooting = false);

	/** The owner's root physics body, if it is simulating. */
	UPrimitiveComponent* GetSimulatingRoot() const;

	/** Same as the engine's gravity? Then physics bodies can just use the engine's. */
	bool MatchesWorldGravity() const;
};
