// The Evergarden

#include "Core/EgGameMode.h"
#include "Core/EgPlayerController.h"
#include "Character/EgCharacter.h"

AEgGameMode::AEgGameMode()
{
	DefaultPawnClass = AEgCharacter::StaticClass();
	PlayerControllerClass = AEgPlayerController::StaticClass();
}
