// The world's own small effects: dust under hooves and boots, a burst where a body lands, a skid, rings and a wake
// on water, drops off a body that came out of it, and the places that breathe. The pool, the bodies that are followed
// and the standing places; what each looks like is a row of effects.json.

#include "BSEffectsWorld.h"
#include "BSAudioSubsystem.h"
#include "BSEffectsSettings.h"
#include "BSEffectsSubsystem.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSMoveSubsystem.h"
#include "BSSun.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace
{
	const TCHAR* const SurfaceWords[] = { TEXT("dirt"), TEXT("grass"), TEXT("stone"), TEXT("wood"), TEXT("water"), TEXT("other") };
	const TCHAR* const FeetWords[] = { TEXT("boot"), TEXT("hoof"), TEXT("claw"), TEXT("pad") };

	EBSFxSurface SurfaceOf(FName Word)
	{
		static const FName Dirt(TEXT("dirt"));
		static const FName Grass(TEXT("grass"));
		static const FName Stone(TEXT("stone"));
		static const FName Wood(TEXT("wood"));
		static const FName Water(TEXT("water"));
		static const FName Deep(TEXT("waterdeep"));
		return Word == Dirt ? EBSFxSurface::Dirt : Word == Grass ? EBSFxSurface::Grass : Word == Stone ? EBSFxSurface::Stone : Word == Wood ? EBSFxSurface::Wood
			: (Word == Water || Word == Deep) ? EBSFxSurface::Water : EBSFxSurface::Other;
	}

	/** From In.X..In.Y to Out.X..Out.Y, held at both ends. */
	float Map(float Value, float InA, float InB, float OutA, float OutB)
	{
		return FMath::GetMappedRangeValueClamped(FVector2f(InA, InB), FVector2f(OutA, OutB), Value);
	}

	FVector FeetOf(const ACharacter* Hero)
	{
		return Hero->GetActorLocation() - FVector(0.f, 0.f, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}

	/** Has the row's impact a layer the sun lights (dust, spray)? Only then is shade looked for. */
	bool IsLitRow(const FBSFxRow& Row)
	{
		for (const FBSFxLayer& Layer : Row.Part(EBSFxMoment::Impact).Layers)
		{
			if (Layer.bLit)
			{
				return true;
			}
		}
		return false;
	}

	/** Seconds the water's own timed ring waits after a step of the same body made rings. */
	constexpr double RippleAfterStepSeconds = 0.6;
}

// ------------------------------------------------------------------------------------------------ setting up

void UBSEffectsSubsystem::SetupWorld()
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	FBSWorldFx& W = WorldFx;
	W.Motes.Reset();
	W.Motes.Reserve(Settings->MaxWorldMotes);
	for (int32 Feet = 0; Feet < static_cast<int32>(EBSFxFeet::Count); ++Feet)
	{
		for (int32 Surface = 0; Surface < static_cast<int32>(EBSFxSurface::Count); ++Surface)
		{
			W.StepRows[Feet][Surface] = FName(*FString::Printf(TEXT("step_%s_%s"), FeetWords[Feet], SurfaceWords[Surface]));
		}
	}
	for (int32 Surface = 0; Surface < static_cast<int32>(EBSFxSurface::Count); ++Surface)
	{
		W.LandRows[Surface] = FName(*FString::Printf(TEXT("land_%s"), SurfaceWords[Surface]));
		W.SkidRows[Surface] = FName(*FString::Printf(TEXT("skid_%s"), SurfaceWords[Surface]));
		W.HaltRows[Surface] = FName(*FString::Printf(TEXT("halt_%s"), SurfaceWords[Surface]));
	}

	// The zone's one wind is the flora's: what bends a tree bends a chimney's smoke.
	W.Wind = FBSWorldWind();
	float Degrees = 25.f;
	if (const UMaterialParameterCollection* Collection = Cast<UMaterialParameterCollection>(Settings->WindCollection.TryLoad()))
	{
		UWorld* World = GetWorld();
		if (const UMaterialParameterCollectionInstance* Instance = World ? World->GetParameterCollectionInstance(Collection) : nullptr)
		{
			Instance->GetScalarParameterValue(TEXT("WindStrength"), W.Wind.Strength);
			Instance->GetScalarParameterValue(TEXT("WindDirectionDegrees"), Degrees);
			Instance->GetScalarParameterValue(TEXT("GustSize"), W.Wind.GustSize);
			Instance->GetScalarParameterValue(TEXT("GustSpeed"), W.Wind.GustSpeed);
			Instance->GetScalarParameterValue(TEXT("CalmBetweenGusts"), W.Wind.Calm);
			Instance->GetScalarParameterValue(TEXT("WindHighBoost"), W.Wind.HighBoost);
			Instance->GetScalarParameterValue(TEXT("WindHighStartZ"), W.Wind.HighStartZ);
			Instance->GetScalarParameterValue(TEXT("WindHighEndZ"), W.Wind.HighEndZ);
			W.Wind.Source = Collection->GetName();
		}
	}
	W.Wind.Way = FRotator(0.f, Degrees, 0.f).Vector();

	// light-look-001: the sky's sun is a component of the sky's own actor (BSSun).
	W.SunWay = BSSun::Way(GetWorld());
	W.bSetUp = true;
	UE_LOG(LogBrokenSky, Display, TEXT("Effects of the world: at most %d loose pieces; bodies followed within %.0f cm, steps drawn within %.0f cm; the wind is %s (to %.0f degrees, strength %.2f, gusts %.0f cm apart); the sun %s"),
		Settings->MaxWorldMotes, Settings->WorldBodyDistance, Settings->WorldStepDistance, *W.Wind.Source, Degrees, W.Wind.Strength, W.Wind.GustSize,
		W.SunWay.IsZero() ? TEXT("was NOT found: nothing is taken to be in shade") : *FString::Printf(TEXT("stands %.0f degrees high"), FMath::RadiansToDegrees(FMath::Asin(-W.SunWay.Z))));
}

void UBSEffectsSubsystem::BindFootfalls()
{
	if (WorldFx.bBoundSteps)
	{
		return;
	}
	if (UBSAudioSubsystem* Audio = UBSAudioSubsystem::Get(this))
	{
		// The very moment the sound of a boot or a hoof is asked for: the puff and the thud are one event.
		Audio->OnFootfall.AddWeakLambda(this, [this](const FBSFootfall& Fall) { HandleFootfall(Fall); });
		WorldFx.bBoundSteps = true;
	}
}

FVector UBSEffectsSubsystem::WindAt(const FVector& Place) const
{
	// As the flora's material has it (Tools/Flora/ue_import_flora.py): a wave of gusts that travels with the wind.
	const FBSWorldWind& Wind = WorldFx.Wind;
	const float Time = static_cast<float>(WorldFx.Now);
	const float Travel = static_cast<float>(FVector::DotProduct(Place, Wind.Way)) / FMath::Max(Wind.GustSize, 1.f);
	const float Gust = 0.5f + 0.5f * FMath::Sin(UE_TWO_PI * (Travel - Time * Wind.GustSpeed) + 1.3f * FMath::Sin(Time * 0.37f));
	const float High = 1.f + Wind.HighBoost * FMath::Clamp((static_cast<float>(Place.Z) - Wind.HighStartZ) / FMath::Max(Wind.HighEndZ - Wind.HighStartZ, 1.f), 0.f, 1.f);
	return Wind.Way * (UBSEffectsSettings::Get()->WindSpeed * Wind.Strength * High * FMath::Lerp(Wind.Calm, 1.f, Gust));
}

bool UBSEffectsSubsystem::IsInShade(const FVector& Place) const
{
	const UWorld* World = GetWorld();
	if (!World || WorldFx.SunWay.IsZero() || WorldFx.SunWay.Z > -0.05f)
	{
		return false;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSEffectsShade), false);
	const FVector From = Place + FVector(0.f, 0.f, 40.f);
	return World->LineTraceSingleByObjectType(Hit, From, From - WorldFx.SunWay * UBSEffectsSettings::Get()->ShadeTraceLength, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
}

EBSFxSurface UBSEffectsSubsystem::KnownSurface(EBSFxSurface Surface, bool bMount) const
{
	if (Surface != EBSFxSurface::Other)
	{
		return Surface;
	}
	static const FName HeroStep(TEXT("hero.step"));
	static const FName MountStep(TEXT("mount.step"));
	const UBSAudioSubsystem* Audio = UBSAudioSubsystem::Get(this);
	const FBSAudioEventDef* Event = Audio ? Audio->GetData().Events.Find(bMount ? MountStep : HeroStep) : nullptr;
	return Event ? SurfaceOf(Event->FallbackSurface) : EBSFxSurface::Other;
}

EBSFxSurface UBSEffectsSubsystem::SurfaceAt(const FVector& Feet, const AActor* Ignore, bool bMount) const
{
	const UBSAudioSubsystem* Audio = UBSAudioSubsystem::Get(this);
	return Audio ? KnownSurface(SurfaceOf(Audio->SurfaceUnder(Feet, Ignore)), bMount) : EBSFxSurface::Other;
}

