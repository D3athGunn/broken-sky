#pragma once

#include "CoreMinimal.h"

/** One thing a spyglass shows (an objective's "sights"): what it is called, the place it looks at, its line. */
struct FBSQuestSight
{
	FName Id;
	/** "looks_at": a place of design/places.json. */
	FName Place;
	FString Text;
	/** "aim": the point in the level the glass must look at, if the place's own point on the ground is not it (a tower's top, the middle of a fall). */
	bool bHasAim = false;
	FVector Aim = FVector::ZeroVector;
};

/**
 * One ambush on the way of an escort: Count of Creature come out of their lair once, when the creature that is led comes within NearLair
 * of the lair or within NearHome of the place it is led to, whichever is first, and the ambush before it is over.
 * They go for the creature that is led; it waits where it is until they are dead.
 */
struct FBSQuestAmbushSpec
{
	FName Id;
	FName Creature;
	int32 Count = 2;
	/** Their level; 0: the quest's. */
	int32 Level = 0;
	/** The lair's middle, zone centimetres, and how wide they stand in it. */
	FVector2D Lair = FVector2D::ZeroVector;
	float LairRadius = 400.f;
	float NearLair = 0.f;
	float NearHome = 0.f;
	/** What the player is told as they come (a line of the quest's data). */
	FString Say;
};

/** One objective, as design/quests.json writes it. */
/** One answer of a "choose" objective: its button's words, what the person says to it, the silver he pays at once. */
struct FBSQuestOptionSpec
{
	FName Id;
	FString Label;
	FString Say;
	int32 Silver = 0;
};

struct FBSQuestObjectiveSpec
{
	FName Id;
	/** talk, deliver, kill, collect, interact, listen, escort, guild, choose_mount, ride, glide. */
	FName Type;
	/** npc, npc_role, creature, object, scene. */
	FName TargetKind;
	FName TargetId;
	int32 Count = 1;
	/** The tracker's line; {n} is the count so far. */
	FString Tracker;
	FName Where;
	/** The item carried (deliver), looted (collect from a creature) or picked up. */
	FName Item;
	/** An item the target hands over when the objective is met. */
	FName Gives;
	/** "item_each": Item is used up at each use, not only at the last (a portion of feed for each of the granny's pigs). */
	bool bItemEach = false;
	/**
	 * "give" with "heals": true (quests-002, the wounded man in the wood): the person takes one thing of the hero's bag
	 * that heals (food, a potion, a bandage: an item with health in its use), chosen in the person's window.
	 */
	bool bHeals = false;
	/**
	 * "area": true: the big map shows the objective's place as a rough area (its radius_cm), not a point (quests-002, the
	 * treasure: "the big map shows a rough area"). Its thing shows no marker until the hero is near it (the object's
	 * "shown_within_cm").
	 */
	bool bArea = false;
	/** What the target says when the objective is met. */
	FString Say;
	TArray<FName> AlsoCounts;
	/** What a spyglass shows: each sight's line (Sights) and the whole of it (SightList), in the design's order. */
	TArray<FString> Sights;
	TArray<FBSQuestSight> SightList;
	/** The mounts to choose from (mount_riding_horse, ...). */
	TArray<FName> Choices;
	/**
	 * A "choose" objective (quests-002, the swindler: the game's first choice): what the person asks ("ask", the
	 * window's words) and the answers the hero may give ("options"). The one chosen is the quest's for good
	 * (FBSQuestProgress::Chosen): later steps may be for one answer only, and the quest's ending may be its own.
	 */
	FString Ask;
	TArray<FBSQuestOptionSpec> Options;
	/** An escort's ambushes, in the order they come (wolf-001: Home Before Dark's wolves). */
	TArray<FBSQuestAmbushSpec> Ambushes;
	/**
	 * "drop": a "collect"
	 * from a creature only. While this objective is open, a kill of its creature (or of one it also counts) by the hero
	 * gives him Item at this chance, unless the kill's own loot brought it already (UBSQuestSubsystem::NoteQuestDrops).
	 * 0: only what the creature's own loot brings counts, as before.
	 */
	float Drop = 0.f;
};

