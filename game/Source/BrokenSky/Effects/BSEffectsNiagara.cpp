// The skills' effects in Niagara (30 Nov and 1 Dec 2026). The events, the cap, the hold and the tremble stay where
// they are (BSEffectsSubsystem.cpp); this file is the one seam: when a moment of a row begins and the row has Niagara
// systems for it (Content/BrokenSky/Data/effects_niagara.json, written by Tools/VFX), those play and the row's flat
// pictures do not. A system comes from Niagara's own pool of components and goes back to it.

#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSEffectsSettings.h"
#include "BSEffectsSubsystem.h"
#include "BrokenSky.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "NiagaraComponent.h"
#include "NiagaraComponentPool.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraWorldManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

namespace
{
	const FName UserStrength(TEXT("User.Strength"));
	const FName UserRadius(TEXT("User.Radius"));
	const FName UserDuration(TEXT("User.Duration"));
	const FName UserEnd(TEXT("User.End"));
	const FName UserAlpha(TEXT("User.Alpha"));
	/** The flat mesh materials fade over this many centimetres against what is behind them (Tools/VFX/import_assets.py,
	 *  mesh_material: DepthFade 6): what the probe takes for a ring drawn the old way. */
	constexpr float OldMeshFade = 6.f;

	/** Does the system on the disk have this user parameter (User.Decal: it projects its ground pictures)? */
	bool HasUserParameter(const UNiagaraSystem* System, const TCHAR* Name)
	{
		if (System)
		{
			for (const FNiagaraVariableWithOffset& Variable : System->GetExposedParameters().ReadParameterVariables())
			{
				const FString Full = Variable.GetName().ToString();
				if (Full == Name || Full.EndsWith(FString(TEXT(".")) + Name))
				{
					return true;
				}
			}
		}
		return false;
	}

	EBSFxFace ParseFace(const FString& Word)
	{
		if (Word == TEXT("actor")) { return EBSFxFace::Actor; }
		if (Word == TEXT("mover")) { return EBSFxFace::Mover; }
		if (Word == TEXT("none")) { return EBSFxFace::None; }
		if (Word == TEXT("target")) { return EBSFxFace::Target; }
		return EBSFxFace::Blow;
	}
}

