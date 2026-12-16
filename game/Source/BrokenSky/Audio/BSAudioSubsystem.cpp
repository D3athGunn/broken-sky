#include "BSAudioSubsystem.h"
#include "BSAudioCheats.h"
#include "BSHeroCharacter.h"
#include "BrokenSky.h"
#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioMixerDevice.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"

namespace
{
	const TCHAR* GroupName(EBSVoiceGroup Group)
	{
		switch (Group)
		{
		case EBSVoiceGroup::Steps: return TEXT("steps");
		case EBSVoiceGroup::Hooves: return TEXT("hooves");
		case EBSVoiceGroup::Interface: return TEXT("interface");
		case EBSVoiceGroup::Combat: return TEXT("combat");
		default: return TEXT("other");
		}
	}

	const TCHAR* ClassName(EBSAudioClass Class)
	{
		switch (Class)
		{
		case EBSAudioClass::Music: return TEXT("music");
		case EBSAudioClass::Ambience: return TEXT("ambience");
		case EBSAudioClass::Effects: return TEXT("effects");
		case EBSAudioClass::Interface: return TEXT("interface");
		default: return TEXT("master");
		}
	}

	constexpr int32 ClassCount = static_cast<int32>(EBSAudioClass::Count);
}

UBSAudioSubsystem* UBSAudioSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSAudioSubsystem>() : nullptr;
}

bool UBSAudioSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBSAudioSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBSAudioSubsystem, STATGROUP_Tickables);
}

bool UBSAudioSubsystem::HasDevice() const
{
	const UWorld* World = GetWorld();
	return World && World->GetAudioDeviceRaw() != nullptr;
}

FString UBSAudioSubsystem::DescribeDevice() const
{
	const UWorld* World = GetWorld();
	FAudioDevice* Device = World ? World->GetAudioDeviceRaw() : nullptr;
	if (!Device)
	{
		return TEXT("none (-nosound, or the engine made no audio device): sounds are counted, nothing is rendered");
	}
	const Audio::FMixerDevice* Mixer = static_cast<const Audio::FMixerDevice*>(Device);
	const Audio::FAudioPlatformDeviceInfo& Info = Mixer->GetPlatformDeviceInfo();
	// 'Unknown' is the engine's name for no hardware: it then mixes in real time into its null device.
	// The application volume is 0 while the game's window is not in front: the engine mutes it, sounds still count.
	return FString::Printf(TEXT("'%s' channels=%d sample_rate=%d app_volume=%.2f%s"),
		*Info.Name, Info.NumChannels, Info.SampleRate, FApp::GetVolumeMultiplier(), bRecording ? TEXT(" recording") : TEXT(""));
}

void UBSAudioSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Settings = UBSAudioSettings::Get();
	bLogEvents = Settings->bLogEvents;
	Random.Initialize(static_cast<int32>(FPlatformTime::Cycles64() & 0x7fffffff));
	UBSAudioCheats::RegisterWithCheatManagers(&InWorld);

	if (IsRunningDedicatedServer())
	{
		// Online: nobody hears a dedicated server. No sound is loaded and nothing here ticks (the first server check,
		// 1 Dec 2026, found it running the music and the beds with no device).
		UE_LOG(LogBrokenSky, Display, TEXT("Audio: off, this is a dedicated server"));
		return;
	}
	if (!Settings->bEnabled)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Audio: switched off in the settings (BSAudioSettings.bEnabled)"));
		return;
	}

	// The data.
	FString Problem;
	TArray<FString> Warnings;
	const FString AudioFile = FPaths::Combine(FPaths::ProjectContentDir(), Settings->DataFile);
	const FString MountFile = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/mount_clips.json"));
	if (!Data.Load(AudioFile, MountFile, Problem, Warnings))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Audio: %s. The game is silent. Write the file with: python Tools/Audio/make_audio_data.py"), *Problem);
		return;
	}
	for (const FString& Warning : Warnings)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Audio data: %s"), *Warning);
	}

	Muted.Reset();
	for (const FName& Event : Settings->MutedEvents)
	{
		Muted.Add(Event);
	}
	Gains.Reset();
	for (const FBSAudioEventGain& Gain : Settings->EventGains)
	{
		Gains.Add(Gain.Event, Gain.Gain);
	}

	// The mix: the game's levels are the settings', whatever the asset holds.
	MixVolume[static_cast<int32>(EBSAudioClass::Master)] = Settings->MasterVolume;
	MixVolume[static_cast<int32>(EBSAudioClass::Music)] = Settings->MusicVolume;
	MixVolume[static_cast<int32>(EBSAudioClass::Ambience)] = Settings->AmbienceVolume;
	MixVolume[static_cast<int32>(EBSAudioClass::Effects)] = Settings->EffectsVolume;
	MixVolume[static_cast<int32>(EBSAudioClass::Interface)] = Settings->InterfaceVolume;

	Mix = Cast<USoundMix>(Settings->SoundMix.TryLoad());
	const FSoftObjectPath* ClassPaths[ClassCount] = { &Settings->MasterClass, &Settings->MusicClass, &Settings->AmbienceClass, &Settings->EffectsClass, &Settings->InterfaceClass };
	Classes.SetNum(ClassCount);
	int32 ClassesFound = 0;
	for (int32 Index = 0; Index < ClassCount; ++Index)
	{
		Classes[Index] = Cast<USoundClass>(ClassPaths[Index]->TryLoad());
		ClassesFound += Classes[Index] ? 1 : 0;
	}
	if (!Mix || ClassesFound < ClassCount)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Audio: the sound mix or a sound class is missing (%s, %d of %d classes): the class volumes cannot be set. Run Tools/Audio/ue_import_audio.py in the editor."),
			*Settings->SoundMix.ToString(), ClassesFound, ClassCount);
	}
	else
	{
		UGameplayStatics::SetBaseSoundMix(&InWorld, Mix);
		ApplyVolumes(0.f);
	}

	// Every sound the data names, loaded now: the first step must not wait for the disk.
	const double LoadStart = FPlatformTime::Seconds();
	int32 Wanted = 0;
	int32 Loaded = 0;
	auto Preload = [this, &Wanted, &Loaded](const FSoftObjectPath& Path)
	{
		if (!Path.IsNull())
		{
			++Wanted;
			Loaded += LoadSound(Path) ? 1 : 0;
		}
	};
	for (const TPair<FName, FBSAudioEventDef>& Pair : Data.Events)
	{
		Preload(Pair.Value.Sound);
		for (const TPair<FName, FSoftObjectPath>& Variant : Pair.Value.Variants)
		{
			Preload(Variant.Value);
		}
	}
	for (const FBSAudioPlace& Place : Data.Places)
	{
		Preload(Place.Bed);
		Preload(Place.Music);
	}
	for (const FBSAudioEmitter& Emitter : Data.Emitters)
	{
		Preload(Emitter.Sound);
	}

	const FString MapName = InWorld.GetMapName();
	bEmitters = false;
	for (const FString& Word : Settings->EmitterMaps)
	{
		bEmitters |= !Word.IsEmpty() && MapName.Contains(Word);
	}

	Now = 0.0;
	MusicNextStart = Settings->MusicFirstDelay;
	bReady = true;
	BindCombat();
	BindMove();

	UE_LOG(LogBrokenSky, Display, TEXT("Audio: ready. %d events, %d places, %d emitters (%s on %s), %d mounts with hoof times; %d of %d sounds loaded in %.0f ms; data '%s' written %s; device %s"),
		Data.Events.Num(), Data.Places.Num(), Data.Emitters.Num(), bEmitters ? TEXT("on") : TEXT("off"), *MapName, Data.Mounts.Num(), Loaded, Wanted,
		(FPlatformTime::Seconds() - LoadStart) * 1000.0, *Data.Status, *Data.Written, *DescribeDevice());
}

void UBSAudioSubsystem::Deinitialize()
{
	bReady = false;
	for (TPair<FName, TObjectPtr<UAudioComponent>>& Pair : LoopComponents)
	{
		if (Pair.Value)
		{
			Pair.Value->Stop();
		}
	}
	LoopComponents.Reset();
	if (MusicComponent)
	{
		MusicComponent->Stop();
		MusicComponent = nullptr;
	}
	if (WindComponent)
	{
		WindComponent->Stop();
		WindComponent = nullptr;
	}
	bWindSounding = false;
	NextHurtVoice.Reset();
	GlideLandedAt.Reset();
	Heard.Reset();
	Creatures.Reset();
	Loops.Reset();
	Super::Deinitialize();
}

void UBSAudioSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bReady)
	{
		return;
	}
	Now += DeltaTime;

	UpdatePlayer();
	if (Now >= NextHeardRefresh)
	{
		NextHeardRefresh = Now + Settings->AIRefreshSeconds;
		RefreshHeard();
		RefreshCreatures();
		HearHowls();
		// What is remembered of units and heroes that are gone.
		for (auto It = NextHurtVoice.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		for (auto It = GlideLandedAt.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid() || Now - It.Value() > 10.0)
			{
				It.RemoveCurrent();
			}
		}
	}
	for (FBSCreatureSounds& State : Creatures)
	{
		UpdateCreature(State, DeltaTime);
	}
	for (FBSHeroSounds& State : Heard)
	{
		UpdateHero(State, DeltaTime);
	}

	// Sounds whose moment has come.
	for (int32 Index = Pending.Num() - 1; Index >= 0; --Index)
	{
		if (Pending[Index].Time <= Now)
		{
			FBSPendingSound Due = Pending[Index];
			Pending.RemoveAtSwap(Index);
			if (Due.bAtOwner)
			{
				if (const AActor* Owner = Due.Request.Owner.Get())
				{
					Due.Request.Location = Owner->GetActorLocation();
				}
				else
				{
					continue;	// its owner is gone
				}
			}
			Play(Due.Request);
		}
	}
	// A voice is given back at the end its length foretold, or sooner when the component it plays on stops (a cast faded
	// as it ended or broke, a far one cut short) or is gone.
	Voices.RemoveAllSwap([this](const FBSVoice& Voice)
	{
		return Voice.End <= Now || (Voice.bOnComponent && (!Voice.Component.IsValid() || !Voice.Component->IsPlaying()));
	});

	// Skills (sfx-001): every unit's casts heard from its first frame, what units are under, the held sounds' fades.
	BindSkillUnits();
	WatchSkillStates();
	UpdateHeld();

	if (Now >= NextAmbience)
	{
		NextAmbience = Now + Settings->AmbienceRefreshSeconds;
		UpdateAmbience();
	}
	UpdateLoops(DeltaTime);
	UpdateGlideWind(DeltaTime);
	UpdateMusic(DeltaTime);
}

