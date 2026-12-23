#include "BSActionData.h"
#include "BrokenSky.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	const TCHAR* StatWords[] = { TEXT("damage"), TEXT("light"), TEXT("heavy"), TEXT("skill"), TEXT("crit"), TEXT("crit_damage"), TEXT("speed"), TEXT("stamina"),
		TEXT("stamina_regen"), TEXT("dodge_cost"), TEXT("block_cost"), TEXT("block"), TEXT("health"), TEXT("move"), TEXT("steal"), TEXT("cooldown"), TEXT("head"),
		TEXT("back"), TEXT("taken"), TEXT("heal"), TEXT("reach"), TEXT("draw") };
	const TCHAR* WhenWords[] = { TEXT(""), TEXT("held"), TEXT("low"), TEXT("full"), TEXT("far"), TEXT("near"), TEXT("self_low"), TEXT("dodged"), TEXT("swapped"), TEXT("fresh"), TEXT("blocking") };
	const TCHAR* EventWords[] = { TEXT("light"), TEXT("heavy"), TEXT("skill"), TEXT("crit"), TEXT("head"), TEXT("back"), TEXT("kill"), TEXT("dodge"), TEXT("block"), TEXT("parry"), TEXT("swap"), TEXT("heal") };
	static_assert(UE_ARRAY_COUNT(StatWords) == static_cast<int32>(EBSActStat::Count));
	static_assert(UE_ARRAY_COUNT(WhenWords) == static_cast<int32>(EBSActWhen::Count));
	static_assert(UE_ARRAY_COUNT(EventWords) == static_cast<int32>(EBSActEvent::Count));

	template <typename TEnum, int32 N>
	bool Word(const TCHAR* const (&Words)[N], const FString& Text, TEnum& Out)
	{
		for (int32 Index = 0; Index < N; ++Index)
		{
			if (Text == Words[Index])
			{
				Out = static_cast<TEnum>(Index);
				return true;
			}
		}
		return false;
	}

	FString TextOf(const FJsonObject& In, const TCHAR* Key)
	{
		FString Out;
		In.TryGetStringField(Key, Out);
		return Out;
	}

	void Number(const FJsonObject& In, const TCHAR* Key, float& Out)
	{
		double Value = 0.0;
		if (In.TryGetNumberField(Key, Value))
		{
			Out = static_cast<float>(Value);
		}
	}

	void Whole(const FJsonObject& In, const TCHAR* Key, int32& Out)
	{
		double Value = 0.0;
		if (In.TryGetNumberField(Key, Value))
		{
			Out = FMath::RoundToInt32(Value);
		}
	}

	FBSActMove ReadMove(const TSharedPtr<FJsonObject>& In, const FBSActMove& From = FBSActMove())
	{
		FBSActMove Out = From;
		if (!In.IsValid())
		{
			return Out;
		}
		// (A name that is not there leaves what it began with.)
		const auto Named = [&In](const TCHAR* Key, FName& Its) { if (In->HasField(Key)) { Its = FName(*TextOf(*In, Key)); } };
		Named(TEXT("how"), Out.How);
		Named(TEXT("clip"), Out.Clip);
		Number(*In, TEXT("windup_s"), Out.Windup);
		Number(*In, TEXT("hit_s"), Out.Windup);
		Number(*In, TEXT("total_s"), Out.Total);
		Number(*In, TEXT("factor"), Out.Factor);
		Number(*In, TEXT("arc"), Out.Arc);
		Number(*In, TEXT("reach"), Out.Reach);
		Number(*In, TEXT("range"), Out.Range);
		Number(*In, TEXT("speed"), Out.Speed);
		Number(*In, TEXT("burst"), Out.Burst);
		Number(*In, TEXT("knockback"), Out.Knockback);
		Number(*In, TEXT("rush_cm"), Out.Rush);
		Number(*In, TEXT("spread"), Out.Spread);
		Number(*In, TEXT("every_s"), Out.Every);
		Number(*In, TEXT("draw_s"), Out.DrawSeconds);
		Number(*In, TEXT("raise_s"), Out.RaiseSeconds);
		Number(*In, TEXT("hold_at_s"), Out.HoldAt);
		In->TryGetBoolField(TEXT("from_press"), Out.bFromPress);
		Number(*In, TEXT("cooldown_s"), Out.Cooldown);
		Whole(*In, TEXT("count"), Out.Count);
		In->TryGetBoolField(TEXT("through"), Out.bThrough);
		Named(TEXT("loose"), Out.Loose);
		Named(TEXT("after"), Out.After);
		Number(*In, TEXT("after_s"), Out.AfterSeconds);
		Number(*In, TEXT("step_cm"), Out.Step);
		In->TryGetBoolField(TEXT("plant"), Out.bPlant);
		Number(*In, TEXT("shot_after_s"), Out.ShotAfter);
		Named(TEXT("answer"), Out.Answer);
		const TArray<TSharedPtr<FJsonValue>>* Turns = nullptr;
		if (In->TryGetArrayField(TEXT("clips"), Turns) && Turns)
		{
			for (const TSharedPtr<FJsonValue>& Turn : *Turns) { Out.Clips.Add(FName(*Turn->AsString())); }
		}
		return Out;
	}

	const TArray<TSharedPtr<FJsonValue>>& ListOf(const FJsonObject& In, const TCHAR* Key)
	{
		static const TArray<TSharedPtr<FJsonValue>> None;
		const TArray<TSharedPtr<FJsonValue>>* Out = nullptr;
		return In.TryGetArrayField(Key, Out) && Out ? *Out : None;
	}
}

