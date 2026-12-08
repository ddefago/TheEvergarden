// The Evergarden

#include "Tether/EgHandleComponent.h"
#include "Tether/EgTetherSolver.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarEgEdgesAll(
	TEXT("eg.Edges.All"),
	1,
	TEXT("Which edges hands can grab. 1 = every edge of every block (unless sheer), 0 = only marked lips."),
	ECVF_Default);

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

void UEgHandleComponent::GetEdgeEnds(FVector& OutStart, FVector& OutEnd) const
{
	const FVector Centre = GetComponentLocation();
	if (!IsEdge())
	{
		OutStart = OutEnd = Centre;
		return;
	}
	// Along local Y, ignoring the component's scale: EdgeLength is in world cm.
	const FVector Along = GetComponentQuat().GetRightVector() * (EdgeLength * 0.5f);
	OutStart = Centre - Along;
	OutEnd = Centre + Along;
}

FVector UEgHandleComponent::GetClosestGripLocation(const FVector& WorldPoint) const
{
	if (!IsEdge())
	{
		return GetGripLocation();
	}
	FVector Start, End;
	GetEdgeEnds(Start, End);
	return FMath::ClosestPointOnSegment(WorldPoint, Start, End);
}

bool UEgHandleComponent::IsEdgeGrippable() const
{
	return !IsEdge() || bMarked || CVarEgEdgesAll.GetValueOnGameThread() != 0;
}

AActor* UEgHandleComponent::GetHeldActor() const
{
	if (bIsEdgeGripPoint)
	{
		const USceneComponent* Parent = GetAttachParent();
		return Parent ? Parent->GetOwner() : nullptr;
	}
	return GetOwner();
}

bool UEgHandleComponent::ServesUp(const FVector& WorldUp) const
{
	if (!IsEdge() || !bLipsKnown)
	{
		return true;
	}
	for (const FVector& LocalUp : LipUps)
	{
		if (FVector::DotProduct(GetComponentQuat().RotateVector(LocalUp), WorldUp) > 0.9f)
		{
			return true;
		}
	}
	return false;
}
