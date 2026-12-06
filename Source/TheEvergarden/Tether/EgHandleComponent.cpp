// The Evergarden

#include "Tether/EgHandleComponent.h"
#include "Tether/EgTetherSolver.h"
#include "Engine/World.h"

UEgHandleComponent::UEgHandleComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	bVisualizeComponent = true;
#endif
}

void UEgHandleComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		Solver->RegisterHandle(this);
	}
}

void UEgHandleComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UEgTetherSolver* Solver = UEgTetherSolver::Get(this))
	{
		Solver->UnregisterHandle(this);
	}

	Super::EndPlay(EndPlayReason);
}