EBSFxFeet UBSEffectsSubsystem::FeetKindOf(const AActor* Hero) const
{
	const UBSMountComponent* Mount = Hero ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
	if (!Mount || !Mount->IsMounted())
	{
		return EBSFxFeet::Boot;
	}
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const FName Id = Mount->GetSpec().Id;
	return Settings->ClawMounts.Contains(Id) ? EBSFxFeet::Claw : Settings->PadMounts.Contains(Id) ? EBSFxFeet::Pad : EBSFxFeet::Hoof;
}

FVector UBSEffectsSubsystem::CurrentAt(const FVector& Place, int32* Hint) const
{
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	FBSWaterSample Sample;
	if (Move && Move->WaterAt(Place, Sample, Hint ? *Hint : -1))
	{
		if (Hint)
		{
			*Hint = Sample.Hint;
		}
		return FVector(Sample.Flow.X, Sample.Flow.Y, 0.0) * Sample.CurrentSpeed;
	}
	return FVector::ZeroVector;
}

// ------------------------------------------------------------------------------------------------ the pool

FBSWorldMote* UBSEffectsSubsystem::NewMote(bool bPlayers)
{
	FBSWorldFx& W = WorldFx;
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const int32 Cap = Settings->MaxWorldMotes;
	// The others' pieces (AI players', the places') stop short of the player's reserve; his own may fill the pool.
	const int32 Room = bPlayers ? Cap : FMath::Max(Cap - Settings->PlayerReservedMotes, 0);
	if (W.Motes.Num() < Room)
	{
		++W.Counters.Motes;
		FBSWorldMote& Made = W.Motes.AddDefaulted_GetRef();
		Made.Serial = ++W.MoteSerial;
		W.Counters.PeakMotes = FMath::Max(W.Counters.PeakMotes, W.Motes.Num());
		return &Made;
	}
	++W.Counters.MotesDropped;
	if (!bPlayers)
	{
		return nullptr;
	}
	// The whole pool is full, his reserve too: the piece nearest its end that is not his makes room (a search that only
	// his own pieces filling the reserve can call for).
	int32 Oldest = INDEX_NONE;
	float OldestShare = -1.f;
	for (int32 Index = 0; Index < W.Motes.Num(); ++Index)
	{
		const FBSWorldMote& Each = W.Motes[Index];
		const float Share = Each.Age / FMath::Max(Each.Life, 0.01f);
		if (!Each.bPlayers && Share > OldestShare)
		{
			OldestShare = Share;
			Oldest = Index;
		}
	}
	if (Oldest == INDEX_NONE)
	{
		return nullptr;
	}
	W.Motes[Oldest] = FBSWorldMote();
	W.Motes[Oldest].Serial = ++W.MoteSerial;
	++W.Counters.Motes;
	return &W.Motes[Oldest];
}

int32 UBSEffectsSubsystem::SpawnLayer(const FBSFxRow& Row, const FBSFxLayer& Layer, const FVector& Place, const FVector& Way, float Strength, float Detail, bool bPlayers, const FVector& Carry, float Light, float Fade,
	const FBSWorldStand* From)
{
	if (Layer.Kind != EBSFxKind::Sprite && Layer.Kind != EBSFxKind::Ground && Layer.Kind != EBSFxKind::Crumbs)
	{
		return 0;
	}
	if (Layer.Chance < 1.f && Random.FRand() > Layer.Chance)
	{
		return 0;
	}
	FBSFxCell Cell;
	Atlas.FindCell(Layer.Cell, Cell);
	const FLinearColor Tint = Layer.bOwnTint ? Layer.OwnTint : Row.Colour(Layer.TintKey);
	const FQuat Facing = Way.ToOrientationQuat();
	const FVector Anchor = Layer.Anchor.Offset.IsZero() ? Place : Place + Facing.RotateVector(Layer.Anchor.Offset);
	const FVector Drift = Carry * Layer.Carry;
	const float Lit = Layer.bLit ? Light : 1.f;
	const float Heading = Layer.bHeading ? FMath::Atan2(static_cast<float>(Way.Y), static_cast<float>(Way.X)) : 0.f;
	// Small life has a budget of its own, counted as each piece is made; a piece that cannot be made gives its place back.
	const bool bLife = Layer.Fly != EBSFxFly::None;
	auto GiveBack = [this](const FBSFxLayer& Of)
	{
		FBSWorldFx& W = WorldFx;
		--W.Counters.LifeNow;
		--W.Counters.LifeMade;
		if (int32* Alive = Of.Most > 0 ? W.LifeOfLayer.Find(&Of) : nullptr)
		{
			--*Alive;
		}
	};

	if (Layer.Kind != EBSFxKind::Crumbs)
	{
		if (bLife && !LifeAllowed(Layer))
		{
			return 0;
		}
		FBSWorldMote* Mote = NewMote(bPlayers);
		if (!Mote)
		{
			if (bLife)
			{
				GiveBack(Layer);
			}
			return 0;
		}
		Mote->Layer = &Layer;
		Mote->Cell = Cell;
		Mote->Tint = Tint;
		Mote->Place = Anchor;
		Mote->Normal = FVector::UpVector;
		Mote->Row = Row.Id;
		if (Layer.Kind == EBSFxKind::Ground)
		{
			if (Layer.bFlat)
			{
				Mote->Place.Z += UBSEffectsSettings::Get()->WaterLift;
			}
			else
			{
				// The ground itself: the picture is projected onto it when it is drawn (DrawMotes; ground-001), and
				// the old way lifts it there.
				FVector Ground;
				FVector Normal;
				if (FindGround(Anchor, Ground, Normal))
				{
					Mote->Place = Ground;
					Mote->Normal = Normal;
				}
			}
		}
		Mote->Drift = Drift;
		Mote->Age = -Layer.At;
		Mote->Life = Layer.Life;
		Mote->Roll = Heading + FMath::DegreesToRadians(Layer.Roll) + (Layer.bRollRandom ? Random.FRandRange(0.f, UE_TWO_PI) : 0.f);
		Mote->Spin = FMath::DegreesToRadians(Layer.Spin);
		Mote->Scale = Strength;
		Mote->Light = Lit;
		Mote->Fade = Fade;
		Mote->bPlayers = bPlayers;
		if (bLife)
		{
			BeginLife(*Mote, Layer, Way, From, 0, FVector::ForwardVector, 0.f, 0.f);
		}
		return 1;
	}

	const int32 Number = FMath::Max(FMath::RoundToInt(Layer.Count * Detail), 1);
	const float HalfAngle = FMath::DegreesToRadians(FMath::Clamp(Layer.Spread, 0.f, 180.f));
	// A flock's one way across the sky, its side of the camera and its height: the burst's own.
	FVector BurstWay = FVector::ForwardVector;
	float BurstSide = 0.f;
	float BurstHeight = 0.f;
	if (Layer.Fly == EBSFxFly::Cross)
	{
		// A flock crosses the camera's view: across it (to its right or its left, give or take 25 degrees) and in front of it,
		// half the roam's least to all of it away, so that a still picture may catch it and none flies through the camera.
		const FVector Forward = Sheet.GetCameraForward().GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
		const FVector Across(-Forward.Y, Forward.X, 0.f);
		BurstWay = (Random.FRand() < 0.5f ? Across : -Across).RotateAngleAxis(Random.FRandRange(-25.f, 25.f), FVector::UpVector);
		// BeginLife lays the line at (-Way.Y, Way.X) times the side: the side's sign puts it in front of the camera.
		const FVector Side(-BurstWay.Y, BurstWay.X, 0.f);
		const float Away = Random.FRandRange(0.5f, 1.f) * Layer.Roam.X;
		BurstSide = FVector::DotProduct(Side, Forward) >= 0.0 ? Away : -Away;
		BurstHeight = Random.FRandRange(Layer.Height.X, FMath::Max(Layer.Height.X, Layer.Height.Y));
	}
	int32 Made = 0;
	for (int32 Index = 0; Index < Number; ++Index)
	{
		if (bLife && !LifeAllowed(Layer))
		{
			break;
		}
		FBSWorldMote* Mote = NewMote(bPlayers);
		if (!Mote)
		{
			if (bLife)
			{
				GiveBack(Layer);
			}
			break;
		}
		FVector Throw;
		bool bOnRim = false;
		const float Heading0 = FMath::Atan2(static_cast<float>(Way.Y), static_cast<float>(Way.X));
		switch (Layer.Throw)
		{
		case EBSFxThrow::Up: Throw = Random.VRandCone(FVector::UpVector, HalfAngle); break;
		case EBSFxThrow::Away: Throw = Random.VRandCone(Way, HalfAngle); break;
		case EBSFxThrow::Back: Throw = Random.VRandCone((-Way + FVector(0.f, 0.f, 0.45f)).GetSafeNormal(), HalfAngle); break;
		case EBSFxThrow::Behind: Throw = Random.VRandCone((-Way + FVector(0.f, 0.f, 0.5f)).GetSafeNormal(), HalfAngle); break;
		case EBSFxThrow::Ring:
		{
			// Every way along the ground; with "spokes" only so many ways, evenly round, the first one ahead (a fountain's threads).
			const float Angle = Layer.Spokes > 0 ? Heading0 + Random.RandRange(0, Layer.Spokes - 1) * UE_TWO_PI / Layer.Spokes : Random.FRandRange(0.f, UE_TWO_PI);
			Throw = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.12f).GetSafeNormal();
			bOnRim = Layer.Spokes > 0 && Layer.Radius > 0.f;
			break;
		}
		default: Throw = Random.VRand(); break;
		}
		Mote->Layer = &Layer;
		Mote->Cell = Cell;
		Mote->Tint = Tint;
		Mote->Normal = FVector::UpVector;
		if (bOnRim)
		{
			// It leaves from the rim itself, on its spoke.
			Mote->Place = Anchor + FVector(Throw.X, Throw.Y, 0.0).GetSafeNormal() * Layer.Radius;
		}
		else
		{
			Mote->Place = Anchor + (Layer.Radius > 0.f ? Random.VRand() * Random.FRandRange(0.f, Layer.Radius) * FVector(1.f, 1.f, Layer.bFlat ? 0.f : 1.f) : FVector::ZeroVector);
		}
		Mote->Velocity = Throw * Random.FRandRange(Layer.Speed.X, Layer.Speed.Y) * FMath::Sqrt(FMath::Max(Strength, 0.05f));
		Mote->Drift = Drift;
		Mote->Age = -Layer.At;
		Mote->Life = Random.FRandRange(Layer.Life, Layer.LifeMax);
		Mote->Roll = Random.FRandRange(0.f, UE_TWO_PI);
		Mote->Spin = FMath::DegreesToRadians(Layer.Spin) * (Random.FRand() < 0.5f ? -1.f : 1.f);
		Mote->Scale = Random.FRandRange(0.75f, 1.25f) * Strength;
		Mote->Light = Lit;
		Mote->Fade = Fade;
		Mote->bPlayers = bPlayers;
		if (bLife)
		{
			BeginLife(*Mote, Layer, Way, From, Index, BurstWay, BurstSide, BurstHeight);
			// What needs the sun (a mote in a sunbeam) or shade (a firefly) is made only there; a test's own place shows it anywhere.
			// Shade is where the sun's line meets something or a tree's crown: a wood's leaves have no collision, and the line
			// alone found no shade in Lantern Wood (piece 6: every firefly refused). A mote in a sunbeam needs neither.
			if (Layer.Needs != EBSFxNeeds::Any && !(From && From->bTest)
				&& (IsInShade(Mote->Place) || IsInCrownShadow(Mote->Place)) != (Layer.Needs == EBSFxNeeds::Shade))
			{
				WorldFx.Motes.Pop(EAllowShrinking::No);
				GiveBack(Layer);
				++WorldFx.Counters.LifeRefused;
				continue;
			}
		}
		++Made;
	}
	return Made;
}

