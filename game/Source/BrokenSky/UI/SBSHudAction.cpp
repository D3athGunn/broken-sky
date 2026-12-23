// The action combat's parts of the interface: the crosshair, the stamina bar and the weapons' window with its trees.
// They read UBSActionSubsystem and keep nothing of their own but which tree is looked at.

#include "SBSHudAction.h"
#include "BSActionSubsystem.h"
#include "BSText.h"
#include "BSUISettings.h"
#include "BSUISubsystem.h"

namespace
{
	const float TreeTop = 100.f;
	const float TreeRow = 90.f;
	const float TreeLeft = 300.f;
	const float BranchWide = 338.f;

	bool ActInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}
	FBox2f ActBox(float X, float Y, float Wide, float High)
	{
		return FBox2f(FVector2f(X, Y), FVector2f(X + Wide, Y + High));
	}
	FBox2f WeaponRow(int32 Index) { return ActBox(20.f, 66.f + 56.f * Index, 252.f, 52.f); }
	FBox2f WeaponPlace(int32 Index, int32 Slot)
	{
		const FBox2f Row = WeaponRow(Index);
		return ActBox(Row.Min.X + 76.f + 82.f * Slot, Row.Max.Y - 19.f, 76.f, 18.f);
	}
	FVector2f NodeCentre(const FBSActNode& Node)
	{
		return FVector2f(TreeLeft + BranchWide * Node.Branch + 58.f + 110.f * Node.Column, TreeTop + 34.f + TreeRow * Node.Row);
	}
	FBox2f NodeBox(const FBSActNode& Node)
	{
		const float Half = Node.bActive ? 28.f : 22.f;
		const FVector2f Centre = NodeCentre(Node);
		return FBox2f(Centre - FVector2f(Half, Half), Centre + FVector2f(Half, Half));
	}
	/** The five keys with what is on them, under the tree. */
	FBox2f KeyBox(int32 Key) { return ActBox(TreeLeft + 166.f + 72.f * Key, 574.f, 52.f, 52.f); }
	FBox2f ResetButton(const FBSUIGroup& Group) { return ActBox(Group.Size.X - 164.f, Group.Size.Y - 44.f, 140.f, 30.f); }

	FName SkillIconOf(FName SkillId)
	{
		const UBSUISettings* Config = UBSUISettings::Get();
		const FName* Icon = Config->SkillIcons.Find(SkillId);
		return Icon ? *Icon : Config->DefaultSkillIcon;
	}
	FString NodeName(const UBSActionSubsystem& Action, const FBSActNode& Node)
	{
		FBSSkillSpec Spec;
		return Node.bActive && Action.FindSkillSpec(Node.Id, Spec) ? Spec.Name : Node.Name;
	}
}

