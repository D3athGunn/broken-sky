#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "BSItemTypes.h"
#include "BSUITypes.generated.h"

struct FBSHeroIdentity;

/**
 * Who a unit is to the player: it chooses the colour of a name plate, a unit frame's name and a minimap dot
 * (the kit's who.* tokens).
 */
UENUM(BlueprintType)
enum class EBSUnitRelation : uint8
{
	/** Another player (an AI player). */
	Player,
	/** In the player's party. */
	Party,
	/** A person of the world: quest giver, vendor, guard. */
	Npc,
	/** A creature that leaves the player alone. */
	Neutral,
	/** A creature or person that attacks. */
	Hostile,
	Dead
};

/** What a name plate shows for one unit. Filled by the unit itself (IBSNameplateUnit) or by the interface for AI players. */
USTRUCT(BlueprintType)
struct FBSNameplateInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	FString Name;

	/** The line under the name: a guild (shown in angle brackets), or a role ("Stable master"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	FString SubLine;

	/** True puts SubLine in angle brackets, as a guild's name. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	bool bSubLineIsGuild = false;

	/** Shown before the name; 0 shows none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	int32 Level = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	EBSUnitRelation Relation = EBSUnitRelation::Npc;

	/** Where the plate goes in the world: just above the head (the mount included). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	FVector WorldLocation = FVector::ZeroVector;

	/** The unit's own model, where that is a part of the level and not of the unit's actor (a notice board): the
	 *  world hides a plate, but a thing's own model never hides its own name (task hud-001). */
	TWeakObjectPtr<const class UPrimitiveComponent> OwnModel;

	/** Health now and at most; MaxHealth 0 means the unit has no health to show. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	float Health = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	float MaxHealth = 0.f;

	/** The health bar shows on the plate (a creature that is fought or hostile). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	bool bShowHealth = false;

	/** A kit piece drawn above the name (marker_quest_available, marker_quest_turnin, ...); none for nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	FName Marker;

	/** A kit piece for the target frame's portrait (portrait_orc_f, crest_blade, an icon); none takes a plain disc. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate")
	FName Portrait;

	/** Optional appearance key of the model actually on screen. Keep Portrait a drawable fallback. */
	FName PortraitModel;

	/** The plate stays visible to this distance instead of the settings' (a quest giver); 0 keeps the settings'. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Nameplate", meta = (Units = "cm"))
	float VisibleDistance = 0.f;

	/** The unit is only a name over another's body (one of the stable's animals): that body. Its name and its icon stand
	 *  over this body, wherever it walks. None for a unit with a body of its own. */
	TWeakObjectPtr<const AActor> BodyOf;

	/** For a unit with no skinned body: how far WorldLocation hangs over the thing's own top. Its icon stands on the top. */
	float AboveTop = 0.f;

	/** The unit is on its feet for as long as nothing in the game has it sit, lie or ride (a person of the zone): what hangs
	 *  over it then stays at its standing height, however deep it bows over its work. */
	bool bStands = false;
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UBSNameplateUnit : public UInterface
{
	GENERATED_BODY()
};

/**
 * The one thing a unit does to get a name plate (and to be shown in the target frame): an actor that implements
 * this is found by the interface when it is spawned, with no registration. Creatures and NPCs implement it;
 * AI players need not (the interface reads them from the AI player subsystem). A hero implements it for its identity,
 * with no plate of its own (HasOwnNameplate is false); a person, who wears a hero's body, has both.
 */
class BROKENSKY_API IBSNameplateUnit
{
	GENERATED_BODY()

public:
	/** Fill Out and return true; return false to show no plate now (hidden, despawning). Called every frame while near. */
	virtual bool GetNameplateInfo(FBSNameplateInfo& Out) const = 0;

	/** False for a unit whose plate the interface makes itself (a hero: the AI players' plates come from their subsystem),
	 *  so it is not gathered with the units that plate themselves when it spawns. */
	virtual bool HasOwnNameplate() const { return true; }

	/** A hero's identity (name, race, class, level) for the unit frames and the chat; null for anything that is not a hero. */
	virtual const FBSHeroIdentity* GetHeroIdentity() const { return nullptr; }

	/** A person of the world's id (BSNpcSubsystem); None for anything else. */
	virtual FName GetPersonId() const { return NAME_None; }

