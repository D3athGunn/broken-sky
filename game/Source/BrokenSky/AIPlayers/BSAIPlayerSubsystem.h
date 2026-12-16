#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/EngineBaseTypes.h"
#include "BSAIPlayerData.h"
#include "BSAIPlayerTypes.h"
#include "BSPartyQuestion.h"
#include "BSChatLines.h"
#include "BSNetCrowdChat.h"
#include "BSChatTypes.h"
#include "BSRouteGraph.h"
#include "BSAIPlayerSubsystem.generated.h"

class ABSAIPlayerController;
class ABSHeroCharacter;
class ACameraActor;
class APlayerController;
enum class EBSEmoteRefusal : uint8;
class ACharacter;
class UBSMountComponent;
class UBSAIPlayerSettings;
class UBSChatSubsystem;
class UBSCombatComponent;
class USkeletalMeshComponent;
enum class EBSMountState : uint8;

/** A member of the player's party as the party frames need him: real numbers whether he has a body or not. */
struct FBSAIPartyMemberState
{
	FString Name;
	FName ClassId;
	int32 Level = 1;
	float Health = 0.f;
	float MaxHealth = 1.f;
	/** He lies dead (he stands again beside the player when the fight is over). */
	bool bDead = false;
	bool bInCombat = false;
	bool bHasBody = false;
};

/** How an AI player moves right now. */
enum class EBSAIMove : uint8
{
	/** Stands (at its spot, or where it is). */
	None,
	/** Follows its path. */
	Path,
	/** Keeps its place behind a party leader. */
	Follow
};

/** One AI player: who it is, where it is, what it does. Lives in the subsystem; its body comes and goes. */
struct FBSAIPlayer
{
	int32 Id = INDEX_NONE;
	FBSAIRosterEntry Entry;
	const FBSAIArchetype* Archetype = nullptr;
	FName MountId;

	/** On a server: his wing was open the last time the clients were told of it, so its end is still to be told (TellGliders). */
	bool bToldGliding = false;
	/** On a server: when the clients were last told that his wing opened or closed. */
	double WingTurnedAt = -1.e9;

	// Coming and going.
	bool bOnline = false;
	double OfflineUntil = 0.0;
	bool bHasLastPos = false;
	/** Walking out through the gate to leave, not sitting down to fade. */
	bool bLeavingByGate = false;

	// Simulation level and body.
	EBSAISimLevel Level = EBSAISimLevel::Offline;
	EBSAISimLevel WantedLevel = EBSAISimLevel::Offline;
	TWeakObjectPtr<ABSHeroCharacter> Hero;
	TWeakObjectPtr<ABSAIPlayerController> Controller;
	/** On a server: the body a dance was begun on for the dance word he has now (ServerDance); none while he has no such
	 *  word. */
	TWeakObjectPtr<ABSHeroCharacter> DanceBody;
	/** On a server: the body he was last made to sit on the ground with, while he is to sit there (ServerSit). */
	TWeakObjectPtr<ABSHeroCharacter> SitBody;
	/** On a server: until when his leaving waits for him to sit down (LeaveByGateOrSeat). One who has not by then goes. */
	double LeaveLatest = 0.0;
	float PlayerDistance = 0.f;
	/** The ground's height where a cheap body was last put down: the next trace starts near it. */
	float GroundZ = 0.f;
	bool bHasGroundZ = false;
	/** Where that was. */
	FVector2D GroundAt = FVector2D::ZeroVector;

	// Where it is: the ground point under it, the way it faces, how fast it goes.
	FVector Pos = FVector::ZeroVector;
	float Yaw = 0.f;
	float Speed = 0.f;
	bool bMounted = false;

	// Where it belongs.
	int32 Home = INDEX_NONE;
	int32 Area = INDEX_NONE;
	/** Set by the population balance: go and live at this place next. */
	int32 TravelOrder = INDEX_NONE;

	// What it does.
	int32 Routine = INDEX_NONE;
	int32 Step = INDEX_NONE;
	EBSAIActivity Activity = EBSAIActivity::None;
	/** 0 nothing yet, 1 on the way, 2 there and doing it. */
	uint8 Phase = 0;
	double PhaseEnd = 0.0;
	/** How long the step lasts once the hero is there. */
	float StepSeconds = 20.f;
	int32 Spot = INDEX_NONE;
	FVector Target = FVector::ZeroVector;
	float TargetYaw = 0.f;
	/** The spot's own facing; TargetYaw strays from it a little while the hero looks about. */
	float SpotYaw = 0.f;
	double NextFidget = 0.0;
	EBSAIPose Pose = EBSAIPose::Standing;
	FName ArriveSituation;
	/** The design's word for the step (dance, train, fight, ...), and what the hero may say while it is there. */
	FName Word;
	/** Times this step he came to stand beside one of his look and went on to another point (once a step: MoveFromTwin). */
	uint8 TwinMoves = 0;
	TArray<FName> Says;
	double NextSay = 0.0;
	/** A hero that moves about its place does so until this time. */
	double RoamEnd = 0.0;
	bool bMayRide = true;
	bool bStayMounted = false;
	bool bGliding = false;
	float GlideSpeed = 0.f;
	/** With a body on the glide line: 0 not begun with this body, 1 the jump and the run to the drop, 2 in the air with the wing, 3 down and folding it. */
	uint8 GlideStage = 0;
	double GlideStageEnd = 0.0;
	double GlideGiveUp = 0.0;
	/** The seat of the level he is going to or sits on (an index of the population's seats), -1 for none. */
	int32 Seat = INDEX_NONE;
	/** His step would have him on a seat of the level: he chooses one when he is at the place. */
	bool bWantsSeat = false;
	/** At the Leap: he has jumped (the wing opens when the drop is under him). */
	bool bGlideJumped = false;

	// Moving.
	EBSAIMove Move = EBSAIMove::None;
	FBSRoutePath Path;
	float PathDist = 0.f;
	/** How far right of the path's middle it is aiming now; eases to its lane. */
	float Lateral = 0.f;
	/** Its lane on a road: 0 the middle, 1 the right edge of what a hero may use. */
	float Lane = 0.5f;
	bool bWalk = false;
	/** Its own pace, around 1. */
	float Pace = 1.f;
	bool bArrived = false;
	/** His way waits for a search for a way spread over frames (bSpreadWays). He stands where he is (Phase 1, Move None,
	 *  not arrived) until the search WayWaitKey has ended, then sets off on the way he would have had at once. WayTarget
	 *  is his point as StartTravel left it before his way was looked for, bWayPreferWalk its walk word, WayWaitSince when
	 *  he began to wait (fx-next-10dec). */
	bool bWayPending = false;
	bool bWayPreferWalk = false;
	uint64 WayWaitKey = 0;
	FVector WayTarget = FVector::ZeroVector;
	double WayWaitSince = 0.0;
	/** What he was doing when his wait began: another doing since (set by something else) lets go the choice that waited
	 *  with him, and his way to his point goes on, as it would have at once (the judge's second read). */
	EBSAIActivity WayWaitActivity = EBSAIActivity::None;
	/** A follower's new way that waits for a search: the search he waits for, and his way as it was asked (by the roads,
	 *  before the ways round things were opened). He stands where he asked until it has ended, then takes that way from
	 *  there (the judge's second read). */
	uint64 FollowAskKey = 0;
	FBSRoutePath FollowWay;
	/** Whom he followed when he asked (LeaderIdOf), and when: another leader since forgets the ask. */
	int32 FollowAskLeader = INDEX_NONE;
	double FollowAskSince = 0.0;
	/** A choice that is decided by whether his way reaches its point, waiting with him for that way's search (1: a point
	 *  clear of his twin, MoveFromTwin; 2: a stall, BrowseStall; 3: a leaver's walk out of the player's sight as he begins
	 *  to leave, BeginLogout; 4: the same once more as he would go, Think; 0: none). What the choice changed and what it would undo
	 *  is kept here: the point as claimed, the spot, place, facing, point, phase and while he had before. When the wait
	 *  ends, EndTrial decides it as the choice did at once (fx-next-10dec). */
	uint8 TrialKind = 0;
	/** Another doing was set while it waited: when its way is known only the spots it claimed are settled, and what the
	 *  caller would have done next is not done (the judge's third read). */
	bool bTrialQuiet = false;
	FVector TrialClaimed = FVector::ZeroVector;
	int32 TrialSpot = INDEX_NONE;
	int32 TrialOldSpot = INDEX_NONE;
	int32 TrialOldArea = INDEX_NONE;
	float TrialOldYaw = 0.f;
	float TrialOldSeconds = 0.f;
	FVector TrialOldTarget = FVector::ZeroVector;
	uint8 TrialOldPhase = 0;
	bool bTrialOldArrived = false;
	bool bTrialHeldOld = false;
	int32 TrialTwin = INDEX_NONE;
	double TrialTwinDistance = 0.0;
	/** It has been inside the road's width on this stretch (so being outside it afterwards is worth counting). */
	bool bOnRoad = false;
	double NextThink = 0.0;
	double NextMove = 0.0;
	double LastMove = 0.0;
	double NextRepath = 0.0;
	/** Steps of a far body that met a thing, in a row (the reviewer's read of E5, finding 1); a clear step sets it back. */
	uint8 StepBlocks = 0;
	/** His way's lanes are let go: he keeps to the line his way was looked along (a step in his lane met a thing). */
	bool bLaneHeld = false;
	/** A follower whose straight step to his slot met a thing asks the way to it, near as well as far. */
	bool bFollowByWay = false;
	/** A body is not asked for again before this time (his point was no place for one: piece E7). */
	double NextBodyTry = 0.0;
	/** A stuck body's puts that found no place for him, in a row; and how often one who leaves walked out of the player's sight first (piece E7). */
	uint8 StuckRefused = 0;
	uint8 LeaveWalks = 0;

	// Stuck.
	FVector StuckMark = FVector::ZeroVector;
	double StuckCheck = 0.0;
	/** Standing: when he is next looked at for a small thing's top, and where he stood when the last look found none. */
	double NextTopLook = 0.0;
	FVector TopClearAt = FVector(1.e9);
	/** The last clear look counts until then; after it he is looked at again where he stands. */
	double TopClearUntil = 0.0;
	float StuckSeconds = 0.f;
	uint8 StuckStage = 0;
	float SidestepLeft = 0.f;
	float SidestepSign = 1.f;

	// Groups.
	int32 Party = INDEX_NONE;
	int32 PartySlot = 0;
	bool bInPlayerParty = false;
	/** On a server: the number of the real players' party he fills (above 0), while bInPlayerParty; 0: none, and always in
	 *  single player, whose one party is the player's. */
	int32 HeroParty = 0;
	int32 Gathering = INDEX_NONE;

	// The player.
	double GreetReadyAt = 0.0;
	double MountWordReadyAt = 0.0;
	double EmoteAnswerReadyAt = 0.0;
	float PlayerNearSeconds = 0.f;
	double LookUntil = 0.0;
	FVector LookAt = FVector::ZeroVector;
	/** The body turns to what it looks at, not only the head. */
	bool bFaceLook = false;
	float DodgeLeft = 0.f;
	FVector2D DodgeDir = FVector2D::ZeroVector;
	double LastSpoke = -1.e9;

	// In the player's party, a unit of combat (BSAIPlayerFight.cpp).
	/** His combat component while he is in the player's party and has a body. */
	TWeakObjectPtr<UBSCombatComponent> Unit;
	/** What he has of his health, 0 to 1, and whether he lies dead: kept here while he has no body. */
	float HealthShare = 1.f;
	bool bFallen = false;
	double FallenAt = 0.0;
	/** What he fights now, and the friend he mends now. */
	TWeakObjectPtr<UBSCombatComponent> FightFoe;
	TWeakObjectPtr<UBSCombatComponent> FightFriend;
	bool bFighting = false;
	double NextFightThink = 0.0;
	float FightDodgeLeft = 0.f;
	FVector2D FightDodgeWay = FVector2D::ZeroVector;
	/** Where he was when the fight began: he does not run from it for good. */
	FVector FightAnchor = FVector::ZeroVector;
	/** A test's level for him as a member (BSAIPartyOf); 0: his own. */
	int32 FightLevel = 0;
	// What a test reads (BSAIPartyFight, BSAIExpectPartyFight): since he joined or the last reset.
	float FightDealt = 0.f;
	float FightTaken = 0.f;
	float FightMended = 0.f;
	int32 FightMends = 0;
	int32 FightSkills = 0;
	int32 FightFalls = 0;
	int32 FightRises = 0;
	float FightLowest = 1.f;
	float FightHighestAfterLow = 0.f;
	float FightIdle = 0.f;
	float FightWorstIdle = 0.f;
	float FightSeconds = 0.f;
	TMap<FName, int32> FightSkillCounts;

	// The crowd as different people (BSAIPlayerCrowd.cpp).
	/** The body he wears (an index of the bodies met: a mesh) and his look (that body with his class's gear): two of one look are twins. */
	int32 BodyId = INDEX_NONE;
	int32 LookId = INDEX_NONE;
	/** His height against his body's own, from his id in the roster. */
	float Height = 1.f;
	/** Whom he is turned to where he stands (an AI player's id; -1: nobody), and whether he looks out from a landmark. */
	int32 FaceTo = INDEX_NONE;

	// The towns' public places (BSAIPlayerTown.cpp).
	/** The public place (a row of the town's places) whose life he spends a while of his day in; -1: his own day. */
	int32 Town = INDEX_NONE;
	double TownUntil = 0.0;
	/** He is not asked again before this. */
	double TownRest = 0.0;
	/** What he does there now (EBSAITownDo). */
	uint8 TownDo = 0;

	bool HasBody() const { return Level == EBSAISimLevel::Full || Level == EBSAISimLevel::Cheap; }
};

/** What one asked to a public place does there (FBSAIPlayer::TownDo). */
namespace EBSAITownDo
{
	enum Type : uint8 { None = 0, Sit, Talk, Stand, Cross, Ride, Party, Count };
}

/** A public place of a town as the routes have it (a row of UBSAIPlayerSettings::TownPlaces). */
struct FBSAITownRow
{
	/** The settings' row and the routes' place. */
	int32 Row = INDEX_NONE;
	int32 Place = INDEX_NONE;
	FVector Middle = FVector::ZeroVector;
	float Radius = 0.f;
	/** The routes' places on its far sides. */
	TArray<int32> Through;
	bool bParty = false;
	FVector PartyAt = FVector::ZeroVector;
	/** Since the start: how many were asked, how many parties stood at the point. */
	int32 Asked = 0;
	int32 Parties = 0;
	/** When someone last walked or rode through it (the test's "nobody crosses it"). */
	double LastCrossed = -1.0e9;
	float StandShare = 0.65f;
	float TalkShare = 0.55f;
};

/** Who is in a public place now and what each does. */
struct FBSAITownCount
{
	int32 Inside = 0;
	int32 Sitting = 0;
	int32 Talking = 0;
	int32 Standing = 0;
	int32 Crossing = 0;
	int32 Riding = 0;
	/** In a party that stands at the party's point (and its leader). */
	int32 InParty = 0;
	/**
	 * Asked by the town: inside, and on their way to it or across it; of them, those who stay more than a minute yet and are
	 * in it or within the settings' TownHoldReach (a minute's ride), and those further out than that.
	 */
	int32 Asked = 0;
	int32 Coming = 0;
	int32 Staying = 0;
	int32 AskedFar = 0;
};

/** How many of each look and body are chosen so far, while the crowd is put together. */
struct FBSAICrowdTally
{
	TArray<int32> Looks;
	TArray<int32> Bodies;
	TMap<FName, TArray<int32>> LooksByKind;
	TMap<FName, TArray<int32>> BodiesByKind;
	/** Race and sex together, and class: a spread of peoples, sexes and classes. */
	TMap<uint32, int32> Peoples;
	TMap<FName, int32> Classes;
	int32 Chosen = 0;
};

/** Heroes who travel together: a leader and those who keep formation behind it. */
struct FBSAIParty
{
	bool bActive = false;
	/** The leader's id, or -1 when the player leads. */
	int32 Leader = INDEX_NONE;
	TArray<int32> Members;
};