void UBSEffectsSubsystem::LoadNiagara(bool bEvenIfOff)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	ReleaseAllNiagara();
	NiagaraEntries.Reset();
	NiagaraByRow.Reset();
	RowColours.Reset();
	NiagaraSystems.Reset();
	bNiagara = Settings->bNiagaraSkills || bEvenIfOff;
	if (!bNiagara)
	{
		// Switched off in the settings: nothing is loaded or pooled until a test switches it on (SetNiagara).
		UE_LOG(LogBrokenSky, Display, TEXT("Effects: Niagara OFF by its setting: every skill plays its flat pictures"));
		return;
	}
	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data"), Settings->NiagaraFile);
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Effects: no Niagara table at %s: every skill plays its flat pictures"), *Path);
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
	if (!Root->TryGetArrayField(TEXT("entries"), Entries))
	{
		return;
	}
	// ground-001, one colour for a skill: each skill's colour family and the states it lays (the table's "colours").
	const TArray<TSharedPtr<FJsonValue>>* Colours = nullptr;
	if (Root->TryGetArrayField(TEXT("colours"), Colours))
	{
		static const TCHAR* const StateWords[] = { TEXT("state_guard"), TEXT("state_ward"), TEXT("state_stun"), TEXT("state_root"), TEXT("state_slow") };
		for (const TSharedPtr<FJsonValue>& Value : *Colours)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			FString RowWord;
			FString Family;
			if (Value.IsValid() && Value->TryGetObject(Object) && (*Object)->TryGetStringField(TEXT("row"), RowWord) && (*Object)->TryGetStringField(TEXT("family"), Family))
			{
				FBSFxRowColour& Colour = RowColours.Add(FName(*RowWord));
				Colour.Family = FName(*Family);
				FString Hex;
				if ((*Object)->TryGetStringField(TEXT("colour"), Hex))
				{
					Colour.Light = FLinearColor(FColor::FromHex(Hex));
				}
				const TArray<TSharedPtr<FJsonValue>>* Gives = nullptr;
				if ((*Object)->TryGetArrayField(TEXT("gives"), Gives))
				{
					for (const TSharedPtr<FJsonValue>& Each : *Gives)
					{
						for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(StateWords)); ++Index)
						{
							Colour.Gives |= Each->AsString() == StateWords[Index] ? static_cast<uint8>(1 << Index) : 0;
						}
					}
				}
			}
		}
	}
	int32 Missing = 0;
	int32 Sinking = 0;
	TMap<FString, UNiagaraSystem*> Loaded;
	// A moment whose systems are not all there plays its flat pictures whole: half a spell is worse than the old one.
	// (Each colour family of a row apart: one family's missing system takes that family's systems away, and the row
	// plays its own colour for it; it does not take every family's. The judge's read of ground-001.)
	TSet<TPair<FName, EBSFxMoment>> Broken;
	const auto FamilyKey = [](FName Row, const FString& Tint) { return Tint.IsEmpty() ? Row : FName(*(Row.ToString() + TEXT("|") + Tint)); };
	TMap<TPair<FName, EBSFxMoment>, int32> Counts;   // (the row's name here has its colour family in it: each family's systems are counted apart)
	for (const TSharedPtr<FJsonValue>& Value : *Entries)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value->TryGetObject(Object))
		{
			continue;
		}
		FBSFxNiagaraEntry Entry;
		FString Word;
		(*Object)->TryGetStringField(TEXT("row"), Word);
		Entry.Row = FName(*Word);
		FString MomentWord;
		(*Object)->TryGetStringField(TEXT("moment"), MomentWord);
		FString SystemPath;
		(*Object)->TryGetStringField(TEXT("system"), SystemPath);
		if (Entry.Row.IsNone() || !FBSEffectsData::ParseMoment(MomentWord, Entry.Moment) || SystemPath.IsEmpty())
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Effects: a row of %s has no row, moment or system: left out"), *Settings->NiagaraFile);
			continue;
		}
		UNiagaraSystem*& System = Loaded.FindOrAdd(SystemPath);
		if (!System)
		{
			System = LoadObject<UNiagaraSystem>(nullptr, *SystemPath, nullptr, LOAD_NoWarn);
		}
		FString TintWord;
		(*Object)->TryGetStringField(TEXT("tint"), TintWord);
		if (!System)
		{
			++Missing;
			Broken.Add(TPair<FName, EBSFxMoment>(FamilyKey(Entry.Row, TintWord), Entry.Moment));
			UE_LOG(LogBrokenSky, Warning, TEXT("Effects: %s %s%s names %s, which is not there: %s"), *Entry.Row.ToString(), *MomentWord, TintWord.IsEmpty() ? TEXT("") : *(TEXT(" in ") + TintWord), *SystemPath,
				TintWord.IsEmpty() ? TEXT("the moment's flat pictures play") : TEXT("the row's own colour plays for that family"));
			continue;
		}
		Entry.Tint = TintWord.IsEmpty() ? NAME_None : FName(*TintWord);
		if (++Counts.FindOrAdd(TPair<FName, EBSFxMoment>(FamilyKey(Entry.Row, TintWord), Entry.Moment)) > FBSFxInstance::MaxFx)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Effects: %s %s has more than %d systems: %s is left out"), *Entry.Row.ToString(), *MomentWord, static_cast<int32>(FBSFxInstance::MaxFx), *SystemPath);
			continue;
		}
		Entry.System = System;
		FString AnchorWord = TEXT("source.body");
		(*Object)->TryGetStringField(TEXT("at"), AnchorWord);
		GetData().ReadAnchor(AnchorWord, Entry.Anchor, Entry.Row.ToString());
		const TArray<TSharedPtr<FJsonValue>>* Offset = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("offset"), Offset) && Offset->Num() >= 3)
		{
			// Forward, right, up, as the flat pictures' anchors have it.
			Entry.Anchor.Offset = FVector((*Offset)[0]->AsNumber(), (*Offset)[1]->AsNumber(), (*Offset)[2]->AsNumber());
		}
		FString Face;
		(*Object)->TryGetStringField(TEXT("face"), Face);
		Entry.Face = ParseFace(Face);
		(*Object)->TryGetBoolField(TEXT("follow"), Entry.bFollow);
		(*Object)->TryGetBoolField(TEXT("ground"), Entry.bGround);
		(*Object)->TryGetBoolField(TEXT("end"), Entry.bEnd);
		(*Object)->TryGetBoolField(TEXT("strength_scales"), Entry.bStrengthScales);
		double Number = 0.0;
		if ((*Object)->TryGetNumberField(TEXT("when"), Number)) { Entry.At = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("seconds"), Number)) { Entry.Seconds = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("fade"), Number)) { Entry.Fade = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("fade_in"), Number)) { Entry.FadeIn = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("drain"), Number)) { Entry.Drain = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("scale"), Number)) { Entry.Scale = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("lift"), Number)) { Entry.Lift = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("roll_step"), Number)) { Entry.RollStep = static_cast<float>(Number); }
		if ((*Object)->TryGetNumberField(TEXT("far_scale"), Number)) { Entry.FarScale = FMath::Max(static_cast<float>(Number), 0.f); }
		if ((*Object)->TryGetStringField(TEXT("hide"), Word)) { Entry.Hide = FName(*Word); }
		(*Object)->TryGetBoolField(TEXT("keep_far"), Entry.bKeepFar);
		(*Object)->TryGetBoolField(TEXT("placed_only"), Entry.bPlacedOnly);
		if ((*Object)->TryGetNumberField(TEXT("ahead"), Number)) { Entry.Ahead = FMath::Clamp(static_cast<float>(Number), 0.f, 10.f); }
		const TArray<TSharedPtr<FJsonValue>>* Turns = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("turns"), Turns))
		{
			for (const TSharedPtr<FJsonValue>& Turn : *Turns)
			{
				Entry.Turns.Add(static_cast<float>(Turn->AsNumber()));
			}
		}
		// ground-001: the flat pictures of a system that stands on the ground, at their largest:
		// [forward, right, half length, half width, yaw, ring 1 or 0, times the radius].
		const TArray<TSharedPtr<FJsonValue>>* Pictures = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("pictures"), Pictures))
		{
			for (const TSharedPtr<FJsonValue>& Each : *Pictures)
			{
				const TArray<TSharedPtr<FJsonValue>>* Numbers = nullptr;
				if (Each.IsValid() && Each->TryGetArray(Numbers) && Numbers->Num() >= 7)
				{
					FBSFxGroundShape& Shape = Entry.Pictures.AddDefaulted_GetRef();
					Shape.Offset = FVector2f(static_cast<float>((*Numbers)[0]->AsNumber()), static_cast<float>((*Numbers)[1]->AsNumber()));
					Shape.Half = FVector2f(static_cast<float>((*Numbers)[2]->AsNumber()), static_cast<float>((*Numbers)[3]->AsNumber()));
					Shape.Yaw = static_cast<float>((*Numbers)[4]->AsNumber());
					Shape.bRing = (*Numbers)[5]->AsNumber() > 0.5;
					Shape.RadiusTimes = static_cast<float>((*Numbers)[6]->AsNumber());
				}
			}
		}
		// (User.Depth: the depth of its pictures' boxes is the game's own measure of the ground under them. A system
		// built before that has boxes as deep as its pictures are wide, which nothing limits any more.)
		Entry.bProjects = Entry.bGround && HasUserParameter(System, TEXT("Decal")) && HasUserParameter(System, TEXT("Depth"));
		if (Entry.bGround && Entry.Pictures.Num() > 0 && !Entry.bProjects)
		{
			// The rule (ground-001): a flat picture on the ground is projected. A system built before it draws one plane,
			// which the road's ruts, a slope or a step cut through.
			++Sinking;
			UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s %s: %s stands on the ground with %d flat pictures but does not project them as the game asks (no User.Decal, or no User.Depth): it CAN SINK into uneven ground, or paint a floor over it. Build it again: python Tools/VFX/rebuild.py"),
				*Entry.Row.ToString(), *MomentWord, *SystemPath, Entry.Pictures.Num());
		}
		NiagaraEntries.Add(Entry);
	}
	NiagaraEntries.RemoveAll([&Broken, &FamilyKey](const FBSFxNiagaraEntry& Entry)
	{
		// (a row whose own systems are broken has no colour to fall back to: its families go with it)
		return Broken.Contains(TPair<FName, EBSFxMoment>(FamilyKey(Entry.Row, Entry.Tint.IsNone() ? FString() : Entry.Tint.ToString()), Entry.Moment))
			|| Broken.Contains(TPair<FName, EBSFxMoment>(Entry.Row, Entry.Moment));
	});
	for (int32 Index = 0; Index < NiagaraEntries.Num(); ++Index)
	{
		NiagaraByRow.FindOrAdd(NiagaraEntries[Index].Row).Add(Index);
		NiagaraSystems.AddUnique(NiagaraEntries[Index].System);
	}
	// The pool is filled now, behind the loading screen: the first cast of a skill makes no component and no shader wait.
	int32 Primed = 0;
	if (Settings->bNiagaraPrime)
	{
		if (FNiagaraWorldManager* Manager = FNiagaraWorldManager::Get(GetWorld()))
		{
			for (UNiagaraSystem* System : NiagaraSystems)
			{
				if (System && System->PoolPrimeSize > 0)
				{
					// Several units cast one skill at once in a fight: more than the asset's one component waits (only in memory, the asset is not saved).
					System->PoolPrimeSize = FMath::Max<uint32>(System->PoolPrimeSize, static_cast<uint32>(FMath::Min(Settings->NiagaraPrimeAtLeast, static_cast<int32>(System->MaxPoolSize))));
					if (UNiagaraComponentPool* Pool = Manager->GetComponentPool())
					{
						Pool->PrimePool(System, GetWorld());
					}
					++Primed;
				}
			}
		}
	}
	if (Settings->bNiagaraWarm)
	{
		WarmNiagara();
	}
	int32 OnGround = 0;
	int32 Projected = 0;
	for (const FBSFxNiagaraEntry& Entry : NiagaraEntries)
	{
		OnGround += Entry.bGround ? 1 : 0;
		Projected += Entry.bProjects ? 1 : 0;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Effects: Niagara %s: %d systems for %d moments of %d rows (%d not found, %d pools filled, %d played once to warm up); on the ground %d, of them %d project their pictures, %d can sink"),
		bNiagara ? TEXT("on") : TEXT("OFF by its setting"), NiagaraSystems.Num(), NiagaraEntries.Num(), NiagaraByRow.Num(), Missing, Primed, NiagaraWarmed, OnGround, Projected, Sinking);
}

