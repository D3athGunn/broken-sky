// Ambience and music: one bed by the place the hero is in, emitters that come from a place, one theme by place.

#include "BSAudioSubsystem.h"
#include "BrokenSky.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace
{
	/** A loop is never sent quieter than this share of its level while it sounds: the engine drops what it takes for silence. */
	constexpr float LoopFloor = 0.01f;
}

// ------------------------------------------------------------------------------------------------ loops

FBSAudioLoop& UBSAudioSubsystem::FindOrAddLoop(FName Id, const FSoftObjectPath& Sound)
{
	if (FBSAudioLoop* Known = Loops.FindByPredicate([Id](const FBSAudioLoop& Loop) { return Loop.Id == Id; }))
	{
		return *Known;
	}
	FBSAudioLoop& Loop = Loops.AddDefaulted_GetRef();
	Loop.Id = Id;
	Loop.Sound = Sound;
	return Loop;
}

float UBSAudioSubsystem::EmitterGain(const FBSAudioEmitter& Emitter, float Distance) const
{
	// The engine's "natural sound" curve, as the component is told to use it: decibels fall evenly over the falloff.
	const float Share = FMath::Clamp((Distance - Emitter.Inner) / FMath::Max(Emitter.Falloff, 1.f), 0.f, 1.f);
	return Share >= 1.f ? 0.f : FMath::Pow(10.f, Settings->EmitterFloorDb * Share / 20.f);
}

float UBSAudioSubsystem::GetLoopGain(FName Id) const
{
	static const FName Music(TEXT("music"));
	if (Id == Music)
	{
		return MusicState == EBSMusicState::Waiting ? 0.f : FMath::Clamp(MusicGain, 0.f, 1.f);
	}
	// The wind in the player's wing: what it is played at, and (as "glider.wind.pitch") its pitch.
	static const FName GliderWind(TEXT("glider.wind"));
	static const FName GliderWindPitch(TEXT("glider.wind.pitch"));
	if (Id == GliderWind)
	{
		return GetGlideWindLevel();
	}
	if (Id == GliderWindPitch)
	{
		return GetGlideWindPitch();
	}
	const FBSAudioLoop* Loop = Loops.FindByPredicate([Id](const FBSAudioLoop& Known) { return Known.Id == Id; });
	if (!Loop || !Loop->bSounding)
	{
		return 0.f;
	}
	if (Loop->Emitter != INDEX_NONE && Data.Emitters.IsValidIndex(Loop->Emitter))
	{
		return Loop->Gain * EmitterGain(Data.Emitters[Loop->Emitter], Loop->Distance);
	}
	return Loop->Gain;
}

FString UBSAudioSubsystem::GetStateWord(const FString& Key) const
{
	if (Key == TEXT("place.hero")) { return HeroPlace.ToString(); }
	if (Key == TEXT("place.bed")) { return BedPlace.ToString(); }
	if (Key == TEXT("place.music")) { return MusicPlace.ToString(); }
	if (Key == TEXT("music.theme")) { return MusicState == EBSMusicState::Waiting || MusicTheme.IsNull() ? FString(TEXT("none")) : MusicTheme.GetAssetName(); }
	if (Key == TEXT("music.state"))
	{
		return MusicState == EBSMusicState::Playing ? TEXT("playing") : MusicState == EBSMusicState::FadingOut ? TEXT("fading_out") : TEXT("waiting");
	}
	return FString(TEXT("?"));
}

