#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSAIPlayerCheats.generated.h"

class UBSAIPlayerSubsystem;

/**
 * The AI players' test commands, on the console and in test scripts (Tools/Tests/aiplayers_*.txt).
 * An extension of the cheat manager: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: only the editor's binaries know the defaults, a packaged build refuses a bare command.
 */
UCLASS()
class BROKENSKY_API UBSAIPlayerCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/** Bring Count AI players into the level (0: the settings' Population), on the routes that belong to it. Starts over if they are there already. */
	UFUNCTION(Exec)
	void BSAISpawn(int32 Count = 0);

	/** The same, forcing the zone plan's routes (1) or the test routes built in code (0). */
	UFUNCTION(Exec)
	void BSAISpawnOn(int32 Count = 0, int32 ZoneRoutes = 0);

	/** Everyone leaves at once. */
	UFUNCTION(Exec)
	void BSAIClear();

	/** Change how many should be online; the crowd grows or shrinks one by one, with lines in the chat. */
	UFUNCTION(Exec)
	void BSAIOnline(int32 Count = 0);

	/** Print the population: how many online, at which level, doing what, at which place. */
	UFUNCTION(Exec)
	void BSAIPopulation();

	/** Print how many are at each simulation level and what the subsystem costs a frame. 1 starts the measuring again after printing. */
	UFUNCTION(Exec)
	void BSAIStats(int32 Reset = 0);

	/** The ways' searches spread over frames (fx-next-10dec): 1 on, 0 off (every search at once, as before 10 Dec 2026),
	 *  -1 as the settings say. */
	UFUNCTION(Exec)
	void BSAISpreadWays(int32 On = 1);

	/** Each frame's time and the crowd's own tick for Seconds: median, p99, the worst, and the frames over 33, 50 and
	 *  100 ms (the line BSAIFrames), with the ways' searches. */
	UFUNCTION(Exec)
	void BSAIFrames(float Seconds = 60.f);

	/** Routes, spots, cliff edges and a label over every head: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSAIDebug(int32 On = 1);

	/** Put the player at a place of the routes (dawnglade_square, stable, watchtower, ...), moved by an offset in centimetres. */
	UFUNCTION(Exec)
	void BSAITeleport(FName Place = NAME_None, float OffsetX = 0.f, float OffsetY = 0.f);

	/**
	 * The whole map's check (task ai-001): begins counting who is stuck, who floats, who sinks, where people crowd a gateway
	 * or a bridge end, and which kind of people grows in number. Minutes over 0: it ends by itself after so much game time.
	 * The test moves the player from station to station (BSAIWorldCheckStation); only bodies near him are looked at.
	 */
	UFUNCTION(Exec)
	void BSAIWorldCheck(float Minutes = 0.f);

	/** The check's next station: the player is put at world x, y (as BSAITeleportXY) and the station is named in the table's head. */
	UFUNCTION(Exec)
	void BSAIWorldCheckStation(FName Station = NAME_None, float X = 0.f, float Y = 0.f);

	/** Ends the check and prints its table. Strict 1: an error line for every count over 0. */
	UFUNCTION(Exec)
	void BSAIWorldCheckEnd(int32 Strict = 0);

	/**
	 * The ground of every way of the whole map, as a far body is given it, every Step cm: how many points of the ways
	 * lie on a tree's crown, on another thing over the land (named), under a bridge's deck. Strict 1: an error line
	 * for a point on a crown or under a deck. The same in every run: no body is needed.
	 */
	UFUNCTION(Exec)
	void BSAIGroundScan(float Step = 250.f, int32 Strict = 0);

	/**
	 * Every node and stretch of the AI players' ways, every place, spot and seat, every person of the level, every
	 * patrol's end and every creature camp: can a hero walk there from the open world (light-008)? A line for each that
	 * cannot (behind a shut gate, inside a wall or a rock, under the land, no ground), the counts, and the line a test
	 * expects: "BSAIExpectReach: yes, ..." or "BSAIExpectReach: NO, ...". Radius: how far from a way a point is walked
	 * to (further ones are judged by their ground only). Strict 1: the NO is an error line. No body is needed.
	 */
	UFUNCTION(Exec)
	void BSAIExpectReach(float Radius = 12000.f, int32 Strict = 1);

	/**
	 * One way looked at as the AI players look at it: what is under both ends and round them, what stands in the straight
	 * line, and the search round it with the budget of a leg, of a road's stretch and ten times that.
	 */
	UFUNCTION(Exec)
	void BSAIWayProbe(float X = 0.f, float Y = 0.f, float ToX = 0.f, float ToY = 0.f);

	/**
	 * Every place's end of the AI players' routes: can one who stands there walk away from it? "BSAIExpectWayEnds: yes, ..."
	 * or "NO, ..." with the places whose end stands on a thing no step leads down from. Strict 1: the NO is an error line.
	 * Names (a,b,c): these places must be at the end of their own link, on open ground with a straight way to the road.
	 */
	UFUNCTION(Exec)
	void BSAIExpectWayEnds(int32 Strict = 1, const FString& Names = TEXT(""));

	/** No road of the AI players' routes was walked as it is (no way round a thing found) from within Radius of x, y since the start: yes, or an error line. */
	UFUNCTION(Exec)
	void BSAIExpectNoRoadKept(float X = 0.f, float Y = 0.f, float Radius = 1500.f);

	/** Of the riders BSAIRideThrough sent last, at least one is within Radius of x, y (Inside 1), or beyond it (Inside 0): yes, or an error line. */
	UFUNCTION(Exec)
	void BSAIExpectRiders(float X = 0.f, float Y = 0.f, float Radius = 1500.f, int32 Inside = 1);

	/** At each named place (a,b,c) Draws points drawn as a roam draws them: none in a pocket no way leads out of is taken; and the
	 *  point x, y, if given, is a pocket at the first place and refused. A place written b=N may take up to N such points (a remainder
	 *  known from before, counted and said). Yes, or an error line. */
	UFUNCTION(Exec)
	void BSAIExpectStandsOpen(const FString& Names = TEXT(""), int32 Draws = 300, float X = 0.f, float Y = 0.f);

	/** Points every Step cm within Reach of a place's middle (or of X, Y), drawn over everything for Seconds: green taken with a way out,
	 *  red taken with none (the search ran out of cells), yellow taken where its budget did not tell, blue refused. Only points a roam
	 *  draws: within 0.85 of the place's radius. */
	UFUNCTION(Exec)
	void BSAIStandMarks(FName Place = NAME_None, float Step = 25.f, float Reach = 450.f, float Seconds = 60.f, float X = 0.f, float Y = 0.f);

	/** The flood of the open cells from each open place's end: each place's cells reached of those in its circle, the time, the worst frame. */
	UFUNCTION(Exec)
	void BSAIFloodLog();

	/** yes when the flood is done at every open place and those whose flood says nothing are exactly Shut (place ids, a comma between);
	 *  NO while it is not done, or when another place says nothing, or a named one does not. */
	UFUNCTION(Exec)
	void BSAIExpectFloods(const FString& Shut = TEXT(""), int32 Places = 0);

	/** yes when the point X, Y is a clear stand in the place on a cell its flood reached, and a draw takes it (the open ground beside a
	 *  refused garden, as a test's check that the rule refuses what it should, not everything). */
	UFUNCTION(Exec)
	void BSAIExpectStandTaken(FName Place = NAME_None, float X = 0.f, float Y = 0.f);

	/** Given 1: yes when a spot of the place is given out within 30 cm of X, Y and its flood reached it (a spot given out nearer, where
	 *  it went); 0: yes when a spot of the place there is not given out and none there is (SettleSpot). */
	UFUNCTION(Exec)
	void BSAIExpectSpot(FName Place = NAME_None, float X = 0.f, float Y = 0.f, int32 Given = 1, int32 Count = 1);

	/** For a picture: the place's spots within Reach of X, Y as posts 2.5 m high, magenta given out, black not given out, orange waiting to be looked at, for Seconds. */
	UFUNCTION(Exec)
	void BSAISpotMarks(FName Place = NAME_None, float X = 0.f, float Y = 0.f, float Reach = 600.f, float Seconds = 30.f);

	/** yes when the free spot of the place nearest From, held, moved to To (as a way cut short moves it) and let go, may not be taken at once,
	 *  and once looked at is given out on ground its flood reached or not given out. */
	UFUNCTION(Exec)
	void BSAIExpectSpotRelease(FName Place = NAME_None, float FromX = 0.f, float FromY = 0.f, float ToX = 0.f, float ToY = 0.f);

	/** Put the player at world x, y (on the ground there). */
	UFUNCTION(Exec)
	void BSAITeleportXY(float X = 0.f, float Y = 0.f);

	/** Run everyone's routine this many seconds ahead at once. */
	UFUNCTION(Exec)
	void BSAIFastForward(float Seconds = 60.f);

	/** Write the chat history to the log (0: all of it). */
	UFUNCTION(Exec)
	void BSAIChatDump(int32 Count = 0);

	/** Print the chat's pace over the last Seconds (0: 60): messages by channel, gaps in the zone channel, repeats. */
	UFUNCTION(Exec)
	void BSAIChatReport(float Seconds = 60.f);

	/** Write every chat message to the log as it is heard: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSAIChatLog(int32 On = 1);

	/** Hold everyone at one simulation level: full, cheap or counted; auto gives the choice back to distance. */
	UFUNCTION(Exec)
	void BSAILevel(const FString& Level = TEXT("auto"));

	/** Send Count heroes who stand about on a ride to a far place now (0: 6). */
	UFUNCTION(Exec)
	void BSAIRide(int32 Count = 6);

	/** Start a talking circle near the player now. */
	UFUNCTION(Exec)
	void BSAIGather();

	/** Have someone whisper a group invite now; accept it; decline it; send the party home. */
	UFUNCTION(Exec)
	void BSAIInvite();

	/** A test's hand: AI players in earshot greet the player now, until a greeting names him (its line is in the log). An
	 *  Error if none does, or if Must is given (spaces as underscores) and the line does not hold it; with Not 1, if the line does hold it. */
	UFUNCTION(Exec)
	void BSAIGreet(const FString& Must = TEXT(""), int32 Not = 0);

	UFUNCTION(Exec)
	void BSAIAccept();

	UFUNCTION(Exec)
	void BSAIDecline();

	/** The player uses an emote (wave, bow, cheer, dance, ...): an AI player it faces nearby answers. */
	UFUNCTION(Exec)
	void BSAIEmote(FName EmoteName = NAME_None);

	/** The player is put Distance cm in front of the nearest seated AI player, the camera looking at it (a test's look at a sitter). */
	UFUNCTION(Exec)
	void BSAIGoToSeated(float Distance = 350.f);

	/**
	 * A fixed camera on the nearest seated AI player: Distance cm from it, Side degrees round from the way it faces
	 * (0 is from the front, 90 from its left side), at chest height. The player's hero stays where it is.
	 */
	UFUNCTION(Exec)
	void BSAIWatchSeated(float Distance = 380.f, float Side = 60.f);

	/** The view goes back to the player's own camera. */
	UFUNCTION(Exec)
	void BSAIWatchOff();

	/**
	 * Who rides what: for each mount of the stable, how many of the roster the design gives it, how many of those are
	 * in the zone now and how many in the saddle; and every rider with a body is looked at: an error line for each who
	 * sits on another mount than the design gives him. With AtLeast above 0, an error line too if fewer riders with a
	 * body were there to look at.
	 */
	UFUNCTION(Exec)
	void BSAIMounts(int32 AtLeast = 0);

	/** The nearest Count AI players who stand at their place get on their own mounts and stay in the saddle where they stand (only those given MountId, if one is named). */
	UFUNCTION(Exec)
	void BSAISaddle(int32 Count = 12, FName MountId = NAME_None);

	/** A fixed camera of the test's own Distance cm from the nearest AI rider on that mount (any, if none is named), Side degrees round from his front. If nobody near rides it the log says so and the view stays. */
	UFUNCTION(Exec)
	void BSAIWatchRider(FName MountId = NAME_None, float Distance = 520.f, float Side = 60.f);

	/** The nearest AI player who stands on foot within 30 m of the player emotes at him: wave, bow, cheer, dance ... With Look 1 the camera turns to him; with Look 2 the one with the fewest others round him is taken and a fixed camera 3 m in front of him, a little to his side, watches. */
	UFUNCTION(Exec)
	void BSAIEmoteNearest(FName EmoteName = NAME_None, int32 Look = 0);

	/** Turn the player's hero and the camera to a yaw at once (X east is 0, Y south is 90), to aim a test ride. */
	UFUNCTION(Exec)
	void BSAIFace(float Yaw = 0.f);

	/** Move the camera out (negative) or in by wheel notches, for a picture of a crowd. */
	UFUNCTION(Exec)
	void BSAIZoom(float Notches = -4.f);

	UFUNCTION(Exec)
	void BSAILeave();

	/** Sessions last Min to Max seconds from now on, so a test sees people log out and in. */
	UFUNCTION(Exec)
	void BSAISessions(float MinSeconds = 180.f, float MaxSeconds = 360.f);

	/** Print the heroes within Radius of the player as name plates would get them (0: 1500), and the minimap's count. */
	UFUNCTION(Exec)
	void BSAINear(float Radius = 1500.f);

	/** Put the player's hero in a guild by name, to hear its channel (no name: out of the guild). */
	UFUNCTION(Exec)
	void BSAIGuild(const FString& Guild = TEXT(""));

	// ---- seats of the level

	/** Begins the ground watch afresh: every AI player with a body is looked at twice a second, what is under his feet and round him. */
	UFUNCTION(Exec)
	void BSAIGroundWatch();

	/** The ground watch's verdict, an error line unless nobody stood more than 1.5 m over the land on a thing no walkable way leads to (a roof, a wall's top) and nobody inside a building; whoever did is named with his place. AtLeastLooks: fewer looks at bodies than that is an error too. AtLeastFarRiderLooks: so is fewer looks than that at placed riders in view within 70 m of the camera (the bodies the far ground fit drew in the air). */
	UFUNCTION(Exec)
	void BSAIExpectGround(int32 AtLeastLooks = 0, int32 AtLeastFarRiderLooks = 0);

	/** A fixed camera over the point X Y, Up cm over what is solid there, looking at the point AtX AtY, AtUp cm over what is solid there. BSAIWatchOff ends it. */
	UFUNCTION(Exec)
	void BSAILookFrom(float X = 0.f, float Y = 0.f, float Up = 3000.f, float AtX = 0.f, float AtY = 0.f, float AtUp = 0.f);

	/** Ways and points kept out of buildings to the log: each way bent round a thing, each that ends before a wall, each point moved. */
	UFUNCTION(Exec)
	void BSAIWayLog(int32 On = 1);

	/** Who has which seat, and the counts since the last reset (how many sat at once, who yielded, any body on a bench's top). With 1 the counts begin again. */
	UFUNCTION(Exec)
	void BSAISeats(int32 Reset = 0);

	/** Seat events to the log: who goes to which seat, sits down, rises, yields. */
	UFUNCTION(Exec)
	void BSAISeatLog(int32 On = 1);

	/** An AI player who stands about near the player goes to sit on this seat now (none: the free one nearest the player; "player": the player's own, which is refused). Body: orc_male, human_female, draconid ... */
	UFUNCTION(Exec)
	void BSAISendToSeat(FName Seat = NAME_None, const FString& Body = TEXT(""));

	/** An error line unless no AI player stands or sits inside a view kept clear now (the settings' ClearViews: the fountain's hands from the square's south); whoever does is named. */
	UFUNCTION(Exec)
	void BSAIExpectClearView();

	/** The seats' checks, an error line for each that fails: so many seated now, never more than the share taken, nobody at the Sixth Chair, on a top, two on a spot, or at the player's spot. */
	UFUNCTION(Exec)
	void BSAIExpectSeats(int32 AtLeast = 0);

	/** A fixed camera at the nearest AI player who sits on a seat (of this body, if given): Distance from him, Side degrees round from his front, Height over the ground. */
	UFUNCTION(Exec)
	void BSAIWatchSeat(float Distance = 300.f, float Side = 90.f, float Height = 110.f, const FString& Body = TEXT(""));

	/** The player's hero is put Distance in front of the nearest AI player who sits on a seat, a little to his side, the player's own camera turned to him. */
	UFUNCTION(Exec)
	void BSAIGoToSeat(float Distance = 450.f, const FString& Body = TEXT(""));

	/** The player's hero is put before a seat of this thing that no AI player has (fountain_seat, bench_2; none: any), ready for F (BSQuestUse). */
	UFUNCTION(Exec)
	void BSAISitPlayer(FName On = NAME_None, float Distance = 180.f);

	/** A race for one seat: an AI player is sent to the free seat nearest the player, and the player's hero is put before that same seat, ready for F. The AI player must yield. */
	UFUNCTION(Exec)
	void BSAISeatRace(const FString& Body = TEXT(""));

	/** After a race: the player sits on the seat, the AI player who was sent has given it up and sits or stands elsewhere. */
	UFUNCTION(Exec)
	void BSAIExpectRace();

	// ---- gliders

	/** So many AI players begin the glide home from the Leap now, one after another. */
	UFUNCTION(Exec)
	void BSAIGlide(int32 Count = 1);

	/** Who is on the glide line and how; an error line if one is in the air with no wing. */
	UFUNCTION(Exec)
	void BSAIGliders();

	/** The player's hero is put on the ground under the glide line at this share of its length (0 the Leap, 1 the landing), Side cm to the line's right, looking up the line towards the Leap. */
	UFUNCTION(Exec)
	void BSAIUnderGlide(float Share = 0.5f, float Side = 0.f, float LookPitch = 25.f);

	/** A camera that flies with the nearest AI glider: Distance from him, Side degrees round from his front, Up cm over him (negative: from below). */
	UFUNCTION(Exec)
	void BSAIWatchGlider(float Distance = 900.f, float Side = 90.f, float Up = 100.f);

	/** The player's hero is put on the Leap, Back cm behind the mark and Side cm to the line's right, looking at the mark. */
	UFUNCTION(Exec)
	void BSAIGoToLeap(float Back = 700.f, float Side = 350.f);

	/** A fixed camera at the Leap's open edge, where the gliders jump: Back cm before the edge along their run, Side cm to its right, Up cm over the stone, looking at the edge. */
	UFUNCTION(Exec)
	void BSAIWatchLeap(float Back = 300.f, float Side = 700.f, float Up = 220.f);

	// ---- the player's party in a fight

	/**
	 * A TEST'S HAND, a player has no such command: an AI player of this class (cl_knight, cl_archer, cl_mage, cl_mender,
	 * cl_skirmisher; the nearest who is in no party) is put beside the player and into his party, as a hero of Level
	 * (0: his own). A player invites by /invite or says yes to a whispered invite, and takes people at their own level.
	 */
	UFUNCTION(Exec)
	void BSAIPartyOf(FName ClassId = NAME_None, int32 Level = 0);

	/** A TEST'S HAND, a player has no such command: every member of the player's party is put beside him, on foot (after a test's teleport; a player's party walks or rides after him). */
	UFUNCTION(Exec)
	void BSAIPartyHere();

	/** A line for each member of the player's party: health, what he dealt, took and mended, how long he stood idle, his skills; and what the fighting costs a frame. With 1 the counts begin again. */
	UFUNCTION(Exec)
	void BSAIPartyFight(int32 Reset = 0);

	/**
	 * The party's fight since the last reset, a line yes or NO for each: so many members; each dealt damage; the mender's
	 * heals landed on someone below full health; nobody stood idle longer than MaxIdle seconds while the player was in
	 * combat with something left to fight; a member's health fell and rose; with Falls 0 or more, so many fell and stood again.
	 */
	UFUNCTION(Exec)
	void BSAIExpectPartyFight(int32 Members = 2, float MaxIdle = 3.f, int32 Falls = -1);

	/** A TEST'S HAND, a player has no such command: the member at this place of the party (1 the first) is set to this share of his health; with 0 he is struck dead. */
	UFUNCTION(Exec)
	void BSAIPartyHealth(int32 Place = 1, float Share = 0.f);

	/**
	 * A TEST'S HAND, a player has no such command (task skills-001): one creature of this kind made Offset cm beside the
	 * member at this place of the party (1 the first), so that something fights him at arm's length: what he uses then
	 * (a step away, a ring round himself, a heal of his own when he is low) is seen. With Ready 1 his cooldowns are made
	 * over first (once for each foe of his: a second foe at once is made with Ready 0), so that what he used in an
	 * earlier fight does not keep him from it; the new creature, and only it, is set on him when its body is there (an
	 * error line if it cannot be, or if he died meanwhile). Every word must be given in a packaged build.
	 */
	UFUNCTION(Exec)
	void BSAIPartyFoeOn(int32 Place = 1, FName CreatureId = NAME_None, float Offset = 150.f, int32 Ready = 1);

	/**
	 * A TEST'S HAND, a player has no such command (skills-001, the judge's read of the answers): the member at this place
	 * (1 the first) is of this race for combat (its ability on slot 7 and its trait), his body unchanged, as
	 * BSCombatRace does for the player. So that each race's ability is seen used by an AI player whatever the names the
	 * run gives the members.
	 */
	UFUNCTION(Exec)
	void BSAIPartyRace(int32 Place = 1, FName RaceId = NAME_None);

	/** A test's check (skills-001): the member at this place (1 the first) used this skill, or with the word race his race's ability, at least so many times (1 or more) since the fight's counts were last reset (BSAIPartyFight 1). */
	UFUNCTION(Exec)
	void BSAIExpectUsed(int32 Place = 1, FName SkillId = NAME_None, int32 AtLeast = 1);

	// ---- the crowd as different people (BSAIPlayerCrowd.cpp)

	/** A count of looks now: how many of those online have a twin (the same body and class's gear) within 15 m, at each gathering place and on the roads; who wears the player's body near him. Label goes into each line. */
	UFUNCTION(Exec)
	void BSAICrowd(const FString& Label = TEXT("now"));

	/** The same count as a check: an error line for twins who stand at the gathering places and for anyone in the player's body within 20 m of him. */
	UFUNCTION(Exec)
	void BSAIExpectCrowd(const FString& Label = TEXT("now"));

	/**
	 * What the AI players in bodies wear of the armour (armour-light-001, piece C3; BSAIPlayerOutfits.cpp): by level, how
	 * many wear one set whole, pieces of two or more sets, nothing, and a cloak; the tiers of their pieces. Expect 1: an
	 * error line for fewer than 30 counted, a piece above its wearer's level or at a level no
	 * +CrowdSets= row of its set reaches, one in no armour or in part of an outfit, a cloak no crowd row gives, a share of
	 * mixed outfits or of cloaks more than three standard deviations from the rows', and one who wears something else
	 * than at the last such count.
	 */
	UFUNCTION(Exec)
	void BSAIOutfits(const FString& Label = TEXT("now"), int32 Expect = 0);

	/** A TEST'S HAND: the crowd anew with piece E's mends on (1) or off (0), from the same dice: a before and an after in one game. */
	UFUNCTION(Exec)
	void BSAICrowdMends(int32 On = 1);

	/** From the camera that shows the game now (the player's, or a test's fixed one): how many AI players in the picture within Reach show a face, a profile, a back. */
	UFUNCTION(Exec)
	void BSAIFaces(const FString& Label = TEXT("now"), float Reach = 4000.f);

	/** The same as a check: an error line unless half or more show a face or a profile. */
	UFUNCTION(Exec)
	void BSAIExpectFaces(const FString& Label = TEXT("now"), float Reach = 4000.f);

	/** A line for every AI player with a body within Radius of the player: look, height, weapons, whom he is turned to, what he wears. */
	UFUNCTION(Exec)
	void BSAICrowdNear(float Radius = 2500.f);

	/** Begins the watch of the ways: who is inside a fountain's basin, how fast riders go where they are to walk. */
	UFUNCTION(Exec)
	void BSAIWaysWatch();

	/** The watch's verdict, a line yes or NO for the basins and one for the riders. */
	UFUNCTION(Exec)
	void BSAIExpectWays();

	/** A TEST'S HAND: Count AI players are put at one place and ride to another (through the court, through the square). */
	UFUNCTION(Exec)
	void BSAIRideThrough(FName From = NAME_None, FName To = NAME_None, int32 Count = 3);

	/** A line: the level's stalls and the points to browse at, by place. */
	UFUNCTION(Exec)
	void BSAIStalls();

	/** A count now: who is in each of the towns' public places (Gate Court, the market row, Dawnglade's square, its inn) and what each does. Label goes into each line. */
	UFUNCTION(Exec)
	void BSAITown(const FString& Label = TEXT("now"));

	/** The same as a check: an error line for a place with fewer than its least in it, or with nobody doing what it is to have done. */
	UFUNCTION(Exec)
	void BSAIExpectTown(const FString& Label = TEXT("now"));

	/** A TEST'S HAND: the crowd anew from the same dice with the towns' life on (1) or off (0): a before and an after in one game. */
	UFUNCTION(Exec)
	void BSAITownLife(int32 On = 1);

	/**
	 * A fixed camera at a point of the world that looks at another, with a field of view; Across and Down say where
	 * in the picture the point looked at lies (0.5 0.5: the middle), as the photo lane's BSPhotoLookAt does.
	 */
	UFUNCTION(Exec)
	void BSAILookFromAbs(float X = 0.f, float Y = 0.f, float Z = 0.f, float AtX = 0.f, float AtY = 0.f, float AtZ = 0.f, float FieldOfView = 55.f, float Across = 0.5f, float Down = 0.5f);

	/** Piece E7's probes on the level's own walls, props and seats round the player: one "BSAIExpectE7 <what>: yes" or "NO" line each, with what the code before E7 answered. */
	UFUNCTION(Exec)
	void BSAIProbeE7();

	/** "BSAIExpectE7 the loading screen": the reactions to the player wait while the loading screen covers the world. */
	UFUNCTION(Exec)
	void BSAIProbeScreen();

	/** What of the dressing within Radius of the player (0: 30 m) the walkers meet by its collision and what they cannot; and the routes' spots there that are no clear stand. */
	UFUNCTION(Exec)
	void BSAIDressing(float Radius = 0.f);

	/** Who is in the camera's view: how many, how many within 40 m, what they do, who pushes against a thing, who stands in another. */
	UFUNCTION(Exec)
	void BSAIPlacesLook(const FString& Label = TEXT("here"));

	/** Yes or NO: no body came into the world or left it in the camera's view within 40 m, no greeting was made behind the loading screen; with piece E7's counts. BeforeRun 1: after a stretch with BSAIBeforeE7 1: the counts are said and what was seen is set back to none. */
	UFUNCTION(Exec)
	void BSAIExpectPlaces(int32 BeforeRun = 0);

	/** 1: the code answers as it did before piece E7 (a test's "before" run only); 0: as it does now. */
	UFUNCTION(Exec)
	void BSAIBeforeE7(int32 On = 1);

private:
	/** The seat and the AI player of the last BSAISeatRace. */
	FName RaceSeat;
	FString RaceName;

	/** A fixed camera of the tests' own at Eye, looking at At. */
	void ViewFrom(const FVector& Eye, const FVector& At, float FieldOfView = 55.f, float Across = 0.5f, float Down = 0.5f);
	TWeakObjectPtr<class ACameraActor> TestCamera;

	UBSAIPlayerSubsystem* GetSubsystem() const;
};
