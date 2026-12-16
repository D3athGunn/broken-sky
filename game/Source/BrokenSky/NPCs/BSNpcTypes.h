#pragma once

#include "CoreMinimal.h"
#include "BSNpcTypes.generated.h"

class ABSNpcCharacter;

/** What kind of prepared line a person says (design/lines.json, the "npc" list, and what quests make them say). */
UENUM(BlueprintType)
enum class EBSNpcLineKind : uint8
{
	/** On talking to them. */
	Greeting,
	/** When the player walks away from the exchange. */
	Farewell,
	/** Said aloud unasked, every one to three minutes. */
	Bark,
	/** A crier's announcement, every two to four minutes. */
	Cry,
	/** An answer to something that happened (a trigger). */
	React,
	TrainerTeach,
	TrainerNothingNew,
	TrainerOtherClass,
	/** A turn of two people talking to each other. */
	Talk,
	/** A line of a told piece (a scene). */
	Scene,
	/** What a quest makes them say: an offer, a reminder, thanks, an objective's answer. */
	Quest
};

/** A thing laid beside a person's body (npcs.json "props": the dreamer's heap of rags and his sack, dreamer-001). */
struct FBSNpcProp
{
	/** The static mesh (a soft path). */
	FSoftObjectPath Mesh;
	/** Where, in the body's own space from its feet: forward, right, up (cm). */
	FVector At = FVector::ZeroVector;
	/** Its turn in the body's space (pitch, yaw, roll in degrees) and its size. */
	FRotator Turn = FRotator::ZeroRotator;
	FVector Scale = FVector::OneVector;
};

/** One person of the zone, as design/npcs.json writes them. Ids are the design's (npc_maera, pl_five_hands_fountain). */
USTRUCT(BlueprintType)
struct FBSNpcSpec
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FString Name;

	/** The line under the name plate ("Reeve of Dawnglade"); may be empty. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FString Title;

	/** light_elf, dark_elf, human, orc, draconid; "any" for a role anyone fills. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName RaceId;

	/** female, male or either. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName Sex;

	/** The design's words for what they do ("stable master, quest giver"). */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FString Role;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName PlaceId;

	/** Item ids they sell; empty for no shop. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	TArray<FName> Sells;

	/** The class they train (cl_knight), or none. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName Teaches;

	/** The design's words for what else they do ("found a guild", "heals the player for free"); words only. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	TArray<FString> Services;

	/**
	 * What the game really does when the hero talks to them, besides quests (design/npcs.json "service"; task items-001,
	 * 3 Dec 2026): guild (the guild book). A trader and a trainer are not written here: they are known by Sells and
	 * Teaches (UBSNpcSubsystem::HasService answers trader and trainer from those).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	TArray<FName> GameServices;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	TArray<FName> QuestsGiven;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	TArray<FName> QuestsTurnedIn;

	/** No name of their own (a gate guard); Count bodies share the id. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	bool bGeneric = false;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	int32 Count = 1;

	/** Where the design puts them, zone centimetres (X east, Y south); a spot of the level's layout takes its place. */
	FVector2D DesignPos = FVector2D::ZeroVector;

	/** More places for a role with several bodies. */
	TArray<FVector2D> AlsoAt;

	/**
	 * A stretch of road the role's bodies from PatrolFromCopy on ride there and back, in pairs (the road wardens: the
	 * design's "mounted patrol, two pairs"; task ai-001, 2 Dec 2026): its two ends, zone centimetres. Empty: they stand.
	 */
	TArray<FVector2D> PatrolBetween;
	int32 PatrolFromCopy = 0;
	/** The mount they ride (a row of the game's mounts); none: on foot. */
	FName PatrolMount;

	/** The words lines.json files a role's lines under: class_trainer, vendor, guard, villager. */
	TArray<FName> RoleWords;

	/**
	 * How they are found (design/npcs.json "pose"; task quests-002, 6 Dec 2026): none (they stand), sit_seat (on a bench
	 * or stool behind them, with the seat clips), sit (on the ground), lie (lying, the death clip held). A quest may change
	 * it while the game runs (UBSNpcSubsystem::SetPose: the wounded man gets to his feet). One who sits or lies does not
	 * turn to the player; one who sits still looks at him.
	 */
	FName Pose;
	/**
	 * A clip of the heroes' the body plays for as long as it is there (npcs.json "pose" when it names none of the states
	 * above: "LieBack", hero_clips.json), and it never turns to the player nor looks at him: the dreamer lies on his back
	 * under the bridge (dreamer-001). None: the person stands, turns and looks as people do.
	 */
	FName PoseClip;
	/**
	 * Now and then a clip of the heroes' over the pose, and back into it (npcs.json "now_and_then": {"clip":
	 * "LieBackWave", "seconds": [30, 60], "with_line": "ln_dabney_bark_03"}): each time a span drawn in the range has
	 * passed (from the body's coming and from the clip's last start), and whenever the person says that line. The clip
	 * begins and ends on the pose's own first frame: the dreamer waves at nothing (dreamer-001). None: the pose only.
	 */
	FName NowAndThen;
	FVector2D NowAndThenSeconds = FVector2D(30.0, 60.0);
	FName NowAndThenLine;
	/** Things laid beside the body (npcs.json "props"). */
	TArray<FBSNpcProp> Props;
	/** An effect that plays over the body for as long as it is there (npcs.json "aura": a Niagara system's soft path),
	 *  and where, in the body's space from its feet (forward, right, up, cm). */
	FSoftObjectPath Aura;
	FVector AuraAt = FVector::ZeroVector;
	/** A material in place of the first of their own body's (npcs.json "skin": the dreamer's rags on the commoner's
	 *  body). Only on the body of their own it is made for (npc_bodies.json); never on a hero's body. */
	FSoftObjectPath Skin;
};

