#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSNetRequests.h"
#include "BSEmoteComponent.generated.h"

class ACharacter;
class UAnimInstance;
class IBSActionAnimator;
class UBSCombatComponent;
class UBSGlideComponent;
class UBSMountComponent;
class UBSSwimComponent;

/** Why an emote was not begun (the owner is told; the interface shows the settings' red line for it). */
UENUM()
enum class EBSEmoteRefusal : uint8
{
	None,
	/** Not an emote of lines.json, or no clip of hero_clips.json for it. */
	Unknown,
	Riding,
	Gliding,
	Swimming,
	/** On a quest's seat. */
	Seated,
	Dead,
	Casting,
	Moving,
	InAir,
	/** The server's own word (BeginByServer) where it is not for: not a dedicated server, or a hero a player has. Never
	 *  sent to a client. */
	NotServers
};

/** What every machine is to show of a hero's emote: the server's word (single player: the game's own). */
USTRUCT()
struct FBSEmoteState
{
	GENERATED_BODY()

	/** The emote ("dance", the chat's command without its slash); none for no emote. */
	UPROPERTY()
	FName Id;

	/** Counts up with every change, a start or an end: a machine that has shown this number has nothing to do. The same
	 *  emote begun twice (a second wave) is two numbers. Four bytes, so no number of changes unseen comes round again. */
	UPROPERTY()
	int32 Serial = 0;

	/** For an end: a sitting hero gets up (SitUp), because he wished to move or ended it himself. Death, a mount, the
	 *  wing, the water, a skill or a blow end it without getting up: what took him plays instead. */
	UPROPERTY()
	bool bRise = false;
};

/** One emote as the data has it. */
struct FBSEmoteSpec
{
	FName Id;
	/** The hero's clip (A_Hero_<Clip>); for the sit, the loop between SitDown and SitUp. */
	FName Clip;
	/** One round of the clip (hero_clips.json). */
	float Seconds = 0.f;
	/** Plays until it is ended (Dance); otherwise once. */
	bool bLoop = false;
	/** Sits down on the ground: SitDown, the Sit loop, SitUp. */
	bool bSit = false;
};