struct FBSQuestStepSpec
{
	FName Id;
	/** Its objectives in any order; else top to bottom. */
	bool bAnyOrder = false;
	/**
	 * "shown_from_start": the tracker and the log show its objectives from the moment the quest is taken, before the
	 * step comes (board-001, Design goal: what can be seen to at once shows at once; Supper Round's third basket, which still
	 * comes last). Every other step shows when it comes, one after another.
	 */
	bool bShownEarly = false;
	/** "only_if": the step is for one answer of the quest's choice only (quests-002); for any other it is passed over
	 *  as if done, and neither the log nor the tracker shows it. */
	FName OnlyIf;
	TArray<FBSQuestObjectiveSpec> Objectives;
};

struct FBSQuestItemSpec
{
	FName Item;
	int32 Count = 1;
};

/**
 * How a quest ends after one answer of its choice ("endings" in quests.json, quests-002: the swindler handed to the
 * watch or let go): its own thanks, and rewards in place of the quest's own. Refund: a tally of the session (the
 * silver lost at the swindler's table) is paid back on top of the silver.
 */
struct FBSQuestEndingSpec
{
	FString CompletionText;
	bool bHasRewards = false;
	int32 Experience = 0;
	int32 Silver = 0;
	TArray<FBSQuestItemSpec> RewardItems;
	FName Refund;
};

/** One quest, as design/quests.json writes it. */
struct FBSQuestSpec
{
	FName Id;
	FString Title;
	FName Region;
	int32 Order = 0;
	int32 Level = 1;
	FName Giver;
	FName TurnIn;
	TArray<FName> PrerequisiteQuests;
	int32 MinLevel = 0;
	TArray<FBSQuestItemSpec> AcceptItems;
	TArray<FBSQuestStepSpec> Steps;

	int32 Experience = 0;
	int32 Silver = 0;
	TArray<FBSQuestItemSpec> RewardItems;
	TArray<FName> ChooseOne;
	TArray<FString> Unlocks;
	FName TitleId;
	/** The world's state it switches on when done (beacon_lit, player_flew_home). */
	FName WorldChange;

	FString OfferText;
	FString ProgressText;
	/** "not_yet" in the quest's text, if the design gives one: what the giver says to a hero whose level is still too low. */
	FString NotYetText;
	FString CompletionText;
	FString LogText;
	TArray<FName> LeadsTo;
	/**
	 * "offer_shows": "first_step": the offer's window lists only the first step's objectives; the others come one after
	 * another as they open (quests-002: the granny, whose chores come as she is talked to again). Otherwise the offer
	 * shows the whole quest (board-001: what the hero says yes to).
	 */
	bool bOfferShowsFirstStep = false;
	/**
	 * "lies_until_ready" (quests-002, the wounded man): these people lie on the ground until the quest is ready to hand
	 * in (he has been helped), then stand. "rests_once_taken": these animals of the stable stop leading and stay at their
	 * trail's end once the quest is taken (the dog that led the hero to him sits beside him).
	 */
	TArray<FName> LiesUntilReady;
	TArray<FName> RestsOnceTaken;
	/** The endings by the answer chosen (FBSQuestEndingSpec). */
	TMap<FName, FBSQuestEndingSpec> Endings;
};

/** A thing of the world a player uses, as design/places.json writes it under "objects". */
struct FBSQuestObjectSpec
{
	FName Id;
	/** As shown over it: "Sky Shard". */
	FString Name;
	/** The data's own words ("sky shard"): what the translations know it by (FBSQuestData::ShownName). */
	FString DataName;
	/** collect, sit, interface, use item, ride through, glide through, jump, land, ... */
	FName Kind;
	FName Place;
	/** Where it is, zone centimetres; several for a thing that lies about in numbers. */
	TArray<FVector2D> Points;
	/**
	 * For a point of a ride, beside each point (unset for none): "pass_cm", the middle of the way the rider takes past it,
	 * where its gate of light stands (lap-001: the lap's posts stand at their gates' feet, the gates on open ground).
	 */
	TArray<TOptional<FVector2D>> Passes;
	FName Gives;
	float RespawnSeconds = 0.f;
	bool bOrdered = false;
	/**
	 * "quest_only": it stands in the world only while a step of a quest of the player's own asks for it (board-001; the
	 * screenshot 58: a lap post stood by the road after the quest). Else it is a thing of the world, there for everyone.
	 */
	bool bQuestOnly = false;
	FName WorldChange;
	/**
	 * "shown_within_cm" (quests-002, the treasure's mound: "within 5 m a marker"): its marker, its name and its pin on the
	 * maps show only while the hero is this near; 0 for always.
	 */
	float ShownWithinCm = 0.f;
	/** Kind "loot" (the treasure's chest): using it opens its loot window; taking all is its objective. */
	bool bLoot = false;
};

