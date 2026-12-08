// The Evergarden

#pragma once

#include "CoreMinimal.h"

class AEgPortal;

/**
 * The doorways something passes through on its way from one end (A) to the other (B): for
 * example from a hand's shoulder to the handle it holds, when the body has walked through a
 * doorway without letting go.
 *
 * Each entry is a portal entered going from A toward B (you come out of its partner). The
 * transform GetAToB() carries positions from A's side of all those doorways to B's side, so a
 * distance "through" the doorways can be measured as one straight line.
 *
 * Plain C++ struct (not a USTRUCT): it lives inside FEgTether, which only the solver touches.
 */
struct FEgPortalPath
{
	TArray<TWeakObjectPtr<AEgPortal>, TInlineAllocator<2>> Entries;

	bool IsEmpty() const { return Entries.Num() == 0; }

	/** End A went in through Portal (and came out of its partner). */
	void OnACrossed(AEgPortal* Portal);

	/** End B went in through Portal (and came out of its partner). */
	void OnBCrossed(AEgPortal* Portal);

	/** Carries a position on A's side to B's side of every doorway on the path. */
	FTransform GetAToB() const;

	/** Carries a position on B's side back to A's side. */
	FTransform GetBToA() const { return GetAToB().Inverse(); }

	/** Does the path go through this doorway (either end of it)? */
	bool Uses(const AEgPortal* Portal) const;

	/** False if a doorway on the path was removed or unlinked. */
	bool IsValid() const;
};