	/** How far away its plate is still asked for, where that is farther than the plates' own reach (the settings'
	 *  NameplateTargetDistance); 0 keeps the reach. For a goal that must be seen from afar: the marker over First Wind's
	 *  landing ring, seen from the wall the glide starts on (lap-001). Asked of every far unit every frame: keep it cheap. */
	virtual float GetNameplateReach() const { return 0.f; }
};

/** What a unit frame shows: the player's frame and the target's. */
struct FBSUIUnitState
{
	bool bValid = false;
	FString Name;
	/** The class's name as shown ("Knight"); empty shows nothing. */
	FString ClassName;
	int32 Level = 0;
	EBSUnitRelation Relation = EBSUnitRelation::Player;
	float Health = 1.f;
	float MaxHealth = 1.f;
	bool bHasResource = false;
	float Resource = 1.f;
	float MaxResource = 1.f;
	/** The colour token of the resource bar: focus, mana or fury. */
	FName ResourceToken;
	bool bDead = false;
	/** A kit piece drawn through the portrait's disc; none draws a plain disc. */
	FName Portrait;
	/** The player's own frame writes the health as numbers, a target's as a percentage. */
	bool bIsPlayer = false;
	/** The unit is casting (a creature's tell before its rush): a warning on the target's frame. */
	bool bCasting = false;
	float CastShare = 0.f;
	FString CastName;
};

/** The kinds of floating text over a unit (the kit's hit.* tokens). */
UENUM(BlueprintType)
enum class EBSFloatingText : uint8
{
	/** Damage the player dealt. */
	Dealt,
	/** A critical hit the player dealt: larger, with a shake. */
	Crit,
	/** Damage the player took. */
	Taken,
	Heal,
	/** Miss, dodge, block: a word. */
	Miss,
	Experience
};

/**
 * One line of a tooltip under its title. A tooltip reads in sections (the kind, the main numbers, the stats, the
 * effects, the requirements, the story, the price, what a click does): the first line of each has bSection, and the
 * painter leaves more room above it.
 */
struct FBSUITooltipLine
{
	FString Text;
	/** A colour token of the kit. */
	FName ColorToken = TEXT("ivory.dim");
	bool bItalic = false;
	/** Words at the right end of the line's first row (the slot beside the kind, the speed beside the damage). */
	FString Right;
	FName RightColor = TEXT("ivory.dim");
	/** A sum of silver drawn after the words, with the coin; under 0: none. */
	int32 Silver = -1;
	/** The first line of a section. */
	bool bSection = false;
	/** A main number: the letters one size up. */
	bool bStrong = false;
};

/** A tooltip: what the pointer rests on, said in a title and a few lines. */
struct FBSUITooltip
{
	/** Names the thing, so the tooltip knows when the pointer moved to another. */
	FName Key;
	FString Title;
	FName TitleColor = TEXT("ivory");
	/** Item art above the text. Other tips keep their normal size. */
	FName PreviewIcon;
	bool bPreviewWorn = false;
	TArray<FBSUITooltipLine> Lines;
	/** 0: beside the pointer. 1: above Anchor (below it where there is no room). 2: left of Anchor (right of it where there is no room). */
	int32 Side = 0;
	/** The thing it speaks of, in the pixels of the window being painted (FBSUIPaint::ToAbsolute). */
	FBox2f Anchor = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
	/** The next line added begins a section (Section() sets it, the line takes it). */
	bool bSectionNext = false;
	/**
	 * The numbers the lines tell, each under a name ("if.health", "damage.min", "use.cooldown"), exactly as they are
	 * written. The tooltips' checks (BSUITipCheats) wear, use and cast the thing and compare the game with these.
	 */
	TArray<TPair<FName, float>> Facts;

	void Fact(const TCHAR* What, float Value) { Facts.Emplace(FName(What), Value); }

	/** The number told under a name; Otherwise when the tooltip tells none. */
	float FactOr(FName What, float Otherwise = 0.f) const
	{
		for (const TPair<FName, float>& Each : Facts)
		{
			if (Each.Key == What)
			{
				return Each.Value;
			}
		}
		return Otherwise;
	}

	bool HasFact(FName What) const
	{
		return Facts.ContainsByPredicate([What](const TPair<FName, float>& Each) { return Each.Key == What; });
	}

	/** The line after this call is the first of a new section. */
	void Section() { bSectionNext = true; }