void SBSCrosshair::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSActionSubsystem* Action = UBSActionSubsystem::Get(Owner.Get());
	const UWorld* World = Action ? Action->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	const FVector2f C = Group.Size * 0.5f;
	const FLinearColor Dark(0.f, 0.f, 0.f, 0.55f);
	const FLinearColor Ink = Action->IsOnFoe() ? FLinearColor(1.f, 0.16f, 0.1f, 1.f) : FLinearColor(1.f, 1.f, 1.f, 0.9f);
	const float Gap = Action->GetSpreadPixels();
	Paint.Round(C, 3.f, Dark);
	Paint.Round(C, 1.8f, Ink);
	for (const FVector2f& Way : { FVector2f(1.f, 0.f), FVector2f(-1.f, 0.f), FVector2f(0.f, 1.f), FVector2f(0.f, -1.f) })
	{
		Paint.Line(C + Way * (Gap - 1.f), C + Way * (Gap + 9.f), 3.6f, Dark);
		Paint.Line(C + Way * Gap, C + Way * (Gap + 8.f), 1.8f, Ink);
	}
	if (const float Zoom = Action->GetSightZoom(); Zoom > 0.f)
	{
		const FBox2f Under = ActBox(C.X - 28.f, C.Y + 40.f, 56.f, 24.f);
		Paint.Fill(Under, FLinearColor(0.f, 0.f, 0.f, 0.35f));
		Paint.Text(FString::Printf(TEXT("%.1fx"), Zoom), Paint.Style.Type(TEXT("body")), Under, Paint.Style.Color(TEXT("ivory")), EBSUIAlign::Centre, false);
	}
	if (const float Draw = Action->GetDrawShare(); Draw > 0.f)
	{
		// The heavy attack's charge, for every weapon: the ring fills, warms, and beats when the blow is at its full.
		const bool bFull = Draw >= 1.f;
		const float Beat = bFull ? 1.5f * (0.5f + 0.5f * FMath::Sin(static_cast<float>(World->GetTimeSeconds()) * 14.f)) : 0.f;
		const FLinearColor Fill = bFull ? FLinearColor(1.f, 0.62f, 0.08f) : FMath::Lerp(FLinearColor(1.f, 1.f, 1.f, 0.9f), FLinearColor(1.f, 0.8f, 0.35f), Draw);
		Paint.Ring(C, 28.f, 35.f + Beat, Dark, Dark);
		Paint.Ring(C, 29.5f, 33.5f + Beat, Fill, Fill, Draw);
	}
	if (Action->IsPlacing())
	{
		// The circle is on the ground and waits for the second click.
		const FBox2f Under = ActBox(C.X - 78.f, C.Y + 44.f, 156.f, 18.f);
		Paint.Fill(Under, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		Paint.Text(TEXT("Click: cast   Right: cancel"), Paint.Style.Type(TEXT("small")), Under, Paint.Style.Color(TEXT("ivory")), EBSUIAlign::Centre, false);
	}
	// A blow that landed: white; gold for the head or a critical hit; red for a kill.
	const float Since = static_cast<float>(World->GetTimeSeconds() - Action->GetHitTime());
	if (Since >= 0.f && Since < 0.3f)
	{
		const float Fade = 1.f - Since / 0.3f;
		const FLinearColor Mark = Action->GetHitKind() == 2 ? FLinearColor(1.f, 0.1f, 0.06f, Fade) : Action->GetHitKind() == 1 ? FLinearColor(1.f, 0.68f, 0.12f, Fade) : FLinearColor(1.f, 1.f, 1.f, Fade);
		const float From = 9.f + 5.f * Since / 0.3f;
		for (const FVector2f& Way : { FVector2f(1.f, 1.f), FVector2f(-1.f, 1.f), FVector2f(1.f, -1.f), FVector2f(-1.f, -1.f) })
		{
			Paint.Line(C + Way * From, C + Way * (From + 8.f), 2.6f, Mark);
		}
	}
}

void SBSStaminaBar::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSActionSubsystem* Action = UBSActionSubsystem::Get(Owner.Get());
	const FBSActWeapon* Mine = Action ? Action->GetActive() : nullptr;
	const FBSActWeapon* Other = Action ? Action->GetWeapon(1 - Action->GetActiveSlot()) : nullptr;
	if (!Mine || !Other)
	{
		return;
	}
	const float High = Group.Size.Y;
	const FBox2f Left = ActBox(0.f, 0.f, High, High);
	const FBox2f Right = ActBox(Group.Size.X - High, 0.f, High, High);
	Paint.Fill(Left, FLinearColor(0.01f, 0.014f, 0.03f, 0.8f));
	Paint.Piece(Mine->Icon, Left.ExpandBy(-2.f));
	Paint.Outline(Left, 1.f, Paint.Style.Color(TEXT("thread.400")));
	const bool bWait = Action->GetSwapWait() > 0.f;
	Paint.Fill(Right, FLinearColor(0.01f, 0.014f, 0.03f, 0.8f));
	Paint.Piece(Other->Icon, Right.ExpandBy(-2.f), FLinearColor(1.f, 1.f, 1.f, bWait ? 0.3f : 0.75f));
	Paint.Outline(Right, 1.f, Paint.Style.Color(TEXT("ivory.faint")));
	Paint.Text(TEXT("Q"), Paint.Style.Type(TEXT("small")), ActBox(Right.Max.X + 5.f, 0.f, 20.f, High), Paint.Style.Color(TEXT("ivory")));

	const FBox2f Bar = ActBox(High + 8.f, High * 0.5f - 6.f, Group.Size.X - High * 2.f - 16.f, 12.f);
	const float Share = FMath::Clamp(Action->GetStamina() / FMath::Max(Action->GetMaxStamina(), 1.f), 0.f, 1.f);
	Paint.Fill(Bar.ExpandBy(1.5f), FLinearColor(0.f, 0.f, 0.f, 0.75f));
	Paint.Fill(FBox2f(Bar.Min, FVector2f(Bar.Min.X + (Bar.Max.X - Bar.Min.X) * Share, Bar.Max.Y)),
		Action->IsBlocking() ? FLinearColor(0.35f, 0.6f, 1.f) : Share < 0.3f ? FLinearColor(0.85f, 0.22f, 0.08f) : FLinearColor(0.75f, 0.58f, 0.12f));
}