bool UBSEffectsSubsystem::TakeAIBudget(int32 Bursts)
{
	FBSWorldFx& W = WorldFx;
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	if (W.Motes.Num() >= Settings->MaxWorldMotes - Settings->PlayerReservedMotes)
	{
		W.Counters.PoolFull += Bursts;
		return false;
	}
	if (W.AIBudget < 1.f)
	{
		W.Counters.OverBudget += Bursts;
		return false;
	}
	// A fall of four hooves may overdraw by three: the next frames pay it back.
	W.AIBudget -= static_cast<float>(Bursts);
	return true;
}

int32 UBSEffectsSubsystem::WorldBurst(FName RowId, const FVector& Place, const FVector& Way, float Strength, bool bPlayers, const FVector& Carry, float Light)
{
	if (!bEnabled || !WorldFx.bSetUp || !Sheet.IsReady())
	{
		return 0;
	}
	const FBSFxRow* Row = GetData().Find(RowId);
	if (!Row || Row->Part(EBSFxMoment::Impact).IsEmpty())
	{
		return 0;
	}
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const float DistanceSquared = static_cast<float>(FVector::DistSquared(Place, CameraPlace));
	if (!bPlayers && DistanceSquared > FMath::Square(Settings->WorldMaxDistance))
	{
		++WorldFx.Counters.TooFar;
		return 0;
	}
	const float Detail = (!bPlayers && DistanceSquared > FMath::Square(Settings->WorldHalfDistance)) ? 0.5f : 1.f;
	const FVector Level = Way.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	// What the sun lights (dust, spray) is dimmer where the sun does not reach: the one material is as bright in shade as
	// in the open. A caller that looked already (a fall of four hooves looks once) says so.
	if (Light < 0.f)
	{
		Light = 1.f;
		if (IsLitRow(*Row) && IsInShade(Place))
		{
			Light = Settings->ShadeLight;
			++WorldFx.Counters.InShade;
		}
	}
	int32 Made = 0;
	for (const FBSFxLayer& Layer : Row->Part(EBSFxMoment::Impact).Layers)
	{
		Made += SpawnLayer(*Row, Layer, Place, Level, Strength, Detail, bPlayers, Carry, Light, 1.f);
	}
	++WorldFx.Counters.Bursts;
	return Made;
}

void UBSEffectsSubsystem::StepMotes(float DeltaTime)
{
	FBSWorldFx& W = WorldFx;
	const float WindEase = FMath::Max(UBSEffectsSettings::Get()->WindEaseSeconds, 0.01f);
	// Small life is counted again every frame: its budget and each layer's "most".
	W.Counters.LifeNow = 0;
	W.LifeOfLayer.Reset();
	for (int32 Index = W.Motes.Num() - 1; Index >= 0; --Index)
	{
		FBSWorldMote& Mote = W.Motes[Index];
		if (Mote.bLife && W.LifeDebug.bFreeze && Mote.Age >= 0.f && Mote.Layer)
		{
			// A test's freeze: it stays where it is, its wings as they are (and it is counted).
			++W.Counters.LifeNow;
			if (Mote.Layer->Most > 0)
			{
				++W.LifeOfLayer.FindOrAdd(Mote.Layer);
			}
			continue;
		}
		Mote.Age += DeltaTime;
		if (Mote.Age < 0.f)
		{
			continue;
		}
		if (Mote.Age >= Mote.Life || !Mote.Layer)
		{
			W.Motes.RemoveAtSwap(Index, EAllowShrinking::No);
			continue;
		}
		const FBSFxLayer& Layer = *Mote.Layer;
		if (Mote.bLife)
		{
			// Gone once the camera is well past its far limit: what lives long (a court's pigeons) comes again with its place.
			if (Mote.Far > 0.f && FVector::DistSquared(Mote.Place, CameraPlace) > FMath::Square(Mote.Far * 1.3f))
			{
				W.Motes.RemoveAtSwap(Index, EAllowShrinking::No);
				continue;
			}
			++W.Counters.LifeNow;
			if (Layer.Most > 0)
			{
				++W.LifeOfLayer.FindOrAdd(&Layer);
			}
			StepLife(Mote, Layer, DeltaTime);
			if (Layer.Wind > 0.f)
			{
				Mote.Place += WindAt(Mote.Place) * (Layer.Wind * FMath::Min(Mote.Age / WindEase, 1.f) * DeltaTime);
			}
			Mote.Roll += Mote.Spin * DeltaTime;
			continue;
		}
		if (Layer.Kind == EBSFxKind::Crumbs)
		{
			Mote.Velocity.Z += Layer.Gravity * DeltaTime;
			Mote.Velocity *= FMath::Exp(-Layer.Drag * DeltaTime);
		}
		Mote.Place += (Mote.Velocity + Mote.Drift) * DeltaTime;
		if (Layer.Wind > 0.f)
		{
			Mote.Place += WindAt(Mote.Place) * (Layer.Wind * FMath::Min(Mote.Age / WindEase, 1.f) * DeltaTime);
		}
		Mote.Roll += Mote.Spin * DeltaTime;
	}
	W.Counters.LifePeak = FMath::Max(W.Counters.LifePeak, W.Counters.LifeNow);
}

