#include "BSAudioCheats.h"
#include "BSAudioSubsystem.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** master, music, ambience, effects, interface; Count for anything else. */
	EBSAudioClass ParseClass(const FString& Text)
	{
		if (Text.Equals(TEXT("master"), ESearchCase::IgnoreCase)) { return EBSAudioClass::Master; }
		if (Text.Equals(TEXT("music"), ESearchCase::IgnoreCase)) { return EBSAudioClass::Music; }
		if (Text.Equals(TEXT("ambience"), ESearchCase::IgnoreCase)) { return EBSAudioClass::Ambience; }
		if (Text.Equals(TEXT("effects"), ESearchCase::IgnoreCase)) { return EBSAudioClass::Effects; }
		if (Text.Equals(TEXT("interface"), ESearchCase::IgnoreCase)) { return EBSAudioClass::Interface; }
		return EBSAudioClass::Count;
	}

	void AddTo(UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSAudioCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSAudioCheats>(Manager));
		}
	}
}

void UBSAudioCheats::RegisterWithCheatManagers(UWorld* World)
{
	static bool bRegistered = false;
	if (!bRegistered)
	{
		bRegistered = true;
		UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda([](UCheatManager* Manager)
		{
			AddTo(Manager);
		}));
	}
	if (World)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (const APlayerController* Controller = It->Get())
			{
				AddTo(Controller->CheatManager);
			}
		}
	}
}

UBSAudioSubsystem* UBSAudioCheats::GetSubsystem() const
{
	UBSAudioSubsystem* Audio = UBSAudioSubsystem::Get(this);
	if (!Audio)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudio: this world has no audio subsystem"));
	}
	return Audio;
}

void UBSAudioCheats::BSAudioStatus()
{
	if (const UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->LogStatus();
	}
}

void UBSAudioCheats::BSAudioReset()
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->ResetCounters();
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioReset: counters at nothing"));
	}
}

void UBSAudioCheats::BSAudioExpect(const FString& Counter, int32 Min, int32 Max)
{
	if (const UBSAudioSubsystem* Audio = GetSubsystem())
	{
		const int32 Sum = Audio->SumCounters(Counter);
		if (Sum >= Min && Sum <= Max)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioExpect PASS %s=%d (wanted %d to %d)"), *Counter, Sum, Min, Max);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAudioExpect FAIL %s=%d (wanted %d to %d)"), *Counter, Sum, Min, Max);
		}
	}
}

void UBSAudioCheats::BSAudioExpectGain(FName Loop, float Min, float Max)
{
	if (const UBSAudioSubsystem* Audio = GetSubsystem())
	{
		const float Gain = Audio->GetLoopGain(Loop);
		if (Gain >= Min - 0.0005f && Gain <= Max + 0.0005f)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioExpectGain PASS %s=%.3f (wanted %.3f to %.3f)"), *Loop.ToString(), Gain, Min, Max);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAudioExpectGain FAIL %s=%.3f (wanted %.3f to %.3f)"), *Loop.ToString(), Gain, Min, Max);
		}
	}
}

void UBSAudioCheats::BSAudioExpectIs(const FString& Key, const FString& Value)
{
	if (const UBSAudioSubsystem* Audio = GetSubsystem())
	{
		const FString Is = Audio->GetStateWord(Key);
		if (Is.Equals(Value, ESearchCase::IgnoreCase))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioExpectIs PASS %s=%s"), *Key, *Is);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAudioExpectIs FAIL %s=%s (wanted %s)"), *Key, *Is, *Value);
		}
	}
}

void UBSAudioCheats::BSAudioVolume(const FString& Class, float Volume)
{
	UBSAudioSubsystem* Audio = GetSubsystem();
	const EBSAudioClass Parsed = ParseClass(Class);
	if (!Audio || Parsed == EBSAudioClass::Count)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioVolume: '%s' is not a class (master, music, ambience, effects, interface)"), *Class);
		return;
	}
	Audio->SetUserVolume(Parsed, Volume);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioVolume %s slider=%.2f plays_at=%.3f"), *Class, Audio->GetUserVolume(Parsed), Audio->GetClassVolume(Parsed));
}

void UBSAudioCheats::BSAudioMute(const FString& Class, int32 On)
{
	UBSAudioSubsystem* Audio = GetSubsystem();
	if (!Audio)
	{
		return;
	}
	if (Class.Equals(TEXT("all"), ESearchCase::IgnoreCase))
	{
		Audio->SetMuted(EBSAudioClass::Master, On != 0);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMute all (the master) muted=%d"), On != 0 ? 1 : 0);
		return;
	}
	const EBSAudioClass Parsed = ParseClass(Class);
	if (Parsed == EBSAudioClass::Count)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioMute: '%s' is not a class (master, music, ambience, effects, interface, all)"), *Class);
		return;
	}
	Audio->SetMuted(Parsed, On != 0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMute %s muted=%d plays_at=%.3f"), *Class, Audio->IsMuted(Parsed) ? 1 : 0, Audio->GetClassVolume(Parsed));
}

