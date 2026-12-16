// The player's keys as the interface shows them (task controls-001, 5 Dec 2026): the action bar's numbers, the mount's
// and the glider's keys, the prompt's key. Each follows the key map (Player/BSKeyMap.h) every frame, so a key changed
// in the Controls tab shows everywhere at once.

#include "BSUISubsystem.h"
#include "BSKeyMap.h"

FString UBSUISubsystem::KeyLabel(EBSKey Key, bool bShort) const
{
	const UBSKeyMap* Map = UBSKeyMap::Get(this);
	return Map ? Map->KeyName(Key, bShort) : UBSKeyMap::NameOfKey(UBSKeyMap::Info(Key).Default[0], bShort);
}

void UBSUISubsystem::UpdateKeyLabels()
{
	for (int32 Index = 0; Index < Model.Slots.Num() && Index < 12; ++Index)
	{
		Model.Slots[Index].KeyLabel = KeyLabel(UBSKeyMap::SlotKey(Index), true);
	}
	Model.MountSlot.KeyLabel = KeyLabel(EBSKey::Mount, true);
	// The glider opens with the Jump key in the air: in the same corner and the same letters as the mount's H.
	Model.GliderSlot.KeyLabel = KeyLabel(EBSKey::Jump, true);
	Model.PromptKey = KeyLabel(EBSKey::Interact, false);
}

bool UBSUISubsystem::BuildGliderTooltip(FBSUITooltip& Out) const
{
	Out.Key = TEXT("glider");
	// "Glider" alone is also an AI player's name, with a translation of its own: the thing has a context.
	Out.Title = BSLOCX("Glider", "the glider");
	Out.Add(BSFMT("Press {Key} while falling to open or fold it.", UBSKeyMap::Arg(this, TEXT("Key"), EBSKey::Jump)), TEXT("ivory.dim"));
	if (Model.GliderSlot.bLocked)
	{
		Out.Add(BSLOC("You have no glider yet."), TEXT("ivory.faint"));
	}
	return true;
}
