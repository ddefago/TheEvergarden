// The Evergarden

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "EgGameMode.generated.h"

/** Spawns AEgCharacter driven by AEgPlayerController. Single-player only. */
UCLASS()
class THEEVERGARDEN_API AEgGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AEgGameMode();
};
