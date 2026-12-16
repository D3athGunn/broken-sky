#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CheatManager.h"
#include "BSAudioCheats.generated.h"

class UBSAudioSubsystem;

/**
 * The sound's test and tuning commands, on the console and in test scripts (Tools/Tests/audio_*.txt).
 * An extension of the cheat manager: there in development builds, gone in shipping. Results go to LogBrokenSky.
 * Pass every parameter in a test script: a packaged build refuses a bare command.
 * A class is master, music, ambience, effects or interface (or all, where it says so).
 */
UCLASS()
class BROKENSKY_API UBSAudioCheats : public UCheatManagerExtension
{
	GENERATED_BODY()

public:
	/** Adds these commands to the cheat managers of World now and to every one made later. Safe to call more than once. */
	static void RegisterWithCheatManagers(UWorld* World);

	/** Print the device, the volumes, the place, every bed, emitter and the music, the voices and every counter. */
	UFUNCTION(Exec)
	void BSAudioStatus();

	/** Forget every counter (a test counts from here). */
	UFUNCTION(Exec)
	void BSAudioReset();

	/**
	 * Check a counter: the sum of every counter that is Counter or starts with "Counter." must be Min to Max.
	 * Logs "BSAudioExpect PASS" or an error line "BSAudioExpect FAIL", which fails the test run.
	 * Examples: player.hero.step.dirt.run, player.hero.step, ai.hero.step, out.limit.steps, music.start.
	 */
	UFUNCTION(Exec)
	void BSAudioExpect(const FString& Counter, int32 Min = 1, int32 Max = 1000000);

	/**
	 * Check what a loop is played at now, 0 to 1: a bed's share of the crossfade (bed.SW_BedDawngladeDay), an
	 * emitter's share by distance (fountain, mill_wheel, mill_stream, great_fall_near, great_fall_far), the music's
	 * fade (music). 0 when it does not sound. PASS or an error line FAIL.
	 */
	UFUNCTION(Exec)
	void BSAudioExpectGain(FName Loop = NAME_None, float Min = 0.f, float Max = 1.f);

	/** Check a word of the state: place.hero, place.bed, place.music, music.theme (an asset's name or none), music.state. */
	UFUNCTION(Exec)
	void BSAudioExpectIs(const FString& Key, const FString& Value);

	/** The player's slider of a class, 0 to 1. */
	UFUNCTION(Exec)
	void BSAudioVolume(const FString& Class, float Volume = 1.f);

	/** Mute (1) or unmute (0) a class, or all. */
	UFUNCTION(Exec)
	void BSAudioMute(const FString& Class, int32 On = 1);

	/** The game's own level of a class for this session, 0 to 1 (the lasting value is in DefaultGame.ini). */
	UFUNCTION(Exec)
	void BSAudioMix(const FString& Class, float Volume = 0.5f);

	/** Keep the sliders and mutes (GameUserSettings.ini). */
	UFUNCTION(Exec)
	void BSAudioSave();

	/** Write every sound to the log as it is asked for: 1 on, 0 off. */
	UFUNCTION(Exec)
	void BSAudioLog(int32 On = 1);

	/** Play an interface sound by name (click, hover, window_open, quest_done, ...). */
	UFUNCTION(Exec)
	void BSAudioUI(FName Name = NAME_None);

	/** Play any event at the hero (mount.whinny, hero.land, glider.open, ...). */
	UFUNCTION(Exec)
	void BSAudioPlay(FName Event = NAME_None);

	/**
	 * The sound of one blow by the player's hero on his target, as combat would report it, with no damage done:
	 * his class's weapon, and with 1 a critical blow (the game's own are one in twenty). For tests and for tuning by ear.
	 */
	UFUNCTION(Exec)
	void BSAudioBlow(int32 Critical = 0);

	/** Print the ground under the hero as a step would hear it, and why. */
	UFUNCTION(Exec)
	void BSAudioSurface();

	/**
	 * Print the ground at a point of the world as a step there would hear it (the trace runs from 60 cm above Z to
	 * 140 cm below it, so a roof over the point is not in the way). With a surface name as the fourth word it is a
	 * check: PASS, or an error line FAIL.
	 */
	UFUNCTION(Exec)
	void BSAudioSurfaceAt(float X = 0.f, float Y = 0.f, float Z = 0.f, FName Expect = NAME_None);

	/** Four slabs in front of the hero, one per surface in the settings' order, each Length centimetres long. */
	UFUNCTION(Exec)
	void BSAudioTestFloor(float Length = 1200.f);

	/** Start recording the game's own output; Seconds is how long it is expected to run. Needs a game with sound (-Sound). */
	UFUNCTION(Exec)
	void BSAudioRecord(float Seconds = 30.f);

	/** Stop recording and write Saved/Audio/<Name>.wav. */
	UFUNCTION(Exec)
	void BSAudioRecordStop(const FString& Name = TEXT("recording"));

	/** Hold the music of a place (title, dawnglade, riftway, highcrown, glide); none gives it back to the hero's place. */
	UFUNCTION(Exec)
	void BSAudioMusicPlace(FName Place = NAME_None);

	/** Jump the playing theme to this many seconds before its end. */
	UFUNCTION(Exec)
	void BSAudioMusicSeek(float SecondsBeforeEnd = 5.f);

	/** The silences between themes, for a test; -1 -1 gives the settings' back. */
	UFUNCTION(Exec)
	void BSAudioMusicPauses(float MinSeconds = 2.f, float MaxSeconds = 3.f);

private:
	UBSAudioSubsystem* GetSubsystem() const;
};