/**
 * A hero's emotes: the wheel on X, the chat's /dance and the AI players' answer all go through here, so they do the
 * same thing. Part of every hero; it ticks only while an emote is wanted or shown.
 *
 * What plays: the clip of the emote's name. A looping clip (Dance) plays until it is ended, the rest once; the sit
 * goes down (SitDown), sits (Sit, looping) and gets up (SitUp) when a move key is pressed, the hero held in place
 * meanwhile as on a quest's seat.
 *
 * What ends it: a move (a key, a test's drive, any speed over UBSEmoteSettings::MoveStopSpeed), a jump or a fall, the
 * wing, the water, a mount, a quest's seat, a skill (a cast), a blow taken, death, another action's clip over it.
 *
 * Online (the rule of lane online: the client asks, the server decides and everyone shows it). The owner asks with
 * ServerEmote; the server checks the hero is on foot, still and alive, and sets State, which reaches every machine,
 * the owner's too: the owner plays the emote when the server's answer arrives, and a refusal comes back with
 * ClientEmoteRefused. The owner ends an emote at once when its hero moves and tells the server; the server also ends
 * it by its own check of every hero, whoever moves him (a move, a jump, death, a mount, the wing, the water, a skill,
 * a blow), and ends a once-only emote by the clip's length. An end asked before the server's word on the start came
 * still reaches the server. Each machine compares State with what it shows in its tick, and marks a change seen only
 * once its body could play it, so a hero that comes into view (a late joiner) dancing is seen dancing.
 * In single player FBSNet decides there is no server to wait for: a request is taken at once.
 *
 * A hero nobody plays (an AI player on a dedicated server) has no owner who asks: the server says his emotes itself with
 * BeginByServer and EndByServer (piece N). They are plain calls, not requests: no client can send one, and they refuse a
 * hero a player has. From there it is the same state, shown and ended as a player's.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSEmoteComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSEmoteComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The emotes the data has (lines.json's emotes that have a clip in hero_clips.json), read once. */
	static const FBSEmoteSpec* FindSpec(FName Id);
	static void GetKnownEmotes(TArray<FName>& Out);
	/** How long a clip of the hero's is (hero_clips.json, read once; 0: no such clip): for a dedicated server, which has no
	 *  body to play it on and counts its seconds. */
	static float GetClipSeconds(FName Clip);

	/**
	 * The hero's own player asks for an emote (none: end the one that plays). None back: taken (single player, or the
	 * server's server; it shows now) or sent to the server (online). Otherwise why not; that is also counted for
	 * GetRefusalCount, so the interface shows the red line.
	 */
	EBSEmoteRefusal RequestEmote(FName Id);

	/** End the emote the hero shows, if any (for the owner: also tells the server). */
	void RequestStop();

	/** For a test of the server's own check: the request goes to the server without this machine's check first (in
	 *  single player the server's check is made here). A refusal comes back as any refusal does. */
	void AskServerUnchecked(FName Id);

	/** Why an emote could not begin now, as this machine sees the hero; None if it can. */
	EBSEmoteRefusal CheckCanBegin(FName Id) const;

	/**
	 * The server's own word for a hero nobody plays (an AI player of a dedicated server): he begins this emote of the
	 * game's list, if he could as a player (CheckCanBegin). None: begun. NotServers (and a line in the log): asked
	 * anywhere else, or for a hero a player has. Not a request: no client reaches it.
	 */
	EBSEmoteRefusal BeginByServer(FName Id);
	/** The server's own word for such a hero: his emote ends (bRise: a sitting one gets up). False if he is in none, or
	 *  the word is not for him. */
	bool EndByServer(const TCHAR* Why, bool bRise = false);

	/** This machine shows that emote of his with another clip of the hero's (a second dance); none: the emote's own again.
	 *  What is wanted of him does not change. One he is looping now goes over to it at once. */
	void SetClipFor(FName Id, FName Clip);

	/** The emote the server (or the single-player game) has him in; none for none. */
	FName GetWanted() const { return State.Id; }

	/** The emote this machine shows; none for none (a dedicated server shows nothing). */
	FName GetShown() const { return ShownId; }

	/** On the server: this emote was his last, and it ended because he was seen to move, nothing else (one of the crowd
	 *  who had to step aside dances on when he stands again). */
	bool EndedByMove(FName Id) const { return State.Id.IsNone() && !Id.IsNone() && MovedOutOf == Id; }

	/** The number of his state: the same on the server and on every client that has heard its last word. */
	int32 GetStateNumber() const { return State.Serial; }

	/** The clip this machine shows him in (none: nothing is shown), and whether his body plays it now. */
	FName GetShownClip() const { return PhaseClip; }
	bool IsShownClipPlaying() const;

	/** What this machine shows: "none", "once", "loop", "sitdown", "sit", "situp". */
	const TCHAR* GetPhaseName() const;

	/** Refusals so far and the last one (single player and the server's answers alike). */
	int32 GetRefusalCount() const { return RefusalCount; }
	EBSEmoteRefusal GetLastRefusal() const { return LastRefusal; }

	/** The red line for a refusal (BSEmoteSettings). */
	static FString RefusalText(EBSEmoteRefusal Reason);
	static const TCHAR* RefusalName(EBSEmoteRefusal Reason);

	/** "emote=dance" for BSNetSee (BSNetHeroComponent::DescribeState). */
	FString DescribeState() const;

	/** The whole state, for the log: wanted, shown, phase, its clip, the seat lock, the last refusal. */
	FString Describe() const;

	/** Rounds of the clip that have been shown since it began (a loop's count; 0 when nothing plays). */
	float GetShownRounds() const;