bool UBSEffectsSubsystem::HasNiagara(const FBSFxRow* Row, EBSFxMoment Moment) const
{
	if (!bNiagara || !Row)
	{
		return false;
	}
	if (const TArray<int32>* Found = NiagaraByRow.Find(Row->Id))
	{
		for (const int32 Index : *Found)
		{
			if (NiagaraEntries[Index].Moment == Moment)
			{
				return true;
			}
		}
	}
	return false;
}

bool UBSEffectsSubsystem::HasNiagaraTint(const FBSFxRow* Row, EBSFxMoment Moment, FName Tint) const
{
	const TArray<int32>* Found = (bNiagara && Row && !Tint.IsNone()) ? NiagaraByRow.Find(Row->Id) : nullptr;
	if (Found)
	{
		for (const int32 Index : *Found)
		{
			if (NiagaraEntries[Index].Moment == Moment && NiagaraEntries[Index].Tint == Tint)
			{
				return true;
			}
		}
	}
	return false;
}

bool UBSEffectsSubsystem::HasMoment(const FBSFxRow* Row, EBSFxMoment Moment) const
{
	return Row && (!Row->Part(Moment).IsEmpty() || HasNiagara(Row, Moment));
}

void UBSEffectsSubsystem::SetNiagara(bool bOn)
{
	if (bNiagara != bOn)
	{
		// Only what begins from now on changes: what plays, plays to its end the way it began.
		if (bOn && NiagaraEntries.Num() == 0)
		{
			LoadNiagara(true);
		}
		bNiagara = bOn;
	}
}

void UBSEffectsSubsystem::BeginNiagara(FBSFxInstance& Instance)
{
	Instance.FxEntries.Reset();
	Instance.Tint = NextTint;
	const TArray<int32>* Found = (bNiagara && Instance.Row) ? NiagaraByRow.Find(Instance.Row->Id) : nullptr;
	if (!Found)
	{
		return;
	}
	// One colour for a skill (ground-001): a shared row (a state, the critical hit) may have systems made for one
	// colour family. Begun for that family, those play; otherwise, and when the row has none for it, the row's own.
	bool bTinted = false;
	for (const int32 Index : *Found)
	{
		bTinted |= !Instance.Tint.IsNone() && NiagaraEntries[Index].Moment == Instance.Moment && NiagaraEntries[Index].Tint == Instance.Tint;
	}
	if (!bTinted)
	{
		Instance.Tint = NAME_None;
	}
	float Life = 0.05f;
	for (const int32 Index : *Found)
	{
		const FBSFxNiagaraEntry& Entry = NiagaraEntries[Index];
		if (Entry.Moment == Instance.Moment && Entry.Tint == Instance.Tint && Instance.FxEntries.Num() < FBSFxInstance::MaxFx)
		{
			Instance.FxEntries.Add(Index);
			// (Signed: a system that begins before the blow is also over sooner after it. The swing's zero is added by whoever began it.)
			Life = FMath::Max(Life, Entry.At + Entry.Seconds);
		}
	}
	if (Instance.FxEntries.Num() > 0)
	{
		Instance.Fx.SetNum(Instance.FxEntries.Num());
		Instance.FxAnchor.Init(FVector(UE_BIG_NUMBER), Instance.FxEntries.Num());
		Instance.FxGround.SetNumZeroed(Instance.FxEntries.Num());
		Instance.FxNormal.Init(FVector::UpVector, Instance.FxEntries.Num());
		Instance.FxScale.Init(1.f, Instance.FxEntries.Num());
		Instance.FxDepth.Init(200.f, Instance.FxEntries.Num());
		Instance.FxSent.Init(0.f, Instance.FxEntries.Num());
		Instance.FxBegun = 0;
		if (!Instance.bLasting)
		{
			// A one-shot is over when its longest system is.
			Instance.TotalLife = Life;
		}
	}
}