void UBSAudioSubsystem::StartLoop(FBSAudioLoop& Loop, bool bRandomStart)
{
	USoundBase* Sound = LoadSound(Loop.Sound);
	Loop.bSounding = true;
	Loop.StartedAt = Now;
	Loop.SentVolume = -1.f;
	// A looping wave says "endless" when asked how long it plays; its own length is kept beside that.
	const float Length = Sound ? Sound->Duration : 0.f;
	Loop.Length = Length < INDEFINITELY_LOOPING_DURATION ? Length : 0.f;
	// A loop starts at a random second, so two visits to a place do not begin alike.
	Loop.StartOffset = (bRandomStart && Loop.Length > 2.f) ? Random.FRandRange(0.f, Loop.Length - 1.f) : 0.f;
	Count(TEXT("loop.start.") + Loop.Id.ToString());
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioLoop %.2f start %s sound=%s from_s=%.1f"), Now, *Loop.Id.ToString(), *Loop.Sound.GetAssetName(), Loop.StartOffset);

	UWorld* World = GetWorld();
	if (!Sound || !World || !HasDevice())
	{
		return;
	}
	const float Volume = FMath::Max(Loop.Level * LoopFloor, 0.0001f);
	UAudioComponent* Component = nullptr;
	if (Loop.Emitter != INDEX_NONE && Data.Emitters.IsValidIndex(Loop.Emitter))
	{
		const FBSAudioEmitter& Emitter = Data.Emitters[Loop.Emitter];
		Component = UGameplayStatics::SpawnSoundAtLocation(World, Sound, Loop.At, FRotator::ZeroRotator, Volume, Loop.Pitch, Loop.StartOffset, nullptr, nullptr, false);
		if (Component)
		{
			// Fades with distance from the nearest point, is not panned: the numbers are the data's, not the asset's.
			FSoundAttenuationSettings Attenuation;
			Attenuation.bAttenuate = true;
			Attenuation.bSpatialize = false;
			Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
			Attenuation.AttenuationShape = EAttenuationShape::Sphere;
			Attenuation.AttenuationShapeExtents = FVector(Emitter.Inner, 0.f, 0.f);
			Attenuation.FalloffDistance = Emitter.Falloff;
			Attenuation.dBAttenuationAtMax = Settings->EmitterFloorDb;
			Component->AdjustAttenuation(Attenuation);
		}
	}
	else
	{
		Component = UGameplayStatics::SpawnSound2D(World, Sound, Volume, Loop.Pitch, Loop.StartOffset, nullptr, false, false);
	}
	if (Component)
	{
		LoopComponents.Add(Loop.Id, Component);
		Loop.SentVolume = Volume;
	}
}

void UBSAudioSubsystem::StopLoop(FBSAudioLoop& Loop)
{
	Loop.bSounding = false;
	Loop.Gain = 0.f;
	Count(TEXT("loop.stop.") + Loop.Id.ToString());
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioLoop %.2f stop %s after %.1f s"), Now, *Loop.Id.ToString(), Now - Loop.StartedAt);
	TObjectPtr<UAudioComponent> Component;
	if (LoopComponents.RemoveAndCopyValue(Loop.Id, Component) && Component)
	{
		Component->Stop();
		Component->DestroyComponent();
	}
}

void UBSAudioSubsystem::SendLoopVolume(FBSAudioLoop& Loop, bool bForce)
{
	const TObjectPtr<UAudioComponent>* Component = LoopComponents.Find(Loop.Id);
	if (!Component || !*Component)
	{
		return;
	}
	// The square root of the gain: two beds crossing keep the same power between them.
	const float Volume = FMath::Max(Loop.Level * FMath::Sqrt(FMath::Clamp(Loop.Gain, 0.f, 1.f)), Loop.Level * LoopFloor);
	if (bForce || FMath::Abs(Volume - Loop.SentVolume) > 0.004f)
	{
		(*Component)->SetVolumeMultiplier(Volume);
		Loop.SentVolume = Volume;
	}
}

void UBSAudioSubsystem::UpdateLoops(float DeltaTime)
{
	for (FBSAudioLoop& Loop : Loops)
	{
		if (Loop.Target > 0.f && !Loop.bSounding)
		{
			// Every loop starts somewhere in itself: three emitters share one recording and must not start as one.
			StartLoop(Loop, true);
		}
		if (!Loop.bSounding)
		{
			continue;
		}
		const float Step = DeltaTime / FMath::Max(Loop.FadeSeconds, 0.05f);
		Loop.Gain = Loop.Gain < Loop.Target ? FMath::Min(Loop.Gain + Step, Loop.Target) : FMath::Max(Loop.Gain - Step, Loop.Target);
		if (Loop.Gain <= 0.f && Loop.Target <= 0.f)
		{
			StopLoop(Loop);
			continue;
		}
		SendLoopVolume(Loop, false);
	}
}