void UBSEffectsSubsystem::DrawMotes(int32 Pass)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	FBSWorldCounters& C = WorldFx.Counters;
	const double Began = FPlatformTime::Seconds();
	const int32 QuadsBefore = Sheet.GetQuadsThisFrame();
	ON_SCOPE_EXIT
	{
		C.DrawSeconds += FPlatformTime::Seconds() - Began;
		C.QuadsNow = (Pass == 0 ? 0 : C.QuadsNow) + (Sheet.GetQuadsThisFrame() - QuadsBefore);
		C.PeakQuads = FMath::Max(C.PeakQuads, C.QuadsNow);
	};
	DrawStands(Pass);
	if (Pass == 0)
	{
		C.LifeQuads = 0;
		WorldFx.LifeDrawn.Reset();
	}
	const FBSLifeDebug& Debug = WorldFx.LifeDebug;
	for (const FBSWorldMote& Mote : WorldFx.Motes)
	{
		if (Mote.Age < 0.f || !Mote.Layer)
		{
			continue;
		}
		const FBSFxLayer& Layer = *Mote.Layer;
		const bool bOnGround = Layer.Kind == EBSFxKind::Ground;
		if (bOnGround != (Pass == 0))
		{
			continue;
		}
		const float Lived = Mote.Age / Mote.Life;
		float Alpha = 1.f;
		float Size = 0.f;
		if (Mote.bLife)
		{
			// Small life keeps its size, comes in over "fade_in" and goes over "fade_out" at the end of its life.
			Alpha = Layer.FadeIn > 0.f ? FMath::Min(Mote.Age / Layer.FadeIn, 1.f) : 1.f;
			const float Out = Layer.FadeOut < 0.f ? 1.f : Layer.FadeOut;
			if (Out > 0.f && Mote.Age > Mote.Life - Out)
			{
				Alpha *= FMath::Max(Mote.Life - Mote.Age, 0.f) / Out;
			}
			// What lies on the water (a fish's ring) opens as it lives.
			Size = (Layer.Kind == EBSFxKind::Ground ? FMath::Lerp(Layer.Size.X, Layer.Size.Y, 1.f - FMath::Square(1.f - Lived)) : Layer.Size.X) * Mote.Scale * Debug.SizeScale;
		}
		else if (Layer.Kind == EBSFxKind::Crumbs)
		{
			const float In = Layer.FadeIn > 0.f ? FMath::Min(Mote.Age / Layer.FadeIn, 1.f) : 1.f;
			Alpha = In * (Lived > 0.5f ? (1.f - Lived) / 0.5f : 1.f);
			Size = FMath::Lerp(Layer.Size.X, Layer.Size.Y, Lived) * Mote.Scale;
		}
		else
		{
			const float Out = Layer.FadeOut < 0.f ? Mote.Life * 0.6f : Layer.FadeOut;
			Alpha = Layer.FadeIn > 0.f ? FMath::Min(Mote.Age / Layer.FadeIn, 1.f) : 1.f;
			if (Out > 0.f && Mote.Age > Mote.Life - Out)
			{
				Alpha *= (Mote.Life - Mote.Age) / Out;
			}
			Size = FMath::Lerp(Layer.Size.X, Layer.Size.Y, 1.f - FMath::Square(1.f - Lived)) * Mote.Scale;
		}
		Alpha *= Mote.Fade;
		if (Alpha <= 0.003f || Size <= 0.1f)
		{
			continue;
		}
		FBSFxStyle Style;
		Style.Tint = Mote.Tint;
		Style.Alpha = Alpha;
		Style.Glow = Layer.Glow * Settings->GlowScale * Mote.Light;
		Style.Core = Layer.Core;
		Style.Solid = Layer.Solid;
		Style.Shade = Layer.Shade * Settings->ShadeScale;
		Style.Erode = FMath::Lerp(Layer.Erode.X, Layer.Erode.Y, Lived);
		if (Mote.bLife && Debug.bMarker)
		{
			// A test's marker: one loud colour, opaque, whole, to be counted in a picture.
			Style.Tint = FLinearColor(1.f, 0.f, 1.f);
			Style.Alpha = 1.f;
			Style.Glow = 1.f;
			Style.Core = 0.f;
			Style.Solid = 1.f;
			Style.Shade = 0.f;
			Style.Erode = 0.f;
		}
		const int32 FirstQuad = Sheet.GetQuadsThisFrame();
		if (Mote.bLife && DrawLife(Mote, Layer, Style, Size))
		{
			continue;
		}
		ON_SCOPE_EXIT
		{
			if (Mote.bLife)
			{
				// What the pool's own drawing made of a piece of small life (a firefly, a mote, a fish's ring).
				NoteLifeDrawn(Mote, FirstQuad, Sheet.GetQuadsThisFrame() - FirstQuad, Style.Alpha, Size, -1.f, false);
			}
		};
		if (bOnGround && !Layer.bFlat)
		{
			// ground-001: what lies on the land is projected onto it, as every other flat picture is (a landing's dust
			// ring, a mount's skid: one flat quad sank into uneven ground like the rune circles did). The shape's width
			// lies along its heading, its own aspect across.
			// (Its key and its largest size: what the ground under it asks is kept by the key, checked by its place, and
			// asked for the picture at its largest; the probe measures each picture once, at its largest.)
			const int32 Key = 0x40000000 | static_cast<int32>(Mote.Serial & 0x3fffffffu);
			const float Largest = FMath::Max(Layer.Size.X, Layer.Size.Y) * Mote.Scale * 0.5f;
			if (bGroundProbe)
			{
				const FString What = FString::Printf(TEXT("%s | impact | the sheet's %s"), *Mote.Row.ToString(), *Layer.Cell.ToString());
				AddGroundPicture(Mote.Place, Mote.Normal, Size * 0.5f, Mote.Roll, Mote.Cell, Style, Largest, Key, &What, Layer.Aspect);
			}
			else
			{
				AddGroundPicture(Mote.Place, Mote.Normal, Size * 0.5f, Mote.Roll, Mote.Cell, Style, Largest, Key, nullptr, Layer.Aspect);
			}
		}
		else if (bOnGround)
		{
			// Flat on a water's surface, where its place is: the sheet's own surface quad, with the shape's width along
			// its heading and its own aspect across.
			FVector AxisX = FVector::CrossProduct(FVector::RightVector, Mote.Normal);
			if (!AxisX.Normalize())
			{
				AxisX = FVector::ForwardVector;
			}
			const FVector AxisY = FVector::CrossProduct(Mote.Normal, AxisX);
			float Sin = 0.f;
			float Cos = 1.f;
			FMath::SinCos(&Sin, &Cos, Mote.Roll);
			const FVector Right = (AxisX * Cos + AxisY * Sin) * (Size * 0.5f);
			const FVector Front = (AxisY * Cos - AxisX * Sin) * (Size * 0.5f * Layer.Aspect);
			const FVector Corners[4] = { Mote.Place - Right + Front, Mote.Place + Right + Front, Mote.Place + Right - Front, Mote.Place - Right - Front };
			Sheet.AddQuad(Corners, Mote.Cell, Style);
		}
		else if (Layer.Stretch > 0.f)
		{
			FVector Back = Mote.Velocity * Layer.Stretch;
			if (Back.SizeSquared() < FMath::Square(Size))
			{
				Back = Mote.Velocity.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * Size;
			}
			Sheet.AddAxisQuad(Mote.Place - Back, Mote.Place, Size * 0.5f * Layer.Aspect, Mote.Cell, Style);
		}
		else if (Layer.bUpright)
		{
			// It stands up whatever the camera does (a flame, a splash's crown): it turns about the world's up to face it.
			AddUpright(Mote.Place + FVector(0.0, 0.0, Size * 0.5f * Layer.Aspect * Layer.Foot), Size * 0.5f, Size * 0.5f * Layer.Aspect, Mote.Cell, Style);
		}
		else
		{
			Sheet.AddBillboard(Mote.Place, Size * 0.5f, Size * 0.5f * Layer.Aspect, Mote.Roll, Mote.Cell, Style);
		}
	}
}

// ------------------------------------------------------------------------------------------------ steps and hooves