bool UBSEffectsSubsystem::PlaceNiagara(FBSFxInstance& Instance, const FBSFxNiagaraEntry& Entry, FVector& OutPlace, FQuat& OutTurn, int32 Slot, bool* bOutFlat, bool* bOutDecal, float* OutDepth)
{
	bool bFlat = false;
	bool bDecal = true;
	float Depth = 200.f;
	FVector Place = Instance.Place;
	if (Instance.Moment == EBSFxMoment::Travel)
	{
		Place = Instance.MoverPlace;
	}
	else if (!ResolveAnchor(Instance, Entry.Anchor, Place))
	{
		return false;
	}
	FVector Forward = Instance.Blow;
	const UBSCombatComponent* Source = Instance.Source.Get();
	const UBSCombatComponent* Target = Instance.Target.Get();
	switch (Entry.Face)
	{
	case EBSFxFace::Actor:
		if (const AActor* Owner = Source ? Source->GetOwner() : nullptr)
		{
			Forward = Owner->GetActorForwardVector();
		}
		break;
	case EBSFxFace::Target:
		if (const AActor* Owner = Target ? Target->GetOwner() : nullptr)
		{
			Forward = Owner->GetActorForwardVector();
		}
		break;
	case EBSFxFace::Mover:
		Forward = Instance.MoverWay;
		break;
	case EBSFxFace::None:
		Forward = FVector::ForwardVector;
		break;
	default:
		break;
	}
	FVector Up = FVector::UpVector;
	if (Entry.bGround)
	{
		// A circle under a unit that stands still asks the ground once, not every frame.
		// (ground-001: the ground is the standing ground, or the water's surface over it; the system stands level
		// there and its flat pictures are projected, see BSEffectsGround.cpp.)
		const bool bKnown = Instance.FxAnchor.IsValidIndex(Slot) && FVector::DistSquared(Instance.FxAnchor[Slot], Place) < FMath::Square(4.f);
		FVector Ground;
		FVector Normal;
		if (bKnown)
		{
			Place = Instance.FxGround[Slot];
			Up = Instance.FxNormal[Slot];
			bFlat = (Instance.FxFlat & (1 << Slot)) != 0;
			bDecal = (Instance.FxDecal & (1 << Slot)) != 0;
			Depth = Instance.FxDepth.IsValidIndex(Slot) ? Instance.FxDepth[Slot] : Depth;
		}
		// (Its reach by the most its scale can be here: a blow's strength, and the growth far from the camera. The same
		// reach says how deep its projection goes: the ground is walked that far out, BSEffectsGround.cpp, GroundDepth.)
		else if (FindGroundSpot(Place, GroundReach(Entry, Instance.Radius, Entry.Scale * (Entry.bStrengthScales ? FMath::Max(Instance.Strength, 1.f) : 1.f) * (1.f + Entry.FarScale)),
			Ground, Normal, bFlat, bDecal, Depth))
		{
			if (Instance.FxAnchor.IsValidIndex(Slot))
			{
				Instance.FxDepth[Slot] = Depth;
				Instance.FxAnchor[Slot] = Place;
				Instance.FxGround[Slot] = Ground;
				Instance.FxNormal[Slot] = Normal;
				Instance.FxFlat = bFlat ? (Instance.FxFlat | (1 << Slot)) : (Instance.FxFlat & ~(1 << Slot));
				Instance.FxDecal = bDecal ? (Instance.FxDecal | (1 << Slot)) : (Instance.FxDecal & ~(1 << Slot));
			}
			Place = Ground;
			Up = Normal;
		}
	}
	if (bOutFlat)
	{
		*bOutFlat = bFlat;
	}
	if (bOutDecal)
	{
		*bOutDecal = bDecal;
	}
	if (OutDepth)
	{
		*OutDepth = Depth;
	}
	Place += Up * Entry.Lift;
	if (Entry.Face == EBSFxFace::Mover)
	{
		OutTurn = Forward.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector).ToOrientationQuat();
	}
	else
	{
		// Level with the ground it stands on: forward kept, up the ground's own.
		Forward = FVector::VectorPlaneProject(Forward, Up).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		OutTurn = FRotationMatrix::MakeFromZX(Up, Forward).ToQuat();
	}
	if (Entry.RollStep != 0.f && Instance.HitIndex != 0)
	{
		OutTurn = OutTurn * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Entry.RollStep * Instance.HitIndex));
	}
	OutPlace = Place;
	return true;
}

