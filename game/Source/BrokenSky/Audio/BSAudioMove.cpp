// The glider: the wind in the wing of the player's hero as a loop whose level and pitch follow his air speed, and a
// landing of its own. The wing's opening and furling are played by the glide component by name (glider.open,
// glider.furl: BSMoveSettings).
// Water: a splash going in, drips coming out and a swimmer's strokes, from the water's own events; and which of
// the two water surfaces a step or a hoof fall is on.

#include "BSAudioSubsystem.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMoveSettings.h"
#include "BSMoveSubsystem.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName EventGliderWind(TEXT("glider.wind"));
	const FName EventGliderLand(TEXT("glider.land"));
}

void UBSAudioSubsystem::BindMove()
{
	if (UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this))
	{
		Move->OnGlideEnded.AddUObject(this, &UBSAudioSubsystem::HandleGlideEnded);
		Move->OnWaterEvent.AddUObject(this, &UBSAudioSubsystem::HandleWaterEvent);
	}
}

// ------------------------------------------------------------------------------------------------ water

void UBSAudioSubsystem::HandleWaterEvent(const FBSWaterReport& Report)
{
	static const FName EventWaterEnter(TEXT("water.enter"));
	static const FName EventWaterEnterBig(TEXT("water.enter.big"));
	static const FName EventWaterLeave(TEXT("water.leave"));
	static const FName EventSwimStroke(TEXT("swim.stroke"));

	const ACharacter* Hero = Report.Hero;
	if (!bReady || !Settings->bWater || !Hero)
	{
		return;
	}
	// A splash by how hard he came in, a stroke by how fast he swims.
	const float ByStrength = FMath::Lerp(Settings->WaterQuietGain, 1.f, FMath::Clamp(Report.Strength, 0.f, 1.f));
	FName Event;
	float Gain = 1.f;
	switch (Report.Kind)
	{
	case EBSWaterEvent::Enter:
		Event = Report.Strength >= UBSMoveSettings::Get()->BigSplashStrength ? EventWaterEnterBig : EventWaterEnter;
		Gain = ByStrength;
		break;
	case EBSWaterEvent::MountLeft:
		Event = EventWaterEnterBig;		// a splash a horse wide
		break;
	case EBSWaterEvent::Leave:
		Event = EventWaterLeave;
		break;
	case EBSWaterEvent::Stroke:
		Event = EventSwimStroke;
		Gain = ByStrength;
		break;
	default:
		return;		// ripples, the float beginning and ending, the lip: nothing to hear
	}
	if (!Data.Events.Contains(Event))
	{
		Count(TEXT("out.unnamed.") + Event.ToString());
		return;
	}
	const bool bPlayer = (Hero == PlayerHero.Get());
	if (!bPlayer && (!bHasListener || FVector::DistSquared(Report.Location, ListenerLocation) > FMath::Square(static_cast<double>(Settings->AIStepRadius))))
	{
		return;
	}
	FBSSoundRequest Request;
	Request.Event = Event;
	Request.Location = Report.Location;
	Request.Owner = Hero;
	Request.bPlayer = bPlayer;
	Request.Gain = Gain;
	Request.Group = EBSVoiceGroup::Other;
	Play(Request);
}

FName UBSAudioSubsystem::WaterSurfaceOf(const ABSHeroCharacter* Hero) const
{
	static const FName Shallow(TEXT("water"));
	static const FName Deep(TEXT("waterdeep"));
	const UBSSwimComponent* Swim = (Hero && Settings->bWater) ? Hero->GetSwimComponent() : nullptr;
	if (!Swim)
	{
		return NAME_None;
	}
	const float Depth = Swim->GetWaterDepth();
	return Depth > Settings->DeepWadeDepth ? Deep : Depth > Settings->WadeDepth ? Shallow : FName();
}

FName UBSAudioSubsystem::WaterSurfaceAt(const FVector& Feet) const
{
	static const FName Shallow(TEXT("water"));
	static const FName Deep(TEXT("waterdeep"));
	const UBSMoveSubsystem* Move = Settings->bWater ? UBSMoveSubsystem::Get(this) : nullptr;
	if (!Move)
	{
		return NAME_None;
	}
	const float Depth = Move->DepthAt(Feet);
	return Depth > Settings->DeepWadeDepth ? Deep : Depth > Settings->WadeDepth ? Shallow : FName();
}

void UBSAudioSubsystem::HandleGlideEnded(const FBSGlideReport& Report)
{
	const ACharacter* Hero = Report.Hero;
	if (!bReady || !Hero || Report.Reason != EBSGlideEnd::Landed || !Data.Events.Contains(EventGliderLand))
	{
		return;
	}
	const bool bPlayer = (Hero == PlayerHero.Get());
	if (!bPlayer && (!bHasListener || FVector::DistSquared(Report.EndLocation, ListenerLocation) > FMath::Square(static_cast<double>(Settings->AIEventRadius))))
	{
		return;
	}
	GlideLandedAt.Add(Hero, Now);
	FBSSoundRequest Request;
	Request.Event = EventGliderLand;
	Request.Location = Report.EndLocation - FVector(0.f, 0.f, Hero->GetSimpleCollisionHalfHeight());
	Request.Owner = Hero;
	Request.bPlayer = bPlayer;
	Request.Group = EBSVoiceGroup::Other;
	Play(Request);
}