// ------------------------------------------------------------------------------------------------ the mix

float UBSAudioSubsystem::GetClassVolume(EBSAudioClass Class) const
{
	const UBSAudioUserSettings* User = UBSAudioUserSettings::Get();
	UBSAudioUserSettings* Mutable = const_cast<UBSAudioUserSettings*>(User);
	if (Mutable->Mute(Class))
	{
		return 0.f;
	}
	return FMath::Clamp(MixVolume[static_cast<int32>(Class)], 0.f, 1.f) * FMath::Clamp(Mutable->Slider(Class), 0.f, 1.f);
}

void UBSAudioSubsystem::ApplyVolumes(float FadeSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !Mix || Classes.Num() < ClassCount)
	{
		return;
	}
	for (int32 Index = 0; Index < ClassCount; ++Index)
	{
		if (Classes[Index])
		{
			// The master's adjuster reaches its children, so a class is heard at master times its own.
			UGameplayStatics::SetSoundMixClassOverride(World, Mix, Classes[Index], GetClassVolume(static_cast<EBSAudioClass>(Index)), 1.f, FadeSeconds, true);
		}
	}
}

void UBSAudioSubsystem::SetUserVolume(EBSAudioClass Class, float Volume)
{
	if (Class == EBSAudioClass::Count)
	{
		return;
	}
	UBSAudioUserSettings::Get()->Slider(Class) = FMath::Clamp(Volume, 0.f, 1.f);
	ApplyVolumes(Settings ? Settings->VolumeFadeSeconds : 0.f);
}

float UBSAudioSubsystem::GetUserVolume(EBSAudioClass Class) const
{
	return Class == EBSAudioClass::Count ? 0.f : UBSAudioUserSettings::Get()->Slider(Class);
}

void UBSAudioSubsystem::SetMuted(EBSAudioClass Class, bool bMuted)
{
	if (Class == EBSAudioClass::Count)
	{
		return;
	}
	UBSAudioUserSettings::Get()->Mute(Class) = bMuted;
	ApplyVolumes(Settings ? Settings->VolumeFadeSeconds : 0.f);
}

bool UBSAudioSubsystem::IsMuted(EBSAudioClass Class) const
{
	return Class != EBSAudioClass::Count && UBSAudioUserSettings::Get()->Mute(Class);
}

void UBSAudioSubsystem::SaveUserVolumes()
{
	UBSAudioUserSettings::Get()->SaveConfig();
}

void UBSAudioSubsystem::SetMixVolume(EBSAudioClass Class, float Volume)
{
	if (Class == EBSAudioClass::Count)
	{
		return;
	}
	MixVolume[static_cast<int32>(Class)] = FMath::Clamp(Volume, 0.f, 1.f);
	ApplyVolumes(Settings ? Settings->VolumeFadeSeconds : 0.f);
}

// ------------------------------------------------------------------------------------------------ one-shots

USoundBase* UBSAudioSubsystem::LoadSound(const FSoftObjectPath& Path)
{
	if (Path.IsNull())
	{
		return nullptr;
	}
	if (const TObjectPtr<USoundBase>* Known = Sounds.Find(Path))
	{
		return *Known;
	}
	USoundBase* Sound = Cast<USoundBase>(Path.TryLoad());
	if (Sound)
	{
		Sounds.Add(Path, Sound);
	}
	else if (!MissingTold.Contains(Path))
	{
		MissingTold.Add(Path);
		UE_LOG(LogBrokenSky, Error, TEXT("Audio: no sound asset at %s (run Tools/Audio/ue_import_audio.py in the editor, or write the data again)"), *Path.ToString());
	}
	return Sound;
}

void UBSAudioSubsystem::Count(const FString& Key, int32 Add)
{
	Counters.FindOrAdd(Key) += Add;
}