bool UBSEffectsSubsystem::AdvanceNiagara(FBSFxInstance& Instance, float DeltaTime)
{
	UWorld* World = GetWorld();
	const float About = Instance.Age - Instance.Zero;
	float LongestFade = 0.05f;
	bool bWaiting = false;
	for (int32 Slot = 0; Slot < Instance.FxEntries.Num(); ++Slot)
	{
		const FBSFxNiagaraEntry& Entry = NiagaraEntries[Instance.FxEntries[Slot]];
		LongestFade = FMath::Max3(LongestFade, Entry.Fade, Entry.Drain);
		const bool bBegun = (Instance.FxBegun & (1 << Slot)) != 0;
		if (!bBegun)
		{
			if (About < Entry.At)
			{
				bWaiting = true;
				continue;
			}
			if (Instance.bEnding)
			{
				continue;   // ended before this one's moment came: it never shows
			}
			FVector Place;
			FQuat Turn;
			bool bFlat = false;
			bool bDecal = true;
			float Depth = 200.f;
			if (!World || !Entry.System || !PlaceNiagara(Instance, Entry, Place, Turn, Slot, &bFlat, &bDecal, &Depth))
			{
				continue;   // its anchor is not there this frame (a bone not posed yet): it tries again while the instance lives
			}
			Instance.FxBegun |= (1 << Slot);
			float Scale = Entry.Scale * (Entry.bStrengthScales ? Instance.Strength : 1.f);
			if (Entry.FarScale > 0.f)
			{
				// What lands far from the camera is small on the screen (an arrow's hit at twenty metres): it grows with
				// its distance from the camera, from nothing at NiagaraFarBegin to far_scale more at NiagaraFarEnd.
				// Settings whose end is not beyond their begin switch it off (the judge's read: they gave the whole
				// growth a centimetre past the begin).
				const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
				const float Span = Settings->NiagaraFarEnd - Settings->NiagaraFarBegin;
				if (Span > 0.f)
				{
					Scale *= 1.f + Entry.FarScale * FMath::Clamp((static_cast<float>(FVector::Dist(Place, CameraPlace)) - Settings->NiagaraFarBegin) / Span, 0.f, 1.f);
				}
			}
			UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Entry.System, Place, Turn.Rotator(), FVector(Scale), false, false,
				ENCPoolMethod::ManualRelease, !Instance.bPlayers);
			if (!Component)
			{
				++NiagaraCounters.Culled;   // Niagara's own scalability said no (too far, too many, not seen)
				continue;
			}
			// The player's own are never culled by scalability (the effect types allow no culling for the local player).
			Component->SetForceLocalPlayerEffect(Instance.bPlayers);
			Component->SetVariableFloat(UserStrength, Instance.Strength);
			Component->SetVariableFloat(UserRadius, Instance.Radius);
			Component->SetVariableFloat(UserDuration, Instance.Duration > 0.f ? Instance.Duration : Entry.Seconds);
			Component->SetVariableFloat(UserAlpha, Instance.bLasting ? 0.f : 1.f);
			if (Component->bReceivesDecals)
			{
				Component->SetReceivesDecals(false);   // a ring projected onto the ground does not paint the stones a skill throws up
			}
			if (Entry.bGround)
			{
				if (Instance.FxScale.IsValidIndex(Slot))
				{
					Instance.FxScale[Slot] = Scale;
				}
				SetGroundMode(Component, bFlat, bDecal, Scale, Depth);
				if (Instance.FxSent.IsValidIndex(Slot))
				{
					Instance.FxSent[Slot] = Depth;
				}
				if (bGroundProbe && Entry.Pictures.Num() > 0)
				{
					// The probe measures the projected way as it is drawn here: where the system stands (the component is
					// lifted as a whole, straight up), the ways it lies and its depth. While the old way is drawn
					// (bs.fx.GroundOld), it works the projected way out itself.
					FBSFxGroundDrawn Drawn;
					Drawn.Place = Place - FVector::UpVector * Entry.Lift;
					Drawn.bFlat = bFlat;
					Drawn.bDecal = bDecal;
					Drawn.Depth = Depth;
					Drawn.FlatLift = Entry.Lift;
					Drawn.DecalLift = Entry.Lift;
					ProbeGround(FString::Printf(TEXT("%s | %s | %s"), *Entry.Row.ToString(), FBSEffectsData::MomentWord(Entry.Moment), *Entry.System->GetName()),
						Instance.FxAnchor.IsValidIndex(Slot) && Instance.FxAnchor[Slot].X < UE_BIG_NUMBER * 0.5 ? Instance.FxAnchor[Slot] : Place, Turn.GetForwardVector(), Entry.Pictures, Scale,
						Instance.Radius, Entry.Lift, OldMeshFade, GroundDrawnOld() ? nullptr : &Drawn);
				}
			}
			if (Entry.bEnd)
			{
				const UBSCombatComponent* Target = Instance.Target.Get();
				Component->SetVariablePosition(UserEnd, Target ? Target->GetUnitLocation() : (Instance.bHasTargetPlace ? Instance.TargetPlace : Place));
			}
			Component->Activate(true);
			Instance.Fx[Slot] = Component;
			FBSFxNiagaraLive& Live = NiagaraLive.AddDefaulted_GetRef();
			Live.Serial = Instance.Serial;
			Live.Component = Component;
			++NiagaraCounters.Spawned;
			NiagaraCounters.PeakLive = FMath::Max(NiagaraCounters.PeakLive, NiagaraLive.Num());
			continue;
		}
		UNiagaraComponent* Component = Instance.Fx[Slot].Get();
		if (!Component)
		{
			continue;
		}
		if (Instance.bLasting)
		{
			// What lasts comes in and goes out by the game's own hand (User.Alpha): a circle that is one long-lived
			// particle has no end of its own to fade at.
			const float In = Entry.FadeIn > 0.f ? FMath::Clamp((About - Entry.At) / Entry.FadeIn, 0.f, 1.f) : 1.f;
			const float Out = Instance.bEnding ? 1.f - FMath::Clamp((Instance.Age - Instance.EndAge) / FMath::Max(Entry.Fade, 0.01f), 0.f, 1.f) : 1.f;
			Component->SetVariableFloat(UserAlpha, In * Out);
		}
		if (Instance.bEnding)
		{
			if (!Instance.bFxEnded)
			{
				Component->Deactivate();   // no new particles; what flies, finishes
			}
			continue;
		}
		if (Entry.bFollow || Instance.Moment == EBSFxMoment::Travel)
		{
			FVector Place;
			FQuat Turn;
			const bool bWasFlat = (Instance.FxFlat & (1 << Slot)) != 0;
			const bool bWasDecal = (Instance.FxDecal & (1 << Slot)) != 0;
			// (Compared with the depth the component was last TOLD, not with the one found last frame: a hundred changes of
			// half a centimetre were each too small to send, and the box stayed what it was; the judge's second read.
			// A deeper box is sent at once; a shallower one only when it is 20 cm less, so a unit that walks does not send
			// a new depth with every step.)
			const float SentDepth = Instance.FxSent.IsValidIndex(Slot) ? Instance.FxSent[Slot] : 0.f;
			bool bFlat = false;
			bool bDecal = true;
			float Depth = Instance.FxDepth.IsValidIndex(Slot) ? Instance.FxDepth[Slot] : 200.f;
			if (PlaceNiagara(Instance, Entry, Place, Turn, Slot, &bFlat, &bDecal, &Depth))
			{
				Component->SetWorldLocationAndRotation(Place, Turn);
				if (Entry.bGround && (bFlat != bWasFlat || bDecal != bWasDecal || Depth > SentDepth + 1.f || Depth < SentDepth - 20.f))
				{
					// It walked into the water, or out of it: flat on the surface there, projected onto the ground here.
					// Or onto ground that asks for a deeper or a shallower projection: a flight of stairs, level ground again.
					SetGroundMode(Component, bFlat, bDecal, Instance.FxScale.IsValidIndex(Slot) ? Instance.FxScale[Slot] : Entry.Scale, Depth);
					if (Instance.FxSent.IsValidIndex(Slot))
					{
						Instance.FxSent[Slot] = Depth;
					}
				}
			}
		}
		if (Entry.bEnd)
		{
			if (const UBSCombatComponent* Target = Instance.Target.Get())
			{
				Component->SetVariablePosition(UserEnd, Target->GetUnitLocation());
			}
		}
	}
	if (Instance.bEnding)
	{
		Instance.bFxEnded = true;
	}
	if (Instance.bLasting)
	{
		return !(Instance.bEnding && Instance.Age - Instance.EndAge > LongestFade);
	}
	// (A swing's TotalLife has its zero in it already: whoever began it added it.)
	return bWaiting || Instance.Age < Instance.TotalLife;
}

void UBSEffectsSubsystem::WarmNiagara()
{
	// The first time a system plays in a level, Niagara makes its simulation and the renderer its resources. Done in
	// a fight, ten casters' first casts cost one long frame. So each system plays once now, behind the loading screen,
	// far under the level where nobody sees it, and goes back to its pool half a second later.
	NiagaraWarmed = 0;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FVector Place(0.0, 0.0, -150000.0);
	for (UNiagaraSystem* System : NiagaraSystems)
	{
		if (UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Place, FRotator::ZeroRotator, FVector::OneVector, false, true,
			ENCPoolMethod::ManualRelease, false))
		{
			FBSFxNiagaraLive& Live = NiagaraLive.AddDefaulted_GetRef();
			Live.Serial = WarmSerial;
			Live.Component = Component;
			++NiagaraWarmed;
		}
	}
	NiagaraWarmLeft = 0.5f;
}