bool UBSAudioSubsystem::IsGlideLanding(const ABSHeroCharacter* Hero) const
{
	// The glide's end and the boots' touch are seen by two systems in either order: still gliding as he touches, or
	// landed from a glide a moment ago, both are the glider's landing.
	if (!Hero || !Data.Events.Contains(EventGliderLand))
	{
		return false;
	}
	const UBSGlideComponent* Glide = Hero->GetGlideComponent();
	if (Glide && Glide->IsGliding())
	{
		return true;
	}
	const double* At = GlideLandedAt.Find(Hero);
	return At && Now - *At <= Settings->GlideLandSeconds;
}

void UBSAudioSubsystem::StopGlideWind()
{
	if (bWindSounding)
	{
		Count(TEXT("loop.stop.glider.wind"));
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioLoop %.2f stop glider.wind"), Now);
	}
	bWindSounding = false;
	WindGain = 0.f;
	WindLevel = 0.f;
	if (WindComponent)
	{
		WindComponent->Stop();
		WindComponent->DestroyComponent();
		WindComponent = nullptr;
	}
}

void UBSAudioSubsystem::UpdateGlideWind(float DeltaTime)
{
	const FBSAudioEventDef* Wind = Data.Events.Find(EventGliderWind);
	const UBSGlideComponent* Glide = PlayerHero.IsValid() ? PlayerGlide.Get() : nullptr;
	const bool bGliding = Wind && Wind->bLoop && Settings->bGlideWind && Glide && Glide->IsGliding();
	if (!bGliding && !bWindSounding)
	{
		return;
	}
	if (!Wind)
	{
		StopGlideWind();
		return;
	}

	// Where his air speed lies between the loop's two speeds: 0 at the slowest (a flare), 1 at the fastest (a dive).
	auto ShareOf = [Wind](float Speed)
	{
		return Wind->SpeedMax > Wind->SpeedMin ? FMath::Clamp((Speed - Wind->SpeedMin) / (Wind->SpeedMax - Wind->SpeedMin), 0.f, 1.f) : 1.f;
	};

	if (bGliding && !bWindSounding)
	{
		bWindSounding = true;
		WindGain = 0.f;
		WindSentVolume = WindSentPitch = -1.f;
		// The wing opens into the air he already falls through: the loop begins at that speed's level, not at the slowest.
		WindShare = ShareOf(Glide->GetAirSpeed());
		Count(TEXT("loop.start.glider.wind"));
		UE_LOG(LogBrokenSky, Display, TEXT("BSAudioLoop %.2f start glider.wind sound=%s at_speed=%.0f"), Now, *Wind->Sound.GetAssetName(), Glide->GetAirSpeed());
		USoundBase* Sound = LoadSound(Wind->Sound);
		UWorld* World = GetWorld();
		if (Sound && World && HasDevice())
		{
			const float Length = Sound->Duration < INDEFINITELY_LOOPING_DURATION ? Sound->Duration : 0.f;
			const float From = Length > 2.f ? Random.FRandRange(0.f, Length - 1.f) : 0.f;
			WindComponent = UGameplayStatics::SpawnSound2D(World, Sound, 0.0001f, FMath::Lerp(Wind->SpeedPitch.X, Wind->SpeedPitch.Y, WindShare), From, nullptr, false, false);
		}
	}

	const float Fade = FMath::Max(Wind->FadeSeconds, 0.05f);
	WindGain = bGliding ? FMath::Min(WindGain + DeltaTime / Fade, 1.f) : FMath::Max(WindGain - DeltaTime / Fade, 0.f);
	if (bGliding)
	{
		const float Target = ShareOf(Glide->GetAirSpeed());
		WindShare += (Target - WindShare) * FMath::Min(DeltaTime / FMath::Max(Settings->GlideWindFollowSeconds, 0.01f), 1.f);
	}
	if (!bGliding && WindGain <= 0.f)
	{
		StopGlideWind();
		return;
	}
	WindLevel = Wind->Volume * EventGain(EventGliderWind) * FMath::Lerp(Wind->SpeedVolume.X, Wind->SpeedVolume.Y, WindShare) * WindGain;
	WindPitch = FMath::Lerp(Wind->SpeedPitch.X, Wind->SpeedPitch.Y, WindShare);
	if (WindComponent)
	{
		if (FMath::Abs(WindLevel - WindSentVolume) > 0.004f)
		{
			WindComponent->SetVolumeMultiplier(FMath::Max(WindLevel, 0.0001f));
			WindSentVolume = WindLevel;
		}
		if (FMath::Abs(WindPitch - WindSentPitch) > 0.003f)
		{
			WindComponent->SetPitchMultiplier(WindPitch);
			WindSentPitch = WindPitch;
		}
	}
}