int32 UBSAudioSubsystem::SumCounters(const FString& Prefix) const
{
	int32 Sum = 0;
	const FString WithDot = Prefix + TEXT(".");
	for (const TPair<FString, int32>& Pair : Counters)
	{
		if (Pair.Key == Prefix || Pair.Key.StartsWith(WithDot))
		{
			Sum += Pair.Value;
		}
	}
	return Sum;
}

void UBSAudioSubsystem::ResetCounters()
{
	Counters.Reset();
}

int32 UBSAudioSubsystem::CountVoices(EBSVoiceGroup Group, bool bAIOnly) const
{
	int32 Sounding = 0;
	for (const FBSVoice& Voice : Voices)
	{
		if (Voice.Group == Group && Voice.End > Now && (!bAIOnly || !Voice.bPlayer))
		{
			++Sounding;
		}
	}
	return Sounding;
}

float UBSAudioSubsystem::EventGain(FName Event) const
{
	const float* Gain = Gains.Find(Event);
	return Gain ? *Gain : 1.f;
}

bool UBSAudioSubsystem::Play(const FBSSoundRequest& Request)
{
	if (!bReady)
	{
		return false;
	}
	const FString EventText = Request.Event.ToString();
	const FBSAudioEventDef* Event = Data.Events.Find(Request.Event);
	if (!Event)
	{
		Count(TEXT("out.unknown.") + EventText);
		static TSet<FName> Told;
		if (!Told.Contains(Request.Event))
		{
			Told.Add(Request.Event);
			UE_LOG(LogBrokenSky, Error, TEXT("Audio: no event '%s' in the data (Content/BrokenSky/Data/audio.json)"), *EventText);
		}
		return false;
	}

	// Which asset: the event's one sound, or the one for this ground and gait.
	FSoftObjectPath Path = Event->Sound;
	const bool bOwnVoice = Request.bPlayer && !Request.bCreature;
	FString Key = FString(Request.bCreature ? (EventText.StartsWith(TEXT("creature.")) ? TEXT("") : TEXT("creature.")) : Request.bPlayer ? TEXT("player.") : TEXT("ai.")) + EventText;
	bool bGuessedSurface = false;
	if (Event->Variants.Num() > 0)
	{
		// Ground that says nothing about itself sounds as the event's fallback, and is counted as a guess.
		static const FName Unknown(TEXT("unknown"));
		FName Surface = Request.Surface;
		if (Surface.IsNone() || Surface == Unknown)
		{
			Surface = Event->FallbackSurface;
			bGuessedSurface = true;
		}
		Key += TEXT(".") + Surface.ToString() + TEXT(".") + Request.Gait.ToString();
		if (const FName* Alias = Event->SurfaceAliases.Find(Surface))
		{
			Surface = *Alias;
		}
		const FString GaitText = Request.Gait.ToString();
		const FSoftObjectPath* Found = Event->Variants.Find(FName(*(Surface.ToString() + TEXT(".") + GaitText)));
		if (!Found)
		{
			Found = Event->Variants.Find(FName(*(Event->FallbackSurface.ToString() + TEXT(".") + GaitText)));
		}
		Path = Found ? *Found : FSoftObjectPath();
	}

	// Counted as asked for, whatever becomes of it: this is what a test reads.
	Count(Key);
	if (bGuessedSurface)
	{
		Count(TEXT("surface.guessed"));
	}

	if (Muted.Contains(Request.Event))
	{
		Count(TEXT("out.muted.") + EventText);
		return false;
	}
	if (!bOwnVoice && !Request.bNoLimit)
	{
		const int32 Limit = Request.Group == EBSVoiceGroup::Steps ? Settings->MaxAIStepVoices
			: Request.Group == EBSVoiceGroup::Hooves ? Settings->MaxAIHoofVoices
			: Request.Group == EBSVoiceGroup::Combat ? Settings->MaxAICombatVoices : Settings->MaxAIOtherVoices;
		if (CountVoices(Request.Group, true) >= Limit)
		{
			Count(FString(TEXT("out.limit.")) + GroupName(Request.Group));
			return false;
		}
	}
	if (!Event->Kind.IsNone() && !Request.bNoLimit && (Event->AtOnce > 0 || Event->StartGap > 0.f))
	{
		// No stacking (sfx-001): a kind of sound has its own number at once, the player's own and others' apart.
		int32 Same = 0;
		double Latest = -1.0;
		for (const FBSVoice& Other : Voices)
		{
			if (Other.Kind == Event->Kind && Other.End > Now && Other.bPlayer == bOwnVoice)
			{
				++Same;
				Latest = FMath::Max(Latest, Other.Start);
			}
		}
		if ((Event->AtOnce > 0 && Same >= Event->AtOnce) || (Event->StartGap > 0.f && Latest >= 0.0 && Now - Latest < Event->StartGap))
		{
			Count(TEXT("out.limit.kind.") + Event->Kind.ToString());
			return false;
		}
	}
	USoundBase* Sound = LoadSound(Path);
	if (!Sound)
	{
		Count(TEXT("out.missing.") + EventText);
		return false;
	}

	const float Volume = Event->Volume * Request.Gain * EventGain(Request.Event) * ((Request.bPlayer || Request.bCreature) ? 1.f : Settings->AIVolumeScale);
	const float Pitch = Event->PitchMax > Event->PitchMin ? Random.FRandRange(Event->PitchMin, Event->PitchMax) : Event->PitchMin;

	FBSVoice Voice;
	const float Length = Sound->GetDuration();
	Voice.End = Now + FMath::Clamp((Length < INDEFINITELY_LOOPING_DURATION ? Length : 2.f) / FMath::Max(Pitch, 0.1f), 0.05f, 12.f);
	Voice.Group = Request.Group;
	Voice.bPlayer = bOwnVoice;
	Voice.Kind = Event->Kind;
	Voice.Start = Now;
	if (Request.CutAfter > 0.f)
	{
		Voice.End = FMath::Min(Voice.End, Now + Request.CutAfter + Settings->SkillFarFadeSeconds);
	}
	else if (Request.HoldSeconds > 0.f && Length >= INDEFINITELY_LOOPING_DURATION)
	{
		Voice.End = Now + Request.HoldSeconds + Event->FadeSeconds;
	}
	Voices.Add(Voice);

	UWorld* World = GetWorld();
	if (!HasDevice())
	{
		Count(TEXT("out.nodevice"));
	}
	else if (Request.b2D)
	{
		UGameplayStatics::PlaySound2D(World, Sound, Volume, Pitch);
		Count(TEXT("out.played"));
	}
	else if (Request.AttachTo.IsValid() || Request.bCast || Request.HoldSeconds > 0.f || Request.CutAfter > 0.f)
	{
		// A sound that is carried (a shot in flight, a cast on its user), held for a while or cut short (sfx-001): the
		// subsystem keeps its component and fades it at its moment (UpdateHeld).
		UAudioComponent* Component = nullptr;
		if (USceneComponent* Carrier = Request.AttachTo.Get())
		{
			Component = UGameplayStatics::SpawnSoundAttached(Sound, Carrier, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true,
				Volume, Pitch, 0.f, nullptr, nullptr, true);
		}
		else
		{
			Component = UGameplayStatics::SpawnSoundAtLocation(World, Sound, Request.Location, FRotator::ZeroRotator, Volume, Pitch, 0.f, nullptr, nullptr, true);
		}
		if (!Component)
		{
			// Not made (the engine makes no component for a sound it would not hear): it takes no voice and is not counted
			// as played (the judge, 6 Dec 2026).
			Voices.Pop();
			Count(TEXT("out.unspawned"));
			return false;
		}
		Voices.Last().Component = Component;
		Voices.Last().bOnComponent = true;
		if (Request.bCast || Request.HoldSeconds > 0.f || Request.CutAfter > 0.f)
		{
			FBSHeldSound& Hold = Held.AddDefaulted_GetRef();
			Hold.Component = Component;
			Hold.Unit = Request.Unit;
			Hold.Skill = Request.Skill;
			Hold.bCast = Request.bCast;
			const float Hold1 = Request.HoldSeconds > 0.f ? Request.HoldSeconds : TNumericLimits<float>::Max();
			const float Hold2 = Request.CutAfter > 0.f ? Request.CutAfter : TNumericLimits<float>::Max();
			const float Until = FMath::Min(Hold1, Hold2);
			// A cast with no time of its own (none is) waits for its end; else it fades at its moment.
			Hold.FadeAt = Until < TNumericLimits<float>::Max() ? Now + Until : Now + 60.0;
			Hold.Fade = Request.CutAfter > 0.f && Hold2 <= Hold1 ? Settings->SkillFarFadeSeconds
				: Request.bCast ? Settings->CastEndFadeSeconds : Event->FadeSeconds;
		}
		Count(TEXT("out.played"));
	}
	else
	{
		// The sound's own attenuation (SA_Steps, SA_Mount) does the distance.
		UGameplayStatics::PlaySoundAtLocation(World, Sound, Request.Location, FRotator::ZeroRotator, Volume, Pitch, 0.f, nullptr, nullptr, Request.Owner.Get());
		Count(TEXT("out.played"));
	}

	if (Request.bFar)
	{
		Count(TEXT("out.skill.far"));   // another's skill far off, played as its quieter, shorter self
	}
	if (bLogEvents)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioEvent %.3f %s sound=%s volume=%.2f pitch=%.2f at=%.0f,%.0f,%.0f%s"),
			Now, *Key, *Sound->GetName(), Volume, Pitch, Request.Location.X, Request.Location.Y, Request.Location.Z,
			Request.bFar ? TEXT(" far") : TEXT(""));
	}
	return true;
}

