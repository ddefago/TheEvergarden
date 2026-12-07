// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EgPortalSubsystem.generated.h"

class AActor;
class AEgPortal;
class AEgPortalGhost;

/**
 * Keeps the world's doorways: who goes through them, the camera's view through them, and the
 * doorway tokens.
 *
 * Crossing. Every frame, each thing that can travel (the player, physics objects with their
 * own gravity) is checked against every open doorway: if its centre went in through the front
 * of a portal, it is carried to the partner by that portal's transform T. Location, facing,
 * velocity and its own down all turn with T. Hands keep holding what they held: the tether now
 * runs through the doorway (UEgTetherSolver measures it straight through).
 *
 * The camera crosses on its own: it goes through a doorway when the line from your body to the
 * camera does, not when you do (ResolveCameraView, used by AEgPlayerCameraManager).
 *
 * Tokens (Daniel's rules): you start with none. Some doorways are stuck open and can never
 * close. Some are open and hold a token: close one to take its token. Some are closed: opening
 * one puts a token in it. Loose tokens lie around (AEgTokenPickup) to be found. There are more
 * doorways than tokens, so the tokens you carry act like a tether length: how far from the
 * stuck-open paths you can open your way.
 *
 * Ropes go through doorways too: each rope piece crosses on its own, and the solver keeps the
 * rope's links measured through the doorway. A doorway with a rope through it can't close.
 */
UCLASS()
class THEEVERGARDEN_API UEgPortalSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UEgPortalSubsystem* Get(const UObject* WorldContext);

	// UTickableWorldSubsystem
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	void RegisterPortal(AEgPortal* Portal);
	void UnregisterPortal(AEgPortal* Portal);
	const TArray<TWeakObjectPtr<AEgPortal>>& GetPortals() const { return Portals; }

	/**
	 * Place the camera given where the body is (Pivot) and where the camera wants to be. If the
	 * line from pivot to camera goes in through a doorway, the camera is carried through it
	 * (location and rotation). Also keeps the camera out of walls, on whichever side it ends up.
	 * Returns the doorway it went through, if any.
	 */
	AEgPortal* ResolveCameraView(const FVector& Pivot, FVector& InOutLocation, FQuat& InOutRotation, const AActor* IgnoreActor, float ProbeRadius) const;

	/** The doorway whose opening the segment goes in through, nearest From (open doorways only). */
	AEgPortal* FindPortalCrossed(const FVector& From, const FVector& To, FVector* OutHit = nullptr) const;

	// Tokens

	/** Open or close a doorway, paying or taking back a token. Says on screen why it can't. */
	bool RequestToggle(AEgPortal* Portal);

	/** Tokens you carry (not in a doorway, not lying around). Starts at 0. */
	UFUNCTION(BlueprintPure, Category = "Evergarden|Portal")
	int32 GetTokensInHand() const { return TokensInHand; }

	/** You picked up a loose token. */
	void AddTokenToHand();

	/** Can this doorway be closed right now? If not, Reason says why. */
	bool CanClose(const AEgPortal* Portal, FString* OutReason = nullptr) const;

private:
	/** Something that can go through doorways, and where its centre was last frame. */
	struct FTraveller
	{
		TWeakObjectPtr<AActor> Actor;
		FVector LastCentre = FVector::ZeroVector;
		TWeakObjectPtr<AEgPortalGhost> Ghost;
	};

	void SetUpTokens();
	void GatherTravellers();
	void UpdateTraveller(FTraveller& Traveller);
	void Cross(AActor* Actor, AEgPortal* Portal);
	void UpdateGhost(FTraveller& Traveller);

	static bool CanTravel(const AActor* Actor);
	static FVector GetCentre(const AActor* Actor);
	static float GetRadius(const AActor* Actor);

	/** Is the actor partly through the opening, coming in from the front? Returns the overlap side's portal. */
	AEgPortal* FindStraddledPortal(const AActor* Actor) const;

	TArray<TWeakObjectPtr<AEgPortal>> Portals;
	TArray<FTraveller> Travellers;

	int32 TokensInHand = 0;
	bool bTokensSetUp = false;
	float GatherCooldown = 0.f;
};
