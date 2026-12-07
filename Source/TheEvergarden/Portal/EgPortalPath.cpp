// The Evergarden

#include "Portal/EgPortalPath.h"
#include "Portal/EgPortal.h"

void FEgPortalPath::OnACrossed(AEgPortal* Portal)
{
	if (!Portal || !Portal->GetPartner())
	{
		return;
	}
	// A was about to enter Portal first: it just did, so that step is gone.
	if (Entries.Num() > 0 && Entries[0].Get() == Portal)
	{
		Entries.RemoveAt(0);
		return;
	}
	// Otherwise, to get from A's new place back to the rest of the path, go back the way A came.
	Entries.Insert(Portal->GetPartner(), 0);
}

void FEgPortalPath::OnBCrossed(AEgPortal* Portal)
{
	if (!Portal || !Portal->GetPartner())
	{
		return;
	}
	// The path's last step came out of Portal: B just went back in, so that step is gone.
	if (Entries.Num() > 0 && Entries.Last().Get() == Portal->GetPartner())
	{
		Entries.Pop();
		return;
	}
	Entries.Add(Portal);
}

FTransform FEgPortalPath::GetAToB() const
{
	// Unreal composes left to right: (X * Y) applies X first.
	FTransform Result = FTransform::Identity;
	for (const TWeakObjectPtr<AEgPortal>& Entry : Entries)
	{
		if (const AEgPortal* Portal = Entry.Get())
		{
			Result = Result * Portal->GetTransformToPartner();
		}
	}
	return Result;
}

bool FEgPortalPath::Uses(const AEgPortal* Portal) const
{
	if (!Portal)
	{
		return false;
	}
	for (const TWeakObjectPtr<AEgPortal>& Entry : Entries)
	{
		const AEgPortal* P = Entry.Get();
		if (P && (P == Portal || P->GetPartner() == Portal))
		{
			return true;
		}
	}
	return false;
}

bool FEgPortalPath::IsValid() const
{
	for (const TWeakObjectPtr<AEgPortal>& Entry : Entries)
	{
		if (!Entry.IsValid() || !Entry->GetPartner())
		{
			return false;
		}
	}
	return true;
}