/** Three to five heroes standing in a circle, talking. */
struct FBSAIGathering
{
	bool bActive = false;
	int32 Place = INDEX_NONE;
	int32 Spot = INDEX_NONE;
	FVector Centre = FVector::ZeroVector;
	int32 Size = 3;
	TArray<int32> Members;
	double EndTime = 0.0;
	double NextTalk = 0.0;
	int32 LastSpeaker = INDEX_NONE;
	float Turn = 0.f;
	/** The group scene of the design this circle plays (gb_fountain_dance), and what its members say. */
	FName Scene;
	TArray<FName> Says;
};

/** A line waiting for its moment (a greeting a breath after the wave). */
struct FBSAIPendingLine
{
	double Time = 0.0;
	int32 Speaker = INDEX_NONE;
	FName Situation;
	EBSChatChannel Channel = EBSChatChannel::Say;
	FName Emote;
	bool bAtPlayer = false;
	/** Words already chosen (a turn of a conversation); empty draws a line of Situation. */
	FString Text;
	/** On a server: the player a whisper goes to. */
	TWeakObjectPtr<APlayerController> To;
};

/** What the population costs, measured every frame. */
/** A seat of the level as the AI players know it (a row of the quests' seats). */
struct FBSAISeat
{
	FName Id;
	/** The thing it is a spot of (bench_3, fountain_seat). */
	FName On;
	/** Where the sitter stands and sits, on the ground. Its height is found when somebody comes to sit. */
	FVector Stand = FVector::ZeroVector;
	FVector Middle = FVector::ZeroVector;
	float Yaw = 0.f;
	float Height = 49.6f;
	/** An AI player may take it. False for a chair of the design (the Sixth Chair): it is its quest's, the player's. */
	bool bOpen = true;
	/** It lies in a view kept clear (settings, ClearViews): no AI player takes it; the player may. */
	bool bInView = false;
	bool MayTake() const { return bOpen && !bInView; }
	bool bGrounded = false;
	/** The AI player who goes to it or sits on it, -1 if none. */
	int32 User = INDEX_NONE;
	/** A test's hand sent him (BSAISendToSeat): he does not count towards the share AI players take by themselves. */
	bool bByHand = false;
	int32 Disc = INDEX_NONE;
};

/** A thing with seats (a bench, the fountain's ring, a chair) as a disc on the ground: its top, on which nobody stands. */
struct FBSAISeatDisc
{
	FName On;
	FVector2D Centre = FVector2D::ZeroVector;
	/** The top's own reach from the centre. */
	float Radius = 0.f;
	/** The ground's height at its seats, and the seats' top above it. */
	float GroundZ = 0.f;
	float Height = 49.6f;
	bool bGroundKnown = false;
};

struct FBSAIStats
{
	double TotalMs = 0.0;
	double LevelsMs = 0.0;
	double ThinkMs = 0.0;
	double FullMs = 0.0;
	double CheapMs = 0.0;
	double AbstractMs = 0.0;
	double SocialMs = 0.0;
	double MaxTotalMs = 0.0;
	double MaxLevelsMs = 0.0;
	double MaxThinkMs = 0.0;
	double MaxMoveMs = 0.0;
	double MaxSocialMs = 0.0;
	double FrameMs = 0.0;
	int32 Frames = 0;
	int32 StuckSteps = 0;
	int32 StuckJumps = 0;
	int32 StuckTeleports = 0;
	int32 Mounts = 0;
	int32 Dismounts = 0;
	int32 Logins = 0;
	int32 Logouts = 0;
	int32 Greets = 0;
	int32 Dodges = 0;
	// Seats of the level, since the last reset.
	int32 SeatWalks = 0;
	int32 SeatSits = 0;
	int32 SeatRises = 0;
	int32 SeatYieldsToPlayer = 0;
	int32 SeatYieldsBlocked = 0;
	int32 SeatMaxTaken = 0;
	int32 SeatMaxSeated = 0;
	int32 SeatOnTopSamples = 0;
	int32 SeatSharedSamples = 0;
	int32 SeatKeptSamples = 0;
	int32 SeatPlayerSamples = 0;
	int32 SeatSamples = 0;
	// Gliders with a body.
	int32 GlideJumps = 0;
	int32 GlideOpened = 0;
	int32 GlideOpenedInAir = 0;
	int32 GlideRescues = 0;
	int32 GlideLanded = 0;
	int32 GlideEndedOther = 0;
	int32 GlideGivenUp = 0;
	int32 BodiesSpawned = 0;
	int32 BodiesRemoved = 0;
	float MinCliffClearance = 1.e9f;
	float MaxOffRoad = 0.f;
};

/** What a joined client dressed an AI body as: his mesh part and its mesh, and the server's word on who he is (its
 *  serial). Another of any of them (a mesh part replaced, another mesh, a new word on him) dresses him again. */
struct FBSAIClientDress
{
	TWeakObjectPtr<const USkeletalMeshComponent> Mesh;
	TWeakObjectPtr<const UObject> Asset;
	TWeakObjectPtr<const UObject> Worn;
	TWeakObjectPtr<const UObject> State;
	int32 Serial = -1;

	bool operator==(const FBSAIClientDress& Other) const
	{
		return Mesh == Other.Mesh && Asset == Other.Asset && Worn == Other.Worn && State == Other.State && Serial == Other.Serial;
	}
};

/** One row of the server's word on its riders, and whether this client has shown him the same (BSAINetRide). */
struct FBSAIRideRow
{
	FString Name;
	FName Mount;
	EBSMountState State{};   // (on foot)
	/** One of the test's standing riders: all of them must be right in one and the same frame. */
	bool bTest = false;
	/** The one who rode off: this client must have shown him riding along, not jumping from place to place. */
	bool bGoer = false;
	/** Under the open wing, and his bank there (-1 to 1). */
	bool bGlides = false;
	float Bank = 0.f;
	FVector Feet = FVector::ZeroVector;
	float Speed = 0.f;
	bool bSame = false;
	FString Why;
};

/** The server's word on its riders (BSAINetRide see <tag>), held against this client's bodies for a few seconds. */
struct FBSAIRideWord
{
	FString Tag;
	double Since = 0.0;
	TArray<FBSAIRideRow> Rows;
	/** All of the test's standing riders near this hero were right in one frame. */
	bool bTestsSame = false;
};

/** A look of a test that waits for its moment: the server's n-th test glider in the air near the hero who asked, or down. */
struct FBSAIRideWait
{
	TWeakObjectPtr<const APawn> Asker;
	TArray<FString> Args;
	int32 Glider = INDEX_NONE;
	bool bInTheAir = false;
	/** He has been in the air since the look was asked for: only then is he "down" by this glide's landing. */
	bool bWasInTheAir = false;
	double GiveUpAt = 0.0;
	/** Since when it has been so (he is looked at a moment after he has landed, not in it). */
	double SoSince = -1.0;
};

/** How a joined client showed one AI body in one frame of a test: where, on what, in what state, and what was wrong with it. */
struct FBSAIRideShown
{
	double At = 0.0;
	FVector Feet = FVector::ZeroVector;
	FName On;
	EBSMountState State{};   // (on foot)
	bool bGlides = false;
	float Bank = 0.f;
	FString Fault;
};

/** What a joined client has shown of one AI body's riding and gliding since the test's last count (TickRideWords). */
struct FBSAIRideTally
{
	/** Its last second and a half. */
	TArray<FBSAIRideShown> Past;
	FString Name;
	EBSMountState Is{};   // (on foot)
	/** He got on (the climb), was in the saddle at once, got off, was on his feet again. */
	int32 Counts[4] = { 0, 0, 0, 0 };
	/** The same of his wing: it opened here (or was open when he came into sight), and a glide that ended in a landing. */
	bool bGlides = false;
	int32 WingOpened = 0;
	/** Those of them that were open as he came into sight (in his body's first tenth of a second here). */
	int32 WingInSight = 0;
	double SeenSince = 0.0;
	int32 WingLanded = 0;
	/** It ended in any other way: none of the crowd's should. */
	int32 WingElse = 0;
};

/**
 * Online (piece F, BSAIPlayerOnline.cpp): the parts of an AI player's life that are not online yet. Where the crowd runs
 * on a dedicated server, UBSAIPlayerSubsystem::PartRunsHere says no to each until it is made to work there; in single
 * player it says yes to all. The one check for "not ready online stays shut, never half open".
 */
enum class EBSAIOnlinePart : uint8
{
	/** In the saddle: open on a server since piece N (BSAIPlayerRideOnline.cpp: TellRiders puts his mount on the wire). */
	Ride,
	/** The wing down the glide line: open on a server since piece N, the same way. */
	Glide,
	/** Sitting on the ground, on a seat, and the sit before logging out: the controller's own clips, which no client sees. */
	Sit,
	/** His emotes: on a server through the hero's emote component, which every client shows (BSAIPlayerEmotesOnline.cpp,
	 *  piece N); the controller's own clip stays single player's. */
	Emotes,
	/** His lines in the chat: the chat posts on its own machine only (chat's routing is lane online's). */
	Chat,
	/** A place in a player's party, and its fight: on a server each real players' party that has AI players in it
	 *  (BSAIPlayerPartyOnline.cpp, piece Z). */
	PartyFight,
};

/**
 * The world is full of players. This subsystem is all of them: it reads the roster and the routes, keeps the
 * wanted number online and spread over the zone's places, lets them log in and out, gives each a routine
 * (stand, stroll, sell, sit by the fountain, ride to the watchtower, travel in a party, talk in a circle),
 * moves them along a route graph with simple steering, makes them speak prepared lines in the chat and react
 * to the player. No server, no model: one loop in the game.
 *
 * Near the player an AI player is a hero with physics; further away a body that slides along its route; out of
 * sight a point on its route that is only counted. BSAIStats on the console prints the cost.
 *
 * The interface reads GetHeroesNear (name plates) and GetMinimapPoints, and binds to the chat (BSChatSubsystem).
 * The animation lanes bind OnEmote and read the pose from the hero's BSAIPlayerController.
 */
UCLASS()
class BROKENSKY_API UBSAIPlayerSubsystem : public UTickableWorldSubsystem, public IBSPartyFillers, public IBSCrowdEars
{
	GENERATED_BODY()

public:
	static UBSAIPlayerSubsystem* Get(const UObject* WorldContext);

	/** A server's: these names are players' heroes' (the accounts service says which, or one comes in now). An AI player of
	 *  such a name goes at once and does not come back: the player's hero is never the one who is turned away. */
	void LeaveNamesTo(const TArray<FString>& PlayersNames);
	/** Is this an AI player's name here, whether he is online or not? Not one that was left to a player. */
	bool IsCrowdName(const FString& Name) const;

	// UWorldSubsystem
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	// FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ------------------------------------------------------------------ the population

	/**
	 * Read the data, build the routes and bring Count AI players into the zone (-1: the settings' Population),
	 * already spread over the places and busy. bTestRoutes builds the test level's routes in code instead of
	 * reading the zone plan; the default looks at the level's name (settings ZoneMaps).
	 */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	void StartPopulation(int32 Count = -1);

	void StartPopulationOn(int32 Count, bool bZoneRoutes);

	/** Everyone leaves at once: no bodies, no chat. */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	void StopPopulation();

	UFUNCTION(BlueprintPure, Category = "AI Players")
	bool IsRunning() const { return bRunning; }

	UFUNCTION(BlueprintPure, Category = "AI Players")
	int32 GetOnlineCount() const { return OnlineCount; }

	/** How many should be online: BSAISpawn and the settings set it. */
	void SetOnlineTarget(int32 Count);

	// ------------------------------------------------------------------ what others read

	/**
	 * The heroes within Radius of Origin, nearest first, for name plates. With bBodiesOnly (the default) only
	 * those with a body in the level; without it also those that are only counted.
	 */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	void GetHeroesNear(FVector Origin, float Radius, TArray<FBSNearbyHero>& OutHeroes, bool bBodiesOnly = true) const;

	/** Everyone online within Radius of Origin, body or not, for the minimap. */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	void GetMinimapPoints(FVector Origin, float Radius, TArray<FBSMinimapPoint>& OutPoints) const;

	/** The AI player's id for a hero in the level, -1 if it is not one. */
	UFUNCTION(BlueprintPure, Category = "AI Players")
	int32 GetIdOfHero(const AActor* Hero) const;

	/** True and the identity if Id is an AI player. */
	UFUNCTION(BlueprintPure, Category = "AI Players")
	bool GetIdentity(int32 Id, FBSHeroIdentity& OutIdentity) const;

	/** An emote happened: a wave, a bow, a nod, sitting down, jumping aside. The animation lanes hook clips here. */
	UPROPERTY(BlueprintAssignable, Category = "AI Players")
	FBSAIEmoteEvent OnEmote;

	/** Someone logged in or out. */
	UPROPERTY(BlueprintAssignable, Category = "AI Players")
	FBSAIPresenceEvent OnPresence;

	/** An AI player whispered a group invite to the player. The interface answers with AcceptInvite or DeclineInvite. */
	UPROPERTY(BlueprintAssignable, Category = "AI Players")
	FBSAIInviteEvent OnInvite;

	// ------------------------------------------------------------------ the player's party

	/** Say yes to the open invite: the hero joins the player's party and follows in formation. False if none is open. */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	bool AcceptInvite();

	UFUNCTION(BlueprintCallable, Category = "AI Players")
	void DeclineInvite();

	/** Put an AI player into the player's party (or take it out). */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	bool SetInPlayerParty(int32 Id, bool bInParty);

	UFUNCTION(BlueprintPure, Category = "AI Players")
	int32 GetPendingInvite() const { return PendingInvite; }

	// ---- the party in a fight (BSAIPlayerFight.cpp)

	/**
	 * For the party frames: a member's health, level, class and whether he lies dead. With a body the numbers are his
	 * combat component's; too far to have one, what he had when it went (and what he got back since). False if Id
	 * is not in the player's party.
	 */
	bool GetPartyMemberState(int32 Id, FBSAIPartyMemberState& OutState) const;

	/** The ids of the AI players in the player's party, in the party's order. */
	const TArray<int32>& GetPlayerPartyIds() const { return PlayerParty.Members; }

	/**
	 * A test's hand (a player has no such command): an AI player of this class (the nearest who is in no party; None:
	 * any class) is put beside the player and into his party, as a hero of Level (0: his own). Returns his id, -1 if nobody fits.
	 */
	int32 PutInPartyByClass(FName ClassId, int32 Level, FString* OutName = nullptr);

	/** A test's hand: every member of the player's party is put beside him, on foot (a player's party walks or rides after him). Returns how many. */
	int32 BringPartyHere();

	/** A line for each member (what he dealt, took, mended, how long he stood idle while the player fought) and one for the party; with bReset the counts begin again. */
	void LogPartyFight(bool bReset);

	/**
	 * A test's verdict since the last reset, an error line for each that fails: so many members, each dealt damage,
	 * a mender's heals landed on someone below full health (if the party has a mender), nobody stood idle longer than
	 * MaxIdle seconds while the player was in combat, and so many fell and stood again (-1: not asked).
	 */
	void ExpectPartyFight(int32 Members, float MaxIdle, int32 Falls);

	/** A test's hand: this member (by his place in the party, 1 the first) is set to this share of his health, or with 0 struck dead by the creature that fights him (or by nobody). */
	bool SetMemberHealth(int32 Place, float Share);
	/** A test's hand (skills-001): the living combat unit of this member (by his place in the party, 1 the first), or none. */
	UBSCombatComponent* GetMemberUnit(int32 Place) const;
	/** A test's check (skills-001): the member at this place (1 the first) used this skill (or with the word "race", his race's ability) at least so many times since the fight's counts were last reset. */
	void ExpectPartyUsed(int32 Place, FName SkillId, int32 AtLeast) const;

	UFUNCTION()
	void HandleFightDamage(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled);