void UBSAudioCheats::BSAudioMix(const FString& Class, float Volume)
{
	UBSAudioSubsystem* Audio = GetSubsystem();
	const EBSAudioClass Parsed = ParseClass(Class);
	if (!Audio || Parsed == EBSAudioClass::Count)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioMix: '%s' is not a class (master, music, ambience, effects, interface)"), *Class);
		return;
	}
	Audio->SetMixVolume(Parsed, Volume);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMix %s game_level=%.3f plays_at=%.3f (for this session; the lasting value is in DefaultGame.ini)"),
		*Class, Volume, Audio->GetClassVolume(Parsed));
}

void UBSAudioCheats::BSAudioSave()
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->SaveUserVolumes();
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioSave: sliders and mutes written to GameUserSettings.ini"));
	}
}

void UBSAudioCheats::BSAudioLog(int32 On)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->SetLogEvents(On != 0);
	}
}

void UBSAudioCheats::BSAudioUI(FName Name)
{
	UBSAudioSubsystem::PlayInterfaceSound(this, Name);
}

void UBSAudioCheats::BSAudioPlay(FName Event)
{
	UBSAudioSubsystem* Audio = GetSubsystem();
	const APlayerController* Controller = GetPlayerController();
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (Audio && !Event.IsNone())
	{
		const bool bPlayed = Audio->PlayEventAt(Event, Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioPlay %s: %s"), *Event.ToString(), bPlayed ? TEXT("asked for") : TEXT("not played (unknown, muted or no asset)"));
	}
}

void UBSAudioCheats::BSAudioBlow(int32 Critical)
{
	UBSAudioSubsystem* Audio = GetSubsystem();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	UBSCombatComponent* Target = Player ? Player->GetTarget() : nullptr;
	if (!Audio || !Player || !Target)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioBlow: the player's hero has no target (BSCombatTargetNearest first)"));
		return;
	}
	Audio->HandleCombatHit(Player, Target, 1.f, NAME_None, false, Critical != 0);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioBlow: one %s blow of a %s on %s, sound only"), Critical != 0 ? TEXT("critical") : TEXT("plain"),
		*Player->GetClassId().ToString(), *Target->GetUnitName());
}

void UBSAudioCheats::BSAudioSurface()
{
	const UBSAudioSubsystem* Audio = GetSubsystem();
	const APlayerController* Controller = GetPlayerController();
	const ACharacter* Hero = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	if (!Audio || !Hero)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioSurface: the player has no hero"));
		return;
	}
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FString Why;
	const FName Surface = Audio->SurfaceUnder(Feet, Hero, &Why);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioSurface %s at x=%.0f y=%.0f z=%.0f: %s"), *Surface.ToString(), Feet.X, Feet.Y, Feet.Z, *Why);
}

void UBSAudioCheats::BSAudioSurfaceAt(float X, float Y, float Z, FName Expect)
{
	const UBSAudioSubsystem* Audio = GetSubsystem();
	if (!Audio)
	{
		return;
	}
	FString Why;
	const FName Surface = Audio->SurfaceUnder(FVector(X, Y, Z), nullptr, &Why);
	if (Expect.IsNone())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioSurfaceAt %s at x=%.0f y=%.0f z=%.0f: %s"), *Surface.ToString(), X, Y, Z, *Why);
	}
	else if (Surface == Expect)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioSurfaceAt PASS %s at x=%.0f y=%.0f z=%.0f: %s"), *Surface.ToString(), X, Y, Z, *Why);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioSurfaceAt FAIL %s at x=%.0f y=%.0f z=%.0f (wanted %s): %s"), *Surface.ToString(), X, Y, Z, *Expect.ToString(), *Why);
	}
}

void UBSAudioCheats::BSAudioTestFloor(float Length)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->BuildTestFloor(Length);
	}
}

void UBSAudioCheats::BSAudioRecord(float Seconds)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->StartRecording(Seconds);
	}
}

void UBSAudioCheats::BSAudioRecordStop(const FString& Name)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->StopRecording(Name);
	}
}

void UBSAudioCheats::BSAudioMusicPlace(FName Place)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		const bool bNone = Place.IsNone() || Place == TEXT("none");
		Audio->SetMusicPlace(bNone ? NAME_None : Place);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusicPlace: %s"), bNone ? TEXT("the hero's place decides") : *Place.ToString());
	}
}

void UBSAudioCheats::BSAudioMusicSeek(float SecondsBeforeEnd)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->SeekMusicToEnd(SecondsBeforeEnd);
	}
}

void UBSAudioCheats::BSAudioMusicPauses(float MinSeconds, float MaxSeconds)
{
	if (UBSAudioSubsystem* Audio = GetSubsystem())
	{
		Audio->SetMusicPauses(MinSeconds, MaxSeconds);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusicPauses: %.1f to %.1f s"), MinSeconds, MaxSeconds);
	}
}