void UBSAudioSubsystem::PlayLater(const FBSSoundRequest& Request, float Delay, bool bAtOwner)
{
	FBSPendingSound Later;
	Later.Time = Now + FMath::Max(Delay, 0.f);
	Later.Request = Request;
	Later.bAtOwner = bAtOwner;
	Pending.Add(Later);
}

void UBSAudioSubsystem::PlayInterfaceSound(const UObject* WorldContext, FName Name)
{
	UBSAudioSubsystem* Audio = Get(WorldContext);
	if (!Audio || Name.IsNone())
	{
		return;
	}
	FBSSoundRequest Request;
	Request.Event = FName(*(TEXT("ui.") + Name.ToString()));
	Request.b2D = true;
	Request.Group = EBSVoiceGroup::Interface;
	Audio->Play(Request);
}

bool UBSAudioSubsystem::PlayEventAt(FName Event, FVector Location)
{
	FBSSoundRequest Request;
	Request.Event = Event;
	Request.Location = Location;
	Request.b2D = Event.ToString().StartsWith(TEXT("ui."));
	Request.Group = Request.b2D ? EBSVoiceGroup::Interface : EBSVoiceGroup::Other;
	if (!Request.b2D && bReady)
	{
		// Whose it is, by where it is: a sound at the player's hero is his own and always plays; anywhere else it is
		// another hero's (a wing opening over the rift), heard only near and under the AI players' limit.
		const ACharacter* Hero = PlayerHero.Get();
		Request.bPlayer = !Hero || FVector::DistSquared(Location, Hero->GetActorLocation()) <= FMath::Square(300.0);
		if (!Request.bPlayer && bHasListener && FVector::DistSquared(Location, ListenerLocation) > FMath::Square(static_cast<double>(Settings->AIEventRadius)))
		{
			Count(TEXT("out.far.") + Event.ToString());
			return false;
		}
	}
	return Play(Request);
}