bool SBSWeaponTree::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return ActInBox(FBox2f(FVector2f::ZeroVector, Group.Size), Local);
}

void SBSWeaponTree::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	UBSUISubsystem* Subsystem = Owner.Get();
	const UBSActionSubsystem* Action = UBSActionSubsystem::Get(Subsystem);
	const FBSActionData& Data = FBSActionData::Get();
	const FBSActWeapon* Weapon = Action ? (Chosen.IsNone() ? Action->GetActive() : Data.Find(Chosen)) : nullptr;
	if (!Weapon)
	{
		return;
	}
	FBSUIStyle& Style = Paint.Style;
	const FBSUITypeStyle& Bold = Style.Type(TEXT("body.bold"));
	const FBSUITypeStyle& Small = Style.Type(TEXT("small"));
	const float Opening = FMath::Clamp(static_cast<float>(Model.Now - Model.SkillsChanged) / 0.16f, 0.f, 1.f);
	Paint.Alpha *= Opening;
	const FBox2f Frame(FVector2f::ZeroVector, Group.Size);
	BSUIPaintWindowFrame(Paint, Frame, TEXT("Weapons"), Pointer);
	// The tree's words are small: a plain dark ground under them, whatever the world behind is.
	Paint.Fill(FBox2f(FVector2f(6.f, 56.f), FVector2f(Group.Size.X - 6.f, Group.Size.Y - 6.f)), FLinearColor(0.004f, 0.007f, 0.018f, 0.72f));

	for (int32 Index = 0; Index < Data.Weapons.Num(); ++Index)
	{
		const FBSActWeapon& Each = Data.Weapons[Index];
		const FBox2f Row = WeaponRow(Index);
		const bool bShown = &Each == Weapon;
		Paint.Fill(Row, Style.Color(TEXT("thread.400"), bShown ? 0.18f : ActInBox(Row, Pointer) ? 0.1f : 0.04f));
		if (bShown) { Paint.Outline(Row, 1.f, Style.Color(TEXT("thread.400"))); }
		Paint.Piece(Each.Icon, ActBox(Row.Min.X + 10.f, Row.Min.Y + 3.f, 46.f, 46.f));
		Paint.Text(Each.Name, Bold, ActBox(Row.Min.X + 76.f, Row.Min.Y, 172.f, 19.f), Style.Color(TEXT("ivory")));
		const int32 Points = Action->GetPoints(Each.Id);
		Paint.Text(FString::Printf(TEXT("Mastery %d%s"), Action->GetProgress(Each.Id).Mastery, Points > 0 ? *FString::Printf(TEXT(", %d to spend"), Points) : TEXT("")), Small,
			ActBox(Row.Min.X + 76.f, Row.Min.Y + 16.f, 172.f, 16.f), Style.Color(Points > 0 ? TEXT("ok") : TEXT("ivory.soft")));
		for (int32 Slot = 0; Slot < 2; ++Slot)
		{
			const bool bHere = Action->GetWeapon(Slot) == &Each;
			BSUIPaintButton(Paint, WeaponPlace(Index, Slot), Slot == 0 ? TEXT("1st") : TEXT("2nd"), Pointer, true, bHere);
		}
	}

	const FBSActProgress& Mine = Action->GetProgress(Weapon->Id);
	for (int32 Branch = 0; Branch < 2; ++Branch)
	{
		Paint.Text(Weapon->Branches[Branch], Bold, ActBox(TreeLeft + BranchWide * Branch, 68.f, BranchWide - 8.f, 24.f), Style.Color(TEXT("thread.400")), EBSUIAlign::Centre);
	}
	for (int32 Branch = 0; Branch < 2; ++Branch)
	{
		// The five skills above, the eight passives below: nothing leads to anything, so nothing is joined.
		const float From = TreeLeft + BranchWide * Branch + 10.f;
		Paint.Line(FVector2f(From, TreeTop + 178.f), FVector2f(From + BranchWide - 32.f, TreeTop + 178.f), 1.f, Style.Color(TEXT("thread.400"), 0.35f));
	}
	const FBSActNode* Under = nullptr;
	for (const FBSActNode& Node : Weapon->Nodes)
	{
		const FBox2f Box = NodeBox(Node);
		const FVector2f Centre = Box.GetCenter();
		const bool bLearned = Mine.Learned.Contains(Node.Id);
		const bool bCan = Action->CanLearn(Weapon->Id, Node.Id);
		const bool bOver = ActInBox(Box, Pointer);
		Under = bOver ? &Node : Under;
		const FName Icon = Node.bActive ? SkillIconOf(Node.Id) : Node.Icon;
		const FLinearColor Tint = bLearned ? FLinearColor::White : bCan ? FLinearColor(0.75f, 0.75f, 0.75f) : FLinearColor(0.24f, 0.25f, 0.28f);
		const FLinearColor Rim = bLearned ? Style.Color(TEXT("thread.400")) : bCan ? Style.Color(TEXT("ok")) : FLinearColor(0.3f, 0.32f, 0.38f);
		if (Node.bActive)
		{
			// A skill for a key is square, with its key; a passive is round.
			Paint.Fill(Box.ExpandBy(3.f), FLinearColor(0.004f, 0.006f, 0.015f, 1.f));
			Paint.Piece(Icon, Box, Tint);
			const bool bPicked = Picked == Node.Id;
			Paint.Outline(Box.ExpandBy(3.f), bOver || bPicked ? 3.f : 2.f, bPicked ? FLinearColor::White : Rim);
			if (const int32 Key = Action->GetKeyOf(Weapon->Id, Node.Id); Key != INDEX_NONE)
			{
				// On a key: its number, on a plate of its own.
				const FBox2f Plate = ActBox(Box.Max.X - 14.f, Box.Min.Y - 5.f, 19.f, 20.f);
				Paint.Fill(Plate, Style.Color(TEXT("thread.400")));
				Paint.Text(FString::FromInt(Key + 1), Bold, Plate, FLinearColor(0.01f, 0.012f, 0.03f), EBSUIAlign::Centre);
			}
		}
		else
		{
			Paint.Round(Centre, 26.f, FLinearColor(0.004f, 0.006f, 0.015f, 1.f));
			Paint.DiscPiece(Icon, Centre, 22.f, Tint);
			Paint.Ring(Centre, bOver ? 22.5f : 23.5f, 26.f, Rim, Rim);
		}
		Paint.Text(NodeName(*Action, Node), Small, ActBox(Centre.X - 54.f, Centre.Y + 29.f, 108.f, 18.f), Style.Color(bLearned ? TEXT("ivory") : TEXT("ivory.faint")), EBSUIAlign::Centre);
	}

	// What is on the keys.
	Paint.Text(TEXT("On your keys"), Bold, ActBox(TreeLeft, 576.f, 160.f, 24.f), Style.Color(TEXT("ivory")));
	Paint.Text(Picked.IsNone() ? TEXT("Click a learned skill") : TEXT("Now click a key"), Small, ActBox(TreeLeft, 600.f, 160.f, 20.f), Style.Color(Picked.IsNone() ? TEXT("ivory.soft") : TEXT("ok")));
	for (int32 Key = 0; Key < FBSActionData::KeyCount; ++Key)
	{
		const FBox2f Box = KeyBox(Key);
		const FName On = Mine.Keys[Key];
		const bool bOver = ActInBox(Box, Pointer);
		Paint.Fill(Box.ExpandBy(3.f), FLinearColor(0.004f, 0.006f, 0.015f, 1.f));
		if (!On.IsNone()) { Paint.Piece(SkillIconOf(On), Box); }
		Paint.Outline(Box.ExpandBy(3.f), bOver ? 3.f : 2.f, !Picked.IsNone() ? Style.Color(TEXT("ok")) : On.IsNone() ? FLinearColor(0.3f, 0.32f, 0.38f) : Style.Color(TEXT("thread.400")));
		const FBox2f Plate = ActBox(Box.Max.X - 14.f, Box.Min.Y - 5.f, 19.f, 20.f);
		Paint.Fill(Plate, On.IsNone() ? FLinearColor(0.3f, 0.32f, 0.38f) : Style.Color(TEXT("thread.400")));
		Paint.Text(FString::FromInt(Key + 1), Bold, Plate, FLinearColor(0.01f, 0.012f, 0.03f), EBSUIAlign::Centre);
		if (bOver && !On.IsNone()) { Under = Weapon->FindNode(On); }
	}
	if (!Picked.IsNone())
	{
		Paint.Piece(SkillIconOf(Picked), FBox2f(Pointer + FVector2f(10.f, 10.f), Pointer + FVector2f(42.f, 42.f)), FLinearColor(1.f, 1.f, 1.f, 0.85f));
	}

	const float Foot = Group.Size.Y - 42.f;
	const int32 Points = Action->GetPoints(Weapon->Id);
	Paint.Text(FString::Printf(TEXT("%s: %d point%s to spend"), *Weapon->Name, Points, Points == 1 ? TEXT("") : TEXT("s")), Bold, ActBox(TreeLeft, Foot, 260.f, 24.f), Style.Color(Points > 0 ? TEXT("ok") : TEXT("ivory.soft")));
	const bool bMost = Mine.Mastery >= Data.Rules.MaxMastery;
	const FBox2f Bar = ActBox(TreeLeft + 270.f, Foot + 8.f, 210.f, 8.f);
	Paint.Fill(Bar, FLinearColor(0.02f, 0.025f, 0.04f, 1.f));
	Paint.Fill(FBox2f(Bar.Min, FVector2f(Bar.Min.X + 210.f * (bMost ? 1.f : FMath::Clamp(Mine.Xp / Data.XpToNext(Mine.Mastery), 0.f, 1.f)), Bar.Max.Y)), Style.Color(TEXT("thread.400")));
	Paint.Outline(Bar, 1.f, Style.Color(TEXT("ivory.faint")));
	BSUIPaintButton(Paint, ResetButton(Group), TEXT("Reset points"), Pointer, Mine.Learned.Num() > 0, false);

	if (Under)
	{
		FBSUITooltip Tip;
		if (!Under->bActive || !Subsystem->BuildSkillTooltip(Under->Id, Tip))
		{
			Tip.Key = Under->Id;
			Tip.Title = NodeName(*Action, *Under);
			Tip.Add(TEXT("Passive"));
			Tip.Section();
			Tip.Add(Under->Does, TEXT("ivory"));
		}
		Tip.Section();
		FString Why;
		if (Action->CanLearn(Weapon->Id, Under->Id, &Why)) { Tip.Add(TEXT("Click to learn (1 point)."), TEXT("ok")); }
		else if (Under->bActive && Mine.Learned.Contains(Under->Id))
		{
			const int32 Key = Action->GetKeyOf(Weapon->Id, Under->Id);
			Tip.Add(Key == INDEX_NONE ? FString(TEXT("Learned. Click it, then a key below.")) : FString::Printf(TEXT("On key %d. Click it, then another key to move it; right-click to take it off."), Key + 1), TEXT("ok"));
		}
		else { Tip.Add(Why, Mine.Learned.Contains(Under->Id) ? TEXT("ok") : TEXT("ivory.soft")); }
		Tip.Side = 2;
		Tip.Anchor = Paint.ToAbsolute(NodeBox(*Under).ExpandBy(6.f));
		Subsystem->OfferTooltip(Tip);
	}
}

