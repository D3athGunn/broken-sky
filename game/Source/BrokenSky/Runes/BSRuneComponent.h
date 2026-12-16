#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSCombatTypes.h"
#include "BSRuneComponent.generated.h"

/** Why a hero may not touch a stone now (none: he may). */
UENUM()
enum class EBSRuneRefusal : uint8
{
	None,
	NoHero,
	NoStone,
	Dead,
	Far,
	/** The stone rests for this hero: he touched it a short while ago. */
	Resting
};

/** A blessing of the data (Content/BrokenSky/Data/runes.json, "blessings"; and draughts.json, the blessings a drink
 *  gives: the Dreamer's Draught, dreamer-001). */
struct FBSRuneBlessingSpec
{
	FName Id;
	/** "Blessing of Vigour": a whole text of the game (looked up where it is drawn). */
	FString Name;
	/** "Greatest health +10%": what it gives, in the words the tooltip shows. */
	FString Line;
	/** health_pct, damage_pct, taken_pct (with CreatureKind), xp_pct; power_pct (damage and healing alike); haze (no
	 *  number: the drinker's swimming head and crooked walk, UBSDraughtEffects). */
	FName Stat;
	float Percent = 0.f;
	/** For taken_pct: the creatures' kind (design/creatures.json) whose blows it lessens. */
	FName CreatureKind;
	/** The colour family of the effects, and the stone's glow and the icon's edge in sRGB. */
	FName Family;
	FColor Colour = FColor::White;
	FName Mesh;
	FName Icon;
	/** How long it lasts, in real seconds; 0: the data's Seconds (a rune stone's blessing). */
	float Seconds = 0.f;
	/** Where it comes from: none for a rune stone's; "draught" for one a drink gives (draughts.json). */
	FName Source;
	/** The tooltip's last line, in the data's words (a draught's); empty: the rune stone's line. */
	FString Note;

	bool IsStones() const { return Source.IsNone(); }
};

/** A stone of the data (Content/BrokenSky/Data/runes.json, "stones"), placed in the level by the same tool. */
struct FBSRuneStone
{
	FName Id;
	FName Kind;
	/** The stone's foot on the ground. */
	FVector Location = FVector::ZeroVector;
	float Yaw = 0.f;
	FName Mesh;
	/** The nearest place of the design, and where the stone stands, for the log and the map's note. */
	FName Near;
	FString What;
};

/** Everything of runes.json. */
struct FBSRuneData
{
	/** How long a blessing lasts, in real seconds. */
	float Seconds = 600.f;
	/** How long a stone rests for a hero after he touched it. */
	float RestSeconds = 120.f;
	/** How near (flat) a hero's middle stands to touch a stone. */
	float ReachCm = 400.f;
	/** How near the player's own hero comes for a stone to be found (on his map). */
	float FoundCm = 3000.f;
	/** The tag of the stones' actors in the level (the second tag is the stone's id). */
	FName LevelTag;
	TArray<FBSRuneBlessingSpec> Blessings;
	TArray<FBSRuneStone> Stones;

	const FBSRuneBlessingSpec* FindBlessing(FName Id) const { return Blessings.FindByPredicate([Id](const FBSRuneBlessingSpec& Each) { return Each.Id == Id; }); }
	/** How long this blessing lasts: its own time, or the stones' Seconds. */
	float SecondsOf(const FBSRuneBlessingSpec& Spec) const { return Spec.Seconds > 0.f ? Spec.Seconds : Seconds; }
	const FBSRuneStone* FindStone(FName Id) const { return Stones.FindByPredicate([Id](const FBSRuneStone& Each) { return Each.Id == Id; }); }
};

/** A blessing a hero has now, for the interface (the row under his frame, its tooltip). */
struct FBSRuneBlessingView
{
	FName Kind;
	const FBSRuneBlessingSpec* Spec = nullptr;
	float SecondsLeft = 0.f;
	float SecondsTotal = 0.f;
};

/**
 * One hero's blessings of the rune stones (UBSRuneSubsystem keeps the rules): when each ends, when each stone he
 * touched may be touched by him again, and the stones he has found. The subsystem puts one on every player's hero
 * where the rules run (single player, the server) and on the player's own hero on a joined client, where it holds what
 * the server said, for the interface.
 *
 * Times are on the subsystem's clock (UBSRuneSubsystem::Clock): real seconds, as the task asks ("10 real minutes"),
 * that run on while the game is closed.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSRuneComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSRuneComponent();

	/** A blessing's kind and the clock's time it ends. One of each kind: the same kind again refreshes it. */
	TMap<FName, double> Ends;

	/** A stone's id and the clock's time this hero may touch it again. */
	TMap<FName, double> Rests;

	/** The stones the player has come near: his map shows them. (Found where the rules run; a joined client is told.) */
	TSet<FName> Found;

	/** A realm server: his record was read (or begun); until then nothing he passes counts. */
	bool bRead = false;
	/** A realm server: his client is told all of it, without a word to the player, once it hears of its hero. */
	bool bTellAll = false;

	/** What his blessings do now, as last given to his combat. */
	FBSBlessingScale Applied;

	/** Counted up at each change of his blessings, at each refusal and each stone found: the interface shows each once. */
	int32 Serial = 0;
	int32 RefusalSerial = 0;
	EBSRuneRefusal LastRefusal = EBSRuneRefusal::None;
	float LastRefusalLeft = 0.f;
	/** The last blessing he was given, and the stone (for the log and the tests). */
	FName LastKind;
	FName LastStone;
	int32 Given = 0;
	/** The last change of his greatest health by his blessings (UBSRuneSubsystem::Push): the greatest health and his
	 *  health's share of it just before and just after, and when (the world's seconds), for the tests. */
	float MaxBefore = 0.f;
	float MaxAfter = 0.f;
	float ShareBefore = 0.f;
	float ShareAfter = 0.f;
	double MaxChangedAt = -1000.0;
};