/** A creature a quest has the player find and lead (the lost lamb), from design/creatures.json. */
struct FBSQuestCreatureSpec
{
	FName Id;
	FString Name;
	FVector2D Spawn = FVector2D::ZeroVector;
	float WalkSpeed = 220.f;
	float RunSpeed = 520.f;
	float Scale = 1.f;
};

struct FBSQuestTitleSpec
{
	FString Name;
	/** "{name} the Windborne". */
	FString ShownAs;
};

struct FBSQuestItemInfo
{
	FString Name;
	FName Kind;
	FName ForClass;
	/** The level it is made for and its tier (1 plain to 3 rare): what a board's notice may give (board-001). */
	int32 Level = 0;
	int32 Tier = 0;
	/** "starts_quest" (quests-002, the treasure map): opening it starts this quest, if it may be taken. */
	FName StartsQuest;
	/** Its use heals (food, a potion, a bandage: "heal" or "heal_over" in its use): what a "give" objective with "heals" takes. */
	bool bHeals = false;
};

/**
 * One kind of notice a village's board pins (design/board.json, board-001): what to do, where, how many. A notice is
 * made from one of these, a person of the village to report to and a reward that follows the hero's level.
 */
struct FBSBoardTaskSpec
{
	FName Id;
	/** hunt, gather or deliver. */
	FName Kind;
	/** The creature to drive off (hunt), the thing of the world to gather (gather), the person to carry to (deliver). */
	FName Target;
	/** Where: a place of design/places.json (a deliver's: the person's own place). */
	FName Place;
	int32 MinCount = 1;
	int32 MaxCount = 1;
	/** deliver: what the board hands over to carry (a parcel, a note). */
	FName Item;
	/** hunt: the creature's level (design/creatures.json); gather, deliver: the ground's ("level"). To choose by the hero's. */
	int32 Level = 1;
	/** Creatures that count as well (a hunt's young ones). */
	TArray<FName> AlsoCounts;
	FString Title;
	/** The tracker's and the log's line: "{n}" is the count so far, "{total}" how many. */
	FString Line;
	/** What the notice on the board says. */
	FString Notice;
	/** What the person says when the hero comes before it is done. */
	FString Progress;
	/** deliver: what the one it is carried to says on taking it. */
	FString Say;
};

/** A village's notice board: where it stands, whom its notices send the hero to, what they ask. */
struct FBSBoardSpec
{
	FName Id;
	/**
	 * The quests of its three places (board-002): the notice in place N, once taken, is quest QuestIds[N] in the log and
	 * the tracker. The first is board.json's "quest" (q_board_dawnglade, the only one until board-002, so that an older
	 * save's notice taken stays in it); the others are it with "_2" and "_3".
	 */
	TArray<FName> QuestIds;
	/** How many notices hang on a board, and how many of them a hero may hold at once (board-002: all three). */
	static constexpr int32 Places = 3;
	/** Which place a quest of this board is for (0 to 2), or INDEX_NONE. */
	int32 PlaceOfQuest(FName QuestId) const { return QuestIds.IndexOfByKey(QuestId); }
	/** The thing of design/places.json that is the board (its points: each board of the village; they share one set of notices). */
	FName Object;
	/** "Dawnglade's notice board". */
	FString Name;
	FName Region;
	/** The board's model in the level (the static mesh's own name, "SM_Dawnglade_NoticeBoard"): the thing stands where
	 *  the level puts that model, and its name and "!" over the model's middle (task hud-001). None: at the design's point. */
	FName Model;
	/** The village's people a notice names to report to: each notice another than the last. */
	TArray<FName> Reporters;
	TArray<FBSBoardTaskSpec> Tasks;
};

/**
 * A board's model that stands in the level where the village has no board any more (design/board.json "removed";
 * task hud-001: Dawnglade's second board, by the Bannerhouse, which was removed). The level is its builder's to
 * change; until it loses the model, the game puts the model away while it runs: not seen, and in nobody's way.
 */
struct FBSBoardGoneSpec
{
	/** The static mesh's own name, as FBSBoardSpec::Model. */
	FName Model;
	/** Where its middle stands, in the design's coordinates, and how far from there it may be, cm. */
	FVector2D At = FVector2D::ZeroVector;
	float Reach = 300.f;
};