void SBSWeaponTree::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	UBSActionSubsystem* Action = UBSActionSubsystem::Get(Subsystem);
	const bool bRight = MouseEvent.GetEffectingButton() == EKeys::RightMouseButton;
	if (!Action || (!bRight && MouseEvent.GetEffectingButton() != EKeys::LeftMouseButton))
	{
		return;
	}
	if (bRight)
	{
		// The right button takes a skill off its key, or empties the hand.
		const FBSActWeapon* Shown = Chosen.IsNone() ? Action->GetActive() : FBSActionData::Get().Find(Chosen);
		int32 Off = INDEX_NONE;
		for (int32 Key = 0; Key < FBSActionData::KeyCount; ++Key) { Off = ActInBox(KeyBox(Key), Local) ? Key : Off; }
		for (const FBSActNode& Node : Shown ? Shown->Nodes : TArray<FBSActNode>())
		{
			Off = Node.bActive && ActInBox(NodeBox(Node), Local) ? Action->GetKeyOf(Shown->Id, Node.Id) : Off;
		}
		FString Said;
		if (Picked.IsNone() && Shown && Off != INDEX_NONE && !Action->SetKey(Shown->Id, Off, NAME_None, &Said)) { Subsystem->ShowError(Said); }
		Picked = NAME_None;
		return;
	}
	if (ActInBox(BSUIWindowCloseButton(FBox2f(FVector2f::ZeroVector, Group.Size)), Local))
	{
		Subsystem->SetWindowOpen(TEXT("skills"), false);
		return;
	}
	const FBSActionData& Data = FBSActionData::Get();
	FString Why;
	for (int32 Index = 0; Index < Data.Weapons.Num(); ++Index)
	{
		for (int32 Slot = 0; Slot < 2; ++Slot)
		{
			if (ActInBox(WeaponPlace(Index, Slot), Local))
			{
				Chosen = Data.Weapons[Index].Id;
				Picked = NAME_None;
				if (!Action->SetWeapon(Slot, Chosen, &Why)) { Subsystem->ShowError(Why); }
				return;
			}
		}
		if (ActInBox(WeaponRow(Index), Local))
		{
			Chosen = Data.Weapons[Index].Id;
			Picked = NAME_None;
			return;
		}
	}
	const FBSActWeapon* Weapon = Chosen.IsNone() ? Action->GetActive() : Data.Find(Chosen);
	if (!Weapon)
	{
		return;
	}
	for (int32 Key = 0; Key < FBSActionData::KeyCount; ++Key)
	{
		if (ActInBox(KeyBox(Key), Local))
		{
			if (Picked.IsNone()) { Picked = Action->GetProgress(Weapon->Id).Keys[Key]; }
			else
			{
				if (!Action->SetKey(Weapon->Id, Key, Picked, &Why)) { Subsystem->ShowError(Why); }
				Picked = NAME_None;
			}
			return;
		}
	}
	if (ActInBox(ResetButton(Group), Local))
	{
		Picked = NAME_None;
		if (!Action->Respec(Weapon->Id, &Why)) { Subsystem->ShowError(Why); }
		return;
	}
	for (const FBSActNode& Node : Weapon->Nodes)
	{
		if (ActInBox(NodeBox(Node), Local))
		{
			if (!Action->IsLearned(Weapon->Id, Node.Id))
			{
				Picked = NAME_None;
				if (!Action->Learn(Weapon->Id, Node.Id, &Why)) { Subsystem->ShowError(Why); }
				// All five keys taken: it stays in the hand, for the key he clicks next.
				else if (Node.bActive && Action->GetKeyOf(Weapon->Id, Node.Id) == INDEX_NONE) { Picked = Node.Id; }
			}
			else if (Node.bActive) { Picked = Picked == Node.Id ? FName() : Node.Id; }
			return;
		}
	}
}