	void Add(const FString& Text, FName ColorToken = TEXT("ivory.dim"), bool bItalic = false)
	{
		if (!Text.IsEmpty())
		{
			FBSUITooltipLine Line;
			Line.Text = Text;
			Line.ColorToken = ColorToken;
			Line.bItalic = bItalic;
			Line.bSection = bSectionNext && Lines.Num() > 0;
			bSectionNext = false;
			Lines.Add(Line);
		}
	}

	/** A line with words at its right end too. */
	void AddPair(const FString& Text, const FString& Right, FName ColorToken = TEXT("ivory.dim"), FName RightColor = TEXT("ivory.dim"))
	{
		if (!Text.IsEmpty() || !Right.IsEmpty())
		{
			Add(Text.IsEmpty() ? FString(TEXT(" ")) : Text, ColorToken);
			Lines.Last().Right = Right;
			Lines.Last().RightColor = RightColor;
		}
	}

	/** A main number, in the bigger letters. */
	void AddStrong(const FString& Text, FName ColorToken = TEXT("ivory"), const FString& Right = FString())
	{
		if (!Text.IsEmpty())
		{
			Add(Text, ColorToken);
			Lines.Last().bStrong = true;
			Lines.Last().Right = Right;
			Lines.Last().RightColor = ColorToken;
		}
	}

	/** Words and a sum of silver with its coin ("Sells for 2 (coin)"). */
	void AddSilver(const FString& Text, int32 Silver, FName ColorToken = TEXT("ivory.dim"))
	{
		Add(Text.IsEmpty() ? FString(TEXT(" ")) : Text, ColorToken);
		Lines.Last().Silver = FMath::Max(Silver, 0);
	}

	/** The whole tooltip as plain lines, for a log, a list or a test: "Left  |  Right", a sum as "N silver", an empty line between sections. */
	void Describe(TArray<FString>& OutLines) const
	{
		OutLines.Add(Title);
		for (const FBSUITooltipLine& Line : Lines)
		{
			if (Line.bSection)
			{
				OutLines.Add(FString());
			}
			FString Row = Line.Text.TrimStartAndEnd();
			if (Line.Silver >= 0)
			{
				Row += FString::Printf(TEXT(" %d silver"), Line.Silver);
			}
			if (!Line.Right.IsEmpty())
			{
				Row += TEXT("  |  ") + Line.Right;
			}
			OutLines.Add(Row);
		}
	}
};

/** The hero being made on the title's second page. */
struct FBSUIHeroChoice
{
	FName RaceId;
	bool bFemale = false;
	FName ClassId;
	FString Name;
	/** His start armour as the page's four rows chose it: four item ids in the order chest, hands, legs, feet (each one
	 *  a new hero may choose, UBSItemSubsystem::FindBasicPieces). Empty until the rows are filled with his class's own
	 *  set (UBSUISubsystem::ResetStartPieces). */
	TArray<FName> StartPieces;
};

/** One quest's part in a mark's note: the quest, what to do there, how far it has come. */
struct FBSUIMapNote
{
	FName QuestId;
	FString QuestTitle;
	/** What to do there, in the tracker's own words ("Supper for Tobin at the Old Wheel", "Return to Oswin"). */
	FString Step;
	/** How far it has come ("1 / 3"); empty for an objective alone. */
	FString Progress;
	/** The objective's id (o1), or "turnin" for a quest ready to hand in here, "waits" for one he will take in later. */
	FName What;
	/** The quest is ready to hand in here: its note comes first. */
	bool bReady = false;
};

/** A snapshot of one active effect on a visible unit. Refreshing the clock keeps its identity. */
struct FBSUIStatus
{
	FName Kind;
	FName SkillId;
	FName Icon;
	FString Name;
	FString Does;
	bool bHarmful = false;
	bool bBlessing = false;
	FLinearColor Colour = FLinearColor::White;
	float SecondsLeft = 0.f;
	float SecondsTotal = 0.f;
};