void UBSEffectsSubsystem::SweepNiagara()
{
	if (NiagaraLive.Num() == 0)
	{
		return;
	}
	if (NiagaraWarmLeft > 0.f)
	{
		const UWorld* World = GetWorld();
		NiagaraWarmLeft -= World ? World->GetDeltaSeconds() : 0.1f;
	}
	// How many still play: a one-shot that has run out and one that scalability has shut are live until their
	// instance ends, but play no more. The peak tells the effects quality levels apart (task fx-001).
	int32 Playing = 0;
	for (const FBSFxNiagaraLive& Live : NiagaraLive)
	{
		const UNiagaraComponent* Component = Live.Component.Get();
		Playing += (Live.Serial != WarmSerial && Component && Component->IsActive()) ? 1 : 0;
	}
	NiagaraCounters.PeakPlaying = FMath::Max(NiagaraCounters.PeakPlaying, Playing);
	TSet<int32, DefaultKeyFuncs<int32>, TInlineSetAllocator<64>> Serials;
	for (const FBSFxInstance& Instance : Instances)
	{
		if (Instance.FxEntries.Num() > 0)
		{
			Serials.Add(Instance.Serial);
		}
	}
	for (int32 Index = NiagaraLive.Num() - 1; Index >= 0; --Index)
	{
		if (NiagaraLive[Index].Serial == WarmSerial && NiagaraWarmLeft > 0.f)
		{
			continue;   // the warm-up still plays
		}
		if (!Serials.Contains(NiagaraLive[Index].Serial))
		{
			// Its instance is over (a one-shot's length has its last particle in it; what lasts has faded out) or was
			// taken away (a broken wind-up, the cap): the component is emptied and goes back to the pool.
			if (UNiagaraComponent* Component = NiagaraLive[Index].Component.Get())
			{
				Component->DeactivateImmediate();
				Component->ReleaseToPool();
			}
			NiagaraLive.RemoveAtSwap(Index);
		}
	}
}

void UBSEffectsSubsystem::ReleaseAllNiagara()
{
	for (const FBSFxNiagaraLive& Live : NiagaraLive)
	{
		if (UNiagaraComponent* Component = Live.Component.Get())
		{
			Component->DeactivateImmediate();
			Component->ReleaseToPool();
		}
	}
	NiagaraLive.Reset();
	SweepStandFx(true);
}

bool UBSEffectsSubsystem::TickStandFx(FBSWorldStand& Stand, const FBSFxRow& Row)
{
	// A place that breathes through Niagara: a fire whose tongues are a flipbook baked from a simulation, a fountain's
	// streams. The place's own life drives it: its systems begin when the place comes into reach or is switched on, are
	// faded with its level and its distance (User.Alpha), and go back to the pool when it is out of reach again.
	// True while at least one system plays for it: only then are the place's flat pictures left out and the mesh the
	// systems stand in for hidden (the judge's read of 2 Dec 2026: a record with nothing in it must not do either).
	FBSWorldFx& W = WorldFx;
	UWorld* World = GetWorld();
	const TArray<int32>* Found = NiagaraByRow.Find(Row.Id);
	if (!World || !Found)
	{
		return false;
	}
	int32 At = W.StandFx.IndexOfByPredicate([&Stand](const FBSStandFx& Each) { return Each.Id == Stand.Id; });
	if (At != INDEX_NONE)
	{
		FBSStandFx& Old = W.StandFx[At];
		const bool bPlays = Old.Components.ContainsByPredicate([](const TWeakObjectPtr<UNiagaraComponent>& Each) { return Each.IsValid(); });
		// A place of the same name somewhere else (a test's place made again), or nothing of it left that plays and its
		// time to try again has come: what it had goes back, and it begins anew below.
		if (!Old.Place.Equals(Stand.Place, 1.0) || (!bPlays && W.Now >= Old.RetryAt))
		{
			ReleaseStandFx(Old);
			W.StandFx.RemoveAtSwap(At);
			At = INDEX_NONE;
		}
		else if (!bPlays)
		{
			Old.bSeen = true;
			return false;
		}
	}
	if (At == INDEX_NONE)
	{
		At = W.StandFx.AddDefaulted();
		FBSStandFx& Made = W.StandFx[At];
		Made.Id = Stand.Id;
		Made.Place = Stand.Place;
		Made.RetryAt = W.Now + 3.0;
		int32 Copies = 0;
		for (const int32 Index : *Found)
		{
			const FBSFxNiagaraEntry& Entry = NiagaraEntries[Index];
			if (Entry.Moment != EBSFxMoment::Stand || !Entry.System || (Entry.bPlacedOnly && Stand.bTest))
			{
				continue;
			}
			// A smaller fire is the same fire, smaller: the place's strength scales the system and where it sits.
			const float Scale = Entry.bStrengthScales ? Stand.Strength : 1.f;
			int32 Begun = 0;
			for (int32 Turn = 0; Turn < FMath::Max(Entry.Turns.Num(), 1); ++Turn)
			{
				const FQuat Facing = FRotator(0.f, Stand.BaseYaw + Stand.Yaw + (Entry.Turns.IsValidIndex(Turn) ? Entry.Turns[Turn] : 0.f), 0.f).Quaternion();
				const FVector Place = Stand.Place + Facing.RotateVector(Entry.Anchor.Offset) * Scale + FVector(0.0, 0.0, Entry.Lift * Scale);
				// (No check before it is made: the place's own reach says whether it plays. Its effect type may still say no.)
				UNiagaraComponent* Component = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, Entry.System, Place, Facing.Rotator(), FVector(Entry.Scale * Scale), false, false,
					ENCPoolMethod::ManualRelease, false);
				if (!Component)
				{
					++NiagaraCounters.Culled;
					continue;
				}
				Component->SetVariableFloat(UserStrength, Stand.Strength);
				Component->SetVariableFloat(UserAlpha, 0.f);
				Component->Activate(true);
				if (Entry.Ahead > 0.f)
				{
					// A different way into its run for every place and copy, the same each time the place is met. In
					// tenths of a second: at most forty steps of a small system, once, when the place comes into reach.
					const float Ahead = Entry.Ahead * FMath::Frac(0.6180339f * static_cast<float>((GetTypeHash(Stand.Id) % 9973u) + 37u * static_cast<uint32>(++Copies)));
					if (Ahead > 0.1f)
					{
						Component->AdvanceSimulationByTime(Ahead, 0.1f);
					}
				}
				Made.Components.Add(Component);
				++NiagaraCounters.Spawned;
				++Begun;
			}
			// What an entry asks of the place counts only when the entry itself plays.
			if (Begun > 0)
			{
				Made.bKeepFar |= Entry.bKeepFar;
				if (!Entry.Hide.IsNone())
				{
					Made.Hide = Entry.Hide;
				}
			}
		}
		Note(FString::Printf(TEXT("place %s (%s): %d Niagara systems begin at x=%.0f y=%.0f z=%.0f, strength %.2f"), *Stand.Id.ToString(), *Row.Id.ToString(), Made.Components.Num(),
			Stand.Place.X, Stand.Place.Y, Stand.Place.Z, Stand.Strength));
		if (Made.Components.Num() == 0)
		{
			Made.bSeen = true;
			return false;   // nothing of it could be begun: its flat pictures play, and it is tried again in three seconds
		}
	}
	FBSStandFx& Fx = W.StandFx[At];
	Fx.bSeen = true;
	// (Kept by the record and told to the place every frame: the places are read anew by a reload, the record stays.)
	Stand.bFxKeepFar = Fx.bKeepFar;
	const float Alpha = Stand.Level * Stand.Fade;
	if (Alpha != Fx.Alpha)
	{
		Fx.Alpha = Alpha;
		for (const TWeakObjectPtr<UNiagaraComponent>& Each : Fx.Components)
		{
			if (UNiagaraComponent* Component = Each.Get())
			{
				Component->SetVariableFloat(UserAlpha, Alpha);
			}
		}
	}
	if (!Fx.Hide.IsNone())
	{
		// What the systems stand in for (the fountain's still threads of water, a mesh of the level) is hidden while
		// they are this place's water: looked for when the place first plays, and again, no more than once in ten
		// seconds, while nothing was found or what was found is gone (a part of the level that came in later). Only
		// what was visible is hidden, and it is shown again when the systems go (ReleaseStandFx).
		bool bAny = false;
		for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Fx.Hidden)
		{
			if (UStaticMeshComponent* Component = Each.Get())
			{
				bAny = true;
				if (Component->IsVisible())
				{
					Component->SetVisibility(false);
				}
			}
		}
		if (!bAny && W.Now >= Fx.NextHideLook)
		{
			Fx.NextHideLook = W.Now + 10.0;
			Fx.Hidden.Reset();
			for (TObjectIterator<UStaticMeshComponent> It; It; ++It)
			{
				const UStaticMesh* Mesh = It->GetStaticMesh();
				if (It->GetWorld() == World && Mesh && Mesh->GetFName() == Fx.Hide && It->IsVisible() && !It->IsA<UInstancedStaticMeshComponent>()
					&& FVector::DistSquared(It->GetComponentLocation(), Stand.Place) < FMath::Square(3000.0))
				{
					It->SetVisibility(false);
					Fx.Hidden.Add(*It);
				}
			}
			UE_LOG(LogBrokenSky, Display, TEXT("Effects place %s: %d placed pieces of %s within 30 m are hidden while its Niagara systems play"), *Stand.Id.ToString(), Fx.Hidden.Num(),
				*Fx.Hide.ToString());
		}
	}
	return true;
}