	UFUNCTION()
	void HandleFightHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId);

	/** Milliseconds the party's fighting took in all and in its worst frame, and the frames counted, since the last reset (BSAIStats prints them). */
	double FightMs = 0.0;
	double FightWorstMs = 0.0;
	int32 FightFrames = 0;
	/** ...and the members' own fighting (targets, skills, steps), inside the "full" share of BSAIStats. */
	double FightMoveMs = 0.0;

	/** Say yes to a recruiter's whispered guild invite: the player's hero takes that guild's name. False if none is open. */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	bool AcceptGuildInvite();

	/** The guilds of the design, for the Bannerhouse's ledger: read from the roster's file the first time they are asked for. */
	const TArray<FBSAIGuildSpec>& GetGuilds() const;
	/**
	 * The player's hero is in this guild from now on (an accepted invitation, a name signed under in the ledger, a guild
	 * founded there): his identity carries it, an open invitation lapses, and his new mates are heard in the guild's
	 * chat soon. How is a word for the log.
	 */
	bool SetPlayerGuild(const FString& GuildName, const FString& How);
	/**
	 * The player's hero is in no guild from now on (he left it in the guild book, or left it to sign under another): his
	 * identity carries no guild, an open invitation lapses, and the AI players treat him as guildless again (no guild
	 * chat, no guild mates' marks; recruiters may ask him again). How is a word for the log. False if there is no hero.
	 */
	bool ClearPlayerGuild(const FString& How);

	/** For a test: the nearest online AI player of a guild whispers its invitation now (as a recruiter who stood near does). */
	bool GuildInviteNow();

	/** From now on the AI players within Radius of a point greet the player by this name (his name with a title: the
	 *  design has the square greet him by the title after The Glide Home). An empty name: by his own name again. */
	void SetPlayerGreetName(const FString& Name, const FVector& Around, float Radius);
	const FString& GetPlayerGreetName() const { return PlayerGreetName; }

	/** For tests: AI players in earshot greet the player, nearest first, until a greeting names him; who it was and what was said. */
	bool GreetNow(FString& OutWho, FString& OutText);

	UFUNCTION(BlueprintPure, Category = "AI Players")
	int32 GetPendingGuildInvite() const { return PendingGuildInvite; }

	/**
	 * The player used an emote (wave, bow, cheer, ...). An AI player it faces nearby answers in kind.
	 * The interface calls this when the player types or clicks an emote.
	 */
	UFUNCTION(BlueprintCallable, Category = "AI Players")
	void PlayerEmoted(FName EmoteName);

	/** Where the nearest seated AI player's body is and which way it faces (a test goes there for a look). False if nobody near is seated. */
	bool FindNearestSeated(FVector& OutFeet, float& OutYaw, FString& OutName) const;

	/**
	 * Who rides what (BSAIMounts): by the stable's ids, how many of the roster the design gives each mount, how many
	 * of those in the zone now, how many of them are in the saddle; and for every rider with a body, whether the
	 * mount under him is the one the design gives him. Returns how many riders with a body sit on another mount
	 * (each is an error line); OutChecked is how many were looked at.
	 */
	int32 LogMounts(int32* OutChecked = nullptr) const;

	/** The nearest Count AI players with a body who stand at their place (of that mount only, if one is named) get on their mounts and stay on them where they stand, as the design's "sit_mounted" does. Returns how many (OutWho: their ids). From: the place they are near, where it is not the player (a server has none). */
	int32 SaddleNear(int32 Count, FName MountId, const FVector* From = nullptr, TArray<int32>* OutWho = nullptr);

	/** Where the nearest AI rider with a body is who sits on this mount (any mount if none is named), which way he faces, his name and his mount's. */
	bool FindNearestRider(FName MountId, FVector& OutFeet, float& OutYaw, FString& OutName, FName& OutMount) const;

	// ---- seats of the level (BSAIPlayerSeats.cpp)

	/** A line for every seat (who has it) and the counts since the last reset; with bReset the counts begin again. */
	void LogSeats(bool bReset);

	/**
	 * A test's hand: an AI player who stands about on foot near the player goes to sit on this seat now (None: the
	 * nearest free one to the player). BodyWord picks his body ("orc male", "human female", "draconid"; empty: anyone).
	 * OnlyId: this one and nobody else. False, with the reason logged, if there is no such seat, it is not free, or nobody fits.
	 */
	bool SendToSeat(FName SeatId, const FString& BodyWord, FString* OutName = nullptr, FName* OutSeat = nullptr, const APawn* Asker = nullptr, double LeastAway = 150.0, int32 OnlyId = INDEX_NONE);

	/** The checks of a test: an error line for each that fails. AtLeast is how many bodies must be seated on seats now. */
	void ExpectSeats(int32 AtLeast);

	/** True if the point lies in a view kept clear (settings, ClearViews). */
	bool IsInClearView(const FVector& Point) const;

	/** A test's check now: an error line unless no AI player stands or sits inside a view kept clear (whoever does is named); those who walk through it are counted, not faulted. */
	void ExpectClearView();

	/** Where the nearest AI player seated on a seat of the level is (BodyWord as above), the way he faces, his name and his seat. */
	bool FindNearestOnSeat(const FString& BodyWord, FVector& OutFeet, float& OutYaw, FString& OutName, FName& OutSeat) const;

	/** Where a seat's sitter stands and faces, as the population knows it. False if there is no such seat. */
	bool GetSeatStand(FName SeatId, FVector& OutStand, float& OutYaw) const;

	/** The first seat of this thing no AI player has (a test sits the player on it by name). None if there is none. */
	FName FindSeatNobodyHas(FName On) const;

	/** The seat the AI player of this name goes to or sits on, None if none. */
	FName GetSeatOf(const FString& Name) const;

	/** The name of an AI player who is walking to a seat now and the seat he walks to (a test takes it from him). False if nobody is. */
	bool FindWalkerToSeat(FString& OutName, FName& OutSeat) const;

	// ---- gliders (BSAIPlayerMove.cpp)

	/** A test's hand: this many AI players begin the glide home now, from the Leap. Returns how many did. */
	int32 SendGliders(int32 Count, TArray<int32>* OutWho = nullptr);

	/** Where the nearest AI player on the glide line with a body is, the way he flies and his speed; false if none has a body now. */
	bool FindNearestGlider(FVector& OutFeet, FVector& OutVelocity, FString& OutName, FString& OutState, const ABSHeroCharacter*& OutHero) const;

	/** The ground under the glide line at this share of its length (0 the Leap, 1 the landing), moved Side cm to the line's right. */
	bool GetGlideLineGround(float Share, float Side, FVector& OutGround, float& OutYaw, float& OutLineHeight) const;

	/** A line: who is on the glide line and how (carried without a body, jumping, flying with the wing, down), and the counts. */
	void LogGliders() const;

	// ---- the whole map's check (BSAIPlayerGround.cpp; task ai-001, 2 Dec 2026)
	/**
	 * Begins the check: until EndWorldCheck (or for Minutes of game time, if over 0) every AI player with a body is looked
	 * at four times a second, and the people at every gateway and bridge end are counted. It counts who is stuck (on
	 * his way, and within 1 m for 10 s), who floats (feet over 0.5 m above what is under them for over half a second,
	 * not in a jump, a fall or a glide), who sinks (over 0.3 m into what he stands on, for over half a second), where
	 * people crowd (over four stand within 3 m of a gateway or a bridge end for over 30 s) and which kind of people
	 * grows in number. The player is where the test puts him: only the bodies near him are there to be looked at.
	 */
	void StartWorldCheck(float Minutes);
	/** Ends the check and prints its table: each place with its counts, then the sums. An error line for every count over 0 if bExpectNone. */
	void EndWorldCheck(bool bExpectNone);
	/**
	 * The ground of every way of the routes, asked for as the game asks for a far body's ground (TraceGround), every
	 * Step cm along every road, path, stair and bridge of the whole map, and held against the land's own height and
	 * against what else stands there: how many points of the ways have their ground on a tree's crown, how many over
	 * the land on another thing (by the thing's name: a bridge's deck, a city's floor and a stair are right), how many
	 * under a bridge's deck. Nothing moves and no body is needed: it is the same in every run. An error line for a
	 * count over 0 of crowns or decks if bExpectNone.
	 */
	void ScanRouteGround(float Step, bool bExpectNone);
	/**
	 * Every point of the zone a body is sent to or stands at, reached on foot from the open world (light-008, build
	 * 3.4: a hero trapped behind Highcrown's shut stair gate). From the node of the place heroes come in by (LeaveByPlace)
	 * along every stretch of the ways a hero can walk (WayIsOpen, else FindCellWay round a thing): the nodes reached. Then
	 * every place, spot, seat, person, patrol's end and creature camp: ground a hero stands on there, not inside a thing,
	 * not under the land, and a way on foot to it from the nearest reached way within Radius (its place's own node must
	 * be reached). Lists each that fails with its name and place, and the counts. An error line for any if bExpectNone.
	 * Nothing moves and no body is needed (the AI's searches for ways are made as for a hero; what it learns of unreached
	 * goals is put back as it was).
	 */
	void CheckReach(float Radius, bool bExpectNone);
	/** The test word BSAIWayProbe: one way, its ends, its straight line and the searches round what stands in it, in lines. */
	void ProbeWay(const FVector2D& From, const FVector2D& To);
	/** The test word BSAIExpectWayEnds: every place's end of the routes is ground one can walk away from; an error line for any that is not, if bStrict. */
	void ExpectWayEnds(bool bStrict, const FString& Names = FString()) const;
	/** The test word BSAIExpectNoRoadKept: no road of the routes was walked as it is (no way round a thing) from within Radius of At since the start. */
	void ExpectNoRoadKept(const FVector2D& At, float Radius) const;
	/** The test word BSAIExpectRiders: of the riders BSAIRideThrough sent last, at least one is within Radius of At (bInside), or beyond it. */
	void ExpectRiders(const FVector2D& At, float Radius, bool bInside) const;
	/** The test word BSAIExpectStandsOpen: at each named place Draws points drawn as a roam draws them; from each one taken a search of
	 *  its own (WayOutCells) towards the road's end of the place's link does not run out of cells before reaching it, some are taken, and
	 *  the point x, y (a pocket's) is refused at the first. A place named name=N may keep N such points: a remainder from before, counted. */
	void ExpectStandsOpen(const FString& Names, int32 Draws, const FVector2D& Pocket) const;
	/** The test word BSAIStandMarks: points every Step cm within Reach of a place's middle, marked over everything for Seconds:
	 *  green where a body stands, the point is taken and a way to the road is found; red where it is taken and the search runs out of
	 *  cells before the road; yellow where its budget does not tell; blue where refused. */
	void MarkStands(FName PlaceId, float Step, float Reach, float Seconds, const FVector2D& At = FVector2D::ZeroVector) const;
	/** For a picture: each spot of the place within Reach of At as a post 2.5 m high over its ground, magenta given out, black not given out, orange waiting to be looked at. */
	void MarkSpots(FName PlaceId, const FVector2D& At, float Reach, float Seconds) const;
	/** The flood of the open cells: each place's cells reached and its time, and the whole's (BSAIFloodLog). */
	void LogFloods() const;
	/** A test's: yes when every place's flood is done and the places whose flood says nothing are exactly Shut (names, a comma between), NO else. */
	void ExpectFloods(const FString& Shut, int32 Places) const;
	/** A test's: yes when the point (a clear stand in the place) is on a cell the place's flood reached and a draw would take it, NO else. */
	void ExpectStandTaken(FName PlaceId, const FVector2D& At) const;
	/** The test word BSAIExpectSpot: bGiven, a spot of the place is given out within 30 cm of the point and its flood reached it; else a spot of
	 *  the place there is not given out (closed for good) and none there is. */
	void ExpectSpot(FName PlaceId, const FVector2D& At, bool bGiven, int32 Count) const;
	/** The test word BSAIExpectSpotRelease: the free spot of the place nearest From is held, moved to To as a way cut short moves it, and let
	 *  go; nobody may take it then, and once looked at it is given out on reached ground or not given out. */
	void ExpectSpotRelease(FName PlaceId, const FVector2D& From, const FVector2D& To);

	/** One more station of the check's tour: said in the table's head. */
	void NoteWorldCheckStation(const FString& Name);
	/** The AI's own word that a body was held up, for the check's table: 0 held up for 1.5 s, 1 put on along his way after 6 s, 2 gave up his way and stands where he met a thing. */
	void NoteWorldCheckHeld(const FBSAIPlayer& P, int32 Kind);

	// ---- what a body stands on (BSAIPlayerGround.cpp)
	/** Begins the watch afresh: twice a second every AI player with a body is looked at, what is under his feet and round him. */
	void StartGroundWatch();
	// --- BSAIPlayerPlaces.cpp (piece E7): the probes, the dressing the walkers know, who is in view, nobody coming or going in sight
	/** The code as it was before piece E7, for a test's "before" line only (never set in play). */
	bool bBeforeE7 = false;
	void ProbeE7();
	void ProbeScreen();
	void LogDressing(float Radius);
	void LogPlace(const FString& Label);
	void ExpectPlaces(bool bBeforeRun);
	/** The watch's verdict since it began: an error line unless nobody stood on a roof or a wall top no walkable way leads to, and nobody inside a building. */
	void ExpectGround(int32 AtLeastLooks, int32 AtLeastFarRiderLooks = 0);
	/** True where a hero can have walked to this point of a thing's top: a road of the routes runs there at its height, or steps a hero can take lead from it down to the land. */
	bool IsWalkableTop(const FVector& Surface) const;
	/** For a test's fixed camera: nothing solid and no other body between the eye and what it looks at. */
	bool IsViewClear(const FVector& Eye, const FVector& At, const FString& ButName) const;

	/** The Leap's open edge (where gliders jump) and the way they run to it; looked for now if it was not yet. False if there is none. */
	bool GetLeapEdge(FVector& OutEdge, float& OutYaw);

	/**
	 * The nearest AI player who stands on foot with a body within Radius of the player emotes at him (a test's way to
	 * see a clip). With bPreferAlone the one with the fewest others within 3 m of him is taken (a camera sees him
	 * whole), the nearest of those. False if there is none.
	 */
	bool EmoteNearest(FName EmoteName, float Radius = 3000.f, FVector* OutWhere = nullptr, float* OutYaw = nullptr, bool bPreferAlone = false);

	/** How many emotes had a clip and played on a body, and how many had none or met a body that sat, rode or moved (BSAIStats prints them). */
	int32 EmoteClipsPlayed = 0;
	int32 EmoteClipsNotPlayed = 0;
	TMap<FName, int32> EmoteClipsByName;

	/** The subsystem's own listener on OnEmote: the emote's clip on the body that emotes. */
	UFUNCTION()
	void HandleEmoteOnBody(int32 AIPlayerId, ABSHeroCharacter* Hero, FName Emote, AActor* Target);

	// ---- the crowd as different people (BSAIPlayerCrowd.cpp)

	/**
	 * A count of the crowd's looks now: how many of those online have a twin (the same body and the same class's
	 * gear) within the settings' TwinRadius, by gathering place and on the roads; who wears the player's body within
	 * PlayerTwinRadius of him. With bExpect an error line for each twin pair among those who stand at a place and
	 * for each of the player's twins. Returns the number of twin pairs among those who stand.
	 */
	int32 LogCrowdLooks(bool bExpect, const FString& Label);

	/**
	 * From a camera at Eye that looks at At with this field of view (across, at 16:9): of the AI players with a body
	 * within Reach whom it has in its picture and nothing hides, how many show a face (their facing within 60 degrees
	 * of the way to the camera), a profile (to 120) or a back. With bExpect an error line unless half or more show a
	 * face or a profile.
	 */
	void LogFaces(const FVector& Eye, const FVector& At, float FieldOfView, float Reach, bool bExpect, const FString& Label);

	/** The player's own camera as LogFaces wants it. False if there is none. */
	bool GetPlayerView(FVector& OutEye, FVector& OutAt, float& OutFieldOfView) const;

	/** A line for every AI player with a body within Radius of the player: his name, look, height, what he wears and whom he is turned to. */
	void LogCrowdNear(float Radius) const;

	/** Begins the watch of the ways afresh: twice a second, who is inside a fountain's basin and how fast riders go in the places where they walk. */
	void StartWaysWatch();
	/** The watch's verdict: an error line if anybody was inside a basin, or a rider went faster than a walk (and a quarter) in a place where riders walk. */
	void ExpectWays();
	/** A TEST'S HAND: Count AI players are put at one place and sent to another, riding where the road allows. Returns how many. */
	int32 SendRidersThrough(FName From, FName To, int32 Count);
	/** A line: the level's stalls and the points before them, by place. */
	void LogStalls() const;
	/**
	 * BSAITown, BSAIExpectTown (BSAIPlayerTown.cpp): who is in each of the towns' public places now and what each does
	 * (sitting, in talk, standing, crossing on foot, riding, a party), how many the town asked; as a check, an error line
	 * for a place with fewer than its least or with nobody doing what it is to have done. Returns the places that failed.
	 */
	int32 LogTown(bool bExpect, const FString& Label);
	/** A test's hand: the crowd anew from the same dice with the towns' life on or off (a before and an after in one game). */
	void RestartTown(bool bOn);

	/** The same crowd anew with the mends on or off (a test's before and after): the settings' bVariedCrowd and bFaces, and the population started again. */
	void RestartCrowd(bool bMended);

	// ------------------------------------------------------------------ tests and tuning (BSAIPlayerCheats calls these)

	void SetDebugDraw(bool bOn) { bDebugDraw = bOn; }
	bool GetDebugDraw() const { return bDebugDraw; }

	/** Hold everyone at one level (for measuring), or Offline to give the choice back to distance. */
	void ForceLevel(EBSAISimLevel Level) { ForcedLevel = Level; NextLevels = 0.0; }

	/** Run the routines Seconds ahead without waiting: everyone is advanced along its day, then the bodies catch up. */
	void FastForward(float Seconds);

	/** One hero leaves every Min to Max seconds from now on, and another comes in (tests make the crowd change quickly). */
	void SetSessionSeconds(float MinSeconds, float MaxSeconds);

	void LogPopulation() const;
	void LogStats(bool bReset);
	/** BSAISpreadWays: 1 the ways' searches spread over frames, 0 every search at once (as before 10 Dec 2026), -1 as the
	 *  settings say (bSpreadWays). */
	void SetSpreadWays(int32 On);
	bool SpreadsWays() const;
	/** BSAIFrames: each frame's time and the crowd's own tick for Seconds, then one line (median, p99, the worst, the
	 *  frames over 33, 50 and 100 ms) and the ways' searches (fx-next-10dec). */
	void MeasureFrames(float Seconds);
	void EndFrames();
	void LogChatReport(float WindowSeconds) const;
	void ResetStats();

	/** Send Count heroes on a ride between two far places now (the ride test). */
	int32 SendRiders(int32 Count);

	/** Start a talking circle near the player now (the chat test). */
	bool StartGatheringNear(const FVector& Where);

	/** Have someone whisper an invite to the player now. */
	bool InviteNow();

	/** The place's centre (ground point), if the routes have it. */
	bool FindPlaceLocation(FName PlaceId, FVector& OutLocation) const;

	/**
	 * A way along the routes from one point of the level to another (the Riftway between the gate and the camp), for
	 * others who ride the roads (the road wardens' patrol). False until the routes are read, or if there is no way.
	 */
	bool FindRoadPath(const FVector& From, const FVector& To, FBSRoutePath& OutPath) const;
	/**
	 * The ground under a point of a way, by the far bodies' own rules (the land, a low top, a bridge's deck; never a
	 * tree's crown or a roof): near the height it had a step ago when that is known. For the people's patrols.
	 */
	bool FindWayGround(const FVector& At, bool bHasGuess, float GuessZ, FVector& OutGround) const;

	const FBSRouteGraph& GetGraph() const { return Graph; }
	const FBSAIStats& GetStats() const { return Stats; }
	const TArray<FBSAIPlayer>& GetPlayers() const { return Players; }
	FBSChatLineLibrary& GetLines() { return Lines; }
	double GetClock() const { return Now; }

	// ---- online (piece F: BSAIPlayerOnline.cpp)

	/** Does the crowd run in this world: single player, and a dedicated server when bOnServer is on. Never a joined client. */
	bool RunsCrowdHere() const;
	/** May this part of an AI player's life run here (EBSAIOnlinePart): all of it in single player. */
	bool PartRunsHere(EBSAIOnlinePart Part, bool bRequest = true) const;
	/**
	 * Where a part that is shut here would run all the same (a gate that leaks): an error line, the first 20 times, and
	 * true. It stops nothing (PartRunsHere is the one check); it is called just before the act itself (a chat line
	 * posted, a mount, the wing, a seat, a sit, an emote's or a dance's clip, a fight), so a test sees any way round.
	 * bOwnClip: what runs is the controller's own clip on the body, which no client ever sees: shut on a server also where
	 * the part is open there in its own way.
	 */
	bool NoteShutRan(EBSAIOnlinePart Part, const FString& Who, const TCHAR* What, bool bOwnClip = false) const;
	/** The test word BSAINetSee: this machine's line about the AI bodies near its hero (BSAIPlayerOnline.cpp). */
	static void CommandNetSee(const TArray<FString>& Args, UWorld* World);
	/** The test word BSAINetRide: the server's AI riders, put on and off by a test's script and held against every
	 *  client's own (BSAIPlayerRideOnline.cpp; not in a public build). */
	static void CommandNetRide(const TArray<FString>& Args, UWorld* World);
	/** The test word BSAIBenchRide, for single player: one who sits on a bench rides off from it (the same file). */
	static void CommandBenchRide(const TArray<FString>& Args, UWorld* World);
	/** The test word BSAICompareLooks: WayIsOpen with and without its one look for four pieces (BSAIPlayerGround.cpp). */
	static void CommandCompareLooks(const TArray<FString>& Args, UWorld* World);
	/** The test word BSAINetTalk: the server's AI players speak when a test's script says so (BSAIPlayerChatOnline.cpp). */
	static void CommandNetTalk(const TArray<FString>& Args, UWorld* World);

	// IBSCrowdEars, on a dedicated server (BSAIPlayerChatOnline.cpp): what real players say and do to the AI players
	virtual FString NameInCrowd(const FString& Name) const override;
	virtual void HearWhisper(APlayerController& From, const FString& Name) override;
	virtual void SeeEmote(APawn& By, FName Word, const AActor* At) override;