/** A person as a point: for the map, the minimap and anything else that wants to know where people are. */
USTRUCT(BlueprintType)
struct FBSNpcPoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName Id;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FString Title;

	/** Where they stand in this level. Z is the ground once they have had a body, else 0. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FVector Location = FVector::ZeroVector;

	/** A kit piece for their quest marker (marker_quest_available, marker_quest_turnin), or none. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	FName Marker;

	/** Null while they are too far to have a body. */
	UPROPERTY(BlueprintReadOnly, Category = "NPC")
	TObjectPtr<ABSNpcCharacter> Body = nullptr;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FBSNpcTalkStarted, FName, NpcId, ABSNpcCharacter*, Npc);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBSNpcTalkEnded, FName, NpcId);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FBSNpcSpoke, FName, NpcId, ABSNpcCharacter*, Npc, const FString&, Text, EBSNpcLineKind, Kind);

/** The quests' seam: what a person opens the exchange with instead of a greeting (an offer, a reminder, thanks). */
DECLARE_DELEGATE_RetVal_TwoParams(bool, FBSNpcOpeningLine, FName /*NpcId*/, FString& /*OutText*/);

/** The quests' seam: the talk key was pressed; true if something nearer than any person took it (a thing to pick up or use). */
DECLARE_DELEGATE_RetVal(bool, FBSNpcKeyOverride);

/** The quests' seam: a right click that met no person, at this pixel of the screen; true if something took it. */
DECLARE_DELEGATE_RetVal_TwoParams(bool, FBSNpcWorldClick, float /*X*/, float /*Y*/);

/** The quests' seam: the marker over a person's head, or none. */
DECLARE_DELEGATE_RetVal_OneParam(FName, FBSNpcMarkerQuery, FName /*NpcId*/);

/** The quests' seam: how much the quests want this person talked to now: 2 an accepted quest asks for them (a greeting,
 *  a hand-in), 1 they have a quest to offer, 0 not at all. */
DECLARE_DELEGATE_RetVal_OneParam(int32, FBSNpcWantedQuery, FName /*NpcId*/);
