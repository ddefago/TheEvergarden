// The Evergarden

#include "Tether/EgTetherSolver.h"
#include "Tether/EgHandleComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarEgTetherDebug(
	TEXT("eg.Tether.Debug"),
	1,
	TEXT("Draw tethers and handles. 0 = off, 1 = tethers, 2 = tethers and every handle."),
	ECVF_Cheat);

FVector FEgTether::GetBodyPoint() const
{
	const USceneComponent* B = Body.Get();
	return B ? B->GetComponentTransform().TransformPosition(BodyLocalOffset) : FVector::ZeroVector;
}

FVector FEgTether::GetHandlePoint() const
{
	const UEgHandleComponent* H = Handle.Get();
	return H ? H->GetGripLocation() : FVector::ZeroVector;
}

UEgTetherSolver* UEgTetherSolver::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UEgTetherSolver>() : nullptr;
}

TStatId UEgTetherSolver::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEgTetherSolver, STATGROUP_Tickables);
}

bool UEgTetherSolver::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UEgTetherSolver::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	PruneInvalid();

	// Milestone 1: character tethers are solved inside the character movement component, so
	// that the correction is part of the same movement step. Rope particles and props will be
	// solved here.

	DrawDebug();
}

void UEgTetherSolver::RegisterHandle(UEgHandleComponent* Handle)
{
	if (Handle)
	{
		Handles.AddUnique(Handle);
	}
}

void UEgTetherSolver::UnregisterHandle(UEgHandleComponent* Handle)
{
	Handles.Remove(Handle);
}

int32 UEgTetherSolver::AddTether(USceneComponent* Body, const FVector& BodyLocalOffset, UEgHandleComponent* Handle, float MaxLength)
{
	if (!Body || !Handle)
	{
		return INDEX_NONE;
	}

	FEgTether Tether;
	Tether.Body = Body;
	Tether.BodyLocalOffset = BodyLocalOffset;
	Tether.Handle = Handle;
	Tether.MaxLength = FMath::Max(0.f, MaxLength);

	const int32 Id = NextTetherId++;
	Tethers.Add(Id, Tether);
	return Id;
}

void UEgTetherSolver::RemoveTether(int32 TetherId)
{
	Tethers.Remove(TetherId);
}

void UEgTetherSolver::SetMaxLength(int32 TetherId, float MaxLength)
{
	if (FEgTether* Tether = Tethers.Find(TetherId))
	{
		Tether->MaxLength = FMath::Max(0.f, MaxLength);
	}
}

bool UEgTetherSolver::IsHandleTethered(const UEgHandleComponent* Handle, const USceneComponent* IgnoringBody) const
{
	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		if (Pair.Value.Handle.Get() == Handle && (!IgnoringBody || Pair.Value.Body.Get() != IgnoringBody))
		{
			return true;
		}
	}
	return false;
}

FVector UEgTetherSolver::ComputeBodyCorrection(const USceneComponent* Body, int32 Iterations) const
{
	if (!Body)
	{
		return FVector::ZeroVector;
	}

	TArray<const FEgTether*, TInlineAllocator<4>> BodyTethers;
	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		if (Pair.Value.IsValid() && Pair.Value.Body.Get() == Body)
		{
			BodyTethers.Add(&Pair.Value);
		}
	}

	if (BodyTethers.Num() == 0)
	{
		return FVector::ZeroVector;
	}

	// Gauss-Seidel: project the body point onto each tether's sphere in turn. With one tether
	// this is exact in one pass; with two (bracing) it converges to the lens where they meet.
	const FTransform BodyTransform = Body->GetComponentTransform();
	FVector Offset = FVector::ZeroVector;
	for (int32 Iter = 0; Iter < FMath::Max(1, Iterations); ++Iter)
	{
		bool bAnyStretched = false;
		for (const FEgTether* Tether : BodyTethers)
		{
			const FVector A = BodyTransform.TransformPosition(Tether->BodyLocalOffset) + Offset;
			const FVector Delta = Tether->GetHandlePoint() - A;
			const float Dist = Delta.Size();
			if (Dist > Tether->MaxLength + UE_KINDA_SMALL_NUMBER)
			{
				Offset += Delta * ((Dist - Tether->MaxLength) / Dist);
				bAnyStretched = true;
			}
		}
		if (!bAnyStretched)
		{
			break;
		}
	}
	return Offset;
}

void UEgTetherSolver::GetTautDirections(const USceneComponent* Body, float Tolerance, TArray<FVector>& OutDirections) const
{
	OutDirections.Reset();
	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		const FEgTether& Tether = Pair.Value;
		if (!Tether.IsValid() || Tether.Body.Get() != Body)
		{
			continue;
		}
		const FVector Delta = Tether.GetHandlePoint() - Tether.GetBodyPoint();
		const float Dist = Delta.Size();
		if (Dist > UE_KINDA_SMALL_NUMBER && Dist >= Tether.MaxLength - Tolerance)
		{
			OutDirections.Add(Delta / Dist);
		}
	}
}

void UEgTetherSolver::PruneInvalid()
{
	Handles.RemoveAll([](const TWeakObjectPtr<UEgHandleComponent>& H) { return !H.IsValid(); });

	for (auto It = Tethers.CreateIterator(); It; ++It)
	{
		if (!It.Value().IsValid())
		{
			It.RemoveCurrent();
		}
	}
}

void UEgTetherSolver::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	const int32 Mode = CVarEgTetherDebug.GetValueOnGameThread();
	const UWorld* World = GetWorld();
	if (Mode <= 0 || !World)
	{
		return;
	}

	for (const TPair<int32, FEgTether>& Pair : Tethers)
	{
		const FEgTether& Tether = Pair.Value;
		const FVector A = Tether.GetBodyPoint();
		const FVector B = Tether.GetHandlePoint();
		const bool bTaut = FVector::Dist(A, B) >= Tether.MaxLength - 1.f;
		DrawDebugLine(World, A, B, bTaut ? FColor::Red : FColor::Green, false, -1.f, SDPG_Foreground, 1.5f);
		DrawDebugSphere(World, B, Tether.MaxLength, 16, bTaut ? FColor(255, 80, 80, 40) : FColor(80, 255, 80, 40), false, -1.f, SDPG_World, 0.f);
	}

	if (Mode >= 2)
	{
		for (const TWeakObjectPtr<UEgHandleComponent>& Handle : Handles)
		{
			if (const UEgHandleComponent* H = Handle.Get())
			{
				DrawDebugSphere(World, H->GetGripLocation(), H->GripRadius, 8, H->bEnabled ? FColor::Cyan : FColor::Silver, false, -1.f, SDPG_Foreground, 0.5f);
			}
		}
	}
#endif
}