const FBSClipStep* FBSClipStep::Find(FName Clip)
{
	static const TMap<FName, FBSClipStep> All = []()
	{
		TMap<FName, FBSClipStep> Out;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/clip_steps.json")))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())
		{
			for (const auto& Pair : Root->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
				const TSharedPtr<FJsonObject>* In = nullptr;
				if (Pair.Value->TryGetObject(In) && (*In)->TryGetArrayField(TEXT("at"), At))
				{
					FBSClipStep& Step = Out.Add(FName(*FString(Pair.Key)));
					for (const TSharedPtr<FJsonValue>& Value : *At) { Step.At.Add(static_cast<float>(Value->AsNumber())); }
				}
			}
		}
		return Out;
	}();
	const FBSClipStep* Step = All.Find(Clip);
	return Step && Step->At.Num() > 1 ? Step : nullptr;
}

float FBSClipStep::Gone(float Seconds) const
{
	const float Frame = FMath::Clamp(Seconds * 30.f, 0.f, static_cast<float>(At.Num() - 1));
	const int32 Index = FMath::Min(FMath::FloorToInt(Frame), At.Num() - 2);
	return FMath::Lerp(At[Index], At[Index + 1], Frame - Index);
}

const FBSActionData& FBSActionData::Get()
{
	static FBSActionData Data = []() { FBSActionData Made; Made.Load(); return Made; }();
	return Data;
}

FName FBSActionData::LooksOf(FName SkillId)
{
	for (const FBSActWeapon& Weapon : Get().Weapons)
	{
		if (const FBSActMade* Own = Weapon.Made.Find(SkillId))
		{
			return Own->Looks;
		}
		if (!Weapon.ClassLike.IsNone() && Weapon.BasicId == SkillId)
		{
			return Weapon.BasicLooks;
		}
	}
	return SkillId;
}