bool UBSAudioSubsystem::PlayEventFrom(FName Event, const AActor* Who)
{
	if (!Who)
	{
		return false;
	}
	FBSSoundRequest Request;
	Request.Event = Event;
	Request.Location = Who->GetActorLocation();
	Request.Owner = Who;
	Request.Group = EBSVoiceGroup::Other;
	if (bReady)
	{
		const ACharacter* Hero = PlayerHero.Get();
		// The player's own only when his hero is known and is the one named (the judge, 6 Dec: not every actor while none is).
		Request.bPlayer = Hero != nullptr && Hero == Who;
		if (!Request.bPlayer && bHasListener && FVector::DistSquared(Request.Location, ListenerLocation) > FMath::Square(static_cast<double>(Settings->AIEventRadius)))
		{
			Count(TEXT("out.far.") + Event.ToString());
			return false;
		}
	}
	return Play(Request);
}

// ------------------------------------------------------------------------------------------------ the surface

FName UBSAudioSubsystem::SurfaceUnder(const FVector& Point, const AActor* Ignore, FString* OutWhy) const
{
	static const FName Unknown(TEXT("unknown"));
	const UWorld* World = GetWorld();
	if (!World || !Settings)
	{
		return Unknown;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSAudioSurface), false, Ignore);
	Params.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	const FVector Start = Point + FVector(0.f, 0.f, Settings->SurfaceTraceUp);
	const FVector End = Point - FVector(0.f, 0.f, Settings->SurfaceTraceDown);
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		if (OutWhy) { *OutWhy = TEXT("no ground under the point"); }
		return Unknown;
	}

	// 1. The engine's way: the physical material's surface type (the Landscape's paint layers carry one each).
	const UPhysicalMaterial* Material = Hit.PhysMaterial.Get();
	if (Material)
	{
		const int32 Type = static_cast<int32>(Material->SurfaceType.GetValue());
		if (Type >= 1 && Type <= Settings->SurfaceTypeNames.Num())
		{
			if (OutWhy)
			{
				// What was hit is named too: where two grounds lie a few centimetres apart, this says which one answered.
				const AActor* HitActor = Hit.GetActor();
				*OutWhy = FString::Printf(TEXT("physical material %s, surface type %d, on %s at z=%.0f"), *Material->GetName(), Type,
					HitActor ? *HitActor->GetActorNameOrLabel() : TEXT("no actor"), Hit.ImpactPoint.Z);
			}
			return Settings->SurfaceTypeNames[Type - 1];
		}
	}

	// 2. By name: the physical material's, then the mesh's, its first material's and the actor's.
	TArray<FString, TInlineAllocator<4>> Names;
	if (Material && Material != GEngine->DefaultPhysMaterial)
	{
		Names.Add(Material->GetName());
	}
	const UPrimitiveComponent* Component = Hit.GetComponent();
	if (const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Component))
	{
		if (MeshComponent->GetStaticMesh())
		{
			Names.Add(MeshComponent->GetStaticMesh()->GetName());
		}
		if (const UMaterialInterface* Surface = MeshComponent->GetMaterial(0))
		{
			Names.Add(Surface->GetName());
		}
	}
	if (const AActor* Actor = Hit.GetActor())
	{
		Names.Add(Actor->GetName());
	}
	for (const FBSSurfaceNameRule& Rule : Settings->SurfaceNameRules)
	{
		for (const FString& Name : Names)
		{
			if (!Rule.Contains.IsEmpty() && Name.Contains(Rule.Contains))
			{
				if (OutWhy) { *OutWhy = FString::Printf(TEXT("name '%s' holds '%s'"), *Name, *Rule.Contains); }
				return Rule.Surface;
			}
		}
	}
	if (OutWhy)
	{
		*OutWhy = FString::Printf(TEXT("no surface type and no name rule (%s, physical material %s)"),
			Component ? *Component->GetName() : TEXT("no component"), Material ? *Material->GetName() : TEXT("none"));
	}
	return Unknown;
}

