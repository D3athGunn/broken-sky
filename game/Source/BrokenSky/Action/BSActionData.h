#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

/**
 * World Reborn Online: the weapons of the action combat, read once from Content/BrokenSky/Data/action_weapons.json
 * (written by Tools/Action/make_action_weapons.py). A weapon decides how a hero fights; there is no class to choose.
 * Inside the game each weapon still stands on one of the old class rows: that is where its skills, sockets, sounds and
 * effects are, and the AI adventurers go on using them.
 */

/** What a passive changes. The words of the file, in this order: BSActionData.cpp. */
enum class EBSActStat : uint8
{
	Damage, Light, Heavy, Skill, Crit, CritDamage, Speed, Stamina, StaminaRegen, DodgeCost, BlockCost, Block, Health, Move,
	Steal, Cooldown, Head, Back, Taken, Heal, Reach, Draw, Count
};

/** When it counts. */
enum class EBSActWhen : uint8 { Always, Held, Low, Full, Far, Near, SelfLow, Dodged, Swapped, Fresh, Blocking, Count };

/** What sets a passive's answer off. */
enum class EBSActEvent : uint8 { Light, Heavy, Skill, Crit, Head, Back, Kill, Dodge, Block, Parry, Swap, Heal, Count };

/** What kind of blow it was. */
enum class EBSActBlow : uint8 { Light, Heavy, Skill };

struct FBSActMod
{
	EBSActStat Stat = EBSActStat::Damage;
	float Add = 0.f;
	EBSActWhen When = EBSActWhen::Always;
	/** Only this skill; none for all. */
	FName SkillId;
};

struct FBSActRule
{
	EBSActEvent Event = EBSActEvent::Light;
	FName SkillId;
	float HealShare = 0.f;
	float Stamina = 0.f;
	float CooldownCut = 0.f;
	float Slow = 0.f;
	float SlowSeconds = 0.f;
	bool bBuff = false;
	EBSActStat Buff = EBSActStat::Damage;
	float Add = 0.f;
	float Seconds = 0.f;
	/** At most once in so many seconds. */
	float Every = 0.f;
};

struct FBSActSet
{
	FName SkillId;
	TSharedPtr<FJsonObject> Fields;
};

/** A skill that is the action combat's own: the game's skill it looks and sounds like, and what is different. */
struct FBSActMade
{
	FName Like;
	/** The row whose effects and sounds it has (Like, unless the file names another). */
	FName Looks;
	FString Name;
	FString Does;
	TSharedPtr<FJsonObject> Fields;
};

/** One node of a weapon's tree: one of its ten active skills, or one of its sixteen passives. Any may be learned at any time. */
struct FBSActNode
{
	FName Id;
	FString Name;
	FString Does;
	FName Icon;
	bool bActive = false;
	int32 Branch = 0;
	int32 Row = 0;
	float Column = 0.f;
	TArray<FBSActMod> Mods;
	TArray<FBSActRule> Rules;
	TArray<FBSActSet> Sets;
};

/** How a blow or a skill is swung, aimed and timed. */
struct FBSActMove
{
	/** self, rush, ring, arc, shot, fan, ground, burst, line, friend, flurry. */
	FName How;
	FName Clip;
	float Windup = 0.3f;
	float Total = 0.6f;
	float Factor = 1.f;
	float Arc = 100.f;
	float Reach = 240.f;
	float Range = 0.f;
	float Speed = 0.f;
	float Burst = 0.f;
	float Knockback = 0.f;
	float Rush = 0.f;
	bool bThrough = false;
	int32 Count = 1;
	float Spread = 0.f;
	float Every = 0.2f;
	/** A heavy attack is charged while the button is held: DrawSeconds to the full, his clip raised in RaiseSeconds to its place
	 *  HoldAt and kept there. bFromPress: the button's first moment already draws (a bow), and a tap looses a light shot. */
	float DrawSeconds = 0.f;
	float RaiseSeconds = 0.2f;
	float HoldAt = 0.f;
	bool bFromPress = false;
	/** Seconds until the skill is ready again, where the game's own number does not suit (a long cast made short); under 0 keeps it. */
	float Cooldown = -1.f;
	/** Clips that take turns: one a light attack of a row, or one a cut of a flurry. None: Clip alone. */
	TArray<FName> Clips;
	/** The clip that begins as the blow comes, where Clip is only the aiming before it (a musket). */
	FName Loose;
	/** A clip that follows AfterSeconds behind the blow and fills the rest of the time (loading again). */
	FName After;
	float AfterSeconds = 0.f;
	/** How far he steps toward the aim as the blow begins; under 0 as far as such a blow does by itself. */
	float Step = -1.f;
	/** It takes the whole body: he stands into it (every blow of a weapon that blocks does so by itself). */
	bool bPlant = false;
	/** A shot loosed so many seconds after the move has begun to carry him (a leap back that shoots); 0: none. */
	float ShotAfter = 0.f;
	/** The clip a turned-aside blow is answered with. */
	FName Answer;
};

