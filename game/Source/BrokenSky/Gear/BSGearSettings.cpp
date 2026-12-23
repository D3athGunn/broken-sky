#include "BSGearSettings.h"
#include "BrokenSky.h"
#include "BSGameSettings.h"
#include "BSTypes.h"
#include "HAL/IConsoleManager.h"
#include "BSItemSubsystem.h"
#include "BSItemTypes.h"
#include "Materials/MaterialInterface.h"
#include "Scalability.h"

const FName UBSGearSettings::ActiveWeaponLoop(TEXT("BSActiveWeaponLoop"));

// Weapons' effects on or off for everyone (the cost measurement switches them, BSWeaponFx): read where an effect is made.
static TAutoConsoleVariable<int32> CVarWeaponEffects(TEXT("bs.WeaponEffects"), 1,
	TEXT("1: the rare weapons show their effects (weapons-001); 0: none (for the cost measurement)."), ECVF_Default);

const TArray<FBSCreatureHeld>& UBSGearSettings::HeldOf(FName Id, const TArray<FBSCreatureHeld>& OfItsLook)
{
	// The last row of an id wins, as everywhere in the game's config.
	const TArray<FBSCreatureHeldRow>& Rows = Get()->CreatureHeld;
	static bool bChecked = false;
	if (!bChecked)
	{
		bChecked = true;
		for (const FBSCreatureHeldRow& Row : Rows)
		{
			if (!UBSCombatSettings::Get()->CreatureLooks.ContainsByPredicate([&Row](const FBSCreatureLook& Look) { return Look.Id == Row.Id; }))
			{
				UE_LOG(LogBrokenSky, Error, TEXT("BSGearSettings: the +CreatureHeld= row %s names no +CreatureLooks= row: it is never used"), *Row.Id.ToString());
			}
		}
	}
	for (int32 Index = Rows.Num() - 1; Index >= 0; --Index)
	{
		if (Rows[Index].Id == Id)
		{
			return Rows[Index].Held;
		}
	}
	return OfItsLook;
}

// ------------------------------------------------------------------------------------------------ the death fall (pig-fall-003)