void UBSEffectsSubsystem::HandleFootfall(const FBSFootfall& Fall)
{
	FBSWorldFx& W = WorldFx;
	const ABSHeroCharacter* Hero = Fall.Hero.Get();
	if (!bEnabled || !W.bSetUp || !Hero || Fall.Num <= 0)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		W.Counters.EventSeconds += FPlatformTime::Seconds() - Began;
		++W.Counters.Events;
	};
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	EBSFxSurface Surface = SurfaceOf(Fall.Surface);
	if (Surface == EBSFxSurface::Other)
	{
		// The sound plays its fallback surface on ground it does not know; the dust goes by the same.
		Surface = KnownSurface(Surface, Fall.bMount);
		W.Counters.Guessed += Fall.Num;
	}
	const int32 Who = Fall.bMount ? 1 : 0;
	const int32 SurfaceIndex = static_cast<int32>(Surface);
	W.Counters.Heard[Who][SurfaceIndex] += Fall.Num;
	int32 Feet = FMath::Min(Fall.Num, 4);
	if (!Fall.bPlayer)
	{
		// An AI player's: nothing far from the camera, and one hoof of the fall where the eye cannot count hooves.
		const double Far = FVector::DistSquared(Fall.Places[0], CameraPlace);
		if (Far > FMath::Square(Settings->WorldStepDistance))
		{
			W.Counters.TooFar += Fall.Num;
			return;
		}
		if (Feet > 1 && Far > FMath::Square(Settings->WorldOneHoofDistance))
		{
			W.Counters.OneHoof += Feet - 1;
			Feet = 1;
		}
	}
	// A body that has just come down made its own burst: the hooves of that landing make no second one.
	FBSWorldBody* Body = FindBody(Hero);
	if (Body && (Body->bWasInAir || W.Now - Body->LandedAt < 0.2))
	{
		return;
	}
	const UBSMountComponent* Mount = Hero->GetMountComponent();
	const bool bRiding = Fall.bMount && Mount && Mount->IsMounted();
	const FVector Velocity = Hero->GetVelocity();
	const float Speed = static_cast<float>(Velocity.Size2D());
	const FVector Way = Speed > 20.f ? Velocity.GetSafeNormal2D() : Hero->GetActorForwardVector().GetSafeNormal2D();
	EBSFxFeet FeetKind = Fall.bMount ? FeetKindOf(Hero) : EBSFxFeet::Boot;
	if (Fall.bMount && FeetKind == EBSFxFeet::Boot)
	{
		FeetKind = EBSFxFeet::Hoof;
	}
	FName RowId = W.StepRows[static_cast<int32>(FeetKind)][SurfaceIndex];
	if (!GetData().Find(RowId) && FeetKind != EBSFxFeet::Boot)
	{
		// A kind of foot with no row of its own on this ground treads like a hoof.
		RowId = W.StepRows[static_cast<int32>(EBSFxFeet::Hoof)][SurfaceIndex];
	}
	const FBSFxRow* Row = GetData().Find(RowId);
	if (!Row)
	{
		return;
	}
	const bool bWet = Surface == EBSFxSurface::Water;
	if (!bWet && !Fall.bMount && Speed < Settings->BootDustMinSpeed)
	{
		// Boots raise dust at a run only.
		W.Counters.TooSlow += Fall.Num;
		return;
	}
	// The second's budget for the crowd and its share of the pool: before anything is looked up for it.
	if (!Fall.bPlayer && !TakeAIBudget(Feet))
	{
		return;
	}

	float Strength = 1.f;
	FVector Carry = FVector::ZeroVector;
	float SurfaceZ = 0.f;
	const UBSSwimComponent* Swim = Hero->GetSwimComponent();
	const bool bWaterUnder = Swim && Swim->GetWaterUnder(SurfaceZ);
	if (bWet)
	{
		if (!bWaterUnder)
		{
			return;
		}
		Carry = CurrentAt(Fall.Places[0], Body ? &Body->WaterHint : nullptr);
		Strength = Fall.bMount ? Map(Speed, 100.f, 800.f, 0.7f, 1.25f) : Map(Speed, 80.f, 450.f, 0.65f, 1.1f);
	}
	else if (Fall.bMount)
	{
		// Less at a walk, all of it at a gallop.
		const float Gallop = FMath::Max(bRiding ? Mount->GetSpec().GallopSpeed : 0.f, 300.f);
		Strength = Map(Speed, Settings->HoofDustWalkSpeed, Gallop * 0.85f, Settings->HoofDustWalkStrength, 1.f);
	}
	else
	{
		Strength = Map(Speed, Settings->BootDustMinSpeed, Settings->BootDustMinSpeed + 300.f, 0.7f, 1.f);
	}
	// The sun or shade is looked for once for the whole fall, not once a hoof.
	float Light = 1.f;
	if (IsLitRow(*Row) && IsInShade(Fall.Places[0]))
	{
		Light = Settings->ShadeLight;
		++W.Counters.InShade;
	}
	// The sound heard the hooves of one frame as one fall on one ground. By a bank they may stand on two: a hoof the
	// water's own map puts on the other side makes nothing (no splash on the bank, no dust out of the water), and a hoof
	// in the water lies on that water's own level. Every hoof is looked at where water is near: under the body, or (one
	// look first, which says how far the nearest water may be) within ShoreLookDistance of the fall, a single hoof's and
	// a body's that reports dry ground too.
	const UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this);
	const int32 Hint = Body ? Body->WaterHint : -1;
	bool bByHoof = false;
	if (Move)
	{
		if (bWet || bWaterUnder)
		{
			bByHoof = true;
		}
		else
		{
			FBSWaterSample First;
			bByHoof = Move->WaterAt(Fall.Places[0], First, Hint) || First.DistanceToWater < Settings->ShoreLookDistance;
		}
	}
	bool bMadeRings = false;
	for (int32 Index = 0; Index < Feet; ++Index)
	{
		FVector Place = Fall.Places[Index];
		if (bByHoof)
		{
			FBSWaterSample Sample;
			const bool bInWater = Move->WaterAt(Place, Sample, Hint) && Place.Z < Sample.SurfaceZ + Settings->HoofInWaterAbove;
			if (bInWater != bWet)
			{
				continue;
			}
			if (bWet)
			{
				Place.Z = Sample.SurfaceZ;
			}
		}
		else if (bWet)
		{
			Place.Z = SurfaceZ;
		}
		if (WorldBurst(RowId, Place, Way, Strength, Fall.bPlayer, Carry, Light) > 0)
		{
			++W.Counters.Made[Who][SurfaceIndex];
			W.Counters.MadeForOthers += Fall.bPlayer ? 0 : 1;
			if (bWet)
			{
				++W.Counters.Rings;
				bMadeRings = true;
			}
		}
	}
	if (bMadeRings && Body)
	{
		Body->WetStepAt = W.Now;
	}
}

// ------------------------------------------------------------------------------------------------ water's events

void UBSEffectsSubsystem::HandleWater(const FBSWaterReport& Report)
{
	static const FName EnterRow(TEXT("water_enter"));
	static const FName PlungeRow(TEXT("water_plunge"));
	static const FName LeaveRow(TEXT("water_leave"));
	static const FName StrokeRow(TEXT("water_stroke"));
	static const FName RippleRow(TEXT("water_ripple"));
	if (!bEnabled || !WorldFx.bSetUp)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		WorldFx.Counters.EventSeconds += FPlatformTime::Seconds() - Began;
		++WorldFx.Counters.Events;
	};
	const ACharacter* Hero = Report.Hero;
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const bool bPlayers = Hero && Controller && Controller->GetPawn() == Hero;
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	// Culled before the water is sampled: far from the camera, an AI player's over the crowd's budget, a ring that
	// a step of his made already.
	if (!bPlayers && FVector::DistSquared(Report.Location, CameraPlace) > FMath::Square(Settings->WorldMaxDistance))
	{
		++WorldFx.Counters.TooFar;
		return;
	}
	if (Report.Kind == EBSWaterEvent::Ripple)
	{
		const FBSWorldBody* Body = FindBody(Hero);
		if (Body && WorldFx.Now - Body->WetStepAt < RippleAfterStepSeconds)
		{
			return;
		}
	}
	if (!bPlayers && !TakeAIBudget(1))
	{
		return;
	}
	const FVector Way = Hero ? Hero->GetActorForwardVector() : FVector::ForwardVector;
	const FVector Carry = CurrentAt(Report.Location, nullptr);
	const float Strength = FMath::Clamp(Report.Strength, 0.f, 1.5f);
	switch (Report.Kind)
	{
	case EBSWaterEvent::Enter:
	case EBSWaterEvent::MountLeft:
	{
		const float Hard = Report.Kind == EBSWaterEvent::MountLeft ? 1.f : Strength;
		if (WorldBurst(EnterRow, Report.Location, Way, 0.55f + 0.9f * Hard, bPlayers, Carry) > 0)
		{
			++WorldFx.Counters.Splashes;
		}
		if (Hard >= Settings->PlungeFromStrength)
		{
			// A body that fell or dived in: a column over the crown.
			WorldBurst(PlungeRow, Report.Location, Way, 0.7f + 0.6f * Hard, bPlayers, Carry);
		}
		Note(FString::Printf(TEXT("impact of water_enter (the world's pool): a splash of strength %.2f%s"), Hard, Hard >= Settings->PlungeFromStrength ? TEXT(" with its column, water_plunge") : TEXT("")));
		break;
	}
	case EBSWaterEvent::Leave:
		WorldBurst(LeaveRow, Report.Location, Way, 1.f, bPlayers, Carry);
		Note(TEXT("impact of water_leave (the world's pool)"));
		break;
	case EBSWaterEvent::Stroke:
		WorldBurst(StrokeRow, Report.Location, Way, 0.7f + 0.5f * Strength, bPlayers, Carry);
		Note(TEXT("impact of water_stroke (the world's pool)"));
		break;
	case EBSWaterEvent::Ripple:
	{
		// A step that made rings in the last moment answered already (above); else the timed ring: a swimmer, one who
		// stands in the stream, one whose steps are too far or over the budget to make their own.
		if (WorldBurst(RippleRow, Report.Location, Way, 0.65f + 0.7f * Strength, bPlayers, Carry) > 0)
		{
			++WorldFx.Counters.Rings;
			Note(TEXT("impact of water_ripple (the world's pool)"));
		}
		break;
	}
	default:
		break;
	}
}

// ------------------------------------------------------------------------------------------------ the bodies

void UBSEffectsSubsystem::RefreshBodies()
{
	FBSWorldFx& W = WorldFx;
	UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Player = Controller ? Controller->GetPawn() : nullptr;
	const FVector Centre = Player ? Player->GetActorLocation() : CameraPlace;
	const float Reach = FMath::Square(UBSEffectsSettings::Get()->WorldBodyDistance);
	for (FBSWorldBody& Body : W.Bodies)
	{
		Body.bSeen = false;
	}
	for (TActorIterator<ABSHeroCharacter> It(World); It; ++It)
	{
		ABSHeroCharacter* Hero = *It;
		const bool bPlayer = Hero == Player;
		if (!bPlayer && FVector::DistSquared(Hero->GetActorLocation(), Centre) > Reach)
		{
			continue;
		}
		// Found through the last refresh's index: no search of every body for every hero.
		FBSWorldBody* Body = FindBody(Hero);
		if (!Body)
		{
			Body = &W.Bodies.AddDefaulted_GetRef();
			Body->Hero = Hero;
			const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
			Body->bWasInAir = Move && Move->IsFalling();
			Body->LastSpeed = static_cast<float>(Hero->GetVelocity().Size2D());
			Body->LastPlace = Hero->GetActorLocation();
			const UBSSwimComponent* Swim = Hero->GetSwimComponent();
			Body->bWasInWater = Swim && Swim->IsInWater();
		}
		Body->bSeen = true;
		Body->bPlayer = bPlayer;
	}
	W.Bodies.RemoveAllSwap([](const FBSWorldBody& Body) { return !Body.bSeen || !Body.Hero.IsValid(); });
	W.BodyIndex.Reset();
	for (int32 Index = 0; Index < W.Bodies.Num(); ++Index)
	{
		W.BodyIndex.Add(W.Bodies[Index].Hero.Get(), Index);
	}
	W.Counters.PeakBodies = FMath::Max(W.Counters.PeakBodies, W.Bodies.Num());

	// Where the sun stands now (one fixed time of day since light-look-001; BSSun finds the sky's sun).
	W.SunWay = BSSun::Way(World);
}