// ------------------------------------------------------------------------------------------------ tests

void UBSAudioSubsystem::BuildTestFloor(float Length)
{
	UWorld* World = GetWorld();
	const ACharacter* Hero = PlayerHero.Get();
	if (!World || !Hero || !Settings)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioTestFloor: the player has no hero"));
		return;
	}
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Cube)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAudioTestFloor: no cube mesh"));
		return;
	}
	Length = FMath::Clamp(Length, 200.f, 10000.f);
	const FVector Forward = Hero->GetActorForwardVector().GetSafeNormal2D();
	const float Yaw = Forward.Rotation().Yaw;
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetSimpleCollisionHalfHeight());
	const int32 Count = Settings->SurfaceTypeNames.Num();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// The slab's top is 4 cm over the floor the hero stands on; the first begins two metres ahead of him.
		const FVector Centre = Feet + Forward * (200.f + Length * (Index + 0.5f)) + FVector(0.f, 0.f, 4.f - 10.f);
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AStaticMeshActor* Slab = World->SpawnActor<AStaticMeshActor>(Centre, FRotator(0.f, Yaw, 0.f), Params);
		if (!Slab)
		{
			continue;
		}
		UStaticMeshComponent* Component = Slab->GetStaticMeshComponent();
		Component->SetMobility(EComponentMobility::Movable);
		Component->SetStaticMesh(Cube);
		Slab->SetActorScale3D(FVector(Length / 100.f, 6.f, 0.2f));
		UPhysicalMaterial* Material = NewObject<UPhysicalMaterial>(Slab, *FString::Printf(TEXT("PM_Test_%s"), *Settings->SurfaceTypeNames[Index].ToString()));
		Material->SurfaceType = static_cast<EPhysicalSurface>(Index + 1);
		Component->SetPhysMaterialOverride(Material);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioTestFloor slab %d: %s (surface type %d) from %.0f to %.0f cm ahead"),
			Index, *Settings->SurfaceTypeNames[Index].ToString(), Index + 1, 200.f + Length * Index, 200.f + Length * (Index + 1));
	}
}

bool UBSAudioSubsystem::StartRecording(float ExpectedSeconds)
{
	UWorld* World = GetWorld();
	if (!World || !HasDevice())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSAudioRecord: skipped, no audio device (the game runs with -nosound). For a recording: Tools/run_game.ps1 -Sound"));
		return false;
	}
	// A game whose window is not in front is muted by the engine (the application volume): a test's window seldom
	// is, on a machine where several games run. While it records, the game sounds whether focused or not.
	if (IConsoleVariable* AppVolumeOff = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableAppVolume")))
	{
		AppVolumeBeforeRecording = AppVolumeOff->GetInt();
		AppVolumeOff->Set(1, ECVF_SetByCode);
	}
	UAudioMixerBlueprintLibrary::StartRecordingOutput(World, FMath::Max(ExpectedSeconds, 1.f), nullptr);
	bRecording = true;
	RecordingSince = Now;
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioRecord: recording the master output (device %s)"), *DescribeDevice());
	return true;
}

bool UBSAudioSubsystem::StopRecording(const FString& Name)
{
	UWorld* World = GetWorld();
	if (!World || !bRecording || !HasDevice())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSAudioRecordStop: skipped, nothing is being recorded"));
		return false;
	}
	bRecording = false;
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Audio")));
	IFileManager::Get().MakeDirectory(*Folder, true);
	const FString Clean = FPaths::MakeValidFileName(Name.IsEmpty() ? FString(TEXT("recording")) : Name);
	UAudioMixerBlueprintLibrary::StopRecordingOutputToAnyPath(World, EAudioRecordingExportType::WavFile, Clean, Folder, nullptr, nullptr);
	if (IConsoleVariable* AppVolumeOff = IConsoleManager::Get().FindConsoleVariable(TEXT("au.DisableAppVolume")))
	{
		AppVolumeOff->Set(AppVolumeBeforeRecording, ECVF_SetByCode);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioRecord: %.2f s written to %s/%s.wav (the file is finished a moment after this line)"),
		Now - RecordingSince, *Folder, *Clean);
	return true;
}

