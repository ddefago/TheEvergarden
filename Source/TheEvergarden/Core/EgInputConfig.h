// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "EgInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Enhanced Input actions and key mappings, built in code.
 *
 * This keeps milestone 1 free of input assets: nothing to create in the editor. When the game
 * needs rebinding or per-platform tuning, replace this with IA_/IMC_ assets and point the
 * character at them; the action names below stay the same.
 */
UCLASS()
class THEEVERGARDEN_API UEgInputConfig : public UObject
{
	GENERATED_BODY()

public:
	static UEgInputConfig* Create(UObject* Outer);

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Mapping;

	UPROPERTY(Transient) TObjectPtr<UInputAction> Move;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Look;
	UPROPERTY(Transient) TObjectPtr<UInputAction> Jump;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ReachLeft;
	UPROPERTY(Transient) TObjectPtr<UInputAction> ReachRight;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SqueezeLeft;
	UPROPERTY(Transient) TObjectPtr<UInputAction> SqueezeRight;

	// Gravity test tools (stand-ins until portals exist).
	UPROPERTY(Transient) TObjectPtr<UInputAction> GravityToLookedAtSurface;
	UPROPERTY(Transient) TObjectPtr<UInputAction> GravityShareWithLookedAt;
	UPROPERTY(Transient) TObjectPtr<UInputAction> GravityResetMine;
	UPROPERTY(Transient) TObjectPtr<UInputAction> GravityResetAll;

	// Doorways: open or close the one in view (stand-in for squeezing its knob).
	UPROPERTY(Transient) TObjectPtr<UInputAction> ToggleDoorway;

private:
	void Build();
};