private:
	// --- BSAIPlayerRideOnline.cpp: the riding and the wing on a server, and both on a joined client (piece N)
	/** The server, at the end of the crowd's tick: every body's hero tells the clients what his mount part says now. */
	void TellRiders();
	/** The same of his glide part, each tick while he is in the air: the bank, dive and flare change all the way down. */
	void TellGliders();
	/** How often since the start the clients were told that one got on, and that one got off (the server's line). */
	int32 ToldOn = 0;
	int32 ToldOff = 0;
	/** The same of the wing: opened, and closed. */
	int32 ToldWingOn = 0;
	int32 ToldWingOff = 0;
	/** A joined client: this body was dressed in the saddle, so he gets his height again when he is on his feet. */
	void NoteDressedInSaddle(ACharacter& Hero, float Height);
	UFUNCTION()
	void HandleClientMount(EBSMountState NewState, FName MountId);
	/** Each with his own height, so nothing has to be looked up when he is back on his feet. */
	TMap<TWeakObjectPtr<ACharacter>, float> ClientDressedInSaddle;
	/** The test word's two ends: the server's handler of a script's word, and its word on the riders to every client. */
	static void RegisterRideWords();
	void RunRideTest(const APawn& Asker, const FString& Words);
	void SendRideWord(const APawn& Asker, const TArray<FString>& Args, int32 AskedId = INDEX_NONE);
	void SendTestRider(const APawn& Asker);
	void HoldTestRiders();
	void TickRideWaits();
	TArray<FBSAIRideWait> RideWaits;
	/** The AI player nearest Eye who sits on a seat gets up and into the saddle in one moment. Who it is, INDEX_NONE if
	 *  nobody sits. bOldWay: the mount is asked for past SyncMount's care for the seat (a test's control). */
	int32 SaddleFromSeat(const FVector& Eye, bool bOldWay);
	int32 TestBench = INDEX_NONE;
	void TellEveryClient(const FString& Text) const;
	void WriteRideCount(const FString& Tag);
	void TakeRideWord(const FString& Text);
	/** A joined client in a test: the server's words held against its own bodies, and what it showed of their riding. */
	void TickRideWords();
	TArray<int32> TestRiders;
	/** The one of them who was sent off on his mount (go): he rides on by himself and is no standing rider any more. */
	int32 TestGoer = INDEX_NONE;
	/** Those the test sent off the Leap: the crowd flies them, and they go on with their day where they come down. */
	TArray<int32> TestGliders;
	TArray<FBSAIRideWord> RideWords;
	/** On a client in a test: its last look, and the last time it stood still for more than a second (until when, how long). */
	double RideTickedAt = 0.0;
	double RideStoodStillUntil = 0.0;
	double RideStoodStill = 0.0;
	/** Only once this client has heard the test word: no other test pays for the look at every bot each frame. */
	bool bRideTest = false;
	TMap<TWeakObjectPtr<const ACharacter>, FBSAIRideTally> RideShown;
	TWeakObjectPtr<ACameraActor> RideCamera;

	// --- BSAIPlayerChatOnline.cpp: the crowd's talk on a dedicated server (piece S)
	/** He says a line of Situation, or Line as it was written, to the players who hear it (To: a whisper's one). False: nobody does. */
	bool ServerSay(FBSAIPlayer& P, const FString& Line, bool bNameIsSelf, FName Situation, EBSChatChannel Channel, APlayerController* To);
	/** The joined player whose hero stands nearest, within Reach (0: anywhere). Null: none. */
	APlayerController* NearestPlayer(const FVector& At, double Reach) const;
	/** When a player near P last heard a line said aloud (single player: the player). */
	double LastSayNear(const FBSAIPlayer& P) const;
	/** A mount's id as the design's lines know it (mount_riding_horse) and its name ("riding horse"); none for none. */
	static void DesignMount(FName MountId, FName& OutDesignId, FString& OutName);
	static void RegisterTalkWords();
	void RunTalkTest(const APawn& Asker, const FString& Words);
	/** When each player last heard a line said aloud, by his hero's name. */
	TMap<FString, double> ServerSayHeard;
	/** When an AI player answers a player's whispers again (his id, the player's hero's name). */
	TMap<TPair<int32, FString>, double> WhisperAnswerReadyAt;
	/** A test holds the crowd's own talk, so that its counts are exact. */
	bool bTalkHeld = false;

	// --- BSAIPlayerOnline.cpp: the crowd on a dedicated server, and its bodies on a joined client
	/** The server's: where the real players' heroes stand, read with the levels. */
	void ReadServerHeroes();
	/** The server's: the seats the real players leave free of the realm's RealmPlayers; that many AI players are wanted. */
	int32 CountRealmSeats() const;
	/** The server's, once a second while the crowd fills the realm (bFillsRealm): the target follows who has joined. */
	void FollowRealPlayers();
	/** How far this point is from the hero the crowd is near: the player's in single player, any real player's on a server. */
	float DistanceToWatcher(const FVector& Pos) const;
	/** The server's: a bot's player state for a body before its controller possesses it, with his identity for every client.
	 *  False if there is none of the game's kind (no client would know him): the body is not made. */
	bool GiveBodyPlayerState(const FBSAIPlayer& P, ABSAIPlayerController* Controller);
	/** The server's: the player state goes before the controller does, so no player is said to have left. */
	void TakeBodyPlayerState(ABSAIPlayerController* Controller);
	// --- BSAIPlayerEmotesOnline.cpp: the emotes of a server's crowd (piece N)
	/** A server's AI player begins an emote of the game's list on his hero's emote component; None: every client that has
	 *  his body will show it. */
	EBSEmoteRefusal ServerEmote(FBSAIPlayer& P, FName EmoteName);
	/** His dance follows the dance word of his step: begun once for each time the word comes (asked again while he still
	 *  comes to a stand), ended when it goes. */
	void ServerDance(FBSAIPlayer& P, bool bWants);
	/** A circle's turn to talk on a server: now and then one of it laughs, if a player's hero is near enough to hear. */
	void ServerCircleLaugh(const TArray<int32>& There);
	/** How often a line of a talking circle is followed by somebody's laugh: one number for single player and a server. */
	static constexpr float CircleLaughChance = 0.12f;
	/** On a server, for one who sits on the ground (a step of his, or before he logs out): the sit of the game's list on his
	 *  hero, begun once he stands still and ended when he gets up or goes. The level's seats have their own steps
	 *  (ABSAIPlayerController::TickSeat). */
	void ServerSit(FBSAIPlayer& P, bool bWants);
	/** For the server's line: who sits where now, and what came of the seats since the start. */
	FString ServerSeatSummary() const;
	/** For the server's line: the emotes begun and not begun since the start, and who is in one now. */
	FString ServerEmoteSummary() const;
	/** On a server: the seats the joined players' heroes sit on (the server's own word: UBSNetSeatComponent). */
	TArray<FName> ServerPlayerSeats;
	TMap<FName, int32> ServerEmotesBegun;
	TMap<FName, int32> ServerEmotesRefused;
	/** The tests' words (not in a public build): what the server does with them, and the AI player they are about. */
	static void RegisterEmoteTest();
	void RunEmoteTest(APlayerController& From, const APawn& Asker, const TArray<FString>& Words, int32 Looks = 0);
	int32 EmoteTestId = INDEX_NONE;
	/** The AI players of the emotes' and the sit's tests stay where the test has them, until it lets them go. */
	void HoldTestPeople();
	/** He is one of those: no circle or scene takes him and no twin sends him on (nobody is while no test of theirs runs). */
	bool IsHeldByTest(int32 Id) const { return (bEmoteTestHeld && Id == EmoteTestId) || (bSitTestHeld && Id == SitTestId); }
	bool bEmoteTestHeld = false;
	bool bSitTestHeld = false;
	/** The state number of his emote when the test pushed him aside. */
	int32 EmoteTestState = INDEX_NONE;
	static void RegisterSitTest();
	void RunSitTest(APlayerController& From, const APawn& Asker, const TArray<FString>& Words, int32 Looks = 0);
	int32 SitTestId = INDEX_NONE;
	/** The seat the test sent him to, and the one he himself has given up to a player since (YieldSeat). */
	FName SitTestSeat;
	FName SitTestGaveUp;
	/** The step aside as it went, looked at each frame: his dance ended by his move, in the very next state; his step's word
	 *  was there all the time. */
	bool bEmoteTestEnded = false;
	bool bEmoteTestWordKept = false;

	/** The server's line every 10 s: how many are online, their bodies and player states, and how many stand near each hero. */
	void WriteServerLine();
	/** A joined client: each AI body the server sent is put in the crowd's clothes, height and colours, once. */
	void TickJoinedClient(float DeltaTime);
	/** False while his body has no mesh or no worn part yet: he is dressed on a later pass. */
	bool DressServerBody(ACharacter& Hero, const FBSHeroIdentity& Who);
	/** What a joined client would record for this body now (his mesh part, mesh, worn part, player state, serial); the
	 *  pass and the test word both hold the record against it. False if he is no bot of the crowd's kind here yet. */
	bool ClientDressNow(const ACharacter* Hero, FBSAIClientDress& Out) const;
	/** Is this body dressed as he is now (the record matches ClientDressNow)? */
	bool IsClientDressed(const ACharacter* Hero) const;
	/** A joined client's copy of the roster (the server's data), by name: a body's design id and people. */
	const FBSAIRosterEntry* FindRosterEntry(const FString& Name);
	/** This world is a dedicated server that runs the crowd (set in Tick). */
	bool bServerCrowd = false;
	TArray<TPair<FString, FVector>> ServerHeroes;
	/** Names of the roster that are players' heroes' (LeaveNamesTo; letters' size does not count). */
	TSet<FString> PlayersNames;
	/** The crowd fills the realm up to RealmPlayers (a server whose crowd was given no number of its own). */
	bool bFillsRealm = false;
	double NextServerLine = 0.0;
	/** The crowd's own ticks since the server's last line: their sum, the worst, and the worst's parts (levels, thinking,
	 *  moving, the social part). The line says them, so a server's long tick can be told the crowd's or not. */
	double LineTickSumMs = 0.0;
	double LineTickWorstMs = 0.0;
	double LineTickWorstPartsMs[4] = {0.0, 0.0, 0.0, 0.0};
	int32 LineTicks = 0;
	/** How many long thinking steps were said by their parts (at most 20). */
	int32 LongThinkLines = 0;
	float ClientLookLeft = 0.f;
	bool bClientRosterRead = false;
	/** When a roster that could not be read is read again (a joined client's world seconds). */
	double ClientRosterRetryAt = 0.0;
	FBSAIPlayerData ClientRoster;
	TMap<FString, int32> ClientRosterByName;
	/** Names the roster gives twice: neither row dresses a body (an error line once). */
	TSet<FString> ClientRosterTwice;
	/** What a joined client dressed each body as (FBSAIClientDress). */
	TMap<TWeakObjectPtr<const ACharacter>, FBSAIClientDress> ClientDressed;
	int32 ClientBodiesDressed = 0;
	/** BSAINetSee's memory: where each body was at the last line (the same body, not the same name), and the bodies each
	 *  line saw, by its tag (a later line's since=<tag>). */
	TMap<TWeakObjectPtr<const ACharacter>, FVector> NetSeeLastPos;
	TMap<FString, TArray<TWeakObjectPtr<const ACharacter>>> NetSeeSeen;
	TMap<FString, TSet<FString>> NetSeeNames;
	/** A joined client's: bots whose name is not in the crowd's roster (not the crowd's: left as they are), said once. */
	TSet<FString> ClientNotCrowd;
	/** How often a shut part ran all the same (NoteShutRan). */
	mutable int32 ShutRanCount = 0;
	/** How often an AI player asked for each part while it was shut (PartRunsHere with bRequest): the server's line says
	 *  it, so a test sees that each gate was reached. A frame's own guard (bRequest false) is not counted. */
	mutable int32 ShutAsked[6] = { 0, 0, 0, 0, 0, 0 };

	// --- BSAIPlayerCrowd.cpp, shared with the joined client's dressing
	/** His height from his people's range and his design id (1 = the hero's own size). */
	float HeightFor(const FBSAIRosterEntry& Entry) const;
	/** His height on the mesh alone and his colours as primitive data: what DressBody does to a body, on any machine. */
	void DressMesh(USkeletalMeshComponent* Mesh, const FBSAIRosterEntry& Entry, float Height) const;

	// --- BSAIPlayerSubsystem.cpp: start, levels, bodies, coming and going
	bool LoadData(bool bZoneRoutes);
	void RegisterLineAliases();
	void ReadPlayer();
	void UpdateLevels();
	void ApplyLevels();
	bool SpawnBody(FBSAIPlayer& P);
	void ReleaseBody(FBSAIPlayer& P);
	void SetLevel(FBSAIPlayer& P, EBSAISimLevel NewLevel);
	bool TraceGround(const FVector& At, FVector& OutGround) const;
	bool TraceGroundNear(const FVector& At, float GuessZ, FVector& OutGround, float MaxRise = 350.f) const;
	void Login(FBSAIPlayer& P, bool bFirstFill);
	void BeginLogout(FBSAIPlayer& P);
	void FinishLogout(FBSAIPlayer& P, bool bQuiet);
	void UpdateComingAndGoing();
	void BalancePlaces();
	void ComputeWanted(TArray<int32>& OutWanted) const;
	void DrawDebug();

	// --- BSAIPlayerBrain.cpp: routines and groups
	void Think(FBSAIPlayer& P);
	void NextStep(FBSAIPlayer& P);
	void BeginStep(FBSAIPlayer& P, const FBSAIRoutineStep& Step);
	void StartTravel(FBSAIPlayer& P, const FVector& To, bool bPreferWalk);
	/** StartTravel's second half: his way from where he stands to P.Target, found, bent round things, and his walk drawn.
	 *  While the thinking is spread, a search for a way that goes on in later frames leaves him waiting for it
	 *  (P.bWayPending). This is called again when that search has ended (fx-next-10dec). */
	void SetOff(FBSAIPlayer& P, bool bPreferWalk);
	/** One who waits for a search sets off now: his point as it was, his way looked for again. */
	void SetOffAfterWait(FBSAIPlayer& P);
	/** StartTravel with every search for his way at once, never over frames: for a caller that decides by whether the
	 *  way reaches its point (a point out of the player's sight, the town's first fill). */
	void StartTravelAtOnce(FBSAIPlayer& P, const FVector& To, bool bPreferWalk);
	/** His waiting choice (P.TrialKind), now that its way is known: kept, or undone as it was at once and what the caller
	 *  did then done now (the rest of his arriving, or a point to roam to). */
	void EndTrial(FBSAIPlayer& P);
	/** Something else moved him while his choice waited: the choice stands as it is, and his old spot is let go. */
	void DropTrial(FBSAIPlayer& P);
	/** MoveFromTwin's and BrowseStall's ends once a way to their point is known (now, or after a wait). */
	/** bQuiet: another doing came while it waited; only what the choice claimed is settled (the judge's third read). */
	bool EndTwinMove(FBSAIPlayer& P, bool bQuiet = false);
	bool EndStallVisit(FBSAIPlayer& P, bool bQuiet = false);
	void OnArrive(FBSAIPlayer& P);
	/** OnArrive after the twin's check: his way is over and he does what he came for. */
	void ArriveHere(FBSAIPlayer& P);
	void ReleaseSpot(FBSAIPlayer& P);
	void StandStill(FBSAIPlayer& P);
	int32 ResolvePlace(const FBSAIPlayer& P, FName PlaceWord);
	int32 PickFarPlace(const FBSAIPlayer& P);
	bool JoinGathering(FBSAIPlayer& P, int32 PlaceIndex, float MinSeconds, float MaxSeconds);
	void SeatInGathering(FBSAIPlayer& P, int32 GatheringIndex);
	int32 OpenGathering(int32 PlaceIndex, const FVector& Centre, int32 SpotIndex, int32 Size, float Seconds);
	void LeaveGathering(FBSAIPlayer& P);
	int32 FindSpotFor(const FBSAIPlayer& P, int32& InOutPlace, EBSAIActivity Activity, FName WantedKind);
	void UpdateGatherings();
	void UpdateScenes();
	bool StartScene(const FBSAIGroupBehaviour& Scene);
	void BeginGlide(FBSAIPlayer& P, int32 PlaceIndex);

	// --- BSAIPlayerSeats.cpp: the level's seats
	void ReadSeats();
	/** The player has this seat: he sits on it or walks to it (on a server, which sets a player's hero on the seat the
	 *  moment he asks for it: any player's hero sits on it). */
	bool IsPlayersSeat(FName SeatId) const;
	/** On a server: ServerPlayerSeats as it is now. */
	void ReadPlayersSeats();
	/** How far (squared, flat) the player's hero is from this point (on a server: the nearest player's). */
	double PlayerSquared2D(const FVector& Point) const;
	int32 FindSeatFor(const FBSAIPlayer& P, int32 PlaceIndex);
	void ClaimSeat(FBSAIPlayer& P, int32 SeatIndex);
	void ReleaseSeat(FBSAIPlayer& P);
	/** One with no body who rises from his seat, or lets it go at its point, stands beside it from then on. */
	void StepOffSeat(FBSAIPlayer& P);
	bool SitOnSeat(FBSAIPlayer& P);
	void YieldSeat(FBSAIPlayer& P, bool bToPlayer);
	void SyncSeat(FBSAIPlayer& P);
	void UpdateSeats(float DeltaTime);
	bool KeepOffSeats(FVector& InOutPoint) const;
	/**
	 * A point to stand at inside a view kept clear (settings, ClearViews) is mirrored out of it, and the facing with it.
	 * Room: what stands round the point (a circle's radius) is kept out too. True if it moved.
	 */
	bool KeepClearView(FVector& InOutPoint, float* InOutYaw = nullptr, float Room = 0.f) const;
	/** A path that crosses a thing with seats (a road runs through the fountain, a leg across the square) goes round it instead. */
	void RoundSeats(FBSRoutePath& Path) const;
	bool MatchesBody(const FBSAIPlayer& P, const FString& BodyWord) const;

	// --- BSAIPlayerMove.cpp: on the glide line with a body
	void FlyGlide(FBSAIPlayer& P, float DeltaTime);
	void SteerGlide(FBSAIPlayer& P, ABSHeroCharacter* Hero);
	void EndGlideHere(FBSAIPlayer& P, bool bLanded);
	bool FindLeapEdge(const FVector& Mark, float LineYaw);
	void RoamOn(FBSAIPlayer& P);
	/** RoamOn when no stall is browsed: a point of the place to go to. */
	void RoamToPoint(FBSAIPlayer& P);
	int32 PickLogin();
	void FormParties(int32 Share);
	void FormPartiesFromDesign(int32 Share);
	void MakeParty(FBSAIPlayer& Leader, const TArray<int32>& MemberIds);
	void LeaveParty(FBSAIPlayer& P);
	void UpdateParties();
	bool GetLeader(const FBSAIPlayer& P, FVector& OutPos, float& OutYaw, float& OutSpeed, bool& bOutMounted) const;
	FVector FormationSlot(const FBSAIPlayer& P, const FVector& LeaderPos, float LeaderYaw, bool bLeaderMounted) const;

	// --- BSAIPlayerMove.cpp: along the routes
	void MoveFull(FBSAIPlayer& P, float DeltaTime);
	void MoveCheap(FBSAIPlayer& P, float DeltaTime, bool bPlaceBody);
	/** A far body's step met a thing: to his way's line, a way asked from where he stands, or he stands there (BSAIPlayerMove.cpp, piece E6). */
	void OnStepBlocked(FBSAIPlayer& P);
	/** No way on from where he stands: a seat or a spot he went to is let go, and he stands where he is. */
	void GiveUpWay(FBSAIPlayer& P);
	bool AdvanceOnPath(FBSAIPlayer& P, float DeltaTime);
	bool WantsRide(const FBSAIPlayer& P) const;
	float TravelSpeed(const FBSAIPlayer& P, const ABSHeroCharacter* Hero) const;
	float LaneOffset(const FBSAIPlayer& P, float HalfWidth, bool bBounded, float DistToEnd) const;
	void Avoid(const FBSAIPlayer& P, const FVector2D& WantDir, FVector2D& InOutSteer, float& InOutSpeed, float Scale) const;
	void KeepFromCliffs(const FBSAIPlayer& P, FVector2D& InOutSteer, bool bRecord);
	void CheckStuck(FBSAIPlayer& P, ABSHeroCharacter* Hero, float WantedSpeed, float DeltaTime);
	/** A full body standing on a small thing's top is put off it, at the nearest place for a body round him (piece E7 (4)). True if he was put. */
	bool PutOffSmallTop(FBSAIPlayer& P, ABSHeroCharacter* Hero);
	void BuildNeighbourGrid();
	void SyncMount(FBSAIPlayer& P, ABSHeroCharacter* Hero, bool bShouldRide);

	// --- BSAIPlayerFight.cpp: the player's party in a fight
	/** Once a frame: every member's unit of combat is there while he has a body, his health is kept, the fallen stand again after the fight. */
	void UpdatePartyFight(float DeltaTime);
	/** His combat component, made if he has a body and none yet. */
	UBSCombatComponent* EnsureMemberUnit(FBSAIPlayer& P);
	/** He is no unit of combat any more (he left the party). */
	void DropMemberUnit(FBSAIPlayer& P);
	void PlaceBesidePlayer(FBSAIPlayer& P);
	/** A member with a body in a fight: his target, his skills, his steps. True if this was his frame (the follower's walking is left out). */
	bool FightMove(FBSAIPlayer& P, ABSHeroCharacter* Hero, ABSAIPlayerController* Controller, float DeltaTime);
	/** Whom he fights and whom he mends, looked at anew. */
	void PickFight(FBSAIPlayer& P, UBSCombatComponent* Unit);
	/** The skill he uses now, if any is ready and fits; true if one began. */
	bool UseFightSkill(FBSAIPlayer& P, UBSCombatComponent* Unit, ABSHeroCharacter* Hero);
	/** The player's unit and the members' with bodies. */
	void GetPartyUnits(TArray<UBSCombatComponent*>& OutUnits) const;
	/** The creatures that fight the party now within the settings' FightReach of the player, kept for the frame. */
	TArray<TWeakObjectPtr<UBSCombatComponent>> PartyThreats;
	/** What the player fights: his target, if he attacks it or it fights. */
	TWeakObjectPtr<UBSCombatComponent> PartyAssist;
	bool bPlayerFights = false;
	bool bFightHooked = false;
	double PartyCalmSince = 0.0;

	// --- BSAIPlayerPartyOnline.cpp: the AI players who fill real players' parties on a server (piece Z)
	virtual int32 FindFiller(const AActor* Hero, const FString& Name) const override;
	virtual bool MayFill(int32 Filler) const override;
	virtual bool StaysHere(int32 Filler) const override;
	virtual bool Fills(int32 Filler, int32 PartyId) const override;
	virtual int32 PickFiller(const APawn* Near) const override;
	virtual bool SetParties(const TArray<FBSFilledParty>& Parties) override;
	virtual bool DescribeFiller(int32 Filler, FBSFillerState& Out) const override;
	/** One real players' party with AI players in it, and what single player keeps once for its one party. */
	struct FHeroParty
	{
		int32 Id = 0;
		/** Its players' heroes, the leader's first. */
		TArray<TWeakObjectPtr<APawn>> Heroes;
		FBSAIParty Party;
		TArray<TWeakObjectPtr<UBSCombatComponent>> Threats;
		TWeakObjectPtr<UBSCombatComponent> Assist;
		bool bFights = false;
		double CalmSince = 0.0;
		/** The leader's hero, read once a frame: there is one, where he stands, how fast he goes. */
		bool bHere = false;
		FVector Pos = FVector::ZeroVector;
		float Yaw = 0.f;
		float Speed = 0.f;
		bool bMounted = false;
	};
	TArray<FHeroParty> HeroParties;
	/** The one whose values stand in the player's places now (FHeroPartyScope). */
	int32 HeroPartyIn = INDEX_NONE;
	/** While it lives, "the player" and "the player's party" of single player's code are this party's. A party of 0
	 *  (single player), or the one in hand already: nothing changes. One inside another's: the other's values go back to
	 *  it meanwhile, and stand here again after. No party comes or goes while one is in hand (SetParties waits). */
	class FHeroPartyScope
	{
	public:
		FHeroPartyScope(UBSAIPlayerSubsystem& InSelf, int32 PartyId);
		~FHeroPartyScope();
		UE_NONCOPYABLE(FHeroPartyScope);
	private:
		void Swap(int32 Which);
		UBSAIPlayerSubsystem& Self;
		int32 Index = INDEX_NONE;
		int32 Outer = INDEX_NONE;
	};
	void ReadPartyLeader(FHeroParty& Its) const;
	/** Its members strike for its leader, or while he has no unit for the next of its players who has one (nobody: none).
	 *  Who of them takes a kill is the combat's to say (UBSCombatSubsystem::NoteDeath). */
	void CreditParty(const FHeroParty& Its);
	/** Once a frame on a server: UpdatePartyFight for each party. */
	void UpdateHeroParties(float DeltaTime);
	/** The unit of combat of the one whose party it is: the player's; on a server the leader's of the party in hand. */
	UBSCombatComponent* PartyLeaderUnit() const;
	/** For the server's line. */
	FString ServerPartySummary() const;