/** Which sign a mark is drawn with on the minimap and the map (BSUIMapSigns.h). */
enum class EBSUIMapSign : uint8
{
	/** A quest to have: the gold diamond with "!". */
	Offer,
	/** A quest of the log to hand in here: a disc in its colour with "?". */
	HandIn,
	/** Where a quest of the log wants the hero now: a diamond in its colour. */
	Goal,
	/** Who will take a quest of the log in once it is done, and a step the list names that comes after the one at hand:
	 *  smaller, a dark disc with "?" in a ring of the quest's colour. */
	Waits,
	/** Who has a quest for him later: grey and smaller. */
	Later,
	/** A trader, a trainer, the guild book, a rune stone, a signpost: FBSUIMapMark::Piece says which. */
	Service
};

/** A mark of a quest on the minimap and the map: someone with work, someone to hand in to, a place or a thing to go to. */
struct FBSUIMapMark
{
	FVector2f World = FVector2f::ZeroVector;
	double WorldZ = 0.;
	/** marker_quest_available, marker_quest_turnin, marker_quest_inactive, pip_quest, or a service's marker_service_*. */
	FName Piece;
	/** Who or what: the tooltip's title on the map. */
	FString Name;
	/** The quest or the person's service: the tooltip's line. */
	FString Line;
	/** The tooltip's second line: the service of a person whose quest has the mark, or what a service means for the hero now. */
	FString More;
	/** Something the hero is after (a hand-in, a goal): it stays on the minimap's rim when it is farther than the minimap shows. */
	bool bChase = false;
	/** 0 a person's quest marker, 1 a goal's pin, 2 a service's marker (a trader, a trainer, the guild book: Service says which). */
	int32 Kind = 0;
	/** The first quest the mark belongs to, for the note the map shows on it (one ready to hand in comes first); none for a
	 *  trade or a quest still on offer (they keep Line). The same as the first FBSUIMapNote; the others are in MoreNotes. */
	FName QuestId;
	FString QuestTitle;
	/** What to do there, in the tracker's own words ("Supper for Tobin at the Old Wheel", "Return to Oswin"). */
	FString Step;
	/** How far it has come ("1 / 3"): the objective's count where it counts, else the quest's objectives done; empty for one alone. */
	FString Progress;
	/** The first note's objective id, or "turnin" / "waits" (FBSUIMapNote::What). */
	FName NoteWhat;
	/** The other quests at this mark (a person who is one quest's goal and takes another in), in the note's order. */
	TArray<FBSUIMapNote> MoreNotes;
	/** What the mark is known by from one gathering to the next (the marks are gathered four times a second): a person's id,
	 *  a place's id, or a thing's id with which of several it is. A pinned note and the tooltip made for a mark go by it. */
	FName Key;
	/** The person the mark stands for or leads to: a goal to serve, greet or talk to joins this person's mark and no neighbour's. None for a place or a thing. */
	FName Person;
	/** A ground to hunt or gather in: its radius in centimetres, drawn as a soft circle round Area; 0 for a point. */
	float Radius = 0.f;
	/** The ground's own middle (its place's point), also where the mark it shares stands a few metres off. */
	FVector2f Area = FVector2f::ZeroVector;
	/** The person the quest is handed in to. */
	bool bTurnIn = false;
	/** The person's service (trader, trainer, guild), with a quest's mark too; none for nobody's. */
	FName Service;
	/** What it is drawn as, and the colours of the quests that want the hero here (UBSUIIconSubsystem::QuestColour), the
	 *  first note's first; none for an offer, a service and a quest for later. Worked out once the marks are gathered. */
	EBSUIMapSign Sign = EBSUIMapSign::Goal;
	TArray<FLinearColor, TInlineAllocator<2>> Colours;
	/** Drawn faded: a fast travel destination the hero has not reached yet (travel-001), shown on the map opened at a sign. */
	bool bDim = false;

	/** Is the quest any of this mark's notes? */
	bool HasQuest(FName Quest) const
	{
		return !Quest.IsNone() && (QuestId == Quest || MoreNotes.ContainsByPredicate([Quest](const FBSUIMapNote& Note) { return Note.QuestId == Quest; }));
	}

	/** "turnin" and "waits" are one note: the quest's, at the person who takes it in. */
	static bool IsTakerNote(FName What)
	{
		static const FName TurnIn(TEXT("turnin"));
		static const FName Waits(TEXT("waits"));
		return What == TurnIn || What == Waits;
	}