/** What a notice pays (board-001): less than the story's quests; the numbers are design/board.json's and its note's. */
struct FBSBoardRewardSpec
{
	/** Experience: this share of what the hero's level asks for the next, rounded to ExperienceRound, times the kind's factor. */
	float ExperienceShare = 0.3f;
	int32 ExperienceRound = 5;
	/** Silver: SilverBase + SilverPerLevel x the level, times the kind's factor, rounded. */
	float SilverBase = 2.f;
	float SilverPerLevel = 1.f;
	TMap<FName, float> KindFactor;
	/** One notice in this many pins an accessory as well (the hero's level or up to AccessoryLevelsBelow under it). */
	int32 AccessoryEvery = 3;
	int32 AccessoryLevelsBelow = 3;
	/** The highest tier a notice's accessory has; a tier above Common shows in one accessory of RareEvery. */
	int32 AccessoryTopTier = 3;
	int32 RareEvery = 4;
};

/**
 * The quests as data, read at start from Content/BrokenSky/Data: the design's quests.json as it is written
 * (all sixteen), the names of items from items.json. Tools/AIPlayers/sync_data.py copies both there.
 */
struct BROKENSKY_API FBSQuestData
{
	bool bLoaded = false;

	/** In the design's order. */
	TArray<FBSQuestSpec> Quests;
	TMap<FName, int32> QuestIndex;
	TMap<FName, FBSQuestTitleSpec> Titles;
	TMap<FName, FBSQuestItemInfo> Items;
	/** The things a quest's objective names (places.json "objects"). */
	TMap<FName, FBSQuestObjectSpec> Objects;
	/** The creatures a quest has the player find or lead. */
	TMap<FName, FBSQuestCreatureSpec> Creatures;

	/** The villages' notice boards (design/board.json), what their notices pay, and each reporter's words of thanks. */
	TArray<FBSBoardSpec> Boards;
	/** Board models the level still has where no board is (design/board.json "removed"): put away while the game runs. */
	TArray<FBSBoardGoneSpec> BoardsGone;
	FBSBoardRewardSpec BoardReward;
	TMap<FName, TArray<FString>> BoardThanks;
	/**
	 * The quests the boards make, three a board (one for each place), not among Quests (no person offers them and the
	 * story's checks pass them by): filled from the notice taken (UBSQuestSubsystem::FillBoardQuest). Find finds them as
	 * it finds the others.
	 */
	TArray<FBSQuestSpec> BoardQuests;
	TMap<FName, int32> BoardQuestIndex;
	/**
	 * Online, on a dedicated server: the board quests of the hero its rules act for now, each filled from his own notice
	 * (online-h; UBSQuestServed::BoardQuests, in BoardQuests' order), or null (single player, a joined client, no hero
	 * served). Find looks there first. Set by UBSQuestSubsystem::EnsureData.
	 */
	TFunction<const TArray<FBSQuestSpec>*()> OwnBoardQuests;

	FString Summary;

	bool Load(FString& OutError);

	const FBSQuestSpec* Find(FName Id) const;
	const FBSBoardSpec* FindBoard(FName BoardId) const;
	const FBSBoardSpec* FindBoardOfQuest(FName QuestId) const;
	const FBSBoardSpec* FindBoardOfObject(FName ObjectId) const;
	const FBSBoardTaskSpec* FindBoardTask(const FBSBoardSpec& Board, FName TaskId) const;
	const FBSQuestObjectiveSpec* FindObjective(const FBSQuestSpec& Quest, FName ObjectiveId, int32* OutStep = nullptr) const;
	FString ItemName(FName ItemId) const;

	/**
	 * A thing's name as it is shown now: the data's words in the player's language where they have a translation, else
	 * the English name with its capitals ("Sky Shard"), which no translation knows.
	 */
	static FString ShownName(const FString& DataName, const FString& EnglishName);

	/** design/board.json, if it is there: the boards, their tasks, rewards and thanks, and one quest a board to fill. */
	void LoadBoards(TSet<FName>& WantedObjects);

	/** True for the kinds of objective the game can count by play (all of them since gliding is in; false for one whose object or place the data lacks). */
	bool IsBuilt(const FBSQuestObjectiveSpec& Objective) const;
};
