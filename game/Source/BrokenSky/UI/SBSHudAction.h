#pragma once

#include "SBSHud.h"

/** World Reborn Online, the action combat: the crosshair, with the spread of a shot round it and a cross at each hit. */
class SBSCrosshair : public SBSHudPart
{
	BS_HUD_PART(SBSCrosshair)
protected:
	virtual void PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const override;
	virtual bool IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const override { return false; }
	virtual void Footprint(const FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, TArray<FBox2f>& Out) const override {}
};

/** The stamina, between the two weapons he carries: the one in his hands at the left, the other at the right with its key. */
class SBSStaminaBar : public SBSHudPart
{
	BS_HUD_PART(SBSStaminaBar)
protected:
	virtual void PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const override;
	virtual bool IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const override { return false; }
};

/** The weapons' window (P): the five weapons and which two he carries at the left, the chosen one's tree at the right. */
class SBSWeaponTree : public SBSHudPart
{
	BS_HUD_PART(SBSWeaponTree)
protected:
	virtual void PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const override;
	virtual bool IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const override;
	virtual void OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent) override;
private:
	/** The weapon whose tree is shown; none: the one in his hands. */
	FName Chosen;
	/** A learned skill he has clicked and now puts on a key; none: nothing in the hand. */
	FName Picked;
};