void UBSAudioSubsystem::LogStatus() const
{
	if (!bReady)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus not ready (switched off, or no data)"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus device %s"), *DescribeDevice());

	FString Volumes;
	for (int32 Index = 0; Index < ClassCount; ++Index)
	{
		const EBSAudioClass Class = static_cast<EBSAudioClass>(Index);
		Volumes += FString::Printf(TEXT(" %s=%.3f(game %.3f x slider %.2f%s)"), ClassName(Class), GetClassVolume(Class),
			MixVolume[Index], GetUserVolume(Class), IsMuted(Class) ? TEXT(", muted") : TEXT(""));
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus volumes%s mix=%s"), *Volumes, Mix ? *Mix->GetName() : TEXT("none"));

	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus place hero=%s bed=%s music=%s listener=%.0f,%.0f,%.0f heard_heroes=%d"),
		*HeroPlace.ToString(), *BedPlace.ToString(), *MusicPlace.ToString(), ListenerLocation.X, ListenerLocation.Y, ListenerLocation.Z, Heard.Num());

	for (const FBSAudioLoop& Loop : Loops)
	{
		const TObjectPtr<UAudioComponent>* Component = LoopComponents.Find(Loop.Id);
		const bool bEngine = Component && *Component && (*Component)->IsPlaying();
		if (Loop.Emitter != INDEX_NONE)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus emitter %s sounding=%d engine_playing=%d distance_m=%.1f gain=%.3f level=%.2f sound=%s"),
				*Loop.Id.ToString(), Loop.bSounding ? 1 : 0, bEngine ? 1 : 0, Loop.Distance / 100.f,
				Loop.bSounding ? EmitterGain(Data.Emitters[Loop.Emitter], Loop.Distance) : 0.f, Loop.Level, *Loop.Sound.GetAssetName());
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus bed %s sounding=%d engine_playing=%d gain=%.3f target=%.0f at_s=%.1f sound=%s"),
				*Loop.Id.ToString(), Loop.bSounding ? 1 : 0, bEngine ? 1 : 0, Loop.Gain, Loop.Target,
				Loop.bSounding && Loop.Length > 0.f ? FMath::Fmod(Loop.StartOffset + (Now - Loop.StartedAt), Loop.Length) : 0.f, *Loop.Sound.GetAssetName());
		}
	}

	const TCHAR* StateText = MusicState == EBSMusicState::Playing ? TEXT("playing") : MusicState == EBSMusicState::FadingOut ? TEXT("fading_out") : TEXT("waiting");
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus music state=%s theme=%s at_s=%.1f of=%.1f gain=%.2f next_start_in_s=%.1f plays=%d held_place=%s engine_playing=%d"),
		StateText, MusicTheme.IsNull() ? TEXT("none") : *MusicTheme.GetAssetName(),
		MusicState == EBSMusicState::Waiting ? 0.0 : Now - MusicStartedAt, MusicState == EBSMusicState::Waiting ? 0.0 : MusicEndsAt - MusicStartedAt,
		MusicGain, MusicState == EBSMusicState::Waiting ? FMath::Max(MusicNextStart - Now, 0.0) : 0.0, MusicPlays,
		*MusicHeldPlace.ToString(), MusicComponent && MusicComponent->IsPlaying() ? 1 : 0);

	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus voices steps=%d hooves=%d other=%d interface=%d (of them AI players: steps=%d of %d, hooves=%d of %d, other=%d of %d) waiting=%d"),
		CountVoices(EBSVoiceGroup::Steps, false), CountVoices(EBSVoiceGroup::Hooves, false), CountVoices(EBSVoiceGroup::Other, false), CountVoices(EBSVoiceGroup::Interface, false),
		CountVoices(EBSVoiceGroup::Steps, true), Settings->MaxAIStepVoices, CountVoices(EBSVoiceGroup::Hooves, true), Settings->MaxAIHoofVoices,
		CountVoices(EBSVoiceGroup::Other, true), Settings->MaxAIOtherVoices, Pending.Num());
	UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus fights voices=%d (of them others': %d of %d) glider_wind sounding=%d level=%.3f pitch=%.3f"),
		CountVoices(EBSVoiceGroup::Combat, false), CountVoices(EBSVoiceGroup::Combat, true), Settings->MaxAICombatVoices,
		bWindSounding ? 1 : 0, GetGlideWindLevel(), GetGlideWindPitch());

	TArray<FString> Keys;
	Counters.GetKeys(Keys);
	Keys.Sort();
	for (const FString& Key : Keys)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus counter %s=%d"), *Key, Counters[Key]);
	}
	if (Keys.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioStatus counter (none: nothing was asked for since the last reset)"));
	}
}