// ------------------------------------------------------------------------------------------------ beds and emitters

void UBSAudioSubsystem::UpdateAmbience()
{
	if (!bHasListener)
	{
		return;
	}
	const FBSAudioPlace* Here = Data.PlaceAt(FVector2D(ListenerLocation.X, ListenerLocation.Y));
	HeroPlace = Here ? Here->Id : NAME_None;

	if (!Settings->bAmbience)
	{
		for (FBSAudioLoop& Loop : Loops)
		{
			Loop.Target = 0.f;
		}
		return;
	}

	// The bed: the place must hold for a moment before its bed takes over.
	if (HeroPlace != BedCandidate)
	{
		BedCandidate = HeroPlace;
		BedCandidateSince = Now;
	}
	if (BedPlace.IsNone() || (BedCandidate != BedPlace && Now - BedCandidateSince >= Settings->BedHoldSeconds))
	{
		if (BedPlace != BedCandidate)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioBed %.2f place %s -> %s"), Now, *BedPlace.ToString(), *BedCandidate.ToString());
			Count(TEXT("bed.change"));
		}
		BedPlace = BedCandidate;
	}
	const FBSAudioPlace* BedOf = Data.FindPlace(BedPlace);
	const FSoftObjectPath Wanted = BedOf ? BedOf->Bed : FSoftObjectPath();
	if (!Wanted.IsNull())
	{
		// Keyed by the sound, so two places with the same bed do not start it twice.
		FBSAudioLoop& Bed = FindOrAddLoop(FName(*(TEXT("bed.") + Wanted.GetAssetName())), Wanted);
		Bed.FadeSeconds = Settings->BedCrossfadeSeconds;
		Bed.Target = 1.f;
	}
	for (FBSAudioLoop& Loop : Loops)
	{
		if (Loop.Emitter == INDEX_NONE && Loop.Sound != Wanted)
		{
			Loop.Target = 0.f;
		}
	}

	// The emitters: each sounds from its nearest point while the hero is inside its reach.
	for (int32 Index = 0; bEmitters && Index < Data.Emitters.Num(); ++Index)
	{
		const FBSAudioEmitter& Emitter = Data.Emitters[Index];
		const float Reach = Emitter.Inner + Emitter.Falloff;
		FBSAudioLoop& Loop = FindOrAddLoop(Emitter.Id, Emitter.Sound);
		Loop.Emitter = Index;
		Loop.Level = Emitter.Volume * Settings->EmitterVolumeScale;
		Loop.Pitch = Emitter.Pitch;
		Loop.FadeSeconds = 0.5f;
		// Far outside its box nothing has to be searched.
		if (!Loop.bSounding && !Emitter.Bounds.ExpandBy(Reach * Settings->EmitterStopShare).IsInside(ListenerLocation))
		{
			Loop.Distance = static_cast<float>(FMath::Sqrt(Emitter.Bounds.ComputeSquaredDistanceToPoint(ListenerLocation)));
			Loop.Target = 0.f;
			continue;
		}
		Loop.At = Emitter.Nearest(ListenerLocation);
		Loop.Distance = static_cast<float>(FVector::Dist(Loop.At, ListenerLocation));
		if (Loop.Distance <= Reach)
		{
			Loop.Target = 1.f;
		}
		else if (Loop.Distance > Reach * Settings->EmitterStopShare)
		{
			Loop.Target = 0.f;
		}
		if (const TObjectPtr<UAudioComponent>* Component = LoopComponents.Find(Loop.Id))
		{
			if (*Component)
			{
				(*Component)->SetWorldLocation(Loop.At);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ music

void UBSAudioSubsystem::SetMusicPlace(FName PlaceId)
{
	MusicHeldPlace = PlaceId;
}

void UBSAudioSubsystem::SetMusicPauses(float MinSeconds, float MaxSeconds)
{
	MusicPauseMin = MinSeconds;
	MusicPauseMax = FMath::Max(MaxSeconds, MinSeconds);
	if (MusicState == EBSMusicState::Waiting && MinSeconds >= 0.f)
	{
		MusicNextStart = FMath::Min(MusicNextStart, Now + Random.FRandRange(MusicPauseMin, MusicPauseMax));
	}
}

void UBSAudioSubsystem::StartMusic(const FSoftObjectPath& Theme, float StartAt)
{
	USoundBase* Sound = LoadSound(Theme);
	const float Length = Sound ? Sound->GetDuration() : 0.f;
	if (!Sound || Length <= 0.f || Length >= INDEFINITELY_LOOPING_DURATION)
	{
		// Nothing to play: try again later rather than every frame.
		MusicNextStart = Now + 10.0;
		return;
	}
	MusicTheme = Theme;
	MusicStartedAt = Now - StartAt;
	MusicEndsAt = MusicStartedAt + Length;
	MusicGain = 0.f;
	MusicSentVolume = -1.f;
	MusicState = EBSMusicState::Playing;
	++MusicPlays;
	Count(TEXT("music.start.") + Theme.GetAssetName());
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusic %.2f start theme=%s place=%s length_s=%.1f"), Now, *Theme.GetAssetName(), *MusicPlace.ToString(), Length);

	UWorld* World = GetWorld();
	if (World && HasDevice())
	{
		MusicComponent = UGameplayStatics::SpawnSound2D(World, Sound, LoopFloor, 1.f, StartAt, nullptr, false, false);
		MusicSentVolume = LoopFloor;
	}
}

void UBSAudioSubsystem::StopMusic()
{
	if (MusicComponent)
	{
		MusicComponent->Stop();
		MusicComponent->DestroyComponent();
		MusicComponent = nullptr;
	}
	MusicState = EBSMusicState::Waiting;
	MusicGain = 0.f;
}

void UBSAudioSubsystem::SeekMusicToEnd(float SecondsBeforeEnd)
{
	if (MusicState != EBSMusicState::Playing)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSAudioMusicSeek: no theme is playing"));
		return;
	}
	const double Length = MusicEndsAt - MusicStartedAt;
	const float At = static_cast<float>(FMath::Max(Length - FMath::Max(SecondsBeforeEnd, 0.f), 0.0));
	MusicStartedAt = Now - At;
	MusicEndsAt = MusicStartedAt + Length;
	if (MusicComponent)
	{
		MusicComponent->Stop();
		MusicComponent->Play(At);
		MusicSentVolume = -1.f;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusic %.2f seek theme=%s to_s=%.1f of %.1f"), Now, *MusicTheme.GetAssetName(), At, Length);
}

void UBSAudioSubsystem::UpdateMusic(float DeltaTime)
{
	if (!Settings->bMusic)
	{
		if (MusicState != EBSMusicState::Waiting)
		{
			StopMusic();
		}
		return;
	}

	// Whose music: a held place (the title screen, the glide), else the hero's, once he has been there a while.
	const bool bHeld = !MusicHeldPlace.IsNone();
	const FName Wanted = bHeld ? MusicHeldPlace : HeroPlace;
	if (Wanted != MusicCandidate)
	{
		MusicCandidate = Wanted;
		MusicCandidateSince = Now;
	}
	if (MusicPlace.IsNone() || (MusicCandidate != MusicPlace && (bHeld || Now - MusicCandidateSince >= Settings->MusicHoldSeconds)))
	{
		MusicPlace = MusicCandidate;
	}
	const FBSAudioPlace* Place = Data.FindPlace(MusicPlace);
	const FSoftObjectPath Theme = Place ? Place->Music : FSoftObjectPath();
	const bool bTestPauses = MusicPauseMin >= 0.f;

	switch (MusicState)
	{
	case EBSMusicState::Waiting:
		if (Now >= MusicNextStart && !Theme.IsNull())
		{
			StartMusic(Theme, 0.f);
		}
		break;

	case EBSMusicState::Playing:
		MusicGain = FMath::Min(MusicGain + DeltaTime / FMath::Max(Settings->MusicFadeInSeconds, 0.01f), 1.f);
		if (Theme != MusicTheme)
		{
			MusicState = EBSMusicState::FadingOut;
			Count(TEXT("music.place_changed"));
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusic %.2f fading out theme=%s over %.1f s: the place is now %s"),
				Now, *MusicTheme.GetAssetName(), Settings->MusicFadeOutSeconds, *MusicPlace.ToString());
		}
		else if (Now >= MusicEndsAt)
		{
			// The theme ended on its own tail: the bed alone for a while.
			const float Pause = bTestPauses ? Random.FRandRange(MusicPauseMin, MusicPauseMax)
				: Random.FRandRange(Settings->MusicPauseMinSeconds, FMath::Max(Settings->MusicPauseMaxSeconds, Settings->MusicPauseMinSeconds));
			Count(TEXT("music.ended"));
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusic %.2f ended theme=%s; silence for %.1f s"), Now, *MusicTheme.GetAssetName(), Pause);
			StopMusic();
			MusicNextStart = Now + Pause;
		}
		break;

	case EBSMusicState::FadingOut:
		if (Theme == MusicTheme)
		{
			// He came back before it was gone: it comes up again.
			MusicState = EBSMusicState::Playing;
			break;
		}
		MusicGain -= DeltaTime / FMath::Max(Settings->MusicFadeOutSeconds, 0.05f);
		if (MusicGain <= 0.f)
		{
			const float Gap = bTestPauses ? Random.FRandRange(MusicPauseMin, MusicPauseMax)
				: Random.FRandRange(Settings->MusicChangeGapMinSeconds, FMath::Max(Settings->MusicChangeGapMaxSeconds, Settings->MusicChangeGapMinSeconds));
			Count(TEXT("music.faded_out"));
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusic %.2f faded out theme=%s; silence for %.1f s"), Now, *MusicTheme.GetAssetName(), Gap);
			StopMusic();
			MusicNextStart = Now + Gap;
		}
		break;
	}

	// A theme the engine took for silent (the music class muted, a slider at nothing) is ended by it and does not come
	// back by itself: with the class heard again, the theme goes on from where it would be by now. Found on 20 Nov:
	// muting the music and unmuting it left the place without music until the next theme, up to two minutes on.
	if (MusicState != EBSMusicState::Waiting && HasDevice() && Now >= MusicResumeCheck)
	{
		MusicResumeCheck = Now + 0.5;
		const bool bHeard = GetClassVolume(EBSAudioClass::Music) > 0.f && GetClassVolume(EBSAudioClass::Master) > 0.f;
		const float At = static_cast<float>(Now - MusicStartedAt);
		if (bHeard && (!MusicComponent || !MusicComponent->IsPlaying()) && At > 0.5f && Now < MusicEndsAt - 1.0)
		{
			if (MusicComponent)
			{
				MusicComponent->DestroyComponent();
				MusicComponent = nullptr;
			}
			if (USoundBase* Sound = LoadSound(MusicTheme))
			{
				MusicComponent = UGameplayStatics::SpawnSound2D(GetWorld(), Sound, LoopFloor, 1.f, At, nullptr, false, false);
				MusicSentVolume = LoopFloor;
				Count(TEXT("music.resumed"));
				UE_LOG(LogBrokenSky, Display, TEXT("BSAudioMusic %.2f resumed theme=%s at_s=%.1f (it had been ended while silent)"), Now, *MusicTheme.GetAssetName(), At);
			}
		}
	}

	if (MusicComponent && MusicState != EBSMusicState::Waiting)
	{
		// The square of the gain: a fade that the ear takes for even.
		const float Volume = FMath::Max(FMath::Square(FMath::Clamp(MusicGain, 0.f, 1.f)), LoopFloor);
		if (FMath::Abs(Volume - MusicSentVolume) > 0.004f)
		{
			MusicComponent->SetVolumeMultiplier(Volume);
			MusicSentVolume = Volume;
		}
	}
}
