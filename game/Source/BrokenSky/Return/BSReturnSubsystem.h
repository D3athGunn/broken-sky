#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BSReturnComponent.h"
#include "BSNetHeroSection.h"
#include "BSSaveSection.h"
#include "BSReturnSubsystem.generated.h"

struct FBSSafePlace;

class ACharacter;
class APawn;

/** A known trap (Content/BrokenSky/Data/traps.json): within Radius of Centre, with the feet below Below. */
struct FBSReturnTrap
{
	FName Id;
	FString Name;
	FVector2D Centre = FVector2D::ZeroVector;
	float Radius = 0.f;
	float Below = 0.f;
};

/**
 * The pause menu offers a return to the village if a hero gets stuck below the waterfall.
 *
 * The rules, for the hero they are given (never "the player"); the values are UBSReturnSettings':
 *  - AskReturn: the button's (and BSReturn's) call. Refused while he is dead, in a fight, already waiting, or while the
 *    button rests after his last return, unless he is stuck (StuckOf: deep water, a known trap, no ground to stand on,
 *    no room for his body, falling too long, nothing under him).
 *  - The wait: WaitSeconds with the cast bar. A blow, a fight, a cast of his own or his death breaks it, and Escape on
 *    his own machine (CancelReturn); moving does not (a hero in water drifts).
 *  - Then he gets off his mount and stands on open ground, clear of everybody, at the nearest safe place (the revive
 *    rule's: inns, camps, squares) of a village he has found. Dawnglade's square always counts. Nothing else of his
 *    changes. The button rests CooldownSeconds.
 *  - A hero falling with nothing under him (under the world, past the land's edge) is put at the village at once.
 *  - A hero loaded inside the ground, under the world or inside rock with no open ground near is put at the village
 *    (UBSSaveSubsystem::Apply calls PutAtVillage). One loaded in a known trap is put there too, a few seconds after
 *    the loading screen, unless a quest has brought him out by then (WatchLoadedInTrap).
 *
 * Online: AskReturn and CancelReturn send "hero.return" from a joined client; the server checks everything again,
 * runs the wait and moves the hero (UBSHeroMovementComponent::ServerPlace); his client is told each step with the
 * notice "hero.return_state" (its copy of the wait and the cooldown is what the interface shows). What the server must
 * take over later is listed in the lane's handoff (game/Saved/board/handoff_online.md, for the lane online).
 *
 * The villages a hero has found are saved with him (the section "return"); an older save has none and starts with
 * Dawnglade only.
 */
UCLASS()
class BROKENSKY_API UBSReturnSubsystem : public UTickableWorldSubsystem, public IBSSaveSection, public IBSNetHeroSection
{
	GENERATED_BODY()

public:
	static UBSReturnSubsystem* Get(const UObject* WorldContext);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ------------------------------------------------------------------ what the button and the keys call

	/** The hero asks to return (the pause menu's row, BSReturn). On a joined client it goes to the server. */
	void AskReturn(APawn* Hero);

	/** The hero's own wait ends here (Escape on his machine). On a joined client it goes to the server. */
	void CancelReturn(APawn* Hero);

	// ------------------------------------------------------------------ what the interface and the tests read

	/** Why the hero may not return now (none: he may), with the cooldown left and why he counts as stuck. */
	EBSReturnRefusal Evaluate(const APawn* Hero, float* OutCooldownLeft = nullptr, EBSReturnStuck* OutStuck = nullptr) const;

	/** Why he counts as stuck now (none: he does not). */
	EBSReturnStuck StuckOf(const APawn* Hero) const;

	/** The small line under the menu's row for a refusal ("Not during a fight", "Ready in 2 min 10 s"); empty for none.
	 *  A whole text is BSLOC's (looked up where it is drawn), a pattern BSFMT's (in the player's language already). */
	static FString ReasonText(EBSReturnRefusal Refusal, float CooldownLeft);

	/** The places a hero can return to: the revive rule's safe places (inns, camps, squares) and the hamlets. */
	const TArray<FBSSafePlace>* GetPlaces() const;

	/** The trap these feet are in, if any. */
	const FBSReturnTrap* FindTrap(const FVector& Feet) const;

	/** The safe place he would go to from this point (the nearest of the villages he has found that has a free spot),
	 *  with where he would stand (his capsule's middle) and his facing. False: none has room (FindRevivePoint then). */
	bool ChooseVillage(const ACharacter* Hero, const FVector& From, FName& OutPlace, FVector& OutMiddle, float& OutYaw, FString* OutName = nullptr) const;