struct FBSActWeapon
{
	FName Id;
	/** The old class row it stands on (cl_knight for the sword and shield). */
	FName ClassId;
	/** The game's class ClassId is a copy of, with one skill only: BasicId, which is BasicLike by another name. None: ClassId is the game's own. */
	FName ClassLike;
	FName BasicLike;
	FString BasicName;
	/** The row whose effects and sounds the basic skill has; none: its own id's. */
	FName BasicLooks;
	/** The pose he holds while he aims; none: as he stands. */
	FName AimClip;
	/** The pose both his arms carry it in while he does nothing with it; none: as the socket has it. */
	FName HoldClip;
	/** Where the left palm closes on it then: cm along the weapon from the right palm, towards the point or muzzle. */
	float HoldLeftCm = 0.f;
	/** It is carried in its scabbard, drawn for each blow and put away after. */
	bool bHoldSheathed = false;
	/** The wheel zooms while he aims with it, up to this many times; 0: it does not. */
	float ZoomMost = 0.f;
	FString Name;
	FName Icon;
	/** The skill whose damage, sound and effect the light and heavy attacks have. */
	FName BasicId;
	bool bBlocks = false;
	/** How heavily its blows bite: the pause and the shake as they land. 1: a sword. */
	float Weight = 1.f;
	float BlockShare = 0.f;
	float BlockCost = 1.f;
	float BlockAngle = 120.f;
	FBSActMove Light;
	/** The light attacks one after another, the last the strongest; none: the light attack again and again, by the rules' combo. */
	TArray<FBSActMove> Chain;
	FBSActMove Heavy;
	/** The ten actives, five a branch, and how each is used. */
	TArray<FName> SkillIds;
	TMap<FName, FBSActMove> Moves;
	TMap<FName, FBSActMade> Made;
	FString Branches[2];
	TArray<FBSActNode> Nodes;

	const FBSActNode* FindNode(FName NodeId) const { return Nodes.FindByPredicate([NodeId](const FBSActNode& Node) { return Node.Id == NodeId; }); }
};

/** How far the feet of a clip carry the body, a frame of 1/30 s each, cm from its start: he goes just as they step, so that
 *  the foot that stands does not slide. Written with the clip (D:/Kimodo/design/stepin.py). */
struct FBSClipStep
{
	TArray<float> At;
	float Gone(float Seconds) const;
	static const FBSClipStep* Find(FName Clip);
};

struct FBSActRules
{
	int32 StartPoints = 3;
	int32 MaxMastery = 14;
	float FirstXp = 150.f, XpGrowth = 1.2f, XpPerDamage = 1.f, XpPerKill = 30.f;
	float Stamina = 100.f, StaminaRegen = 26.f, StaminaWait = 0.8f;
	/** Sprinting: how much faster than his run, and the stamina a second it takes in a fight (none outside one). */
	float SprintShare = 1.5f, SprintCost = 12.f;
	float DodgeCost = 30.f, DodgeSeconds = 0.5f, DodgeCm = 520.f, SafeFrom = 0.03f, SafeTo = 0.38f;
	float HeavyCost = 15.f, HeavyHold = 0.22f, Buffer = 0.3f;
	float SwapSeconds = 0.35f, SwapWait = 0.8f;
	float PerfectBlock = 0.25f, ParryStun = 1.2f;
	float HeadMultiplier = 1.5f, BackMultiplier = 1.2f;
	TArray<float> Combo;
	float ComboKeep = 0.9f;
};

struct FBSActionData
{
	FBSActRules Rules;
	TArray<FBSActWeapon> Weapons;
	/** What was wrong with the file; none when it is whole. */
	TArray<FString> Faults;

	static const FBSActionData& Get();
	/** How many skills he has on his keys. */
	static constexpr int32 KeyCount = 5;
	/** The skill whose effects and sounds this one has: itself, or for one of the action combat's own the game's it is like. */
	static FName LooksOf(FName SkillId);
	const FBSActWeapon* Find(FName WeaponId) const { return Weapons.FindByPredicate([WeaponId](const FBSActWeapon& Each) { return Each.Id == WeaponId; }); }
	const FBSActWeapon* FindByClass(FName ClassId) const { return Weapons.FindByPredicate([ClassId](const FBSActWeapon& Each) { return Each.ClassId == ClassId; }); }
	/** Mastery points of experience from this level to the next. */
	float XpToNext(int32 Mastery) const { return FMath::RoundToFloat(Rules.FirstXp * FMath::Pow(Rules.XpGrowth, static_cast<float>(Mastery))); }

private:
	void Load();
};