const FBSDeathDrop* UBSGearSettings::DeathDropOf(FName Socket)
{
	if (Socket.IsNone())
	{
		return nullptr;
	}
	for (const FBSDeathDrop& Row : Get()->DeathDrops)
	{
		if (Row.Socket == Socket)
		{
			return &Row;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------ weapons (weapons-001)

const FBSWeaponLook* UBSGearSettings::LookOf(FName ItemId)
{
	if (ItemId.IsNone())
	{
		return nullptr;
	}
	// The rows by item, made once: the config does not change in play. The last row of an item wins.
	static TMap<FName, int32> ByItem;
	static int32 Seen = -1;
	const TArray<FBSWeaponLook>& Rows = Get()->WeaponLooks;
	if (Seen != Rows.Num())
	{
		Seen = Rows.Num();
		ByItem.Reset();
		for (int32 Index = 0; Index < Rows.Num(); ++Index)
		{
			ByItem.Add(Rows[Index].Item, Index);
		}
	}
	const int32* At = ByItem.Find(ItemId);
	return At ? &Rows[*At] : nullptr;
}

// The grip is the mesh origin and +Z runs along the piece. The broadest heroes
// carry their hands and hips low. Give their gear more width than extra length.
FVector UBSGearSettings::BodyPieceScale(FName StowedSocket, float BodyScale)
{
	static const FName Bow(TEXT("Gear_BackBow")), Staff(TEXT("Gear_BackStaff")), Crook(TEXT("Gear_BackCrook"));
	static const FName Shield(TEXT("Gear_BackShield")), Quiver(TEXT("Gear_BackQuiver"));
	BodyScale = FMath::Clamp(BodyScale, 1.f, 1.35f);
	const float Extra = BodyScale - 1.f;
	if (StowedSocket == Bow)
	{
		return FVector(BodyScale, 1.f + .45f * Extra, 1.f + .70f * Extra);
	}
	if (StowedSocket == Quiver)
	{
		return FVector(1.f + .35f * Extra);
	}
	if (StowedSocket == Staff || StowedSocket == Crook)
	{
		return FVector(1.f + .75f * Extra, 1.f + .75f * Extra, 1.f + .18f * Extra);
	}
	if (StowedSocket == Shield)
	{
		// Face normal +X. Keep Eaglewall's separate stowed reduction and heel clearance.
		return FVector(1.f + .18f * Extra, 1.f + .60f * Extra, 1.f + .18f * Extra);
	}
	// The longest hip pieces on the War Pigs already end close to the ground.
	return FVector(1.f + .8f * Extra, 1.f + .55f * Extra, 1.f + FMath::Min(.55f * Extra, .07f));
}

bool UBSGearSettings::MakePieces(FName ClassId, FName MainItem, FBSClassGear& Out)
{
	const FBSWeaponLook* Look = LookOf(MainItem);
	if (Look && Look->bBare)
	{
		return true;
	}
	const FBSClassGear* Own = UBSGameSettings::Get()->FindGear(Look && !Look->Sockets.IsNone() ? Look->Sockets : ClassId);
	if (!Look || !Own || Look->Mesh.IsNull() || Look->bOffHand)
	{
		return false;
	}
	Out.MainHand = Own->MainHand;
	Out.MainHand.Mesh = Look->Mesh;
	Out.MainHand.ItemId = MainItem;
	Out.MainHand.StowedOffset = Look->StowedOffset;
	Out.Worn = Own->Worn;
	// A pair (the skirmisher's daggers): the class's row holds one item in both hands, and so does this one.
	if (!Own->OffHand.ItemId.IsNone() && Own->OffHand.ItemId == Own->MainHand.ItemId)
	{
		Out.OffHand = Own->OffHand;
		Out.OffHand.Mesh = Look->Mesh;
		Out.OffHand.ItemId = MainItem;
		Out.OffHand.StowedOffset = Look->StowedOffset;     // the same in each hip socket's own axes (the fit measured both)
	}
	return true;
}

bool UBSGearSettings::MakeOffHand(FName ClassId, FName OffItem, FBSGearPiece& Out)
{
	const FBSWeaponLook* Look = LookOf(OffItem);
	if (!Look || !Look->bOffHand || Look->Mesh.IsNull())
	{
		return false;
	}
	const auto CarriesOne = [](const FBSClassGear* Row) { return Row && !Row->OffHand.ItemId.IsNone() && Row->OffHand.ItemId != Row->MainHand.ItemId; };
	if (!ClassId.IsNone() && !CarriesOne(UBSGameSettings::Get()->FindGear(ClassId)))
	{
		return false;
	}
	const FBSClassGear* Own = UBSGameSettings::Get()->FindGear(!Look->Sockets.IsNone() ? Look->Sockets : ClassId);
	if (!CarriesOne(Own))
	{
		return false;
	}
	Out = Own->OffHand;
	Out.Mesh = Look->Mesh;
	Out.ItemId = OffItem;
	Out.StowedOffset = Look->StowedOffset;
	return true;
}

// The tier an AI player's gear goes up to, drawn by his name and the Crowd shares (the salt keeps the weapon's draw and the
// shield's apart).
static int32 CrowdTier(const UBSGearSettings* Settings, uint32 Draw)
{
	const int32 Total = FMath::Max(Settings->CrowdUpToCommon + Settings->CrowdUpToMagic + Settings->CrowdUpToUnique + Settings->CrowdUpToElite, 1);
	const int32 Roll = static_cast<int32>(Draw % static_cast<uint32>(Total));
	return Roll < Settings->CrowdUpToCommon ? 1
		: Roll < Settings->CrowdUpToCommon + Settings->CrowdUpToMagic ? 2
		: Roll < Settings->CrowdUpToCommon + Settings->CrowdUpToMagic + Settings->CrowdUpToUnique ? 3 : 4;
}

FName UBSGearSettings::CrowdWeapon(const UObject* WorldContext, const FBSHeroIdentity& Who, int32 MostTier)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(WorldContext);
	if (!Items || Who.ClassId.IsNone() || Items->GetItemCount() == 0)
	{
		return NAME_None;
	}
	const UBSGearSettings* Settings = Get();
	const uint32 Draw = FCrc::StrCrc32(*(Who.Name + TEXT("|weapon")));
	if (MostTier <= 0)
	{
		MostTier = CrowdTier(Settings, Draw);
	}
	// The best tier up to that one which his class has at his level, then one of those by the same draw. The boss's
	// weapons (tier 5) are nobody's yet.
	TArray<FName, TInlineAllocator<16>> Best;
	int32 BestTier = 0;
	for (const FName& ItemId : Items->GetItemOrder())
	{
		const FBSItemSpec* Spec = Items->FindItem(ItemId);
		if (!Spec || Spec->EquipSlot != EBSEquipSlot::MainHand || Spec->ForClass != Who.ClassId || Spec->Tier < 1
			|| Spec->Tier > FMath::Min(MostTier, 4) || Spec->Level > FMath::Max(Who.Level, 1) || !LookOf(ItemId))
		{
			continue;
		}
		if (Spec->Tier > BestTier)
		{
			BestTier = Spec->Tier;
			Best.Reset();
		}
		if (Spec->Tier == BestTier)
		{
			Best.Add(ItemId);
		}
	}
	return Best.Num() > 0 ? Best[(Draw / 101u) % static_cast<uint32>(Best.Num())] : FName();
}

FName UBSGearSettings::CrowdShield(const UObject* WorldContext, const FBSHeroIdentity& Who, int32 MostTier)
{
	const UBSItemSubsystem* Items = UBSItemSubsystem::Get(WorldContext);
	const FBSClassGear* Own = UBSGameSettings::Get()->FindGear(Who.ClassId);
	// Only a class that carries something of its own in the other hand (the knight) carries a shield.
	if (!Items || !Own || Own->OffHand.ItemId.IsNone() || Own->OffHand.ItemId == Own->MainHand.ItemId || Items->GetItemCount() == 0)
	{
		return NAME_None;
	}
	const uint32 Draw = FCrc::StrCrc32(*(Who.Name + TEXT("|shield")));
	if (MostTier <= 0)
	{
		MostTier = CrowdTier(Get(), Draw);
	}
	TArray<FName, TInlineAllocator<16>> Best;
	int32 BestTier = 0;
	for (const FName& ItemId : Items->GetItemOrder())
	{
		const FBSItemSpec* Spec = Items->FindItem(ItemId);
		const FBSWeaponLook* Look = Spec ? LookOf(ItemId) : nullptr;
		if (!Look || !Look->bOffHand || Spec->EquipSlot != EBSEquipSlot::OffHand || (!Spec->ForClass.IsNone() && Spec->ForClass != Who.ClassId)
			|| Spec->Tier < 1 || Spec->Tier > FMath::Min(MostTier, 4) || Spec->Level > FMath::Max(Who.Level, 1))
		{
			continue;
		}
		if (Spec->Tier > BestTier)
		{
			BestTier = Spec->Tier;
			Best.Reset();
		}
		if (Spec->Tier == BestTier)
		{
			Best.Add(ItemId);
		}
	}
	return Best.Num() > 0 ? Best[(Draw / 101u) % static_cast<uint32>(Best.Num())] : FName();
}

bool UBSGearSettings::WeaponEffectsOn()
{
	return CVarWeaponEffects.GetValueOnGameThread() != 0;
}

UMaterialInterface* UBSGearSettings::OverlayOf(const FBSWeaponLook* Look)
{
	if (!Look || !WeaponEffectsOn())
	{
		return nullptr;
	}
	// The lighter one below High, as the weapons' Niagara effects shed their detail there (weapons-001).
	const bool bHigh = Scalability::GetQualityLevels().EffectsQuality >= 2;
	const FSoftObjectPath& Path = bHigh ? Look->Overlay : Look->OverlayLow;
	return Path.IsNull() ? nullptr : Cast<UMaterialInterface>(Path.TryLoad());
}