FBSWorldBody* UBSEffectsSubsystem::FindBody(const AActor* Hero)
{
	const int32* Index = Hero ? WorldFx.BodyIndex.Find(Hero) : nullptr;
	if (!Index || !WorldFx.Bodies.IsValidIndex(*Index))
	{
		return nullptr;
	}
	FBSWorldBody& Body = WorldFx.Bodies[*Index];
	return Body.Hero.Get() == Hero ? &Body : nullptr;
}

void UBSEffectsSubsystem::UpdateBody(FBSWorldBody& Body, float DeltaTime)
{
	static const FName WakeSwim(TEXT("wake_swim"));
	static const FName WakeWade(TEXT("wake_wade"));
	static const FName WakeMount(TEXT("wake_mount"));
	static const FName DripRow(TEXT("water_drip"));
	const ABSHeroCharacter* Hero = Body.Hero.Get();
	if (!Hero)
	{
		return;
	}
	FBSWorldFx& W = WorldFx;
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
	const UBSSwimComponent* Swim = Hero->GetSwimComponent();
	const UBSMountComponent* Mount = Hero->GetMountComponent();
	const UBSGlideComponent* Glide = Hero->GetGlideComponent();
	const bool bMounted = Mount && Mount->IsMounted();
	const bool bSwimming = Swim && Swim->IsSwimming();
	const bool bInWater = Swim && Swim->IsInWater();
	const float Depth = Swim ? Swim->GetWaterDepth() : 0.f;
	const bool bInAir = Move && Move->IsFalling() && !bSwimming;
	const FVector Location = Hero->GetActorLocation();
	const FVector Velocity = Hero->GetVelocity();
	const float Speed = static_cast<float>(Velocity.Size2D());
	const FVector Feet = FeetOf(Hero);
	const FVector Way = Speed > 20.f ? Velocity.GetSafeNormal2D() : Hero->GetActorForwardVector().GetSafeNormal2D();
	// Taken somewhere else in one frame (a test's teleport, a revival): nothing of what he did before counts here.
	const bool bJumped = FVector::DistSquared(Location, Body.LastPlace) > FMath::Square(FMath::Max(400.f, Speed * DeltaTime * 3.f));
	Body.LastPlace = Location;
	if (bJumped)
	{
		Body.bWasInAir = bInAir;
		Body.LastSpeed = Speed;
		Body.SkidLeft = 0.f;
		Body.bWasInWater = bInWater;
		Body.FallSpeed = 0.f;
		return;
	}

	// ---- coming down: a burst by the speed he came down with.
	if (bInAir)
	{
		if (!Body.bWasInAir)
		{
			Body.FallSpeed = 0.f;
			Body.bGlided = false;
		}
		Body.FallSpeed = FMath::Max(Body.FallSpeed, static_cast<float>(-Velocity.Z));
		Body.bGlided |= Glide && Glide->IsGliding();
	}
	else if (Body.bWasInAir)
	{
		Body.LandedAt = W.Now;
		// Into water the water's own splash answers; a glider's landing has its row (glide_land).
		if (!bSwimming && Depth < Settings->LandMaxWaterDepth && !Body.bGlided && Body.FallSpeed >= Settings->LandMinSpeed && (Body.bPlayer || TakeAIBudget(1)))
		{
			const EBSFxSurface Surface = SurfaceAt(Feet, Hero, bMounted);
			const float Strength = Map(Body.FallSpeed, Settings->LandMinSpeed, Settings->LandFullSpeed, Settings->LandMinStrength, Settings->LandFullStrength) * (bMounted ? Settings->MountLandScale : 1.f);
			const int32 Made = WorldBurst(W.LandRows[static_cast<int32>(Surface)], Feet, Way, Strength, Body.bPlayer);
			++W.Counters.Landings;
			W.Counters.LandingsMade += Made > 0 ? 1 : 0;
			Note(FString::Printf(TEXT("world: %s%s comes down at %.0f cm/s on %s: a burst %.2f times its size, %d pieces"), Body.bPlayer ? TEXT("the player's hero") : *Hero->GetName(), bMounted ? TEXT(" (mounted)") : TEXT(""),
				Body.FallSpeed, SurfaceWords[static_cast<int32>(Surface)], Strength, Made));
		}
	}
	Body.bWasInAir = bInAir;

	// ---- a sharp stop: a skid's streak while the speed is lost.
	const bool bOnGround = !bInAir && !bSwimming && Depth < Settings->LandMaxWaterDepth;
	const float SkidFromSpeed = bMounted ? Settings->SkidMinSpeedMounted : Settings->SkidMinSpeed;
	// A skid ends a run: how long he had been at a skid's speed before this frame. A body that is put a step aside in
	// one frame (an AI player set right, two who push each other) has speed for that frame and no run.
	const float RunBefore = Body.RunSeconds;
	Body.RunSeconds = (bOnGround && Speed >= SkidFromSpeed * 0.9f) ? Body.RunSeconds + DeltaTime : 0.f;
	// A mount pulled up from a run scrapes the ground: one scrape where the slide begins, and another only when it has
	// slid on, so the marks lie along its way, end to end, and read as one skid. Somebody on foot leaves no mark: a
	// little dust ahead of the feet, once (the rows "halt_"). FromSpeed: the speed the mark's strength is read from.
	auto LaySkidMark = [&](float FromSpeed)
	{
		const FVector At = Feet + Body.SkidWay * (bMounted ? 70.f : 25.f);
		const float Strength = Map(FromSpeed, Settings->SkidEndSpeed, 700.f, 0.55f, 1.15f) * (bMounted ? Settings->MountLandScale : Settings->SkidFootScale);
		const int32 Made = WorldBurst((bMounted ? W.SkidRows : W.HaltRows)[static_cast<int32>(Body.SkidSurface)], At, Body.SkidWay, Strength, Body.bPlayer);
		Body.SkidLastMark = At;
		++Body.SkidMarks;
		// (Counted when something was made of it: a test reads what was laid, not what was asked for.)
		(bMounted ? W.Counters.SkidMarks : W.Counters.Halts) += Made > 0 ? 1 : 0;
	};
	if (bOnGround && Body.SkidLeft <= 0.f && DeltaTime > UE_SMALL_NUMBER)
	{
		const float Lost = (Body.LastSpeed - Speed) / DeltaTime;
		const float FromSpeed = SkidFromSpeed;
		if (Body.LastSpeed >= FromSpeed && Lost >= Settings->SkidMinDeceleration && RunBefore >= Settings->SkidMinRunSeconds && W.Now - Body.SkidEndedAt > 0.5)
		{
			Body.SkidLeft = Settings->SkidSeconds;
			Body.SkidMarks = 0;
			Body.SkidSurface = SurfaceAt(Feet, Hero, bMounted);
			Body.SkidWay = Body.LastWay;
			++W.Counters.Skids;
			Note(FString::Printf(TEXT("world: %s%s stops short from %.0f cm/s on %s: a skid"), Body.bPlayer ? TEXT("the player's hero") : *Hero->GetName(), bMounted ? TEXT(" (mounted)") : TEXT(""), Body.LastSpeed,
				SurfaceWords[static_cast<int32>(Body.SkidSurface)]));
			// The first mark at the stop itself, from the speed he had: a body that stands still within this one
			// frame (most AI players do) showed nothing at all while the mark waited for the slide's next frame
			// (the judge's read of 2 Dec 2026).
			LaySkidMark(Body.LastSpeed);
		}
	}
	if (Body.SkidLeft > 0.f)
	{
		Body.SkidLeft -= DeltaTime;
		if (!bOnGround || Speed < Settings->SkidEndSpeed || Body.SkidLeft <= 0.f)
		{
			Body.SkidLeft = 0.f;
			Body.SkidEndedAt = W.Now;
		}
		else if (bMounted && Body.SkidMarks < Settings->SkidMaxMarks
			&& FVector::DistSquared2D(Feet + Body.SkidWay * 70.f, Body.SkidLastMark) >= FMath::Square(static_cast<double>(Settings->SkidMarkSpacing)))
		{
			LaySkidMark(Speed);
		}
	}
	Body.LastSpeed = Speed;
	if (Speed > 20.f)
	{
		Body.LastWay = Way;
	}

	// ---- water: a wake behind whoever moves through it (or stands in a stream that moves past him), drops when he is out.
	if (bInWater)
	{
		Body.DeepestDip = FMath::Max(Body.DeepestDip, bSwimming ? 200.f : Depth);
		Body.DripLeft = 0.f;
		const float FromDepth = bMounted ? Settings->WakeMinDepthMounted : Settings->WakeMinDepth;
		if (!bInAir && (bSwimming || Depth >= FromDepth) && W.Now >= Body.NextWake && (Body.bPlayer || TakeAIBudget(1)))
		{
			float SurfaceZ = 0.f;
			const FVector Current = CurrentAt(Location, &Body.WaterHint);
			const FVector Through = FVector(Velocity.X, Velocity.Y, 0.0) - Current;
			const float ThroughSpeed = static_cast<float>(Through.Size());
			if (ThroughSpeed >= Settings->WakeMinSpeed && Swim->GetWaterUnder(SurfaceZ))
			{
				const float Spacing = bMounted ? Settings->WakeSpacingMounted : bSwimming ? Settings->WakeSpacingSwim : Settings->WakeSpacing;
				Body.NextWake = static_cast<float>(W.Now) + FMath::Clamp(Spacing / ThroughSpeed, 0.07f, 0.6f);
				const FVector Ahead = Through / ThroughSpeed;
				const FVector Chest(Location.X + Ahead.X * (bMounted ? 85.f : 22.f), Location.Y + Ahead.Y * (bMounted ? 85.f : 22.f), SurfaceZ);
				const float Strength = Map(ThroughSpeed, Settings->WakeMinSpeed, 420.f, 0.6f, 1.2f) * (bMounted ? 1.45f : 1.f);
				if (WorldBurst(bSwimming ? WakeSwim : bMounted ? WakeMount : WakeWade, Chest, Ahead, Strength, Body.bPlayer, Current) > 0)
				{
					++W.Counters.Wakes;
				}
			}
			else
			{
				Body.NextWake = static_cast<float>(W.Now) + 0.2f;
			}
		}
	}
	else
	{
		if (Body.bWasInWater)
		{
			Body.DripLeft = Body.DeepestDip >= Settings->DripDeepFrom ? Settings->DripSecondsDeep : Body.DeepestDip >= Settings->DripShallowFrom ? Settings->DripSecondsShallow : 0.f;
			Body.DripHeight = FMath::Clamp(Body.DeepestDip, 25.f, bMounted ? 170.f : 150.f);
			Body.DripFull = FMath::Max(Body.DripLeft, 0.01f);
			Body.DeepestDip = 0.f;
			Body.NextDrip = 0.f;
		}
		if (Body.DripLeft > 0.f)
		{
			Body.DripLeft -= DeltaTime;
			Body.NextDrip -= DeltaTime;
			if (Body.NextDrip <= 0.f)
			{
				// Many at first, fewer as he dries.
				Body.NextDrip = FMath::Lerp(Settings->DripSlowSeconds, Settings->DripFastSeconds, FMath::Clamp(Body.DripLeft / Body.DripFull, 0.f, 1.f));
				const float Round = bMounted ? 65.f : 26.f;
				const FVector From = Feet + FVector(Random.FRandRange(-Round, Round), Random.FRandRange(-Round, Round), Random.FRandRange(0.35f, 1.f) * Body.DripHeight);
				if (WorldBurst(DripRow, From, Way, 1.f, Body.bPlayer, FVector(Velocity.X, Velocity.Y, 0.0)) > 0)
				{
					++W.Counters.Drips;
				}
			}
		}
	}
	Body.bWasInWater = bInWater;
}

