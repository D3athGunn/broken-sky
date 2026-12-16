#pragma once

#include "CoreMinimal.h"
#include "BSText.h"
#include "Engine/DeveloperSettings.h"
#include "BSLoadingSettings.generated.h"

/**
 * The loading screen's wiring and tuning, as text in Config/DefaultGame.ini under [/Script/BrokenSky.BSLoadingSettings].
 * Its look is the kit's (the interface's tokens, type and pieces); what it shows is named here: the stills, the tips,
 * and which of the game's own texts it may quote. Times are seconds, distances centimetres, sizes design pixels of
 * the 1920 x 1080 sheet.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "The Broken Sky: loading screen"))
class BROKENSKY_API UBSLoadingSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBSLoadingSettings();

	static const UBSLoadingSettings* Get() { return GetDefault<UBSLoadingSettings>(); }

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/**
	 * True: a person's game has the loading screen (the packaged game, or -game without -unattended). False: a
	 * person's game has none. Whatever this says, -BSLoading on the command line switches it on (an unattended run,
	 * which is every test, and the editor's own play have it only so) and -BSNoLoading switches it off.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Loading screen")
	bool bEnabled = true;

	/**
	 * The engine's own on-screen lines ("Preparing Shaders (24)", map warnings, AddOnScreenDebugMessage) are switched
	 * off in the game, packaged or not; -BSScreenMessages on the command line leaves them on (a test that wants them).
	 * The editor's own play is left alone.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Loading screen")
	bool bHideEngineMessages = true;

	// ------------------------------------------------------------------ what it shows

	/**
	 * The stills' folder, under Content: every JPEG and PNG in it is a still (pictures of the game with no interface
	 * on them, one chosen at random each time, never the same twice in a row). A new still is a file dropped in here
	 * and nothing else. Use 16:9, at least 1920 x 1080. The screen crops the picture to fit, with the logo above and
	 * the plate over its bottom quarter, so what matters stands in the middle. The folder is part of the game's data
	 * (staged with BrokenSky/Data). Empty: no folder is read.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	FString StillsFolder = TEXT("BrokenSky/Data/Loading");

	/**
	 * Stills named one by one, beside the folder's: a file under Content that lies elsewhere, or a texture asset
	 * (/Game/BrokenSky/UI/Loading/T_Loading_01). A file the folder already gave is not taken twice. A row that cannot
	 * be read is said once in the log and left out; with no still at all the screen is the cloth alone.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	TArray<FString> Stills;

	/**
	 * The stills with a hero close in them, each named by a piece of its file's name, and whose hero that is. The rule
	 * (22 Nov 2026; the first play: a human knight's first screen showed the light elf, and it read as a mistake): when
	 * the player's own hero is known (the hero he has before him: in the world, behind the title, or saved in his slot)
	 * and is not the stills' hero by race, sex and class, these stills are left out and the screen shows places only.
	 * When his hero is the stills' own, or not known yet (the first start with nothing saved), every still may come.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	TArray<FString> HeroStills;

	/** File names from StillsFolder to show behind Login, in order. The hero pages have their own stage. */
	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	TArray<FString> TitleViews;

	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	FName StillHeroRace = TEXT("light_elf");

	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	FName StillHeroClass = TEXT("cl_knight");

	UPROPERTY(EditAnywhere, Config, Category = "Stills")
	bool bStillHeroFemale = false;

	/** How dark the still is drawn: 1 as it is, 0 black. The words and the logo want it a little under 1. */
	UPROPERTY(EditAnywhere, Config, Category = "Stills", meta = (ClampMin = "0", ClampMax = "1"))
	float StillBrightness = 0.9f;

	/** Room to travel across the picture. Zero keeps the original crop and turns motion off. */
	UPROPERTY(EditAnywhere, Config, Category = "Stills", meta = (ClampMin = "0", ClampMax = "0.3"))
	float StillDrift = 0.04f;

	UPROPERTY(EditAnywhere, Config, Category = "Stills", meta = (ClampMin = "1"))
	float StillDriftSeconds = 24.f;

	/** Tips written here (the keys, the party, the trainer). Each is shown under the label TipLabel. */
	UPROPERTY(EditAnywhere, Config, Category = "Lines")
	TArray<FString> Tips;

	UPROPERTY(EditAnywhere, Config, Category = "Lines")
	FString TipLabel = BSLOC("A word for the road");

	/**
	 * The line of the screen behind which a new hero steps into the world (the screen whose reason is NewHeroReason):
	 * the first steps, in the game's own keys. Empty: a line from the bag, as on every other screen.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Lines")
	FString NewHeroLine = BSLOC("{MoveForward}, {TurnLeft}, {MoveBack} and {TurnRight} walk. Hold a mouse button and move the mouse to look about. {Interact} talks to the person named at the foot of the screen: someone at the gate is calling you.");

	/** The reason of the screen that NewHeroLine is for, as the title gives it (UBSUISubsystem: "Enter the World"). */
	UPROPERTY(EditAnywhere, Config, Category = "Lines")
	FString NewHeroReason = TEXT("Enter the World");

	/**
	 * Lines taken from the game's own data in Content/BrokenSky/Data: what people say (lines.json, with who says it from
	 * npcs.json), what the signs say and what the places are (places.json), what the creatures do before they strike
	 * (creatures.json), the classes (classes.json) and the things in a bag (items.json).
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Lines")
	bool bLinesFromData = true;

	/** A line of the data is used when it is this long: shorter says nothing, longer does not fit three rows. */
	UPROPERTY(EditAnywhere, Config, Category = "Lines", meta = (ClampMin = "1"))
	int32 LineMinLetters = 28;

	UPROPERTY(EditAnywhere, Config, Category = "Lines", meta = (ClampMin = "20"))
	int32 LineMaxLetters = 170;

	/** The plate with the line: its size, and how far its foot is above the picture's foot. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	FVector2D PlateSize = FVector2D(940.0, 148.0);

	UPROPERTY(EditAnywhere, Config, Category = "Look")
	float PlateFromFoot = 84.f;

	/** The gold thread draws itself round the plate in this time, rests, fades and begins again. */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.5"))
	float ThreadDrawSeconds = 2.6f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float ThreadRestSeconds = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0.1"))
	float ThreadFadeSeconds = 0.7f;

	/**
	 * The bar under the plate: how far the world is made. While a level loads it goes on the clock towards BarLoadShare
	 * (the engine says nothing of how far a load is), at 86 percent of it after BarLoadSeconds and never all of it; then
	 * the seven measures of "ready" fill the rest, with a slow creep so that it never stands still; it is full as the
	 * screen lifts.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	bool bShowBar = true;

	/** The seconds a level's load is expected to take on the editor's binaries (the zone: 53.5 s, 22 Nov 2026). */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "1"))
	float BarLoadSeconds = 45.f;

	/**
	 * The same in a cooked (packaged) game, where the zone loads in 3.7 to 4.1 s (22 Nov 2026): with 45 s there the bar
	 * reached 10 percent while the level loaded, stood, then ran to full; with 5 s it is at about half as the level is in.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "1"))
	float BarLoadSecondsCooked = 5.f;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0", ClampMax = "0.95"))
	float BarLoadShare = 0.6f;

	/**
	 * Over the plate, the name of the place the hero is taken to (Enter the World, Continue, standing again far away, a
	 * far move), as the place's banner names it: once he stands there behind the screen it comes in over PlaceFadeSeconds.
	 * The game's start names nothing (the title follows). The place's own banner waits until the screen lifts.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	bool bNamePlace = true;

	UPROPERTY(EditAnywhere, Config, Category = "Look", meta = (ClampMin = "0"))
	float PlaceFadeSeconds = 0.5f;

	/** Design pixels between the name's foot and the plate's top. */
	UPROPERTY(EditAnywhere, Config, Category = "Look")
	float PlaceGap = 12.f;

	// ------------------------------------------------------------------ when it comes and goes

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (ClampMin = "0"))
	float FadeInSeconds = 0.35f;

	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (ClampMin = "0.05"))
	float FadeOutSeconds = 0.7f;

	/** The screen stays whole at least this long once it is up, so that it is never a flash. */
	UPROPERTY(EditAnywhere, Config, Category = "Times", meta = (ClampMin = "0"))
	float MinSeconds = 1.2f;

	/**
	 * "Ready" must hold this long without a break before the screen lifts, and for at least SettleFrames frames drawn:
	 * the measures count what is still being fetched, and a count of nothing must stay nothing while the shadows, the
	 * light and the picture's own smoothing settle behind the screen.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0"))
	float SettleSeconds = 1.0f;

	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0"))
	int32 SettleFrames = 20;

	/** The longest wait at the game's start and after a level was opened; then the screen lifts anyway and the log says what was not ready. */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "1"))
	float MaxWaitStartSeconds = 40.f;

	/** The longest wait after the hero was moved within the level (Enter the World, Continue, standing again, a far move). */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "1"))
	float MaxWaitMoveSeconds = 20.f;

	/**
	 * However often the hero is moved under it, the screen lifts at the latest this long after it was whole (or after its
	 * level was loaded), and the log says what was not ready: a far move under the screen waits for the world anew, but
	 * nothing may hold the screen, and the keys and clicks it swallows, for ever. Never shorter than the wait in force.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "1"))
	float MaxCoverSeconds = 60.f;

	/** The grass counts as grown when the number of tufts on the land has not changed for this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0"))
	float GrassQuietSeconds = 0.6f;

	/** Land on which no grass stands at all (bare land, or grass that has not begun) is waited for this long once all else is ready. */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0"))
	float GrassNoneSeconds = 5.f;

	/** People and creatures count as there when nobody new has appeared within NearDistance of the hero for this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0"))
	float SpawnQuietSeconds = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0"))
	float NearDistance = 12000.f;

	/** How often the costly counts (streaming, grass) are taken while the screen is up. */
	UPROPERTY(EditAnywhere, Config, Category = "Ready", meta = (ClampMin = "0.02"))
	float MeasureEverySeconds = 0.1f;

	/** A hero moved further than this in one frame, by anything but his own speed, was "moved far at once": the screen covers it. */
	UPROPERTY(EditAnywhere, Config, Category = "Far moves", meta = (ClampMin = "100"))
	float FarMoveDistance = 6000.f;

	/** A dead hero who will stand again further away than FarMoveDistance: the screen begins to come this long before he is moved. */
	UPROPERTY(EditAnywhere, Config, Category = "Far moves", meta = (ClampMin = "0"))
	float ReviveLeadSeconds = 0.5f;
};
