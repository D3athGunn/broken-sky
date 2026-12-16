#include "BSGameSettings.h"
#include "BrokenSky.h"
#include "Gear/BSGearSettings.h"
#include "Gear/BSWardrobe.h"

namespace
{
	/** "Light Elf", "light_elf" and "light elf" are one race. */
	FString PlainRace(const FString& Word)
	{
		return Word.ToLower().Replace(TEXT(" "), TEXT("")).Replace(TEXT("_"), TEXT("")).Replace(TEXT("-"), TEXT(""));
	}
}

namespace
{
	const FBSHeroBody* BodyOf(const TArray<FBSHeroBody>& Rows, FName RaceId, bool bFemale)
	{
		if (RaceId.IsNone())
		{
			return nullptr;
		}
		const FString Wanted = PlainRace(RaceId.ToString());
		return Rows.FindByPredicate([&Wanted, bFemale](const FBSHeroBody& Body) { return Body.bFemale == bFemale && PlainRace(Body.Race) == Wanted; });
	}
}

const FBSHeroBody* UBSGameSettings::FindHeroBody(FName RaceId, bool bFemale, FName /*ClassId*/) const
{
	return BodyOf(HeroBodies, RaceId, bFemale);
}

const FBSHeroBody* UBSGameSettings::FindPersonBody(FName RaceId, bool bFemale) const
{
	return BodyOf(PersonBodies, RaceId, bFemale);
}

int32 UBSGameSettings::LoadBodiesAndMounts(TArray<TObjectPtr<UObject>>& Out) const
{
	int32 Missing = 0;
	TArray<FSoftObjectPath> Paths;
	UBSWardrobe::BodiesAndMounts(Paths);   // (one list: a client joined to a server loads the same, in the background)
	for (const FSoftObjectPath& Path : Paths)
	{
		if (UObject* Loaded = Path.TryLoad())
		{
			Out.AddUnique(Loaded);
		}
		else
		{
			++Missing;
			UE_LOG(LogBrokenSky, Error, TEXT("BSGameSettings: %s is named in Config/DefaultGame.ini and does not load"), *Path.ToString());
		}
	}
	return Missing;
}

const FBSClassGear* UBSGameSettings::FindGear(FName Id) const
{
	if (Id.IsNone())
	{
		return nullptr;
	}
	for (const FBSClassGear& Gear : ClassGear)
	{
		if (Gear.Id == Id)
		{
			return &Gear;
		}
	}
	return nullptr;
}

const FBSMountSpec* UBSGameSettings::FindMount(FName Id) const
{
	for (const FBSMountSpec& Spec : Mounts)
	{
		if (Spec.Id == Id)
		{
			return &Spec;
		}
	}
	return nullptr;
}