void FBSActionData::Load()
{
	Rules.Combo = { 1.f, 1.1f, 1.35f };
	const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/action_weapons.json");
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		Faults.Add(TEXT("action_weapons.json cannot be read"));
		UE_LOG(LogBrokenSky, Error, TEXT("Action: %s cannot be read: the action combat is off"), *Path);
		return;
	}
	const TSharedPtr<FJsonObject>* RulesObject = nullptr;
	if (Root->TryGetObjectField(TEXT("rules"), RulesObject))
	{
		const FJsonObject& In = **RulesObject;
		Whole(In, TEXT("start_points"), Rules.StartPoints);
		Whole(In, TEXT("max_mastery"), Rules.MaxMastery);
		Number(In, TEXT("first_xp"), Rules.FirstXp);
		Number(In, TEXT("xp_growth"), Rules.XpGrowth);
		Number(In, TEXT("xp_per_damage"), Rules.XpPerDamage);
		Number(In, TEXT("xp_per_kill"), Rules.XpPerKill);
		Number(In, TEXT("stamina"), Rules.Stamina);
		Number(In, TEXT("stamina_regen"), Rules.StaminaRegen);
		Number(In, TEXT("stamina_wait_s"), Rules.StaminaWait);
		Number(In, TEXT("sprint_share"), Rules.SprintShare);
		Number(In, TEXT("sprint_cost"), Rules.SprintCost);
		Number(In, TEXT("dodge_cost"), Rules.DodgeCost);
		Number(In, TEXT("dodge_s"), Rules.DodgeSeconds);
		Number(In, TEXT("dodge_cm"), Rules.DodgeCm);
		Number(In, TEXT("dodge_safe_from_s"), Rules.SafeFrom);
		Number(In, TEXT("dodge_safe_to_s"), Rules.SafeTo);
		Number(In, TEXT("heavy_cost"), Rules.HeavyCost);
		Number(In, TEXT("heavy_hold_s"), Rules.HeavyHold);
		Number(In, TEXT("buffer_s"), Rules.Buffer);
		Number(In, TEXT("swap_s"), Rules.SwapSeconds);
		Number(In, TEXT("swap_wait_s"), Rules.SwapWait);
		Number(In, TEXT("perfect_block_s"), Rules.PerfectBlock);
		Number(In, TEXT("parry_stun_s"), Rules.ParryStun);
		Number(In, TEXT("head_multiplier"), Rules.HeadMultiplier);
		Number(In, TEXT("back_multiplier"), Rules.BackMultiplier);
		Number(In, TEXT("combo_keep_s"), Rules.ComboKeep);
		const TArray<TSharedPtr<FJsonValue>>& Combo = ListOf(In, TEXT("combo"));
		if (Combo.Num() > 0)
		{
			Rules.Combo.Reset();
			for (const TSharedPtr<FJsonValue>& Value : Combo) { Rules.Combo.Add(static_cast<float>(Value->AsNumber())); }
		}
	}
	for (const TSharedPtr<FJsonValue>& WeaponValue : ListOf(*Root, TEXT("weapons")))
	{
		const TSharedPtr<FJsonObject> In = WeaponValue->AsObject();
		if (!In.IsValid()) { continue; }
		FBSActWeapon Weapon;
		Weapon.Id = FName(*TextOf(*In, TEXT("id")));
		Weapon.ClassId = FName(*TextOf(*In, TEXT("weapon_class")));
		Weapon.Name = TextOf(*In, TEXT("name"));
		Weapon.ClassLike = FName(*TextOf(*In, TEXT("class_like")));
		Weapon.BasicLike = FName(*TextOf(*In, TEXT("basic_like")));
		Weapon.BasicName = TextOf(*In, TEXT("basic_name"));
		Weapon.BasicLooks = FName(*TextOf(*In, TEXT("basic_looks")));
		Weapon.BasicLooks = Weapon.BasicLooks.IsNone() ? Weapon.BasicLike : Weapon.BasicLooks;
		Weapon.AimClip = FName(*TextOf(*In, TEXT("aim_clip")));
		Weapon.HoldClip = FName(*TextOf(*In, TEXT("hold_clip")));
		In->TryGetNumberField(TEXT("hold_left_cm"), Weapon.HoldLeftCm);
		In->TryGetBoolField(TEXT("hold_sheathed"), Weapon.bHoldSheathed);
		In->TryGetNumberField(TEXT("zoom_most"), Weapon.ZoomMost);
		Weapon.Icon = FName(*TextOf(*In, TEXT("icon")));
		Weapon.BasicId = FName(*TextOf(*In, TEXT("basic")));
		Weapon.bBlocks = TextOf(*In, TEXT("right")) == TEXT("block");
		Number(*In, TEXT("weight"), Weapon.Weight);
		const TSharedPtr<FJsonObject>* Part = nullptr;
		if (In->TryGetObjectField(TEXT("light"), Part)) 
		{
			Weapon.Light = ReadMove(*Part);
			for (const TSharedPtr<FJsonValue>& Blow : ListOf(**Part, TEXT("chain")))
			{
				// Each blow is the light attack but for what it names itself.
				FBSActMove& Its = Weapon.Chain.Add_GetRef(ReadMove(Blow->AsObject(), Weapon.Light));
				Its.Clips = { Its.Clip };
			}
		}
		if (In->TryGetObjectField(TEXT("heavy"), Part)) { Weapon.Heavy = ReadMove(*Part); }
		if (In->TryGetObjectField(TEXT("block"), Part))
		{
			Number(**Part, TEXT("share"), Weapon.BlockShare);
			Number(**Part, TEXT("cost"), Weapon.BlockCost);
			Number(**Part, TEXT("angle"), Weapon.BlockAngle);
		}
		if (In->TryGetObjectField(TEXT("skills"), Part))
		{
			for (const auto& Pair : (*Part)->Values)
			{
				Weapon.Moves.Add(FName(*FString(Pair.Key)), ReadMove(Pair.Value->AsObject()));
			}
		}
		if (In->TryGetObjectField(TEXT("made"), Part))
		{
			for (const auto& Pair : (*Part)->Values)
			{
				const FJsonObject& One = *Pair.Value->AsObject();
				FBSActMade Skill;
				Skill.Like = FName(*TextOf(One, TEXT("like")));
				Skill.Looks = FName(*TextOf(One, TEXT("looks")));
				Skill.Looks = Skill.Looks.IsNone() ? Skill.Like : Skill.Looks;
				Skill.Name = TextOf(One, TEXT("name"));
				Skill.Does = TextOf(One, TEXT("does"));
				const TSharedPtr<FJsonObject>* Fields = nullptr;
				if (One.TryGetObjectField(TEXT("fields"), Fields)) { Skill.Fields = *Fields; }
				Weapon.Made.Add(FName(*FString(Pair.Key)), Skill);
			}
		}
		const TArray<TSharedPtr<FJsonValue>>& Branches = ListOf(*In, TEXT("branches"));
		for (int32 Index = 0; Index < 2 && Index < Branches.Num(); ++Index) { Weapon.Branches[Index] = Branches[Index]->AsString(); }
		int32 Passives = 0;
		for (const TSharedPtr<FJsonValue>& NodeValue : ListOf(*In, TEXT("nodes")))
		{
			const TSharedPtr<FJsonObject> From = NodeValue->AsObject();
			if (!From.IsValid()) { continue; }
			FBSActNode Node;
			Node.Id = FName(*TextOf(*From, TEXT("id")));
			Node.Name = TextOf(*From, TEXT("name"));
			Node.Does = TextOf(*From, TEXT("does"));
			Node.Icon = FName(*TextOf(*From, TEXT("icon")));
			Node.bActive = TextOf(*From, TEXT("kind")) == TEXT("active");
			Whole(*From, TEXT("branch"), Node.Branch);
			Whole(*From, TEXT("row"), Node.Row);
			Number(*From, TEXT("column"), Node.Column);
			for (const TSharedPtr<FJsonValue>& Value : ListOf(*From, TEXT("mods")))
			{
				const FJsonObject& One = *Value->AsObject();
				FBSActMod Mod;
				Number(One, TEXT("add"), Mod.Add);
				Mod.SkillId = FName(*TextOf(One, TEXT("skill")));
				if (!Word(StatWords, TextOf(One, TEXT("stat")), Mod.Stat) || !Word(WhenWords, TextOf(One, TEXT("when")), Mod.When))
				{
					Faults.Add(FString::Printf(TEXT("%s: a stat or condition the game does not know"), *Node.Id.ToString()));
				}
				Node.Mods.Add(Mod);
			}
			for (const TSharedPtr<FJsonValue>& Value : ListOf(*From, TEXT("on")))
			{
				const FJsonObject& One = *Value->AsObject();
				FBSActRule Rule;
				Rule.SkillId = FName(*TextOf(One, TEXT("skill")));
				Number(One, TEXT("heal"), Rule.HealShare);
				Number(One, TEXT("stamina"), Rule.Stamina);
				Number(One, TEXT("cooldown"), Rule.CooldownCut);
				Number(One, TEXT("slow"), Rule.Slow);
				Number(One, TEXT("slow_s"), Rule.SlowSeconds);
				Number(One, TEXT("add"), Rule.Add);
				Number(One, TEXT("seconds"), Rule.Seconds);
				Number(One, TEXT("every"), Rule.Every);
				const FString Buff = TextOf(One, TEXT("buff"));
				Rule.bBuff = !Buff.IsEmpty();
				if (!Word(EventWords, TextOf(One, TEXT("event")), Rule.Event) || (Rule.bBuff && !Word(StatWords, Buff, Rule.Buff)))
				{
					Faults.Add(FString::Printf(TEXT("%s: an event or a stat the game does not know"), *Node.Id.ToString()));
				}
				Node.Rules.Add(Rule);
			}
			for (const TSharedPtr<FJsonValue>& Value : ListOf(*From, TEXT("set")))
			{
				const FJsonObject& One = *Value->AsObject();
				FBSActSet Set;
				Set.SkillId = FName(*TextOf(One, TEXT("skill")));
				const TSharedPtr<FJsonObject>* Fields = nullptr;
				if (One.TryGetObjectField(TEXT("fields"), Fields)) { Set.Fields = *Fields; }
				Node.Sets.Add(Set);
			}
			if (Node.bActive) { Weapon.SkillIds.Add(Node.Id); } else { ++Passives; }
			Weapon.Nodes.Add(MoveTemp(Node));
		}
		if (Weapon.SkillIds.Num() != 10 || Passives != 16)
		{
			Faults.Add(FString::Printf(TEXT("%s has %d actives and %d passives, not 10 and 16"), *Weapon.Id.ToString(), Weapon.SkillIds.Num(), Passives));
		}
		for (const FBSActNode& Node : Weapon.Nodes)
		{
			if (Node.bActive && !Weapon.Moves.Contains(Node.Id)) { Faults.Add(FString::Printf(TEXT("%s: nothing says how it is used"), *Node.Id.ToString())); }
		}
		Weapons.Add(MoveTemp(Weapon));
	}
	for (const FString& Fault : Faults)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Action: action_weapons.json: %s"), *Fault);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Action: %d weapons read, %d faults"), Weapons.Num(), Faults.Num());
}