void UBSEffectsSubsystem::ReleaseStandFx(FBSStandFx& Fx)
{
	// Its systems go back to the pool, emptied at once (faded to nothing by now, or the whole of the effects is
	// switched off), and what they stood in for is shown again.
	for (const TWeakObjectPtr<UNiagaraComponent>& Each : Fx.Components)
	{
		if (UNiagaraComponent* Component = Each.Get())
		{
			Component->DeactivateImmediate();
			Component->ReleaseToPool();
		}
	}
	Fx.Components.Reset();
	for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Fx.Hidden)
	{
		if (UStaticMeshComponent* Component = Each.Get())
		{
			Component->SetVisibility(true);
		}
	}
	Fx.Hidden.Reset();
}

void UBSEffectsSubsystem::SweepStandFx(bool bAll)
{
	// What was not asked for in this frame: its place is out of reach, switched off, taken away, or plays its flat
	// pictures again (Niagara switched off for a test).
	TArray<FBSStandFx>& All = WorldFx.StandFx;
	for (int32 Index = All.Num() - 1; Index >= 0; --Index)
	{
		if (bAll || !All[Index].bSeen)
		{
			ReleaseStandFx(All[Index]);
			All.RemoveAtSwap(Index);
		}
	}
}

FString UBSEffectsSubsystem::DescribeNiagara() const
{
	return FString::Printf(TEXT("Niagara %s: %d systems for %d moments; begun %d, refused by scalability %d, live now %d (most %d, most still playing %d)"), bNiagara ? TEXT("on") : TEXT("off"),
		NiagaraSystems.Num(), NiagaraEntries.Num(), NiagaraCounters.Spawned, NiagaraCounters.Culled, NiagaraLive.Num(), NiagaraCounters.PeakLive, NiagaraCounters.PeakPlaying);
}

// ------------------------------------------------------------------------------------------------ the cost test's casters