	/** Is this objective of the quest (its id, or "turnin" / "waits") any of this mark's notes? */
	bool HasNote(FName Quest, FName What) const
	{
		auto Same = [What](FName Other) { return Other == What || (IsTakerNote(Other) && IsTakerNote(What)); };
		return !Quest.IsNone() && ((QuestId == Quest && Same(NoteWhat))
			|| MoreNotes.ContainsByPredicate([Quest, &Same](const FBSUIMapNote& Note) { return Note.QuestId == Quest && Same(Note.What); }));
	}
};

/**
 * What a person offers besides quests, as the interface shows it (BSUIServices.cpp; task items-001, 3 Dec 2026): the
 * marker over the head when there is no quest's, the glyph in the name line when there is, the mark on the minimap
 * and the map, and the line in the map's tooltip, under the name and at the top of the person's window.
 */
struct FBSUIService
{
	/** trader, trainer, guild (UBSNpcSubsystem::HasService). */
	FName Service;
	/** The kit's piece for it (UBSUISettings::ServiceMarkerPieces): marker_service_trader, ... */
	FName Piece;
	/** What the person does, in one short sentence, the same for every hero: "Teaches the Knight's skills.", "Sells food and drink." */
	FString Line;
	/** What it means for this hero now (a trainer's): "Next: Stand Fast at level 4.", "Not your class."; empty for the others. */
	FString ForYou;
	/** The trainer of the hero's class, with a skill he can learn now. */
	bool bReady = false;
};

/** One thing the hero carries, for the character window. */
struct FBSUIGearRow
{
	/** "Main hand", "Off hand", "Worn". */
	FString Slot;
	FString Name;
	FName Icon;
	/** The design's item, if the piece is one; none for a piece the design does not list, and for an empty slot. */
	FName ItemId;
	/** The place on the hero (the inventory's nine); an empty one has no name and no item. */
	EBSEquipSlot WornSlot = EBSEquipSlot::None;
};

/** The character window's contents, gathered once a frame while it is open. */
struct FBSUICharacterSheet
{
	FString Name;
	/** "Level 1 Light Elf Knight". */
	FString Line;
	/** "Melee, sturdy". */
	FString Role;
	FString Description;
	FName Portrait;
	TArray<FBSUIGearRow> Gear;
	/** A label and its value: Health, Experience, Armour, Weapon, Silver. */
	TArray<TPair<FString, FString>> Numbers;
	float ExperienceShare = 0.f;
};

/** One slot of the action bar, as combat fills it. */
struct FBSUIActionSlot
{
	/** The skill's id in the design, for its tooltip; none for anything else. */
	FName SkillId;
	/** The item of the design the place holds (the bar's layout, BSUIActionBar.cpp); none for a skill or nothing.
	 *  An item's count is shown even at 0, greyed, until more come. */
	FName ItemId;
	/** That item's quality token (FBSUIItem::QualityToken) for the icon's edge, as in the bag (bag-001); none for a skill. */
	FName Quality;
	/** A kit piece (icon_skill_strike); none is an empty slot. */
	FName Icon;
	/** The key shown at the slot's top right. */
	FString KeyLabel;
	/** Stack count at the bottom right; 0 shows none. */
	int32 Count = 0;
	/** Seconds of cooldown left and in all; the interface keeps no timer of its own, combat writes these every frame. */
	float CooldownLeft = 0.f;
	float CooldownTotal = 0.f;
	/** The global cooldown: the same wedge, lighter, with no number. */
	bool bGlobalCooldown = false;
	bool bActive = false;
	bool bUsable = true;
	/** The target is too far or too near for it: the icon is dimmed and the key turns red. */
	bool bOutOfRange = false;
	bool bNoResource = false;
	bool bLocked = false;
	/** World seconds when the slot was last pressed, for the press flash. */
	double PressedAt = -1000.0;
};

/** What one place of the action bar holds in the player's own layout: a skill, an item, or nothing (both none). */
struct FBSUIBarPlace
{
	FName SkillId;
	FName ItemId;

	bool IsEmpty() const { return SkillId.IsNone() && ItemId.IsNone(); }
	bool operator==(const FBSUIBarPlace& Other) const { return SkillId == Other.SkillId && ItemId == Other.ItemId; }
};

/** One line of the skills window: a skill of the hero's class. */
struct FBSUISkillRow
{
	FName SkillId;
	FString Name;
	FName Icon;
	/** The hero knows it: it can be dragged onto the bar. */
	bool bKnown = false;
	/** The level it is taught at. */
	int32 Level = 1;
};