// ------------------------------------------------------------------------------------------------ every frame

void UBSEffectsSubsystem::TickWorld(float DeltaTime)
{
	FBSWorldFx& W = WorldFx;
	if (!W.bSetUp)
	{
		return;
	}
	const double Began = FPlatformTime::Seconds();
	W.Now += DeltaTime;
	BindFootfalls();
	TickCrowd(DeltaTime);
	// The crowd's budget fills with the second, never past a tenth of a second's worth (a long frame brings no flood).
	const float PerSecond = UBSEffectsSettings::Get()->AIStepBurstsPerSecond;
	W.AIBudget = FMath::Min(W.AIBudget + DeltaTime * PerSecond, FMath::Max(PerSecond * 0.1f, 4.f));
	if (bEnabled)
	{
		if (W.Now >= W.NextRefresh)
		{
			W.NextRefresh = W.Now + UBSEffectsSettings::Get()->WorldRefreshSeconds;
			RefreshBodies();
		}
		for (FBSWorldBody& Body : W.Bodies)
		{
			UpdateBody(Body, DeltaTime);
		}
		TickStands(DeltaTime);
		if (!W.bBodiesRead)
		{
			ReadBodies();
		}
		TickLife(DeltaTime);
	}
	StepMotes(DeltaTime);
	const double Took = FPlatformTime::Seconds() - Began;
	W.Counters.TickSeconds += Took;
	W.Counters.PeakTickSeconds = FMath::Max(W.Counters.PeakTickSeconds, Took);
	++W.Counters.TickFrames;
}

FString UBSEffectsSubsystem::DescribeWorld() const
{
	const FBSWorldFx& W = WorldFx;
	const FBSWorldCounters& C = W.Counters;
	auto Line = [&C](int32 Who)
	{
		FString Out;
		for (int32 Surface = 0; Surface < static_cast<int32>(EBSFxSurface::Count); ++Surface)
		{
			if (C.Heard[Who][Surface] > 0 || C.Made[Who][Surface] > 0)
			{
				Out += FString::Printf(TEXT("%s%s %d of %d"), Out.IsEmpty() ? TEXT("") : TEXT(", "), SurfaceWords[Surface], C.Made[Who][Surface], C.Heard[Who][Surface]);
			}
		}
		return Out.IsEmpty() ? FString(TEXT("none")) : Out;
	};
	int32 StandsOn = 0;
	for (const FBSWorldStand& Stand : W.Stands)
	{
		StandsOn += Stand.bOn ? 1 : 0;
	}
	const double Frames = FMath::Max(C.TickFrames, 1);
	return FString::Printf(TEXT("hoof falls with a puff or a splash, of those heard: %s | boots: %s | of these under others' feet %d | on ground the sound does not know %d | too far %d, too slow %d, over the crowd's budget %d, its share of the pool full %d, one hoof of a far fall %d | landings %d (with pieces %d) skids %d (scrapes laid by mounts %d, dust only under feet %d) | wakes %d rings %d splashes %d drips %d | bursts %d, in shade %d | pieces now %d peak %d of %d, made %d, dropped %d | quads now %d peak %d | bodies now %d peak %d | places %d of %d on, %d pieces from them | step %.3f ms a frame, worst %.3f ms; footfalls and water %.3f ms a frame (%d events); drawing %.3f ms a frame; over %d frames"),
		*Line(1), *Line(0), C.MadeForOthers, C.Guessed, C.TooFar, C.TooSlow, C.OverBudget, C.PoolFull, C.OneHoof, C.Landings, C.LandingsMade, C.Skids, C.SkidMarks, C.Halts, C.Wakes, C.Rings, C.Splashes, C.Drips, C.Bursts, C.InShade,
		W.Motes.Num(), C.PeakMotes, UBSEffectsSettings::Get()->MaxWorldMotes, C.Motes, C.MotesDropped, C.QuadsNow, C.PeakQuads, W.Bodies.Num(), C.PeakBodies, StandsOn, W.Stands.Num(), C.StandPieces,
		C.TickSeconds / Frames * 1000.0, C.PeakTickSeconds * 1000.0, C.EventSeconds / Frames * 1000.0, C.Events, C.DrawSeconds / Frames * 1000.0, C.TickFrames);
}

FString UBSEffectsSubsystem::DescribeGround(const ACharacter* Hero) const
{
	if (!Hero)
	{
		return TEXT("no hero");
	}
	const FVector Feet = FeetOf(Hero);
	const UBSSwimComponent* Swim = Hero->FindComponentByClass<UBSSwimComponent>();
	float SurfaceZ = 0.f;
	const bool bOverWater = Swim && Swim->GetWaterUnder(SurfaceZ);
	const FVector Current = CurrentAt(Feet, nullptr);
	const FVector Wind = WindAt(Feet);
	return FString::Printf(TEXT("at x=%.0f y=%.0f z=%.0f: the ground sounds like %s, %s, on %s; water %.0f cm at his feet%s, its current %.0f cm/s towards %.0f degrees; the wind %.0f cm/s towards %.0f degrees"),
		Feet.X, Feet.Y, Feet.Z, SurfaceWords[static_cast<int32>(SurfaceAt(Feet, Hero, FeetKindOf(Hero) != EBSFxFeet::Boot))], IsInShade(Feet) ? TEXT("in SHADE") : TEXT("in the sun"),
		FeetWords[static_cast<int32>(FeetKindOf(Hero))], Swim ? Swim->GetWaterDepth() : 0.f,
		bOverWater ? *FString::Printf(TEXT(" (the water's level %.0f)"), SurfaceZ) : TEXT(""), Current.Size(), FMath::RadiansToDegrees(FMath::Atan2(Current.Y, Current.X)),
		Wind.Size(), FMath::RadiansToDegrees(FMath::Atan2(Wind.Y, Wind.X)));
}

void UBSEffectsSubsystem::ResetWorldStats()
{
	WorldFx.Counters = FBSWorldCounters();
}