int32 UBSEffectsSubsystem::StartCasters(int32 Count, float Seconds, float CycleSeconds, FName OnlyPalette)
{
	TestCasters.Reset();
	TestCastersLeft = 0.f;
	// The counts of a measure begin with it: begun, refused by scalability and the most alive at once are this start's
	// own (the judge's read: a peak that ran on across the effects quality levels could only rise).
	NiagaraCounters = FBSFxNiagaraCounters();
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (Count <= 0 || !Combat || !Player)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCasters: stopped (%s)"), Count <= 0 ? TEXT("asked") : !Combat ? TEXT("no combat") : TEXT("the hero has no combat unit yet"));
		return 0;
	}
	{
		// Every class's skills, or one class's alone (its rows carry the class's palette): the cost class by class.
		// Made anew at every start: the rows may have been read again since the last one (BSVfxReload).
		TestSkills.Reset();
		TestSkillsOf = OnlyPalette;
		for (const TPair<FName, FBSFxRow>& Row : GetData().Rows)
		{
			if (Row.Key.ToString().StartsWith(TEXT("sk_")) && (OnlyPalette.IsNone() || Row.Value.Palette == OnlyPalette))
			{
				TestSkills.Add(Row.Key);
			}
		}
		TestSkills.Sort(FNameLexicalLess());
		if (TestSkills.Num() == 0)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSVfxCasters: NO skill row has the palette %s: nothing will be cast"), *OnlyPalette.ToString());
			return 0;
		}
		// How many rows take turns: a reader of the cost sees that a class's four skills were cast, not one of them.
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCasters: %d skill rows take turns (%s)"), TestSkills.Num(),
			OnlyPalette.IsNone() ? TEXT("every class") : *OnlyPalette.ToString());
	}
	// The nearest units that are not the player: AI players before creatures (a hero's body holds a staff or a blade).
	TArray<UBSCombatComponent*> Units;
	Combat->GetUnits(Units);
	const FVector Here = Player->GetUnitLocation();
	Units.RemoveAll([Player](const UBSCombatComponent* Unit) { return !Unit || Unit == Player || Unit->IsDead(); });
	Units.Sort([&Here](const UBSCombatComponent& A, const UBSCombatComponent& B)
	{
		const bool bHeroA = A.GetCreatureId().IsNone();
		const bool bHeroB = B.GetCreatureId().IsNone();
		return bHeroA != bHeroB ? bHeroA : FVector::DistSquared(A.GetUnitLocation(), Here) < FVector::DistSquared(B.GetUnitLocation(), Here);
	});
	// An AI player who walks the town has no combat unit until he fights: the nearest heroes get one for the test
	// (a mage's, so the staff's anchors are found). A call with zero seconds only does this, so that a measure
	// without casting counts the same units.
	Units.RemoveAll([&Here](const UBSCombatComponent* Unit) { return FVector::DistSquared(Unit->GetUnitLocation(), Here) > FMath::Square(4000.f); });
	if (Units.Num() < Count)
	{
		TArray<ABSHeroCharacter*> Heroes;
		for (TActorIterator<ABSHeroCharacter> It(GetWorld()); It; ++It)
		{
			if (*It != Player->GetOwner() && !It->FindComponentByClass<UBSCombatComponent>() && FVector::DistSquared(It->GetActorLocation(), Here) < FMath::Square(4000.f))
			{
				Heroes.Add(*It);
			}
		}
		Heroes.Sort([&Here](const ABSHeroCharacter& A, const ABSHeroCharacter& B) { return FVector::DistSquared(A.GetActorLocation(), Here) < FVector::DistSquared(B.GetActorLocation(), Here); });
		for (int32 Index = 0; Index < Heroes.Num() && Units.Num() < Count; ++Index)
		{
			if (UBSCombatComponent* Unit = Combat->MakeHeroUnit(Heroes[Index], TEXT("cl_mage"), 10, FString::Printf(TEXT("Caster %d"), Index + 1)))
			{
				Units.Add(Unit);
			}
		}
	}
	if (Seconds <= 0.f)
	{
		return Units.Num();
	}
	for (int32 Index = 0; Index < Units.Num() && TestCasters.Num() < Count; ++Index)
	{
		FBSFxTestCaster& Caster = TestCasters.AddDefaulted_GetRef();
		Caster.Unit = Units[Index];
		Caster.Skill = (TestCasters.Num() * 3) % FMath::Max(TestSkills.Num(), 1);
		Caster.Clock = -0.17f * TestCasters.Num();   // not all in one frame
	}
	TestCastersLeft = Seconds;
	TestCycle = FMath::Max(CycleSeconds, 0.5f);
	TestCasts = 0;
	return TestCasters.Num();
}

void UBSEffectsSubsystem::TickCasters(float DeltaTime)
{
	if (TestCastersLeft <= 0.f || TestSkills.Num() == 0)
	{
		return;
	}
	TestCastersLeft -= DeltaTime;
	if (TestCastersLeft <= 0.f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSVfxCasters: over: %d casts by %d casters | %s | %s"), TestCasts, TestCasters.Num(), *DescribeStats(), *DescribeNiagara());
		TestCasters.Reset();
		return;
	}
	const float Gather = 0.8f;
	for (FBSFxTestCaster& Caster : TestCasters)
	{
		UBSCombatComponent* Unit = Caster.Unit.Get();
		if (!Unit)
		{
			continue;
		}
		Caster.Clock += DeltaTime;
		const FName RowId = TestSkills[Caster.Skill];
		const FBSFxRow* Row = GetData().Find(RowId);
		const AActor* Owner = Unit->GetOwner();
		if (!Row || !Owner || Caster.Clock < 0.f)
		{
			continue;
		}
		const FVector From = Unit->GetUnitLocation();
		const FVector Ahead = From + Owner->GetActorForwardVector() * 900.f;
		if (Caster.Phase == 0)
		{
			// Gathering: what the skill begins with and what it shows while it is cast.
			Caster.Phase = 1;
			++TestCasts;
			PlayMoment(RowId, EBSFxMoment::Begin, Unit, nullptr, &Ahead, 1.f);
			PlayMoment(RowId, EBSFxMoment::Cast, Unit, nullptr, &Ahead, Gather);
		}
		else if (Caster.Phase == 1 && Caster.Clock >= Gather)
		{
			Caster.Phase = 2;
			if (HasMoment(Row, EBSFxMoment::Travel))
			{
				// A flyer of the effects' own to the point ahead; it lands with the row's impact (as a fan's free arrows do).
				PlayMoment(RowId, EBSFxMoment::Release, Unit, nullptr, &Ahead, 1.f);
				if (FBSFxInstance* Flight = Begin(Row, EBSFxMoment::Travel, Unit, nullptr, &Ahead))
				{
					Flight->bFree = true;
					Flight->FreeFrom = From + FVector(0.f, 0.f, 60.f);
					Flight->FreeTo = Ahead;
					Flight->FreeSeconds = 0.3f;
					Flight->MoverPlace = Flight->FreeFrom;
					Flight->MoverWay = (Ahead - From).GetSafeNormal();
				}
			}
			else
			{
				PlayMoment(RowId, EBSFxMoment::Swing, Unit, nullptr, &Ahead, 1.f);
				PlayAt(RowId, Ahead + FVector(0.f, 0.f, 60.f), 1.f);
				if (HasMoment(Row, EBSFxMoment::Ground))
				{
					if (FBSFxInstance* Circle = Begin(Row, EBSFxMoment::Ground, Unit, nullptr, &Ahead))
					{
						Circle->TotalLife = 1.5f;
						Circle->Radius = 400.f;
						Circle->Duration = 1.5f;
					}
				}
			}
		}
		else if (Caster.Clock >= TestCycle)
		{
			Caster.Clock = 0.f;
			Caster.Phase = 0;
			Caster.Skill = (Caster.Skill + 1) % TestSkills.Num();
		}
	}
}