private:
	enum class EPhase : uint8 { None, Once, Loop, SitDown, Sit, SitUp };

	/** The client asks the server: an emote, or none to end it (bRise: he gets up, a wish to move or his own end).
	 *  Serial is the client's own count, for the log. */
	UFUNCTION(Server, Reliable)
	void ServerEmote(const FBSNetName& InId, uint8 Serial, bool bRise);

	/** The server's answer to a request it refused (EBSEmoteRefusal as a byte). */
	UFUNCTION(Client, Reliable)
	void ClientEmoteRefused(uint8 Reason, uint8 Serial);

	UFUNCTION()
	void OnRep_State();

	/** The authority sets what everyone is to show (bRise: see FBSEmoteState). */
	void SetState(FName Id, const TCHAR* Why, bool bRise = false);

	/** A blow taken while an emote is wanted or shown ends it (on the machine that runs the fight). */
	UFUNCTION()
	void OnDamageTaken(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled);
	void Refuse(EBSEmoteRefusal Reason);

	/** What is shown follows State. */
	void FollowState();
	/** On a joined client: the clip that is over by its seconds leaves another's body that is not drawn (it stood still there). */
	void StopUnseenClip(IBSActionAnimator* Anim) const;
	/** BeginShown, and where his body could not play it on a machine that only watches him: tried again, later. */
	void ShowNow(FName Id, bool bAgain);
	/** bAgain: he has been in it since before (this machine lost it, ShowAgain, or his hero came with it): a sitting hero
	 *  is seen sitting at once. */
	void BeginShown(FName Id, bool bAgain = false);
	/** bRise: a sitting hero gets up (SitUp) rather than being cut off. */
	void EndShown(bool bRise, const TCHAR* Why);
	void TickShown();
	/** A machine that only watches him: the emote the server still has him in was lost here, and is begun again. */
	void ShowAgain();
	/** A joined client that shows another's hero, while the server's last word has him in an emote that goes on until it is
	 *  ended (a dance, the sit). No other machine shows an emote again. */
	bool WatchesLoop() const;
	/** The wait before the next try to show it, longer each time (at most 8 s). */
	double ShowAgainWait() const;

	/** Why the emote that plays must end now, on the machine that moves the hero (nullptr: it goes on). bRise is set
	 *  when the end is a wish to move, which stands a sitting hero up. */
	const TCHAR* LocalEndReason(bool& bRise) const;
	/** The authority's own check, for every hero whoever moves him (bRise: the end is a move, so a sitting hero is seen
	 *  getting up). */
	const TCHAR* ServerEndReason(bool& bRise) const;

	/** Why the server's own word is not for this hero here (nullptr: it is). */
	const TCHAR* WhyNotServers() const;

	void SetSitLock(bool bLock);
	bool ControlsHero() const;
	bool IsPlayersHero() const;
	bool ShowsHere() const;
	void WakeTick();

	ACharacter* GetHero() const;
	IBSActionAnimator* GetAnimator() const;
	UBSCombatComponent* GetCombat() const;

	UPROPERTY(ReplicatedUsing = OnRep_State)
	FBSEmoteState State;

	TWeakObjectPtr<UBSMountComponent> Mount;
	TWeakObjectPtr<UBSGlideComponent> Glide;
	TWeakObjectPtr<UBSSwimComponent> Swim;

	/** What this machine shows. */
	int32 ShownSerial = -1;
	/** The state his hero came to this machine with (he was in it before this machine saw him): a sitting hero is then
	 *  seen sitting at once, not sitting down. */
	int32 CameWithSerial = -1;
	FName ShownId;
	EPhase Phase = EPhase::None;
	FName PhaseClip;
	/** The body's animation and mesh the clip was begun on: a body made anew (his class and people arrive after him) has
	 *  another mesh, and its animation has begun anew, with the clip gone. */
	TWeakObjectPtr<const UAnimInstance> ShownOn;
	TWeakObjectPtr<const UObject> ShownMesh;
	/** When a lost emote is shown again (0: nothing is lost), and how many times it was in this state. */
	double ShowAgainAt = 0.0;
	int32 ShownAgain = 0;
	double PhaseStarted = 0.0;
	double PhaseEnds = 0.0;
	float PhaseClipSeconds = 0.f;

	/** This machine's own clips for an emote of his (SetClipFor). */
	TMap<FName, FName> ClipsFor;

	/** The authority's end of a once-only emote (the server counts the clip's seconds). */
	double OnceEndsAt = 0.0;
	/** The authority: the emote that ended last, if it ended because he moved (EndedByMove). */
	FName MovedOutOf;

	/** The hero is held in place for the sit by this component (released only by it). */
	bool bSitLock = false;

	/** A blow was taken since the emote began (OnDamageTaken): it ends the emote. */
	bool bStruck = false;
	TWeakObjectPtr<UBSCombatComponent> HeardCombat;

	/** The owner asked the server for a start and has had no answer yet: an end asked meanwhile still goes to the
	 *  server, so the emote does not begin after it was ended. */
	bool bStartAsked = false;

	uint8 RequestSerial = 0;
	int32 RefusalCount = 0;
	EBSEmoteRefusal LastRefusal = EBSEmoteRefusal::None;
};
