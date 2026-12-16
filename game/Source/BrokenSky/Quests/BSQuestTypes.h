#pragma once

#include "CoreMinimal.h"
#include "BSQuestTypes.generated.h"

/** Where a quest stands for the player. */
UENUM(BlueprintType)
enum class EBSQuestState : uint8
{
	/** Its prerequisites are not met (a quest before it, or the player's level). */
	Unavailable,
	/** Its giver would offer it now. */
	Available,
	/** Accepted, objectives open. */
	Active,
	/** Every objective done: hand it in. */
	ReadyToTurnIn,
	/** Handed in and rewarded. */
	Done
};

/** What the exchange with a person shows about a quest. */
UENUM(BlueprintType)
enum class EBSQuestDialogKind : uint8
{
	None,
	/** The giver offers a quest: accept or decline. */
	Offer,
	/** An accepted quest is not finished: the reminder, nothing to press. */
	Progress,
	/** A finished quest is handed in: the thanks, the rewards, a choice if there is one. */
	TurnIn
};

/** So many of an item, with the name to show. */
USTRUCT(BlueprintType)
struct FBSQuestItemStack
{
	GENERATED_BODY()

	/** An id of design/items.json. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName ItemId;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Count = 1;
};

/** What a quest gives when it is handed in. */
USTRUCT(BlueprintType)
struct FBSQuestRewards
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Experience = 0;

	/** Whole silver, the design's one currency. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Silver = 0;

	/** Given in any case. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FBSQuestItemStack> Items;

	/** The player takes one of these; empty for no choice. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FBSQuestItemStack> ChooseOne;

	/** The index in ChooseOne of the item made for the player's class (offered first), 0 if none is. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 SuggestedChoice = 0;

	/** A title earned ("Friend of the Watch"); empty for none. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Title;
};

/** One objective of a quest, as the log and the tracker show it. */
USTRUCT(BlueprintType)
struct FBSQuestObjectiveView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName Id;

	/** talk, deliver, kill, collect, interact, listen, escort, guild, choose_mount, ride, glide. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName Type;

	/** The tracker's line with the count filled in: "Furrow Boars driven off: 3/6". */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Text;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Count = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Needed = 1;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bDone = false;

	/** It can be worked on now (its step has come; in a step done top to bottom it is the next). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bCurrent = false;

	/**
	 * The log and the tracker show it now (board-001): its step has come, or shows from the start. A step still to
	 * come is not listed (the log's entries leave such objectives out; the offer's window shows the whole quest).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bShown = true;

	/** Which step of the quest it belongs to (0 the first). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Step = 0;

	/** False while the game cannot count this kind of objective by play yet (only the test command can). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bBuilt = true;

	/** The place it happens at: its id, its name, and where that is in this level (for the map and an arrow). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName Where;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString WhereName;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bHasWhereLocation = false;

	/** X and Y in this level; Z is 0. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FVector WhereLocation = FVector::ZeroVector;

	/** The maps show its place as a rough area, as large as the place (quests-002, the treasure: no exact point). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bArea = false;
};

/** One quest, as the quest log shows it. */
USTRUCT(BlueprintType)
struct FBSQuestLogEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Title;

	/** The level it is meant for. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Level = 1;

	/** dawnglade, riftway, skysteps, highcrown: the log's headings. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName Region;

	/** The design's order of the quests (1 to 16). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Order = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	EBSQuestState State = EBSQuestState::Unavailable;

	/** The log's paragraph. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Text;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName GiverNpc;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString GiverName;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName TurnInNpc;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString TurnInName;

	/**
	 * Its objectives in the design's order: every one of every step for GetQuest and the offer; in the log's entries
	 * (GetQuestLog) only those shown now (bShown).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FBSQuestObjectiveView> Objectives;

	/** The step at hand (0 the first); the last for a quest ready or done. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 CurrentStep = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FBSQuestRewards Rewards;
};

/** One line of the quest tracker at the screen's edge. */
USTRUCT(BlueprintType)
struct FBSQuestTrackerLine
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName QuestId;

	/** None for a quest's title line. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName ObjectiveId;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Text;

	/** The quest's title, not an objective. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bIsTitle = false;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bDone = false;

	/** Game seconds when this line last changed (the kit flashes a changed line for 0.6 s); -1000 for never. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	float ChangedAt = -1000.f;
};

/** What the quest window shows while the player talks to a person: an offer, a reminder or a turn-in. */
USTRUCT(BlueprintType)
struct FBSQuestDialog
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	EBSQuestDialogKind Kind = EBSQuestDialogKind::None;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName QuestId;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName NpcId;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString NpcName;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Title;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Level = 1;

