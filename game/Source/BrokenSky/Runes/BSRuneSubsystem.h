#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSRuneComponent.h"
#include "BSNetHeroSection.h"
#include "BSSaveSection.h"
#include "BSRuneSubsystem.generated.h"

class AActor;
class APawn;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The rune stones that bless whoever touches them.
 *
 * Ten stones stand across the zone (Content/BrokenSky/Data/runes.json, written with their layout by
 * Tools/Runes/make_runes.py; the level's actors carry the tag "Runes" and the stone's id). Each is of one of four kinds,
 * and each kind gives one blessing for Seconds of real time (10 minutes): greatest health +10%, damage +5%, damage
 * taken from beasts -10%, experience from kills and quests +10%.
 *
 * The rules, for the hero they are given (never "the player"):
 *  - Touch: F at a stone ("Touch: rune stone"), within ReachCm. Refused while he is dead, far, or while the stone rests
 *    for him: RestSeconds (2 minutes) after he touched it. Another stone of the same kind does not rest.
 *  - A blessing of another kind is added to his; the same kind again starts its time anew (refreshes; never two).
 *  - Death keeps them: a blessing runs its time whatever happens to him, and is gone only when its time is.
 *  - The time is real time (UTC), which runs on while the game is closed; a blessing saved with 4 minutes left and
 *    loaded 3 minutes later has 1 left.
 *  - What a blessing does is the combat's (UBSCombatComponent::SetBlessingScale): every number the game shows or uses
 *    goes through it.
 *
 * Online (stage 1's rule: the server gives and times it): Touch on a joined client sends "runes.touch"; the server
 * checks everything again for the hero whose player asked, gives the blessing, times it and ends it, and tells his
 * client each change ("runes.state": the kinds and the seconds left) and every player the flare ("runes.flare"). A
 * refusal goes back to him alone ("runes.refused"). The stones he has found are his own client's (saved in single
 * player only, as the rest of the save).
 *
 * The look: the stone's runes take the blessing's colour and flare at a touch, the hero gets a short effect (a
 * stand-in row of effects.json until lane fx makes the blessing's own), and the interface shows the blessing as an icon
 * with its time under the hero's frame (SBSBlessings), with a tooltip; a found stone is on the map.
 */
UCLASS()
class BROKENSKY_API UBSRuneSubsystem : public UTickableWorldSubsystem, public IBSSaveSection, public IBSNetHeroSection
{
	GENERATED_BODY()

public:
	static UBSRuneSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The stones and the blessings (read once a run). */
	static const FBSRuneData& GetData();

	// ------------------------------------------------------------------ what the key and the tests call

	/** The hero touches the stone (F at it). On a joined client it goes to the server. */
	void Touch(APawn* Hero, FName StoneId);

	/** Where the rules run (single player, the server): gives the hero a blessing of the data that comes from no stone
	 *  (a draught's, dreamer-001) for its own time; the same kind again starts its time anew and never stacks. His client
	 *  is told as after a touch. False: no hero, or no such blessing, or a joined client (nothing is given there). */
	bool GrantBlessing(APawn* Hero, FName Kind);

	/** Why he may not touch it now (none: he may), and the seconds it still rests for him. Where the rules run this is the
	 *  rule; on a joined client it is what his client knows (the server decides). */
	EBSRuneRefusal Evaluate(const APawn* Hero, FName StoneId, float* OutRestLeft = nullptr) const;

	// ------------------------------------------------------------------ what the interface and the tests read

	/** The stone in his reach that F would touch, with the reach's score (lower is better: UBSNpcSubsystem::ReachScore);
	 *  none when no stone is in reach. */
	const FBSRuneStone* StoneInReach(const APawn* Hero, double* OutScore = nullptr) const;

	/** His blessings now, in the data's order of the kinds. */
	void GetBlessings(const APawn* Hero, TArray<FBSRuneBlessingView>& Out) const;

	/** Seconds left of his blessing of this kind (0: none). */
	float SecondsLeft(const APawn* Hero, FName Kind) const;

	/** What his blessings do (all factors 1 without one). */
	FBSBlessingScale ScaleOf(const APawn* Hero) const;

	/** Has the player found this stone (come near it): it is on his map. */
	bool IsFound(const APawn* Hero, FName StoneId) const;

	/** The clock blessings and rests are timed on: real seconds since 1970 (UTC) when the run began, then the run's own
	 *  steady clock (a change of the computer's clock while the game runs moves nothing), plus a test's skip (SkipClock). */
	double Clock() const;

	/** A test's sped-up time: the clock runs this many seconds on at once (the blessings end, the stones stop resting,
	 *  at the next frame). Where the rules run; on a joined client the server's own BSRuneSkip does it. */
	void SkipClock(double Seconds);

	/** The hero's part (made when bMake and there is none). */
	UBSRuneComponent* ComponentOf(APawn* Hero, bool bMake);
	static const UBSRuneComponent* FindComponent(const APawn* Hero);

	/** The stone's actor's mesh in the level (none when the level has not got it). */
	UStaticMeshComponent* StoneMesh(FName StoneId) const;
	int32 CountStonesInLevel() const;
	/** Does the stone stand in this world (an actor of the level with its tag), on any machine, the server's too? The
	 *  data names ten stones; a level without them (a checkout's level before the stones were handed over, a test's
	 *  level) offers none, finds none and gives no blessing (the judge's read, runes-001). */
	bool IsStoneHere(FName StoneId) const;

	/** The flare's glow now (the material's GlowPower), for the tests: 0 when the stone is not in the level. */
	float GlowOf(FName StoneId) const;
	/** How many flares this machine has shown since the level began (any stone, any hero), for the tests. */
	int32 CountFlaresShown() const { return FlaresShown; }
	/** How many flare lights stand in the world now (one while a stone flares, none after), for the tests. */
	int32 CountFlareLights() const;

	/** Words for the log and the tests. */
	static const TCHAR* RefusalWord(EBSRuneRefusal Refusal);
	/** The line under the screen for a refusal ("This stone rests: 1 min 20 s"); a pattern in the player's language. */
	static FString RefusalText(EBSRuneRefusal Refusal, float RestLeft);
	/** "9 min 58 s", "45 s" in the player's language. */
	static FString TimeText(float Seconds);
	/** "10m", "45s" under an icon. */
	static FString ShortTimeText(float Seconds);

	/** One line about the hero: his blessings and their time, the stones that rest for him, how many he found. */
	FString Describe(const APawn* Hero) const;

	// IBSSaveSection "runes": the stones found, his blessings and the stones resting, with their ends in real time.
	virtual FName GetSaveName() const override { return TEXT("runes"); }
	virtual int32 GetSaveVersion() const override { return 1; }
	virtual void WriteSave(FJsonObject& Out) const override;
	virtual void ReadSave(const FJsonObject& In, int32 SavedVersion) override;
	virtual void ResetSave() override;

	// IBSNetHeroSection "runes": the same of each player's hero, in his record on a realm server.
	virtual FName GetSectionName() const override { return GetSaveName(); }
	virtual int32 GetSectionVersion() const override { return GetSaveVersion(); }
	virtual bool IsReadyFor(const FBSNetHeroRef& Hero) const override;
	virtual bool WriteHero(const FBSNetHeroRef& Hero, FJsonObject& Out) const override;
	virtual bool ReadHero(const FBSNetHeroRef& Hero, const FJsonObject& In, int32 SavedVersion) override;
	virtual void StartHero(const FBSNetHeroRef& Hero) override;

private:
	void WritePart(const UBSRuneComponent* Part, FJsonObject& Out) const;
	void ReadPart(UBSRuneComponent& Part, const FJsonObject& In) const;
	static void ResetPart(UBSRuneComponent& Part);
	/** A realm server: his client hears which stones he has found, and his blessings and rests. */
	void TellAll(APawn* Hero, UBSRuneComponent& Part);
	/** The line in the player's own chat: a stone is on his map now. */
	void ShowFound(const FBSRuneStone& Stone);

	/** Once for the whole process: the data, the server's handler and the clients' notices. */
	static void RegisterOnce();
	static FBSRuneData& Data();
	static void LoadData();

	/** Rules: give him the stone's blessing (the checks are done). */
	void Give(APawn* Hero, const FBSRuneStone& Stone);
	/** Rules: refuse him, and tell him why. */
	void Refuse(APawn* Hero, UBSRuneComponent* Part, EBSRuneRefusal Refusal, float RestLeft);
	/** Rules: end what has run out (blessings, rests); true if a blessing ended. */
	bool Expire(const APawn* Hero, UBSRuneComponent* Part, double Now);
	/** His combat takes what his blessings do now; where the rules run for a hero played from afar, his client is told. */
	void Push(APawn* Hero, UBSRuneComponent* Part, bool bTell);
	/** The flare of a stone, the effect on the hero and, for the player's own hero, the toast, the line and the sound. */
	void ShowTouch(FName StoneId, AActor* Hero, FName Kind);
	void ShowTouchNow(FName StoneId, AActor* Hero, FName Kind);

	/** The stones' actors of the level, each with its glow (found again until all are). */
	void FindStoneActors();
	void TickLook(float DeltaTime);
	/** Where the rules run: a stone a player's hero comes near is found (on his map). */
	void TickFound(float DeltaTime);

	struct FStoneLook
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		TWeakObjectPtr<UMaterialInstanceDynamic> Glow;
		/** The flare's light, while the stone flares (UBSRuneSettings::FlareLightCandelas). */
		TWeakObjectPtr<UPointLightComponent> Light;
		double FlareAt = -1000.0;
		float Shown = -1.f;
	};
	/** The flare's light before the stone's carved face, in its blessing's colour, dark until TickLook brightens it. */
	UPointLightComponent* MakeFlareLight(FName StoneId, FStoneLook& Look);
	TMap<FName, FStoneLook> Looks;
	/** The flare's light gone (its stone's glow lost, or the world ending). */
	static void PutOutLight(FStoneLook& Look);
	/** The stones that stand in this world, each with its actor, and when they were last looked for (IsStoneHere). */
	mutable TMap<FName, TWeakObjectPtr<const AActor>> StonesHere;
	mutable double StonesHereAt = -1000.0;
	int32 FlaresShown = 0;
	int32 LookTries = 0;
	float SinceLookTry = 1000.f;
	float SinceFoundCheck = 0.f;
	double ClockSkip = 0.0;
	/** A skip moved every blessing's time: the next frame tells each hero's client its times anew (where the rules run),
	 *  even when the skip ended none (dreamer-001's online test: a swimming head that had just ended by itself left the
	 *  client with the power's time from before the skip). */
	bool bTellAfterSkip = false;
	bool bSectionRegistered = false;
	/** What the save had for the player's hero before he stood in the world (applied when he does). */
	TSharedPtr<FJsonObject> PendingSave;
};