int32 UBSEffectsSubsystem::WorldCount(const FString& What) const
{
	const FBSWorldCounters& C = WorldFx.Counters;
	FString Left;
	FString Right;
	if (What.Split(TEXT("."), &Left, &Right))
	{
		// hoof.dirt, boot.grass, heard.hoof.stone
		const bool bHeard = Left == TEXT("heard");
		FString Feet = Left;
		FString Surface = Right;
		if (bHeard && !Right.Split(TEXT("."), &Feet, &Surface))
		{
			return -1;
		}
		const int32 Who = Feet == TEXT("hoof") ? 1 : Feet == TEXT("boot") ? 0 : -1;
		for (int32 Index = 0; Who >= 0 && Index < static_cast<int32>(EBSFxSurface::Count); ++Index)
		{
			if (Surface == SurfaceWords[Index])
			{
				return bHeard ? C.Heard[Who][Index] : C.Made[Who][Index];
			}
		}
		return -1;
	}
	return What == TEXT("landings") ? C.Landings : What == TEXT("skids") ? C.Skids : What == TEXT("skidmarks") ? C.SkidMarks : What == TEXT("halts") ? C.Halts : What == TEXT("wakes") ? C.Wakes : What == TEXT("rings") ? C.Rings
		: What == TEXT("splashes") ? C.Splashes : What == TEXT("drips") ? C.Drips : What == TEXT("pieces") ? C.Motes : What == TEXT("dropped") ? C.MotesDropped
		: What == TEXT("peak") ? C.PeakMotes : What == TEXT("shade") ? C.InShade : What == TEXT("far") ? C.TooFar : What == TEXT("others") ? C.MadeForOthers
		: What == TEXT("bodies") ? C.PeakBodies : What == TEXT("places") ? C.StandPieces : What == TEXT("landings_made") ? C.LandingsMade
		: What == TEXT("overbudget") ? C.OverBudget : What == TEXT("poolfull") ? C.PoolFull : What == TEXT("onehoof") ? C.OneHoof : What == TEXT("quads") ? C.PeakQuads
		: What == TEXT("riders") ? CountRiders() : What == TEXT("life") ? C.LifeNow : What == TEXT("life_peak") ? C.LifePeak : What == TEXT("life_made") ? C.LifeMade
		: What == TEXT("life_fled") ? C.LifeFled : What == TEXT("life_places") ? C.LifePlaces : What == TEXT("life_quads") ? C.LifeQuads : -1;
}

int32 UBSEffectsSubsystem::CountRiders() const
{
	// The test's crowd that rides now: in the saddle, faster than a trot, within the steps' reach of the camera.
	int32 Riding = 0;
	for (const FBSWorldCrowdRider& Rider : WorldFx.Crowd)
	{
		const ABSHeroCharacter* Hero = Rider.Hero.Get();
		const UBSMountComponent* Mount = Hero ? Hero->GetMountComponent() : nullptr;
		if (Mount && Mount->IsMounted() && Hero->GetVelocity().Size2D() > 500.0
			&& FVector::DistSquared(Hero->GetActorLocation(), CameraPlace) < FMath::Square(UBSEffectsSettings::Get()->WorldStepDistance))
		{
			++Riding;
		}
	}
	return Riding;
}

// ------------------------------------------------------------------------------------------------ a test's crowd

int32 UBSEffectsSubsystem::StartCrowd(int32 Count, float Radius, const TArray<FName>& MountIds)
{
	EndCrowd();
	UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	const ACharacter* Player = Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
	// A test's hand, so its inputs are held: at most a crowd of MaxCrowd, rings out to at most MaxCrowdRadius, and no
	// radius that is not a number (a ring for one rider at a huge radius was a loop that never ended).
	constexpr int32 MaxCrowd = 120;
	constexpr float MaxCrowdRadius = 12000.f;
	if (!World || !Player || Count <= 0 || MountIds.Num() == 0 || !FMath::IsFinite(Radius))
	{
		return 0;
	}
	Count = FMath::Min(Count, MaxCrowd);
	Radius = FMath::Clamp(Radius, 600.f, MaxCrowdRadius);
	FBSWorldFx& W = WorldFx;
	const float HalfHeight = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	W.CrowdCentre = FeetOf(Player);
	// Rings 3.5 m apart from 6 m out, each with riders by its length; neighbouring rings ride round opposite ways.
	TArray<float> Rings;
	for (float Ring = 600.f; Ring <= FMath::Max(Radius, 600.f) + 1.f; Ring += 350.f)
	{
		Rings.Add(Ring);
	}
	float Length = 0.f;
	for (const float Ring : Rings)
	{
		Length += Ring;
	}
	int32 Made = 0;
	for (int32 RingIndex = 0; RingIndex < Rings.Num() && Made < Count; ++RingIndex)
	{
		const bool bLast = RingIndex == Rings.Num() - 1;
		const int32 OnRing = bLast ? Count - Made : FMath::Max(1, FMath::RoundToInt(Count * Rings[RingIndex] / Length));
		const float Turn = (RingIndex % 2 == 0) ? 1.f : -1.f;
		for (int32 Index = 0; Index < OnRing && Made < Count; ++Index)
		{
			const float Angle = UE_TWO_PI * (Index + 0.5f * (RingIndex % 2)) / OnRing;
			const FVector Ground = W.CrowdCentre + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * Rings[RingIndex];
			const FTransform Where(FRotator(0.f, FMath::RadiansToDegrees(Angle) + 90.f * Turn, 0.f), Ground + FVector(0.f, 0.f, HalfHeight + 5.f));
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			ABSHeroCharacter* Hero = World->SpawnActor<ABSHeroCharacter>(Player->GetClass(), Where, Params);
			if (!Hero)
			{
				continue;
			}
			static const FName CrowdTag(TEXT("EffectsCrowd"));
			Hero->Tags.Add(CrowdTag);
			// The hero's class may bring a controller of its own when it is spawned: that one is used and kept, so none is left behind.
			AController* Brain = Hero->GetController();
			if (!Brain)
			{
				Brain = World->SpawnActor<AAIController>(AAIController::StaticClass(), Where, Params);
				if (Brain)
				{
					Brain->Possess(Hero);
				}
			}
			FBSWorldCrowdRider& Rider = W.Crowd.AddDefaulted_GetRef();
			Rider.Hero = Hero;
			Rider.Controller = Brain;
			Rider.Radius = Rings[RingIndex];
			Rider.Turn = Turn;
			Rider.MountId = MountIds[Made % MountIds.Num()];
			++Made;
		}
	}
	return Made;
}

void UBSEffectsSubsystem::TickCrowd(float DeltaTime)
{
	FBSWorldFx& W = WorldFx;
	for (FBSWorldCrowdRider& Rider : W.Crowd)
	{
		ABSHeroCharacter* Hero = Rider.Hero.Get();
		UBSMountComponent* Mount = Hero ? Hero->GetMountComponent() : nullptr;
		if (!Mount)
		{
			continue;
		}
		if (!Mount->IsMounted())
		{
			// A mount comes to a hero who stands: called once he is down on the ground.
			const UCharacterMovementComponent* Move = Hero->GetCharacterMovement();
			if (!Rider.bCalledMount && Move && !Move->IsFalling())
			{
				Rider.bCalledMount = true;
				Mount->MountById(Rider.MountId);
			}
			continue;
		}
		// Round the ring at a gallop, drawn back onto it when he drifts.
		const FVector Out = (Hero->GetActorLocation() - W.CrowdCentre) * FVector(1.0, 1.0, 0.0);
		const float Distance = static_cast<float>(Out.Size());
		if (Distance < 1.f)
		{
			continue;
		}
		const FVector Along = FVector(-Out.Y, Out.X, 0.0) / Distance * Rider.Turn;
		const FVector Back = -Out / Distance * FMath::Clamp((Distance - Rider.Radius) / 400.f, -0.6f, 0.6f);
		Hero->AddMovementInput((Along + Back).GetSafeNormal(), 1.f);
	}
}

void UBSEffectsSubsystem::EndCrowd()
{
	for (FBSWorldCrowdRider& Rider : WorldFx.Crowd)
	{
		if (AController* Brain = Rider.Controller.Get())
		{
			Brain->Destroy();
		}
		if (ABSHeroCharacter* Hero = Rider.Hero.Get())
		{
			Hero->Destroy();
		}
	}
	WorldFx.Crowd.Reset();
}

FString UBSEffectsSubsystem::DescribeCrowd() const
{
	int32 Alive = 0;
	int32 Mounted = 0;
	for (const FBSWorldCrowdRider& Rider : WorldFx.Crowd)
	{
		const ABSHeroCharacter* Hero = Rider.Hero.Get();
		Alive += Hero ? 1 : 0;
		Mounted += (Hero && Hero->GetMountComponent() && Hero->GetMountComponent()->IsMounted()) ? 1 : 0;
	}
	return FString::Printf(TEXT("%d riders of the test's crowd: %d in the level, %d in the saddle, %d riding faster than 500 cm/s within %.0f m of the camera"),
		WorldFx.Crowd.Num(), Alive, Mounted, CountRiders(), UBSEffectsSettings::Get()->WorldStepDistance / 100.f);
}
