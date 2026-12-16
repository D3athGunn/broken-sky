#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSUICheats.generated.h"

class ABSNpcCharacter;
class UBSUISubsystem;

/**
 * The interface's test commands, on the console and in test scripts (Tools/Tests/ui_*.txt).
 * An extension of the cheat manager: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script. A text parameter that comes last takes the rest of the line.
 */
UCLASS()
class BROKENSKY_API UBSUICheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to every cheat manager, now and later. Safe to call more than once. */
	static void RegisterWithCheatManagers();

	/** Show (1) or hide (0) a part: all, player, target, actionbar, mountbar, menu, minimap, chat, cast, banner, error, toast, tooltip, world, nameplates, floating, bubbles. */
	UFUNCTION(Exec)
	void BSUIShow(FName Part = NAME_None, int32 On = 1);

	/** Write the HUD's state to the log: scale, every group's rectangle, overlaps, pieces and fonts, units, place, chat. */
	UFUNCTION(Exec)
	void BSUIState();

	/** The player's interface scale, 0.8 to 1.3 (kept in the user's settings). */
	UFUNCTION(Exec)
	void BSUIScale(float Scale = 1.f);

	/**
	 * Every item of the data (task bag-001): its icon's edge has its quality's colour. For each item of the item
	 * rules, the quality they give it (tier; a quest's thing; a trophy) is turned into the colour of design/items.md,
	 * "Tiers", and compared with the colour the edge is painted (BSUIItemQualityColor; solid) and with the colour its
	 * name has in the tooltip built for it (BuildItemTooltipById); common and a quest's thing must have no edge. An
	 * item the interface's list does not hold is wrong too. Logs one line an item that is wrong, and the sums.
	 */
	UFUNCTION(Exec)
	void BSUIQualityCheck();

	/** A place's title as the game makes it: "region: name" (the Skysteps: The Lantern Wood). */
	UFUNCTION(Exec)
	void BSUIPlaceTitle(const FString& Text = TEXT(""));

	/** A speech bubble with these words over the target, or over the hero when there is none. */
	UFUNCTION(Exec)
	void BSUIBubble(const FString& Text = TEXT(""));

	/** Turn the camera round the hero: 0 looks at him from behind, 180 from before him (a unit he faces then stands
	 *  between him and the camera); the tilt in degrees. */
	UFUNCTION(Exec)
	void BSUILookAtHero(float Around = 180.f, float Pitch = -12.f);

	/** Target a unit by its name on a name plate; nearest, self or none. */
	UFUNCTION(Exec)
	void BSUITarget(const FString& Name = TEXT("nearest"));

	/** Start the cast bar: seconds, then the cast's name. */
	UFUNCTION(Exec)
	void BSUICast(float Seconds = 2.f, const FString& Name = TEXT("Cast"));

	/** End the cast now: 0 finished, 1 interrupted. */
	UFUNCTION(Exec)
	void BSUICastStop(int32 Interrupted = 0);

	/** A floating number: amount, kind (dealt, crit, taken, heal, miss, xp), over (target or player). */
	UFUNCTION(Exec)
	void BSUIHit(int32 Amount = 100, FName Kind = NAME_None, FName Over = NAME_None);

	/** The player's health and resource as shares, 0 to 1; -1 gives them back to the game. */
	UFUNCTION(Exec)
	void BSUIVitals(float Health = -1.f, float Resource = -1.f);

	/** The zone banner: "small line: big line" (the console keeps the bar for itself, so a colon divides them). */
	UFUNCTION(Exec)
	void BSUIBanner(const FString& Text = TEXT(""));

	/** Write what the interface does to the log (places entered, windows, Escape, clicks on the map): 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSUIDebug(int32 On = 1);

	/** Write the save now (agents/reports/SAVE.md). Nothing without a slot: an unattended run names one with -BSSaveSlot=Test_x. */
	UFUNCTION(Exec)
	void BSSaveNow();

	/** Read the slot and make the hero in the world the saved one, as the title's Continue does. */
	UFUNCTION(Exec)
	void BSSaveLoad();

	/** What is in the slot's file: the summary and each section with its version and its JSON. */
	UFUNCTION(Exec)
	void BSSaveDump();

	/** Delete the slot's file. Only a slot whose name begins with Test. */
	UFUNCTION(Exec)
	void BSSaveWipe();

	/** Use another slot from now on (a Test name), or none. */
	UFUNCTION(Exec)
	void BSSaveSlot(const FString& Name = TEXT("none"));

	/** A key into the dummy section "test", which exists to prove the frame. */
	UFUNCTION(Exec)
	void BSSaveNote(const FString& Key, const FString& Text);

	/**
	 * Is the hero in the world what was saved? name, race, sex (m or f), class, level, experience (into the level), mounted (0 or 1), yaw (to ten degrees), silver,
	 * item.<id> (a count in the bag), note.<key>, section.<name> (yes or no: the file has it), continue (lit or
	 * grey: the title's button). A line "...: yes", or an Error.
	 */
	UFUNCTION(Exec)
	void BSSaveExpect(const FString& Key, const FString& Text);

	/** Does the hero stand within so many metres of a point? */
	UFUNCTION(Exec)
	void BSSaveExpectAt(float X, float Y, float Metres = 3.f);

	/** Write rubbish into the slot (a Test name only): the title must survive it. */
	UFUNCTION(Exec)
	void BSSaveDamage();

	/** Put the title up (1) or take it down (0). A game started with -BSTitle opens on it even when unattended. */
	UFUNCTION(Exec)
	void BSUITitle(int32 Show = 1);

	/**
	 * hero-screen-001, to tune the title's stage: set the interface's settings by name for this run of the game
	 * ("StageExposure=0.5 StageKeyCandelas=200"), then the stage, its lights and its backdrop are made again. Logs each
	 * value as it now is.
	 */
	UFUNCTION(Exec)
	void BSUIStage(const FString& Settings = TEXT(""));

	/** The new hero's page: the armour set on show steps on (1) or back (-1). */
	UFUNCTION(Exec)
	void BSUIShowcase(int32 Step = 1);

	/** hero-screen-002: the stage's backdrop drawn at this brightness now (0: black), without making the stage again, so
	 *  a test can show the hero with and without it in the same pose (time stood still, BSPhotoFreeze 1). */
	UFUNCTION(Exec)
	void BSUIBackdropBrightness(float Brightness = 1.f);

	/** A line of a test for a run that draws nothing (-NullRHI): there no key is heard and no painted row can be clicked, so
	 *  the script says what they would have done ("BSUIUnseen BSUIWindow menu 1"). In a window it does nothing at all, so that
	 *  the key and the click before it still have to work. */
	UFUNCTION(Exec)
	void BSUIUnseen(const FString& Line);

	/** Open (1) or close (0) a window: bag, map, character, log, menu, settings. */
	UFUNCTION(Exec)
	void BSUIWindow(FName Window = NAME_None, int32 Open = 1);

	/** Put an item of the design into the bag, as loot does (it_boar_tusk 3). */
	UFUNCTION(Exec)
	void BSUIGive(FName ItemId = NAME_None, int32 Count = 1);

	/** Silver into the purse (or out of it, with a minus). */
	UFUNCTION(Exec)
	void BSUIMoney(int32 Silver = 0);

	/**
	 * Put the pointer on a point of a part for every hover, tooltip and drag: the part's name (or screen), then
	 * the point as shares of its rectangle. "BSUIHover off 0 0" gives the pointer back to the mouse.
	 */
	UFUNCTION(Exec)
	void BSUIHover(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	/** Press the left button on one point of a part, move, and let go on another, through Slate (a drag in the bag). */
	UFUNCTION(Exec)
	void BSUIDrag(FName Part = NAME_None, float FromX = 0.f, float FromY = 0.f, float ToX = 0.f, float ToY = 0.f);

	/** The toast at the top: "title: line", for four seconds. */
	UFUNCTION(Exec)
	void BSUIToast(const FString& Text = TEXT(""));

	/** The red line for "cannot do that". */
	UFUNCTION(Exec)
	void BSUIError(const FString& Text = TEXT(""));

	/** Send a line as if the player had typed it and pressed Enter: plain text or a slash command. */
	UFUNCTION(Exec)
	void BSUISay(const FString& Text = TEXT(""));

	/** Open the chat's input line; close it. */
	UFUNCTION(Exec)
	void BSUIChatOpen();

	UFUNCTION(Exec)
	void BSUIChatClose();

	/** Press and let go a key through Slate, as the keyboard would (Enter, Escape, One, H, ...). */
	UFUNCTION(Exec)
	void BSUIKey(FName Key = NAME_None);

	/** Press a key through Slate and keep it down (skills-001: a circle on the ground held in mixed aiming); BSUIKeyUp lets it go. */
	UFUNCTION(Exec)
	void BSUIKeyDown(FName Key = NAME_None);

	/** Let go a key pressed by BSUIKeyDown, through Slate. */
	UFUNCTION(Exec)
	void BSUIKeyUp(FName Key = NAME_None);

	/** TEST ONLY: the game's window gains (1) or loses (0) the keyboard, as Slate's application activation says when another program comes in front. */
	UFUNCTION(Exec)
	void BSUIAppActive(int32 bActive = 1);

	/** Type characters through Slate, as the keyboard would: they go to whatever has the keyboard. */
	UFUNCTION(Exec)
	void BSUIType(const FString& Text = TEXT(""));

	/** Post a chat line from a named hero on a channel (say, zone, guild, party, whisper, system, emote): "Name: text". */
	UFUNCTION(Exec)
	void BSUIPost(FName Channel = NAME_None, const FString& NameAndText = TEXT(""));

	/** A line of the interface's own in the chat window: a colour token of the kit, then the text. */
	UFUNCTION(Exec)
	void BSUILine(FName ColorToken = NAME_None, const FString& Text = TEXT(""));

	/** The same on the Combat tab. */
	UFUNCTION(Exec)
	void BSUICombatLine(FName ColorToken = NAME_None, const FString& Text = TEXT(""));

	/** Fill an action slot (1 to 12): icon piece, cooldown left and in all (seconds), count. Icon none empties it. */
	UFUNCTION(Exec)
	void BSUISlot(int32 Slot = 1, FName Icon = NAME_None, float CooldownLeft = 0.f, float CooldownTotal = 0.f, int32 Count = 0);

	/** Give the hero experience through combat, as a kill or a quest would (the bar, the numbers, a level-up). */
	UFUNCTION(Exec)
	void BSUIGainExperience(int32 Amount = 100);

	/** The experience bar, 0 to 1 (combat writes it every frame once it is bound). */
	UFUNCTION(Exec)
	void BSUIExperience(float Share = 0.f);

	/** The minimap's zoom step, 0 the nearest. */
	UFUNCTION(Exec)
	void BSUIMinimap(int32 Step = 1);

	/** Draw the minimap (its picture, dots and marks) and the map's arrow as if the hero stood at this point of the zone (world x, y in centimetres); 0 0 0 ends it. */
	UFUNCTION(Exec)
	void BSUIMapAt(float X = 0.f, float Y = 0.f, int32 On = 1);

	/** Read the kit again: auto as it is found, none as if no picture and no font were there. */
	UFUNCTION(Exec)
	void BSUIKit(FName Mode = NAME_None);

	/** The player's own name plate: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSUIOwnPlate(int32 On = 1);

	/** Scroll the chat by rows; positive goes back in time. */
	UFUNCTION(Exec)
	void BSUIScroll(int32 Rows = 3);

	/** For a test: a chat line fades after so many seconds and the backing after so many (not saved). */
	UFUNCTION(Exec)
	void BSUIChatFade(float LineSeconds = 60.f, float BackingSeconds = 8.f);

	/** Open a chat tab: general or combat. */
	UFUNCTION(Exec)
	void BSUITab(FName Tab = NAME_None);

	/** Click the mount button. */
	UFUNCTION(Exec)
	void BSUIMount();

	/**
	 * A left click through Slate at a point of a part, as the mouse would do it: the part's name, then the point
	 * as shares of its rectangle (0.5 0.5 is its middle). The part "screen" is the whole picture.
	 */
	UFUNCTION(Exec)
	void BSUIClick(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	/** The right mouse button at a point of a part, as BSUIClick the left: BSUIRightClick vendor 0.5 0.187 buys one of the first ware. */
	UFUNCTION(Exec)
	void BSUIRightClick(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	/** The left mouse button pressed at a point of a part and held (BSUIRelease lets it go there), through Slate's own
	 *  routing as BSUIClick: a press and its release on either side of a loading screen's lift. */
	UFUNCTION(Exec)
	void BSUIPress(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f);

	UFUNCTION(Exec)
	void BSUIRelease();

	/** A drag from a point of one part to a point of another: BSUIDragTo bag 0.15 0.27 character 0.5 0.5 puts the first bag slot's thing on. */
	UFUNCTION(Exec)
	void BSUIDragTo(FName FromPart = NAME_None, float FromX = 0.5f, float FromY = 0.5f, FName ToPart = NAME_None, float ToX = 0.5f, float ToY = 0.5f);

	/** Open the trade of a person by design id as a talk with no quest business does (npc_ossenka), or close it: BSUIShop none. */
	UFUNCTION(Exec)
	void BSUIShop(FName NpcId = NAME_None);

	/** The rule that skills beyond level 1 wait for a trainer, on or off for this run (combat's bTrainerTeaches), whatever the config says. */
	UFUNCTION(Exec)
	void BSUITrainerRule(int32 On = 1);

	/** Check a word of the trade's state and write an Error if it is not so: BSUIExpect vendor open, trainer closed, chosen it_road_biscuit, count 3, slots 32, worn.main_hand it_emberwing_blade, shake off, hold on, chathas.You_have_learned_Iron_Patience. yes (a chat line has the words), mappiece.marker_quest_available marker_quest_available_map (the piece the maps draw), mappiecegone.pip_quest pip_quest (the same with its replacement missing). */
	UFUNCTION(Exec)
	void BSUIExpect(const FString& What, const FString& Value);

	/** The nearest AI player with a body who is not in the party is asked into it, as the chat's /invite does. */
	UFUNCTION(Exec)
	void BSUIInviteNearest();

	/** Forget which lines of first-time help were shown: each comes once more. On 1 or 0 also sets the settings' switch (it is a user's setting and outlives a test). */
	UFUNCTION(Exec)
	void BSUIHelpForget(int32 On = -1);

	/** A left click through Slate on a unit's name plate. */
	UFUNCTION(Exec)
	void BSUIClickPlate(const FString& Name = TEXT("nearest"));

	/** The name plates' count since it was begun: how many were drawn, moved up, left out, hidden by the world; how
	 *  often two drawn plates lay on each other; what the work costs a frame. With 1 the count begins again. */
	UFUNCTION(Exec)
	void BSUIPlates(int32 Reset = 0);

	/** Every name plate in the picture whose unit has a body: how far the unit is from the camera, and how high over
	 *  the top of its body the plate hangs, in centimetres of the world: the point it hangs on, and its drawn lower
	 *  edge (a plate pushed up on the screen hangs higher). Then how far apart the heights lie, and everybody whose
	 *  plate differs from the middle one by more than the limit. Task hud-001: one height for everyone. */
	UFUNCTION(Exec)
	void BSUIPlateHeights(float LimitCm = 5.f);

	/** A test's wall: Gap cm before the unit of that name (spaces as underscores), between him and the camera, Width
	 *  across and Height up from his feet. "none" takes the test's walls away. */
	UFUNCTION(Exec)
	void BSUIWall(const FString& Name = TEXT("none"), float Gap = 120.f, float Width = 300.f, float Height = 320.f);

	/** The hero is put Back cm behind the unit named first, on the line from the second through the first, and looks
	 *  along it: in the picture the two stand one behind the other and their plates meet (spaces as underscores). */
	UFUNCTION(Exec)
	void BSUILineUp(const FString& Near, const FString& Far, float Back = 400.f, float Pitch = -12.f);

	/** Place two townspeople, a walking pair, or twenty townspeople in the play camera (pair, walk, crowd, clear). */
	UFUNCTION(Exec)
	void BSUIPlateScene(FName Scene);

	/**
	 * Texts that did not fit where they were drawn and ended in an ellipsis (a bubble, a quest's words, a tooltip, a
	 * name in a narrow column). "start" begins counting and forgets what was counted; "list" prints every such text;
	 * "expect" prints the two counts and writes an error line when more texts lost rows than MostRows or more single
	 * lines were shortened than MostLines (none of either unless more are allowed); "stop" ends the counting and
	 * keeps what was counted. Start it BEFORE what is to be judged appears: a bubble keeps the rows it was given.
	 */
	UFUNCTION(Exec)
	void BSUICuts(FName What = NAME_None, int32 MostRows = 0, int32 MostLines = 0);

	/**
	 * Every creature's and person's name laid out in the target frame's row as the frame does it (BSUIFitTargetName,
	 * polish-002): a creature with its kind and level, a person with a level of two digits. Logs each name that needs a
	 * smaller size or the kind's room, and writes an error line when more than MostCut would still be cut.
	 */
	UFUNCTION(Exec)
	void BSUITargetNames(int32 MostCut = 0);

	/** Watch the name plate of the unit with this name, frame by frame (spaces as underscores; "none" stops): the count begins again. */
	UFUNCTION(Exec)
	void BSUIWatch(const FString& Name = TEXT("none"));

	/**
	 * What the watch counted: frames with the name drawn while the world covered the unit, frames with it missing while
	 * the unit stood in plain view, frames with its quest marker missing, frames with the plate moved up, and how high
	 * the marker's top stood over the head (least, most). An error line when a count is over its limit. Give every argument.
	 */
	UFUNCTION(Exec)
	void BSUIWatchReport(int32 MostCoveredShown = 1000000, int32 MostClearMissing = 1000000, int32 MostMarkerMissing = 1000000, float MostHeightSpread = 1000000.f);

	/** 1: the name plates' rules of before 2 Dec 2026 (a marker's plate is moved and put away like any other; the
	 *  target's plate shows through the world), to measure them beside the new ones. 0: the game's own. */
	UFUNCTION(Exec)
	void BSUIOldPlates(int32 On = 0);

	/** Every mark of the minimap and the map: its name, kind, quests, world place, offset from the hero; where the minimap
	 *  draws it from its middle (design pixels at the present zoom) and what that stands for; its pixel on the map's picture;
	 *  each quest's note; and every open objective that has no place to mark ("unmarked: ..."). */
	UFUNCTION(Exec)
	void BSUIMarks();

	/** Every icon over a person, an animal or a thing, for so many seconds, frame by frame: where it is drawn, how much
	 *  of it shows, and where the top of its body is on the screen; a table in Saved/Icons/<Name>.csv (icons-001). */
	UFUNCTION(Exec)
	void BSUIIconWatch(float Seconds = 10.f, const FString& Name = TEXT("icons"));

	/** Every quest of the log: each place it wants the hero at now is drawn on the minimap, in the place or on the rim
	 *  in its direction. An Error line for each that is not, unless Report is 1 (icons-001). */
	UFUNCTION(Exec)
	void BSUIGoalCheck(int32 Report = 0);

	/** Check a mark whose name or step holds NamePart (spaces as underscores, any case) and write an Error if it is not so:
	 *  "within <cm>": the minimap and the map draw it where it stands from the hero, east and south each within so many cm;
	 *  "quest <quest>": one of its notes is of that quest (supper_round or q_supper_round); "gone <quest>": no such mark's note is;
	 *  "notes <n>": its note lists n quests; "pinned <quest>": the note pinned on the map is this mark's and lists that quest. */
	UFUNCTION(Exec)
	void BSUIExpectMark(const FString& NamePart, FName What, const FString& Value);

	/** Check that exactly Count marks have a note of the quest (supper_round or q_supper_round); an Error if not. */
	UFUNCTION(Exec)
	void BSUIExpectMarks(const FString& Quest, int32 Count = 0);

	/** A left click through Slate at the screen point of the map's mark of that name (spaces as underscores; a mark with a
	 *  quest first): its note is pinned, or taken away if it was pinned. Logs the note's lines. The map must be open, the
	 *  mark in view (zoomed: an Error if not). Moved above 0: the button comes up so many design pixels to the right of
	 *  where it went down (BSUIMapClick Dursh 3 still clicks; BSUIMapClick Oswin 40 drags the map instead). */
	UFUNCTION(Exec)
	void BSUIMapClick(const FString& NamePart, float Moved = 0.f);

	/** Logs where the map draws a point of the world, as a share of its picture across and down (the game's own rule,
	 *  UBSUISubsystem::WorldToMapUV). Tools/Map/check_landmarks.py --game-log holds its pixels against these. */
	UFUNCTION(Exec)
	void BSUIMapPoint(float X = 0.f, float Y = 0.f);

	/** The mouse wheel turned Notches notches (up is positive, in) over a point of a part (its name, then shares of its
	 *  rectangle: "BSUIWheel map 0.1724 0.7085 3"), through Slate as a real wheel; one event a notch. */
	UFUNCTION(Exec)
	void BSUIWheel(FName Part = NAME_None, float ShareX = 0.5f, float ShareY = 0.5f, float Notches = 1.f);

	/** As BSUIDrag, but the pointer moves over Seconds, a step every frame, before the button comes up (to film a drag). */
	UFUNCTION(Exec)
	void BSUIDragSlow(FName Part = NAME_None, float FromX = 0.f, float FromY = 0.f, float ToX = 0.f, float ToY = 0.f, float Seconds = 1.f);

	/**
	 * Check the big map's view (task hud-001) and write PASS, or FAIL as an Error: "zoom <value> <within>" the zoom shown
	 * ("max": UBSUISettings::MapZoomMax); "inside" the part in view lies inside the picture; "pin <x> <y>" remembers the
	 * place under that share of the shown picture, and "stays <px>" says it is drawn there still, within so many design
	 * pixels; "centre <x> <y> <within>" the middle of the part in view, as a share of the whole picture; "shown <mark>
	 * yes|no" a mark's place is in view.
	 */
	UFUNCTION(Exec)
	void BSUIExpectMap(const FString& What, const FString& A = TEXT(""), const FString& B = TEXT(""), const FString& C = TEXT(""));
	/**
	 * The title at the top (a place's, a level's), where it stands now: its words and soft plates against the player's
	 * frame, the party, the target's frame, the minimap, the quest tracker, the toast and the hero on the screen, and
	 * the picture's edges. An Error line for each that it lies on, and one when no title shows (BSUINews.h).
	 */
	UFUNCTION(Exec)
	void BSUITitleCheck();

	/**
	 * The zone's name under the minimap, as it stands now: its rows (one, or two for a name too wide for one), its
	 * size, the plate (grown down by a second row) and the quest tracker's place. An Error line when the hero is in no
	 * region, when a row is cut with an ellipsis, when the plate or the clock's place (as if it showed) lies on the
	 * tracker or goes off the picture; with a region's name ("BSUIZoneCheck The Riftway"), also when the hero is in
	 * another region or the tracker is not shown (BSUINews.h, BSUICheckZone).
	 */
	UFUNCTION(Exec)
	void BSUIZoneCheck(const FString& Region = TEXT(""));

	/**
	 * Every picture an icon slot can ask for: each item's icon as the interface chose it, the skills', the mounts', the
	 * toasts' fixed ones and the creatures', the portraits of every race and sex and their fallbacks, the menu's
	 * buttons, the slots' frames, and every piece of the kit. An Error line, naming it, for each that is not in the kit,
	 * has no picture (a plain box) or is drawn from its PNG file (not imported: a packaged game draws a plain box).
	 * Also lists, as plain lines, the items with no picture of their own and the pictures several items share.
	 */
	UFUNCTION(Exec)
	void BSUIIconCheck();

	/**
	 * The death's toast, looked at (a test looks every half second). "reset" forgets; the first look while the hero
	 * lies dead that sees a toast takes it as the death's notice (its title and start). Each later look while he is
	 * dead must see that same toast with that same start: an Error for a look that sees none (a gap: it went and came
	 * back), another toast over it, or the same title begun again (it blinked); a line that changed under the same
	 * start is counted (the countdown). Looks once he stands again note the toasts they see. "expect <word>" writes an
	 * Error unless at least two looks saw the death's notice, none of the faults above was seen, its line changed at
	 * least once, and a look after he stood saw a toast whose title or line holds the word (the toast that waited).
	 */
	UFUNCTION(Exec)
	void BSUIToastLook(FName What = NAME_None, const FString& Word = TEXT(""));

private:
	UBSUISubsystem* GetSubsystem() const;
	bool CheckPlateScene(const FString& Which);
	TArray<TWeakObjectPtr<ABSNpcCharacter>> PlateSceneBodies;
	bool bWalkerStartedLeft = false;
	/** BSUIToastLook's record: the death's notice it pinned, its last line, and what the looks counted. */
	FString ToastLookTitle;
	FString ToastLookLine;
	double ToastLookStart = -1000.0;
	int32 ToastLooks = 0;
	int32 ToastLookRestarts = 0;
	int32 ToastLookChanges = 0;
	int32 ToastLookGaps = 0;
	int32 ToastLookOthers = 0;
	TArray<FString> ToastLookAfter;
};