	/** Rules: put him at the village chosen from this point now (off his mount, his wait over), and say why in the log.
	 *  Used by the wait's end, by a fall under the world and by a load. False if no place had room. */
	bool PutAtVillage(ACharacter* Hero, const FVector& From, const FString& Why);

	/** Rules: a hero loaded in a known trap. He stands where he was saved; once the loading screen is down, if he is
	 *  still in a trap after TrapLoadHoldSeconds he is put at the village. A quest that brings him out of the rift by
	 *  itself (the glide home sets him back on the Leap) does so first, and then nothing more happens. */
	void WatchLoadedInTrap(ACharacter* Hero, const FString& Why);

	/** The hero's part (made when bMake and there is none). */
	UBSReturnComponent* ComponentOf(APawn* Hero, bool bMake);
	static const UBSReturnComponent* FindComponent(const APawn* Hero);

	/** Words for the log and the tests. */
	static const TCHAR* RefusalWord(EBSReturnRefusal Refusal);
	static const TCHAR* StuckWord(EBSReturnStuck Stuck);
	static const TCHAR* EndWord(EBSReturnEnd End);

	/** One line about the hero: may he return, why not, stuck, the wait, found villages, where he would go. */
	FString Describe(APawn* Hero) const;

	const TArray<FBSReturnTrap>& GetTraps() const { return Traps(); }
	/** The point of a safe place of the design (its standing point if it names one); false if there is no such place. */
	bool PlacePoint(FName PlaceId, FVector& OutPoint, FString* OutName = nullptr) const;

	// IBSSaveSection "return": the villages found, the cooldown left.
	virtual FName GetSaveName() const override { return TEXT("return"); }
	virtual int32 GetSaveVersion() const override { return 1; }
	virtual void WriteSave(FJsonObject& Out) const override;
	virtual void ReadSave(const FJsonObject& In, int32 SavedVersion) override;
	virtual void ResetSave() override;

	// IBSNetHeroSection "return": the same of each player's hero, in his record on a realm server.
	virtual FName GetSectionName() const override { return GetSaveName(); }
	virtual int32 GetSectionVersion() const override { return GetSaveVersion(); }
	virtual bool IsReadyFor(const FBSNetHeroRef& Hero) const override;
	virtual bool WriteHero(const FBSNetHeroRef& Hero, FJsonObject& Out) const override;
	virtual bool ReadHero(const FBSNetHeroRef& Hero, const FJsonObject& In, int32 SavedVersion) override;
	virtual void StartHero(const FBSNetHeroRef& Hero) override;

	/** For a test: leave the save's section out while a file is written as an older game wrote it. */
	void SetSaveSectionRegistered(bool bOn);

private:
	static void WritePart(const UBSReturnComponent* Part, FJsonObject& Out);
	void ReadPart(UBSReturnComponent& Part, const FJsonObject& In) const;
	static void ResetPart(UBSReturnComponent& Part);

	/** Once for the whole process: the traps' file, the server's handler and the client's notice. */
	static void RegisterOnce();
	static TArray<FBSReturnTrap>& Traps();
	static void LoadTraps();

	void TickHero(ACharacter* Hero, UBSReturnComponent* Part, float DeltaTime, bool bRules);
	void StartFor(ACharacter* Hero);
	void EndFor(ACharacter* Hero, UBSReturnComponent* Part, EBSReturnEnd End);
	void Refuse(ACharacter* Hero, UBSReturnComponent* Part, EBSReturnRefusal Refusal, float CooldownLeft);
	bool PlaceHero(ACharacter* Hero, const FVector& Middle, float Yaw, bool& bOutGotOff);
	/** A spot of open ground near the place, with room for him and clear of everybody. */
	bool FindSpot(const ACharacter* Hero, const FVector& Point, FVector& OutMiddle) const;

	/** On a machine where a player sits: his own wait on the cast bar, a refusal or a break in the red line. */
	void ShowOwn(float DeltaTime);

	double Now() const;

	int32 ShownStart = 0;
	int32 ShownEnd = 0;
	int32 ShownRefusal = 0;
	TWeakObjectPtr<UBSReturnComponent> ShownPart;
	bool bBarOurs = false;
	double BarStart = 0.0;
	bool bSectionRegistered = false;
};