#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	/** BSAIPlayerPartyTest.cpp: a test's word about the party of the one who asks. */
	static void RegisterPartyTest();
	void RunPartyTest(const APawn& Asker, const FString& What, const FString& Name);
	/** (Its words about the whole realm: how many AI players are online within so many seconds; how many players it is for.) */
	void RunRealmTest(const APawn& Asker, const FString& What, const FString& Text);
	/** (Its word "strike": the member strikes one creature dead, near the players, beside him but far from all of them, or
	 *  near the party's second player only, and who got experience for it.) */
	bool StrikeForTest(const FHeroParty& Its, FBSAIPlayer& Member, const FString& Where, FString& OutSaid);
#endif

	// --- BSAIPlayerGround.cpp: the ground a hero can have walked to
	void WatchGround();
	void WatchWorld();
	/** The whole map's check's state (BSAIPlayerGround.cpp), made when a check first begins. */
	TSharedPtr<struct FBSAIWorldCheckState> WorldCheck;
	bool RoadRunsAt(const FVector& Surface) const;
	bool StepsLeadToLand(const FVector& Surface) const;
	bool IsWalledIn(const FVector& Chest, FString& OutBy) const;
	/** A thing over his head and a thing on InsideRays of 24 lines from his chest: inside a building, a door or not (piece E5). */
	bool IsInBuilding(const FVector& Ground, FString& OutBy) const;
	/** A point a body may be sent to stand at: ground there, not inside a building, room for a body. Where the level's land is loaded and no ground is there: false (piece E6); before the land is there: true. */
	bool IsClearStand(const FVector& Point, FVector* OutGround = nullptr) const;
	/** Ground there (as IsClearStand) and not inside a building; the ground's point in OutGround. */
	bool IsOpenGround(const FVector& Point, FVector* OutGround = nullptr) const;
	/** A far body's step from From to To (both on his ground) meets nothing solid at the chest (a sphere swept with the change of height). */
	bool StepIsClear(const FVector& From, const FVector& To) const;
	/** A point he is sent to, after every shift of it: open ground, not on a seat, not in a view kept clear (the reviewer's read of E5, finding 3). */
	bool PointStands(const FVector& Point) const;
	/** A thing's top no hero walks on: more than SmallTopRise over the land, with lower ground on two opposite sides SmallTopReach away (a cart, a table, a crate, a wall's top). SmallTopAt is the geometry; IsSmallTop is false with bBeforeE7 (piece E7). */
	bool SmallTopAt(const FVector& Ground, FString* OutThing = nullptr) const;
	bool IsSmallTop(const FVector& Ground, FString* OutThing = nullptr) const;
	/** Where a body may come into the world or be put when stuck: ground a hero can stand on, not inside a building, not on a small top (piece E7). */
	bool IsPlaceForBody(const FVector& Point, FVector* OutGround = nullptr) const;
	/** A far body's step to within 150 cm of his seat's stand is spared the sweep only when it began inside those 150 cm (piece E7; before: any step that ended there). */
	bool SeatFrontSpares(const FBSAIPlayer& P, const FVector& Before) const;
	/** The loading screen covers the world: the reactions to the player wait (piece E7). */
	bool ReactionsWait() const;
	/** A road point of the routes out of the radius nobody comes or goes in round the player, the nearest to Near where a body can stand. */
	bool FindOutOfSight(const FVector& Near, FVector& OutPoint) const;
	/** One who leaves walks to such a point first. False: no such point, or no way to it. While the thinking is spread his
	 *  way may be searched over frames: then he stands and it is true, and TrialIfWaits (3 or 4) decides it in EndTrial
	 *  when the way is known (the judge's third read: no search at once near the player). */
	bool WalkOutOfSight(FBSAIPlayer& P, uint8 TrialIfWaits);
	/** BeginLogout's end for one who does not walk out of sight: out through the gate near it, or seated until he fades. */
	void LeaveByGateOrSeat(FBSAIPlayer& P, bool bMayWalk = true);
	/** A body made or removed near the camera is counted and said (a test's line). */
	void NoteBodyChange(const FBSAIPlayer& P, bool bCame);
	bool GroundFits(const struct FHitResult& Hit) const;
	bool WayIsOpen(const FVector& From, const FVector& To, bool bLeaving, FVector& OutLastFree, FString* OutThing = nullptr) const;
	/** A search for a way cell by cell (FindCellWay), held between frames while the thinking is spread (fx-next-10dec):
	 *  its ends and key, the cells looked at and still open, and, once the search is over, the straight stretches made of
	 *  its cells (At: the point kept last). */
	struct FCellWaySearch
	{
		struct FNode
		{
			FIntPoint Cell;
			double Z;
			float Cost;
			int32 Parent;
			bool bClosed;
		};
		uint64 Key = 0;
		uint32 GoalKey = 0;
		FVector Start = FVector::ZeroVector;
		FVector Goal = FVector::ZeroVector;
		FIntPoint StartCell = FIntPoint::ZeroValue;
		double Cell = 50.0;
		double Step = 45.0;
		int32 MaxCells = 0;
		TArray<FNode> Nodes;
		TMap<FIntPoint, int32> Seen;
		TArray<TPair<float, int32>> Open;
		float StartLeft = 0.f;
		float BestLeft = 0.f;
		int32 Best = 0;
		int32 Reached = INDEX_NONE;
		int32 Looked = 0;
		bool bSearched = false;
		int32 Result = 0;
		TArray<FVector> Cells;
		int32 At = 0;
		/** The straight stretches' probes from Cells[At]: the next jump to try, and the furthest cell found open so far. */
		int32 Jump = 0;
		int32 JumpNext = 0;
		TArray<FVector> Way;
		/** Its time, all its slices together. */
		double Ms = 0.0;
		/** Only the cells: it ends when the cell search ends, with its Result and Looked (a way with fewer than two cells: Result 0, as
		 *  a whole search gives), and makes no straight stretches and keeps nothing in CellWays or UnreachedGoals (IsShutIn, CanStart). */
		bool bCellsOnly = false;
		/** The goal counts as reached from a cell only with an open straight step from that cell to it (StraightStepOpen); else the
		 *  search goes on (the flood's looks, StepCanStart: a thin fence between a cell near the goal and the goal; the judge's ninth read). */
		bool bClearLastStep = false;
	};
	/** FindCellWay in its parts. Ends: the ground at both ends and the key; false if no search is needed (no ground at an
	 *  end: OutResult 0; found before: its result and way). Begin: the search from Start. Step: on until it ends (true;
	 *  its result is kept in CellWays) or the clock reaches Until (FPlatformTime::Seconds; 0: no limit). */
	bool CellWayEnds(const FVector& From, const FVector& To, FCellWaySearch& Search, int32& OutResult, TArray<FVector>& OutWay, double Cell = 0.0, double Step = 0.0) const;
	void CellWayBegin(FCellWaySearch& Search, int32 MaxCells) const;
	bool CellWayStep(FCellWaySearch& Search, double Until) const;
	int32 FindCellWay(const FVector& From, const FVector& To, int32 MaxCells, TArray<FVector>& OutWay) const;
	/** OpenWays' search: at once (FindCellWay), or, while the thinking is spread, within what is left of this frame's
	 *  time for searches. CellWayWaits: it goes on in later frames (WayAskedKey names it). */
	int32 AskCellWay(const FVector& From, const FVector& To, int32 MaxCells, TArray<FVector>& OutWay);
	static constexpr int32 CellWayWaits = -1;
	/** Each frame, before the thinking: the searches that go on from earlier frames, oldest first, in the frame's time
	 *  for them; the ones who waited for a search that has ended set off. */
	void PumpWaySearches();
	bool IsWaySearched(uint64 Key) const;
	/** The ways' searches over frames since the start, for the lines (BSAIStats, BSAIFrames, the server's). */
	FString WaySearchSummary() const;
	/** Bends the path round whatever stands in it; a leg off the roads with no way round ends before the wall (his point moves there). False if nothing of the path is left. */
	bool OpenWays(FBSAIPlayer& P);
	/** A follower's way asked for and still searched over frames: true while it is (he stands). Once it has ended he takes
	 *  it from where he asked it (the ways round things found now), and asks again RepathGap later; if that way waits for
	 *  another search, he stands on. */
	bool FollowWayWaits(FBSAIPlayer& P, double RepathGap);
	/** He goes by no asked way any more (near his leader, or another move): the ask is forgotten. */
	void ForgetFollowWay(FBSAIPlayer& P);
	/** A point inside a building moves before its wall, on the side of Anchor. True if it moved. */
	bool KeepInTheOpen(FVector& InOutPoint, const FVector& Anchor) const;
	void OpenSpots();
	/** Once, when the spots are looked at: the routes' end at a place moves off a thing nobody can step down from (bWaysEndInTheOpen). */
	void EndWaysInTheOpen();
	/** The place's own link to the routes, where its end stands on a thing higher than a step, outside any building, and no step leads on from there towards Other: true. */
	bool WayEndsOnThing(int32 PlaceIndex, FVector& OutGround, FVector& OutOther, bool* OutNoGround = nullptr) const;
	/** True where a search from From towards To has no cell left to look at after a few: nobody who stands there can walk away (on a hearth, inside a wall). Nothing of it is kept. */
	bool IsShutIn(const FVector& From, const FVector& To, int32* OutLooked = nullptr, int32 MaxCells = 200, int32* OutResult = nullptr) const;
	/** A point to stand at in a place whose end moved off a thing (the forge's hearth, a well): true only where a search cell by cell
	 *  towards the open end does not run out of cells before its budget: StartCells where a straight open way leads to the open end or
	 *  to the road's end of the link and back, PocketCells elsewhere. Anywhere else: true, as before, with no look. KnownGround: the
	 *  ground IsClearStand already gave for Point (its look is not made again); without it Point must be a clear stand. */
	bool StandIsOpen(int32 PlaceIndex, const FVector& Point, const FVector* KnownGround = nullptr) const;
	/** A search cell by cell from From towards To that runs out of cells before Cells without reaching To (also when it came nearer). */
	bool RunsOut(const FVector& From, const FVector& To, int32 Cells) const;
	/** A search cell by cell from From towards To reaches it or looks at Cells cells: it can start (no ground at an end: it cannot). */
	bool CanStart(const FVector& From, const FVector& To, int32 Cells) const;
	/** CanStart over frames: begun when bLooking is false (From, To, Cells), then on until Until (at least one cell a call). 1 it can
	 *  start, 0 it cannot, -1 not yet (bLooking stays true; call again). Ends a cell apart count as one only with an open straight step
	 *  between them (StraightStepOpen). */
	int32 StepCanStart(FCellWaySearch& Search, bool& bLooking, const FVector& From, const FVector& To, int32 Cells, double Cell, double Step, double Until) const;
	/** One step of the way search, from Pos (a cell's ground) to the cell Next: ground there within a step up or down, not too steep,
	 *  nothing at a knee, a hip or a chest between, room for the body, not at a marked cliff's edge. Its ground in OutNextPos. */
	bool StepIsOpen(const UWorld* World, const FVector& Pos, const FIntPoint& Next, double Cell, double Step, const FCollisionObjectQueryParams& Solid,
		const FCollisionQueryParams& Params, FVector& OutNextPos, FString* OutWhy = nullptr) const;
	/** The ground a step from a height FromZ finds at a cell's middle: within a step of it, not inside a thing, not too steep (StepIsOpen's first look). */
	bool GroundAtCell(const UWorld* World, const FIntPoint& Next, double Cell, double FromZ, double Step, const FCollisionObjectQueryParams& Solid,
		const FCollisionQueryParams& Params, FVector& OutGround, FString* OutWhy = nullptr) const;
	/** From one point of ground to another, as the way search looks at a step: no wall at 60, 140 or 100 cm either way, room for the body at the chest. */
	bool StraightStepOpen(const UWorld* World, const FVector& From, const FVector& To, const FCollisionObjectQueryParams& Solid, const FCollisionQueryParams& Params,
		FString* OutWhy = nullptr) const;
	/** One place's search of the flood of the open cells (below). */
	struct FPlaceFlood;
	void ResetFloods();
	/** A place's turn comes: its grid, and the cells it begins with; or one look along its ways for where it begins. The phase it goes on
	 *  with: 0 the same (another piece of laying out), 1 searching, 2 finishing (it says nothing: Silent says why). */
	int32 LayOutFlood(FPlaceFlood& Flood, const UWorld* World, const FCollisionObjectQueryParams& Solid, const FCollisionQueryParams& Params, double Until);
	/** One cell of a place's search: each side from which a body steps onto it, as the way search takes that step. */
	void FloodCell(FPlaceFlood& Flood, const UWorld* World, const FCollisionObjectQueryParams& Solid, const FCollisionQueryParams& Params);
	/** One piece of a place's finishing (whether a way leads on, its search going on until Until; then one of its spots); true when it is done. */
	bool FinishFlood(FPlaceFlood& Flood, double Until);
	/** Where a place's flood begins when its end gives none: the first open ground along its link (or its ways) from the end, one look a
	 *  piece (its search going on until Until, and on in the next piece). 1 found (Begin), 0 not yet, -1 none within reach (Silent says why). */
	int32 StepLinkStart(FPlaceFlood& Flood, double Until) const;
	/** A spot of a place whose flood did not reach it: given out at the nearest reached cell within FloodSpotMove of it, at the same
	 *  place, or not given out. Said in Said; false while it is held (it waits for its user to leave it). */
	bool SettleSpot(FPlaceFlood& Flood, int32 SpotIndex, FString& Said);
	/** The spots that waited for their users, settled once free and their flood done, until the frame's share (Until) is spent; Pieces
	 *  counts what was done in the frame (its first piece is the frame's one piece past the clock, shared with StepFloods). */
	void SettleWaitingSpots(double Until, int32& Pieces);
	/** A held spot moves to To (a way cut short: where its holder can get; a trial putting it back): where its place has a flood it is
	 *  looked at when free, and the room its flood kept for it is given back. */
	void MoveHeldSpot(int32 SpotIndex, const FVector& To);
	/** Where a body goes when nothing in the place fits: the place's end, or where its flood began along its link when that counts. */
	FVector OpenEndOf(int32 PlaceIndex) const;
	/** The word of a place's search on a point's ground, done or not: 1 its cell reached at that height and a straight step from it to the cell's middle,
	 *  0 not, -1 beyond its circle. */
	int32 FloodWord(const FPlaceFlood& Flood, const FVector& Ground) const;
	/** The point lies within the circle of a place's search whose word counts (FloodRules). */
	bool FloodCovers(int32 PlaceIndex, const FVector& Point) const;
	/** The floods begin (once the routes' ends are in the open): one for each open place with an end. */
	void BeginFloods();
	/** The flood of the open cells is done at the place and a step led out of its end: its word on a point to stand at counts there. */
	bool FloodRules(int32 PlaceIndex) const;
	/** The flood's word on a point's ground: 1 reached from the place's end at that height, 0 not, -1 it says nothing (FloodRules is false, or the
	 *  point lies beyond its circle). */
	int32 FloodSays(int32 PlaceIndex, const FVector& Ground) const;
	/** The floods go on for Budget ms at the most (a frame's share); each says itself when done, and all of them once. */
	void StepFloods(double BudgetMs);
	/** The test word BSAIFloodLog: how far the floods are, and each place's cells. */
	/** The road's end of a place's own link (where a way out of the place joins the routes); the place's node if it has no single link. */
	FVector RoadEndOf(int32 PlaceIndex) const;
	/** StandIsOpen's search where no straight line is open (a pocket runs out of cells before it), and the tests' and the marks' own
	 *  deep search for a way out. */
	static constexpr int32 PocketCells = 32;
	/** StandIsOpen's search where a straight line is open: it only has to start (its first cell is not in a barrel or a rack). */
	static constexpr int32 StartCells = 4;
	static constexpr int32 WayOutCells = 2000;
	/** A follower's place beside his leader with a wall between the two: he keeps behind the leader instead. */
	void KeepSlotOpen(FVector& InOutSlot, const FVector& LeaderPos) const;

	// --- BSAIPlayerCrowd.cpp: the crowd as different people
	/** Every roster entry's body, look and height, from the game's body rows as they are now. */
	void ReadLooks();
	/** The player's body and look, read when his mesh or his gear changes; twins of his who are online then leave quietly and others come. */
	void ReadPlayerLook();
	/** Of Candidates, the one who adds most to the crowd's spread (never the player's body where another is to be had); taken out of the list and counted. -1 if the list is empty. */
	int32 TakeVaried(TArray<int32>& Candidates, FBSAICrowdTally& Tally);
	void CountInTally(const FBSAIPlayer& P, FBSAICrowdTally& Tally) const;
	float VariedScore(const FBSAIPlayer& P, const FBSAICrowdTally& Tally) const;
	/** The point he stands at or is on his way to. */
	FVector StandPointOf(const FBSAIPlayer& P) const;
	/** How near the nearest other of his look (and, less strictly, of his body) stands or will stand to this point; false if none within reach of the settings' radii. */
	bool TwinNear(const FBSAIPlayer& P, const FVector& Point, bool bBodyToo = true) const;
	/** A free spot of this kind at the place with no twin near; where the place has none, one of a place near by; else the one furthest from his twin. -1 if no spot of the kind is free. */
	int32 FindVariedSpot(const FBSAIPlayer& P, int32& InOutPlace, FName Kind);
	/** On arriving at a point of a place: one of his look stands within the twin radius there (however either came): he goes to another point clear of him. */
	bool MoveFromTwin(FBSAIPlayer& P);
	/** Two of one look who stand within the twin radius of each other at a named place (the crowd check's places): one goes elsewhere. */
	void SendTwinsApart();
	/** "trader sell at rail": the kind, the design's word and the spot's kind, for the lines of the checks. */
	FString DoingText(const FBSAIPlayer& P) const;
	/** True if somebody of this look is already of the circle or the party. */
	bool LookAmong(const FBSAIPlayer& P, const TArray<int32>& Ids) const;
	/** Where he turns once he stands: to someone who stands near (and that one to him), to what his spot looks at, out over the square from a landmark's foot. */
	void ChooseFacing(FBSAIPlayer& P);
	/** One who stands alone with his back to the player turns to a profile or a face (called when he looks about). True if he turned. */
	bool TurnFromBack(FBSAIPlayer& P);
	/** One who speaks aloud turns to the nearest who stands by, and that one's head to him. */
	void FaceListener(FBSAIPlayer& P);
	/** A body just made: his height, his tint and colours as primitive data (what he wears over it is the gear's +CrowdWear= rows). */
	void DressBody(FBSAIPlayer& P, ABSHeroCharacter* Hero);

	/** The level's stalls become points to browse at, before their counters (once the routes are built). */
	void ReadStalls();
	/** He goes to stand before a stall of his place (not the one he just left). False if the place has none free. */
	bool BrowseStall(FBSAIPlayer& P, int32 NotSpot);
	/** True inside a place where riders go at a walk. */
	bool InRiderWalkPlace(const FVector& Pos, float Inside = 0.f) const;
	int32 WaysInBasinUnseen = 0;
	void WatchWays();
	TArray<int32> RiderWalkPlaceIds;
	int32 StallsFound = 0;
	bool bWaysWatch = false;
	double NextWaysWatch = 0.0;
	int32 WaysLooks = 0;
	int32 WaysBasinLooks = 0;
	int32 WaysRiderLooks = 0;
	/** Looks at a body getting on or off its mount there (moving, not yet or no longer in the saddle): not riders. */
	int32 WaysMountingLooks = 0;
	float WaysFastestRider = 0.f;
	int32 WaysFastRiderLooks = 0;
	TMap<FString, int32> WaysInBasin;
	TSet<FString> WaysRidersSeen;
	TSet<FString> WaysFastRiders;
	int32 StallVisits = 0;

	// --- BSAIPlayerTown.cpp: the towns' public places
	TArray<FBSAITownRow> TownRows;
	double NextTown = 0.0;
	/** Steps begun at a public place since the start, by what (EBSAITownDo). */
	int32 TownStepsBegun[EBSAITownDo::Count] = {};
	int32 TownReleased = 0;
	/** Since the start: asked from beyond a minute's ride who gave way to one nearer; asked who were let go over a place's most. */
	int32 TownGaveWay = 0;
	int32 TownLetGo = 0;
	/** The routes' places of the settings' rows (once the routes are built). */
	void ReadTownRows();
	void CountTown(int32 RowIndex, FBSAITownCount& Out, int32 NotId = INDEX_NONE) const;
	/** Each public place that has fewer than its least asks the best who is free (bAtOnce: the first fill, everyone straight to where he is to be). */
	void UpdateTown(bool bAtOnce);
	/** Who comes best: the nearest who is free, a hero of a town kind first; a party's leader for the party's point. */
	int32 FindTownComer(int32 RowIndex, bool bPartyLeader) const;
	/** The one asked to this place who is furthest beyond a minute's ride of it goes back to his day; false if none is. */
	bool ReleaseFarAsked(int32 RowIndex);
	/** A point at a far side of a public place to cross to: before a building, never in it; a public place's own middle for one of the rows (the inn's front). */
	FVector TownFarPoint(int32 RowIndex, int32 PlaceIndex);
	void AskToTown(FBSAIPlayer& P, int32 RowIndex, bool bAtOnce);
	/** His next step at the public place he was asked to (instead of his routine's); false: his while there is over. */
	bool BeginTownStep(FBSAIPlayer& P);
	void TownTravel(FBSAIPlayer& P, int32 PlaceIndex, const FVector& To, float Yaw, EBSAIActivity Activity, float Seconds, bool bMayRide);
	bool IsTownKind(const FBSAIPlayer& P) const;

	TArray<FString> BodyNames;
	TArray<TPair<int32, FName>> LookKeys;
	int32 PlayerBodyId = INDEX_NONE;
	int32 PlayerLookId = INDEX_NONE;
	TWeakObjectPtr<UObject> PlayerMeshSeen;
	FName PlayerGearSeen;
	double NextPlayerLook = 0.0;
	double CrowdBegan = 0.0;
	/** Counts since the start (BSAICrowd prints them). */
	int32 CrowdSpotsMoved = 0;
	int32 CrowdTwinMoves = 0;
	int32 CrowdSpotsOtherPlace = 0;
	int32 CrowdSpotsNoChoice = 0;
	int32 CrowdTwinsSentHome = 0;
	/** Since the start: one of two of one look who stood near each other at a named place sent elsewhere (SendTwinsApart). */
	int32 CrowdTwinsSentApart = 0;
	int32 CrowdFacePairs = 0;
	int32 CrowdFaceTurns = 0;
	int32 CrowdTalkTurns = 0;
	int32 CrowdDressed = 0;

	// --- BSAIPlayerSocial.cpp: chat and the player
	void UpdateChat();
	void UpdateReactions();
	bool Speak(FBSAIPlayer& P, FName Situation, EBSChatChannel Channel, const FString& Target = FString());
	void SpeakLater(FBSAIPlayer& P, FName Situation, EBSChatChannel Channel, float Delay);
	void Emote(FBSAIPlayer& P, FName EmoteName, bool bAtPlayer);
	bool InEarshot(const FBSAIPlayer& P) const;
	FBSLineContext MakeContext(const FBSAIPlayer& P, bool bGuildMateForName) const;
	void SayFromStep(FBSAIPlayer& P);
	bool StartConversation(EBSChatChannel Channel, const TArray<int32>* Among);
	void SpeakWords(FBSAIPlayer& P, const FString& Words, EBSChatChannel Channel, float Delay);
	void DeriveZoneTopics();
	float ReactionChance(const TCHAR* Id, float Default) const;
	float ReactionCooldown(const TCHAR* Id, float Default) const;
	void Announce(const FBSAIPlayer& P, bool bLogin);
	FString PlaceNameOf(const FBSAIPlayer& P) const;
	int32 PickZoneSpeaker();
	void LookAtPlayer(FBSAIPlayer& P, float Seconds);

	/**
	 * The stable's meshes and animation classes, loaded when the crowd starts and held here. The mount component
	 * loads them on the first ride; with a crowd that first ride would stop the game for a moment in the middle of play.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> KeptAssets;

	const UBSAIPlayerSettings* Settings = nullptr;
	bool bRunning = false;
	bool bDebugDraw = false;
	bool bAutoStartChecked = false;
	/** True while FastForward runs: nobody speaks into the chat then. */
	bool bFastForwarding = false;
	bool bZoneGraph = false;
	EBSAISimLevel ForcedLevel = EBSAISimLevel::Offline;

	/** The subsystem's own clock: every timer runs on it, so a test can fast-forward. */
	double Now = 0.0;
	FRandomStream Random;

	// The level's seats as the quests' table has them, the things they are spots of as discs nobody stands on, and which seats a place has.
	TArray<FBSAISeat> LevelSeats;
	TArray<FBSAISeatDisc> SeatDiscs;
	TMap<int32, TArray<int32>> PlaceSeats;
	int32 SeatRowsRead = INDEX_NONE;
	int32 SeatRowsKnown = INDEX_NONE;
	double NextSeatsRead = 0.0;
	double NextSeatsWatch = 0.0;
	/** The seat the player is on or walking to, read once a frame. */
	FName PlayerSeat;

	/** The ground watch of a test (BSAIGroundWatch): who stood where no walkable way leads, by name. */
	struct FGroundFault
	{
		FString Name;
		FString On;
		FString Place;
		FString How;
		FVector At = FVector::ZeroVector;
		float Over = 0.f;
		int32 Looks = 0;
		bool bInside = false;
	};
	/** Ways and points kept out of buildings, since the start. */
	bool bSpotsOpened = false;
	double NextSpotsLook = 0.0;
	/** Looks at which the spots waited for the level's people to be in (a gate's spots keep clear of them): ten at the most. */
	int32 SpotsWaits = 0;
	/** What was found for a road's own stretch, looked at once for everybody: the points round a thing in it (none: straight on). */
	mutable TMap<uint64, TArray<FVector>> RoadWays;
	mutable int32 RoadsKept = 0;
	/** Where each of them began and ended, for a test (BSAIExpectNoRoadKept). */
	mutable TArray<TPair<FVector, FVector>> RoadsKeptAt;
	/** The places whose end moved off a thing (EndWaysInTheOpen): the points to stand at there keep out of the pockets beside it. */
	TSet<int32> EndsMovedAt;
	/** The AI players BSAIRideThrough sent last, for BSAIExpectRiders. */
	TArray<int32> LastRiders;
	/** The flood of the open cells round one open place (bFloodPlaces): from its end, every cell a body walks to by the way
	 *  search's own steps, within its draw circle and FloodMargin. A grid of cells (the way search's own, GroundCell wide). */
	struct FPlaceFlood
	{
		int32 Place = INDEX_NONE;
		/** 0 waiting its turn, 1 laid out and searching, 2 finishing (its spots looked at, its line written), 3 done. */
		uint8 Phase = 0;
		/** The cell's side (GroundCell), the step and the margin round its circle, taken when the floods begin (BeginFloods): the flood's
		 *  settings are read once a reading of the routes (see FloodRuleOn). */
		double Cell = 50.0;
		double Step = 0.0;
		double Margin = 0.0;
		/** A search over frames that can start or not (StepCanStart): along its ways from a point found (LookFrom, towards the road's end
		 *  LookTo), or in finishing from where it begins towards its way out (the road's end of its link, or where it crossed its rim). */
		FCellWaySearch Look;
		bool bLooking = false;
		FVector LookFrom = FVector::ZeroVector;
		FVector LookTo = FVector::ZeroVector;
		/** The end's ground. */
		FVector End = FVector::ZeroVector;
		/** Where it begins, which every first cell steps to in a straight line: the end's ground, or (Start 1) the first open ground along
		 *  the place's link, when the end gives no cell to begin with or no way leads on from its cells. */
		FVector Begin = FVector::ZeroVector;
		uint8 Start = 0;
		/** Why it did not begin at the end, when it begins along the link. */
		FString EndSaid;
		/** The look along its ways (StepLinkStart): the next sample (the k-th cell's side along each way in turn), the ways looked along to
		 *  the end of their reach, the points looked at, what each way said, and whether where it begins is found. */
		int32 LinkAt = 0;
		uint32 LinkDone = 0;
		int32 LinkLooked = 0;
		FString LinkSaid;
		bool bBeginFound = false;
		/** The grid's first cell and its cells a side (cells of the way search: a point's cell is its x and y over Cell, rounded). */
		FIntPoint Min = FIntPoint::ZeroValue;
		int32 Size = 0;
		/** The circle it covers, about the place's middle, in cells (squared). */
		FIntPoint Middle = FIntPoint::ZeroValue;
		int64 Reach2 = 0;
		double CentreZ = 0.0;
		/** For each cell: the ground's height over CentreZ in cm where the flood reached it, else Unreached. */
		TArray<int32> Z;
		TArray<int32> Queue;
		int32 Head = 0;
		int32 Reached = 0;
		/** The cells it began with: those by the end that the way search counts as the end reached. */
		int32 Seeds = 0;
		int32 InCircle = 0;
		double Ms = 0.0;
		/** A reached cell lies on the rim of its circle: a way leads on beyond it. */
		bool bRim = false;
		/** Where a body first stepped out over the rim (the ground beyond it): its way out, where the place has no single link. */
		FVector RimOut = FVector::ZeroVector;
		/** It reached the rim or the road's end of its link, and a search walked forwards from where it begins towards its way out (that
		 *  road's end; with several links the first of their road's ends with ground; with none, RimOut) does not run out of cells before
		 *  WayOutCells: only then does its word count (FloodRules). */
		bool bOpen = false;
		/** In finishing: the next of the place's spots to look at (each said reached, held or not reached), then the next of those not
		 *  reached to settle (SettleSpot). */
		int32 FinishAt = 0;
		int32 SettleAt = 0;
		TArray<int32> NotReached;
		/** Where spots stand that bodies go to, by spot: reached ones, held ones on reached ground, those given out nearer (each new one
		 *  keeps 130 cm from the others). */
		TMap<int32, FVector> Reserved;
		int32 SpotsOff = 0;
		int32 Held = 0;
		int32 ClosedBefore = 0;
		FString SpotsSaid;
		/** Why it says nothing, when it does not (no ground at the end, no cell beside it to begin with, no way on from it). */
		FString Silent;
		/** The steps refused onto its first cells, side by side: said when it reaches no further. */
		FString FirstRefused;
		bool IsDone() const { return Phase == 3; }
		/** The point lies in its circle, by its x and y (its grid laid out). */
		bool Covers(const FVector& Point) const
		{
			const int64 DX = FMath::RoundToInt64(Point.X / Cell) - Middle.X;
			const int64 DY = FMath::RoundToInt64(Point.Y / Cell) - Middle.Y;
			return Z.Num() > 0 && DX * DX + DY * DY <= Reach2;
		}
		static constexpr int32 Unreached = MIN_int32;
	};
	TArray<FPlaceFlood> Floods;
	/** Each place's flood in Floods, INDEX_NONE where it has none. */
	TArray<int32> FloodOfPlace;
	int32 FloodAt = 0;
	bool bFloodsBegun = false;
	bool bFloodsDone = false;
	double FloodsBegan = 0.0;
	double FloodsMs = 0.0;
	double FloodsWorstMs = 0.0;
	/** The longest single piece, and what it was (a frame's worst can also be the machine's: this tells the two apart). */
	double FloodsWorstPieceMs = 0.0;
	FString FloodsWorstPiece;
	int32 FloodsFrames = 0;
	int32 FloodsCells = 0;
	/** The spots no flood reached that were held when their flood was done (SettleSpot waits for their users), and their floods. */
	TArray<int32> SpotsWaiting;
	TArray<int32> SpotsWaitingFlood;
	/** Where the look over them goes on in the next frame (from the end down, going round). */
	int32 SpotsWaitingAt = -1;
	/** The flood's rule and how far a spot it did not reach may move (bStandsOnFlood, FloodSpotMove up to 10 m), read once a reading of the
	 *  routes with the rest of its settings (BeginFloods; the judge's eighth read). A change by hand while the game runs takes effect at the
	 *  next reading (a test's BSAISpawn, or a new start), which builds the graph, its spots and the floods anew. */
	bool FloodRuleOn = false;
	double FloodSpotMoveTaken = 0.0;
	/** The floods' share of a frame (FloodMsPerTick), taken with the others once a reading (the judge's ninth read). */
	double FloodMsTaken = 2.0;
	/** What the floods did with the spots they did not reach: given out nearer (moved), not given out (shut). */
	int32 SpotsMoved = 0;
	int32 SpotsShut = 0;
	/** The longest frame's share of settling waiting spots, in ms (FloodMsPerTick is its aim too). */
	double SpotsSettleWorstMs = 0.0;
	/** A way found cell by cell between two ends, kept (the level does not change): its points, and whether it reaches the end (1) or ends as near as a hero can get (2). */
	struct FCellWay
	{
		TArray<FVector> Points;
		int32 Result = 0;
	};
	mutable TMap<uint64, FCellWay> CellWays;
	mutable int32 CellWaysSearched = 0;
	mutable int32 CellWaysFailed = 0;
	mutable double CellWayMs = 0.0;
	mutable double CellWayWorstMs = 0.0;
	/** The searches that go on over frames (fx-next-10dec), oldest first, with the crowd's clock when each was asked for. */
	struct FWaySearchJob
	{
		FCellWaySearch Search;
		double AskedAt = 0.0;
		/** Not begun yet: an earlier search for a goal near its own goes on, and whether that one reaches decides how many
		 *  cells this one may look at (UnreachedGoals), as it would had they been made at once one after the other. */
		bool bBegun = true;
		int32 AskedCells = 0;
	};
	mutable TArray<FWaySearchJob> WaySearchJobs;
	/** A search made at once (FindCellWay) first ends the queued searches for its own two ends and for a goal near its
	 *  own, oldest first: the order of the asks is kept (fx-next-10dec, the judge's first read). */
	void FinishQueuedFor(uint64 Key, uint32 GoalKey) const;
	/** Every queued search to its end at once (the spread was turned off). */
	void FinishAllQueued();
	/** Inside CellWayStep: the looks along ways there are the search's own time, not counted against the frame twice. */
	mutable bool bInCellStep = false;
	/** True during the crowd's tick while the thinking is spread: a search may then go on in later frames. */
	bool bWaySearchesSpread = false;
	/** BSAISpreadWays: 1 on, 0 off, -1 as the settings say. */
	int32 SpreadWaysWord = -1;
	/** What is left of this frame's time for searches (ms), and the search the last AskCellWay that waits named. */
	mutable double WaySearchLeftMs = 0.0;
	uint64 WayAskedKey = 0;
	/** OpenWays found that its way waits for a search (it returned false and changed nothing). */
	bool bWayWaitAsked = false;
	/** Since the start: searches that went on over frames; waits (one who waited twice counts twice); the longest wait
	 *  (s); the most waiting at once; the longest slice of a search spread over frames (ms); the searches made at once
	 *  (all of them while the spread is off) and the longest; the choices that waited for their way, and how many of
	 *  them were kept. */
	int32 WaySearchesSpread = 0;
	int32 WayWaits = 0;
	double WayWaitWorst = 0.0;
	/** A follower's longest wait for his asked way, ended (the judge's third read: the report left them out). */
	double FollowWaitWorst = 0.0;
	int32 WayWaitMost = 0;
	mutable double WaySliceWorstMs = 0.0;
	mutable int32 WaysAtOnce = 0;
	mutable double WayAtOnceWorstMs = 0.0;
	int32 TrialsWaited = 0;
	int32 TrialsKept = 0;
	/** Choices that waited and were let go before their way was known (a logout, a new way, his doing changed). */
	int32 TrialsDropped = 0;
	/** Searches that had gone on over frames and were ended at once, to their end: before a search made at once, or when
	 *  the spread was turned off; and the longest such end (ms). */
	mutable int32 WaysEndedAtOnce = 0;
	mutable double WayEndedAtOnceWorstMs = 0.0;
	/** This tick: how many who waited were set off once the frame's time was spent. One a tick at most, the sure wake, and
	 *  only the oldest ready waiter's; the others set off in a later tick (the judge's second, third and fourth reads). */
	int32 SureWakesThisTick = 0;
	bool MayWakeWaiter(const FBSAIPlayer& P) const;
	/** Counts a wake: one made once the frame's time is spent is the tick's sure wake. Call before SetOffAfterWait. */
	void CountWake();
	/** Of those whose search has ended and who wait to set off, the one who has waited longest: the tick's one sure
	 *  wake is his (the judge's third read). */
	int32 OldestReadyWaiter = INDEX_NONE;
	void FindOldestReadyWaiter();
	/** PumpWaySearches' loop: the queued searches go on, oldest first, while the frame's time lasts, or the queue's own
	 *  slice (ms; it counts only what the queue spends); all they spend comes off the frame's time; their waiters set off
	 *  as MayWakeWaiter says. */
	void PumpQueue(double SliceMs);
	/** A choice that waited ended with no spot of his at the end of the way this wake set him on: he stops where he stands
	 *  and turns from it, to his doing's next step (the judge's fourth read). */
	void TurnFromRejectedWay(FBSAIPlayer& P);
	/** Whom a follower follows: -2 the player, a party leader's index, or INDEX_NONE. */
	int32 LeaderIdOf(const FBSAIPlayer& P) const;
	/** Ends one queued search at once, to its end (counted in WaysEndedAtOnce). */
	void EndQueuedJobAtOnce(FWaySearchJob& Job) const;
	/** This tick's thinking: its time in searches cell by cell and the cells they looked at; its time in WayIsOpen and how
	 *  often (the long thinking step's line says them). */
	mutable double TickCellMs = 0.0;
	mutable int32 TickCells = 0;
	mutable double TickWayOpenMs = 0.0;
	mutable int32 TickWayOpens = 0;
	mutable int64 WayRoomsEmpty = 0;   // (rooms over four pieces with nothing but the land in them, since the start)
	mutable bool bNoRoomLook = false;   // (BSAICompareLooks: without the one look for four pieces)
	/** Thinking steps over 50 ms since the start (the lines say at most 20 of them); the crowd's ticks over 20 ms, and the
	 *  lines said of them (at most 40). */
	int32 LongThinkSteps = 0;
	int32 LongTicks = 0;
	int32 LongTickLines = 0;
	/** BSAIFrames: each frame's time and the crowd's own tick, until FramesUntil (FPlatformTime::Seconds). */
	double FramesUntil = 0.0;
	double FramesBegan = 0.0;
	int32 FramesLongAtStart = 0;
	TArray<float> FramesMs;
	TArray<float> FramesCrowdMs;
	/** The world's ticks watched (fx-next-10dec): a world tick over 33.3 ms is said by its parts: before the actors' ticks,
	 *  the actors' and subsystems' ticks with the crowd's own, after them, and the garbage collected in it. On a dedicated
	 *  server with the crowd, always; in single player while BSAIFrames measures. */
	void WatchWorldTicks(bool bOn);
	void OnWatchTickStart(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds);
	void OnWatchPreActors(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds);
	void OnWatchPostActors(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds);
	void OnWatchTickEnd(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds);
	void OnWatchGcStart();
	void OnWatchGcEnd();
	void ResetWorldTickWatch();
	FString WorldTickSummary() const;
	FDelegateHandle WatchHandles[6];
	bool bWatchingTicks = false;
	bool bInWorldTick = false;
	double WatchBegan = 0.0;
	double WatchPreActors = 0.0;
	double WatchPostActors = 0.0;
	double WatchGcBegan = 0.0;
	double WatchTickGcMs = 0.0;
	double WatchTickCrowdMs = 0.0;
	int32 WatchTickBodies = 0;
	/** In which of the tick's parts the crowd's tick fell (0 before the actors, 1 among them, 2 after them); the garbage
	 *  collected in each part, and the part of it inside the crowd's own tick (taken out of the crowd's share). */
	int32 WatchCrowdPart = -1;
	int32 WatchGcStartPart = -1;
	double WatchGcByPart[3] = { 0.0, 0.0, 0.0 };
	double WatchGcInCrowdMs = 0.0;
	bool bInCrowdTick = false;
	double WatchCrowdBegan = 0.0;
	int32 WatchTicks = 0;
	int32 WatchLong = 0;
	int32 WatchLongLines = 0;
	double WatchWorstMs = 0.0;
	/** Of the long world ticks, how many had each part as their largest: the crowd, garbage, the other actors and
	 *  subsystems, before the actors, after the actors. */
	int32 WatchLargest[5] = { 0, 0, 0, 0, 0 };
	int32 WatchGcs = 0;
	int32 WatchGcsOutside = 0;
	double WatchGcWorstMs = 0.0;
	/** On a server with the crowd: the game thread's own work from one world tick's start to the next, by the processor's
	 *  count of its cycles. A tick that is long only because other programs had the processor has little of it. */
	uint64 WatchBeganCycles = 0;
	double WatchWorkWorstMs = 0.0;
	int32 WatchWorkLong = 0;
	int32 WatchWorkMeasured = 0;
	/** Points a search did not reach (by 1 m): the next search for one of them is a short one. */
	mutable TSet<uint32> UnreachedGoals;
	mutable int32 SpotsBroughtNear = 0;
	mutable int32 TopSearches = 0;
	mutable double TopSearchTotalMs = 0.0;
	mutable double TopSearchWorstMs = 0.0;
	mutable TMap<uint64, bool> RoadPointInside;
	mutable int32 WaysBent = 0;
	mutable int32 WaysCut = 0;
	mutable int32 PointsMoved = 0;
	mutable int32 WaysAsked = 0;
	/** IsInBuilding's answers by the metre (the level's collision does not change): the roof's thing, or none (the reviewer's read of E5, finding 7). */
	mutable TMap<uint64, TPair<FName, bool>> InBuildingKnown;
	mutable int32 InBuildingAsked = 0;
	mutable int32 InBuildingReused = 0;
	/** Far bodies' steps that met a thing, ways asked again for it, ways given up; seat-goers with no way to the seat; points that failed after their last shift. */
	int32 StepsBlocked = 0;
	int32 StepReplans = 0;
	int32 WaysGivenUp = 0;
	int32 SeatWaysCut = 0;
	int32 PointsKept = 0;
	/** Piece E7's counts (BSAIExpectPlaces prints them). */
	int32 PointsNudged = 0;
	int32 PointsTight = 0;
	int32 BodiesHeldBack = 0;
	int32 StuckPutsRefused = 0;
	/** E7 (4): stuck bodies that asked their way again instead of jumping; full bodies put off a small top; far steps up
	 *  onto one refused; far bodies who gave up their way inside another body and stepped back along it. */
	int32 StuckWaysAsked = 0;
	int32 SmallTopPutsOff = 0;
	int32 SmallTopSteps = 0;
	int32 GiveUpsSteppedBack = 0;
	int32 PopsInSight = 0;
	int32 PopsNear = 0;
	int32 GreetsCovered = 0;
	int32 ReactionsHeld = 0;
	int32 LoginsMovedOut = 0;
	int32 LeaversWalked = 0;
	double PopQuietUntil = 0.0;
	bool bGroundWatch = false;
	double NextGroundWatch = 0.0;
	double GroundWatchBegan = 0.0;
	int32 GroundLooks = 0;
	int32 GroundBodyLooks = 0;
	int32 GroundAirLooks = 0;
	int32 GroundOnThingLooks = 0;
	int32 GroundHighWalkLooks = 0;
	int32 GroundUnderLooks = 0;
	int32 GroundMostBodies = 0;
	/** Looks at a body drawn more than a metre off its capsule (the ground fit's lift), the most of it and whose. */
	int32 GroundDrawnLooks = 0;
	/** Looks at a placed rider in view within the far fit's reach of the camera: the bodies the fault showed on. */
	int32 GroundFarRiderLooks = 0;
	float GroundDrawnMost = 0.f;
	FString GroundDrawnWho;
	TMap<FString, FGroundFault> GroundFaults;
	TMap<FString, int32> GroundHighThings;
	TMap<FString, int32> GroundOverThings;
	/** What the steps' search found, by the cell of a thing's top (50 cm) and its height. */
	mutable TMap<FIntPoint, TArray<TPair<float, bool>>> WalkableTops;

	/** The Leap's open edge, looked for once from the mark: the way a glider runs and how far the drop is. */
	bool bLeapLooked = false;
	bool bLeapFound = false;
	float LeapYaw = 0.f;
	float LeapRun = 0.f;

	FBSAIPlayerData Data;
	FBSRouteGraph Graph;
	FBSChatLineLibrary Lines;
	TArray<FBSAIPlayer> Players;
	TArray<FBSAIParty> Parties;
	TArray<FBSAIGathering> Gatherings;
	TArray<FBSAIPendingLine> PendingLines;
	TArray<float> PlaceShare;

	int32 OnlineTarget = 0;
	int32 OnlineCount = 0;
	float ChurnMin = 180.f;
	float ChurnMax = 360.f;
	double NextLeave = 0.0;
	double NextScene = 0.0;
	double NextStrayWhisper = 0.0;
	double NextGuildInvite = 0.0;
	int32 PendingGuildInvite = INDEX_NONE;
	double GuildInviteLapses = 0.0;
	/** Zone topics by archetype, worked out from what its routine says and which of that the zone channel has lines for. */
	TMap<FName, TArray<FName>> ZoneTopicsByArchetype;

	// The player, read once a frame.
	bool bHasPlayer = false;
	TWeakObjectPtr<ACharacter> PlayerHero;
	/** The player hero's mount, found when the hero changes (read every frame). */
	TWeakObjectPtr<UBSMountComponent> PlayerMount;
	FVector PlayerPos = FVector::ZeroVector;
	FVector2D PlayerDir = FVector2D(1.0, 0.0);
	float PlayerYaw = 0.f;
	float PlayerSpeed = 0.f;
	bool bPlayerMounted = false;
	FBSHeroIdentity PlayerIdentity;
	/** The player's mount as the design's lines name it: mount_riding_horse and "riding horse". */
	FName PlayerMountDesignId;
	FString PlayerMountName;
	FString PlayerGreetName;
	FVector PlayerGreetAround = FVector::ZeroVector;
	float PlayerGreetRadius = 0.f;

	// Timers on the subsystem's clock.
	double NextLevels = 0.0;
	double NextLogin = 0.0;
	double NextChurn = 0.0;
	double NextBalance = 0.0;
	double NextZoneChat = 0.0;
	/** When the zone channel last carried a line, so two never come on top of each other. */
	double LastZoneLine = -1.e9;
	/** When the player last heard idle talk nearby. */
	double LastSayHeard = -1.e9;
	/** Mounts that may still be called this frame: getting on makes a component, so a crowd does it one a frame. */
	int32 MountBudget = 1;
	double NextGuildChat = 0.0;
	mutable TArray<FBSAIGuildSpec> Guilds;
	mutable bool bGuildsRead = false;
	double NextPartyChat = 0.0;
	double NextReactions = 0.0;
	double NextGreet = 0.0;
	double NextRidePast = 0.0;
	double NextDodgeLine = 0.0;
	double NextInvite = 0.0;
	/** The quest's own party (rx_party_invite): when it may ask again, and whether the open invite is its (the whole party then comes, whoever of it asked). */
	double NextPartyInvite = 0.0;
	bool bPendingInviteWholeParty = false;
	/** The party that asked (its index and its leader then): the one that comes if it is still that party. */
	int32 PendingInviteParty = INDEX_NONE;
	int32 PendingInviteLeader = INDEX_NONE;
	bool PartyInviteNow();
	double NextGroups = 0.0;
	double NextDebugLabels = 0.0;
	int32 PendingInvite = INDEX_NONE;
	double InviteLapses = 0.0;
	int32 LevelCursor = 0;
	FBSAIParty PlayerParty;

	// Neighbours: every body's place, hashed by cell, rebuilt once a frame.
	static constexpr int32 GridBuckets = 256;
	TArray<int32, TInlineAllocator<12>> Grid[GridBuckets];
	float GridCell = 400.f;
	static int32 GridIndex(int32 X, int32 Y) { return static_cast<int32>((static_cast<uint32>(X) * 73856093u) ^ (static_cast<uint32>(Y) * 19349663u)) & (GridBuckets - 1); }

	FBSAIStats Stats;
};