	/** What the person says: the offer, the reminder or the thanks. They say it aloud as well. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Text;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FBSQuestObjectiveView> Objectives;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FBSQuestRewards Rewards;

	/** The person offers the choice of a mount now (the stable master while the quest's step asks for it): the window has a button for it. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bMountChoice = false;

	/**
	 * The person asks for a thing of the bag (a "give" objective, quests-002: something that heals, to the wounded man):
	 * the window shows what the hero carries that would do (GiveOptions; empty: nothing would), and a button gives the
	 * one chosen (UBSQuestSubsystem::GiveFromDialog).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bGives = false;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName GiveObjective;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FBSQuestItemStack> GiveOptions;

	/**
	 * A thing's loot, no person's (quests-002: the treasure's chest): the turn-in's window shows what it holds (the
	 * rewards), "Take all" takes it and ends the quest (LootObjective counts first).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bLoot = false;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName LootObjective;

	/**
	 * The person asks the hero to choose (quests-002): a "choose" objective's answers (the swindler's plea: take his
	 * winnings, or call the watch), or the swindler's own table ("shell_game": play a round, or walk away). One button
	 * an answer (UBSQuestSubsystem::ChooseFromDialog); ChoiceFor names what is chosen: the objective, or the table.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bChoice = false;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName ChoiceFor;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FName> ChoiceIds;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	TArray<FString> ChoiceLabels;

	/** The line under the title in place of the kind's own ("Your choice", "Ten silver a round"); empty: the kind's. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString SubLine;
};

/** A thing of the world a quest has the player pick up, use, ride past or lead, as a point: for the map and the minimap. */
USTRUCT(BlueprintType)
struct FBSQuestThingView
{
	GENERATED_BODY()

	/** ob_sky_shard, ob_skysteps_lamp, cr_lost_lamb. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName ObjectId;

	/** Which of several (0 for the first shard, the first lamp). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	int32 Point = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Name;

	/** What F does with it, where that is not its name ("Offer sweetgrass" at an animal of the paddock); empty: the prompt is its name. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Prompt;

	/** Where it is in this level; Z is the ground once it has been found, else 0. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FVector Location = FVector::ZeroVector;

	/** A quest of the log wants it now (it has a name over it; the map may mark it). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bWanted = false;

	/** The quest and its objective that want it now (none while nothing does): the note on its pin on the map. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName WantedQuest;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName WantedObjective;

	/** F or a right click would do something with it now. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bUsable = false;

	/** The F key would use it now: usable, and the hero stands within reach of it (UBSQuestSettings::UseRange and UseHeight). For a prompt. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bInReach = false;

	/** Lit, passed, or picked up and not yet back. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bSpent = false;

	/** What F does with it, as a word for the prompt ("Cut", "Read", "Light": "Cut: sweetgrass"). Empty for a seat, whose name is the prompt. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Verb;

	/** The seat F would take now: no quest's thing. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bSeat = false;

	/** A village's notice board (board-001): its id, and whether it has a notice he may take now (its "!"). */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName Board;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bBoardNotice = false;
};

/** One mount of the choice at the stable's paddock gate. */
USTRUCT(BlueprintType)
struct FBSQuestMountChoice
{
	GENERATED_BODY()

	/** The design's id: mount_riding_horse. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName DesignId;

	/** The stable's id (UBSGameSettings::Mounts): RidingHorse. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FName MountId;

	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	FString Name;

	/** The game has this mount today; the others are shown and cannot be taken. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bInStable = false;

	/** The hero's mount now. */
	UPROPERTY(BlueprintReadOnly, Category = "Quest")
	bool bCurrent = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBSQuestEvent, FName, QuestId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSQuestThingEvent, FName, ObjectId, int32, Point);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBSQuestMountEvent, FName, MountId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FBSQuestObjectiveEvent, FName, QuestId, FName, ObjectiveId, int32, Count, int32, Needed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBSQuestDialogEvent, const FBSQuestDialog&, Dialog);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FBSQuestSimpleEvent);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FBSQuestItemEvent, FName, ItemId, int32, Change, int32, NowHeld);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSQuestSilverEvent, int32, Silver, int32, Change);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSQuestTitleEvent, FName, TitleId, const FString&, ShownAs);
