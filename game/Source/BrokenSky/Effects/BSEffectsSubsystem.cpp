#include "BSEffectsSubsystem.h"
#include "BSActionData.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSCombatSubsystem.h"
#include "BSCombatBrain.h"
#include "BSEffectsCheats.h"
#include "BSEffectsMaterial.h"
#include "BSEffectsSettings.h"
#include "BSEffectsShake.h"
#include "BSHandWork.h"
#include "BSMoveSubsystem.h"
#include "BSWaterTypes.h"
#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ScopeExit.h"

UBSEffectsSubsystem* UBSEffectsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UBSEffectsSubsystem>() : nullptr;
}

bool UBSEffectsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UBSEffectsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UBSEffectsSubsystem, STATGROUP_Tickables);
}

void UBSEffectsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	UBSEffectsCheats::RegisterWithCheatManagers();
	if (IsRunningDedicatedServer())
	{
		return;   // online (lane online, stage 1): a dedicated server draws nothing, so nothing is set up and Tick stands still
	}
	Setup();
}

void UBSEffectsSubsystem::Deinitialize()
{
	ReleaseHolds();
	Instances.Reset();
	ReleaseAllNiagara();
	ShutdownGround();
	Sheet.Shutdown();
	LifeSheet.Shutdown();
	Super::Deinitialize();
}

FBSEffectsData& UBSEffectsSubsystem::GetData()
{
	if (!Data.bLoaded)
	{
		Data.Load();
	}
	return Data;
}

void UBSEffectsSubsystem::Note(const FString& Text) const
{
	if (bLogEvents)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Effects %.2f: %s"), GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0, *Text);
	}
}

void UBSEffectsSubsystem::Setup()
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	bEnabled = Settings->bEnabled;
	bLogEvents = Settings->bLogEvents;
	Random.Initialize(20112026);
	GetData();
	const bool bAtlas = Atlas.Load(this);
	AtlasTexture = Atlas.GetTexture();
	BaseMaterial = BSEffectsMaterial::Resolve(MaterialSource);
	// The skills' quads and the world's loose pieces share the sheet; each has its own cap.
	Sheet.Init(GetWorld(), BaseMaterial, AtlasTexture, Settings->MaxQuads + Settings->MaxWorldMotes + 64);
	bWaitingForShaders = BSEffectsMaterial::IsCompiling(BaseMaterial);
	if (bWaitingForShaders)
	{
		Sheet.SetVisible(false);
	}
	// Small life's own sheet: a material that writes depth, so that the engine's TSR does not average a moving piece away.
	LifeSheet.Init(GetWorld(), BaseMaterial, AtlasTexture, Settings->MaxLifeQuads + 64);
	const FString LifeHow = SetLifeLook(Settings->LifeLook);
	BindCombat(UBSCombatSubsystem::Get(this));
	BindWorld();
	SetupWorld();
	LoadNiagara();
	SetupGround();
	bSetUp = true;
	UE_LOG(LogBrokenSky, Display, TEXT("Effects: %d rows with %d layers, %d shapes on the sheet%s; material: %s%s; small life: %s; at most %d effects and %d quads at once; combat %s"),
		Data.Rows.Num(), Data.NumLayers, Atlas.NumCells(), bAtlas ? TEXT("") : TEXT(" (THE SHEET DID NOT LOAD)"), *MaterialSource,
		bWaitingForShaders ? TEXT(", its shaders are compiling") : TEXT(""), *LifeHow, Settings->MaxLiveEffects, Settings->MaxQuads,
		bBoundCombat ? TEXT("heard") : TEXT("NOT FOUND"));
}

void UBSEffectsSubsystem::Reload()
{
	Instances.Reset();
	LoadNiagara();
	// The world's loose pieces point into the rows that are about to be read again.
	WorldFx.Motes.Reset();
	WorldFx.Stands.Reset();
	WorldFx.bStandsRead = false;
	WorldFx.LifeOfLayer.Reset();
	WorldFx.bBodiesRead = false;
	Data.Load();
	if (Atlas.Load(this))
	{
		AtlasTexture = Atlas.GetTexture();
		Sheet.SetMaterial(BaseMaterial, AtlasTexture);
		SetLifeLook(LifeLook);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Effects: read again: %d rows with %d layers, %d shapes"), Data.Rows.Num(), Data.NumLayers, Atlas.NumCells());
}

void UBSEffectsSubsystem::SetEnabled(bool bOn)
{
	bEnabled = bOn;
	if (!bOn)
	{
		Instances.Reset();
		ReleaseAllNiagara();
		WorldFx.Motes.Reset();
		ReleaseHolds();
	}
}

// ------------------------------------------------------------------------------------------------ the player's switches

bool UBSEffectsSubsystem::IsCameraShakeOn()
{
	return UBSEffectsUserSettings::Get()->bCameraShake;
}

void UBSEffectsSubsystem::SetCameraShakeOn(bool bOn)
{
	UBSEffectsUserSettings::Get()->bCameraShake = bOn;
}

bool UBSEffectsSubsystem::IsHitHoldOn()
{
	return UBSEffectsUserSettings::Get()->bHitHold;
}

void UBSEffectsSubsystem::SetHitHoldOn(bool bOn)
{
	UBSEffectsUserSettings::Get()->bHitHold = bOn;
}

void UBSEffectsSubsystem::SaveUserSettings()
{
	UBSEffectsUserSettings::Get()->SaveConfig();
}

// ------------------------------------------------------------------------------------------------ what combat says

void UBSEffectsSubsystem::BindCombat(UBSCombatSubsystem* Combat)
{
	if (!Combat || bBoundCombat)
	{
		return;
	}
	Combat->OnHit.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleHit);
	Combat->OnMiss.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleMiss);
	Combat->OnGroundEffect.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleGroundEffect);
	Combat->OnProjectileLaunched.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleProjectile);
	Combat->OnHeal.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleHeal);
	Combat->OnUnitDied.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleUnitDied);
	bBoundCombat = true;
}

void UBSEffectsSubsystem::BindWorld()
{
	if (!bBoundQuests)
	{
		if (UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this))
		{
			Quests->OnThingUsed.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleThingUsed);
			Quests->OnQuestCompleted.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleQuestCompleted);
			bBoundQuests = true;
		}
	}
	if (!bBoundMove)
	{
		if (UBSMoveSubsystem* Move = UBSMoveSubsystem::Get(this))
		{
			// Dust where a glider comes down on his feet.
			Move->OnGlideEnded.AddWeakLambda(this, [this](const FBSGlideReport& Report)
			{
				static const FName LandRow(TEXT("glide_land"));
				if (Report.Reason == EBSGlideEnd::Landed)
				{
					PlayAt(LandRow, Report.EndLocation, 1.f);
				}
			});
			// The water (swimming's report: a place on the surface, a strength): loose pieces of the world's own pool.
			Move->OnWaterEvent.AddWeakLambda(this, [this](const FBSWaterReport& Report) { HandleWater(Report); });
			bBoundMove = true;
		}
	}
}

void UBSEffectsSubsystem::PlayWater(FName Kind, const FVector& Location, float Strength)
{
	static const FName Enter(TEXT("enter"));
	static const FName Leave(TEXT("leave"));
	static const FName Stroke(TEXT("stroke"));
	FBSWaterReport Report;
	Report.Kind = Kind == Enter ? EBSWaterEvent::Enter : Kind == Leave ? EBSWaterEvent::Leave : Kind == Stroke ? EBSWaterEvent::Stroke : EBSWaterEvent::Ripple;
	Report.Location = Location;
	Report.Strength = Strength;
	HandleWater(Report);
}

const FBSSkillSpec* UBSEffectsSubsystem::SkillOf(const UBSCombatComponent* Unit, FName SkillId) const
{
	if (!Unit || !Unit->GetCreatureId().IsNone())
	{
		return nullptr;
	}
	if (const FBSSkillSpec* Own = Unit->FindSkillById(SkillId))
	{
		return Own;   // the tree's skills and the race's ability are only in his own list (skills-001)
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (const FBSClassSpec* Class = Combat ? Combat->GetData().FindClass(Unit->GetClassId()) : nullptr)
	{
		return Class->Skills.FindByPredicate([SkillId](const FBSSkillSpec& Skill) { return Skill.Id == SkillId; });
	}
	return nullptr;
}

int32 UBSEffectsSubsystem::HitsOf(const UBSCombatComponent* Unit, FName SkillId) const
{
	const FBSSkillSpec* Skill = SkillOf(Unit, SkillId);
	return Skill ? FMath::Max(Skill->Hits, 1) : 1;
}

void UBSEffectsSubsystem::WatchStates(const TArray<UBSCombatComponent*>& Units, float DeltaTime)
{
	// What a unit is under shows for as long as it is under it: each a row of its own, its cast part while it lasts,
	// its impact part when a blow meets it, its release part when it ends before its time.
	static const FName StateRows[] = { TEXT("state_guard"), TEXT("state_ward"), TEXT("state_stun"), TEXT("state_root"), TEXT("state_slow") };
	static const uint8 Ward = 2;
	if (!bEnabled)
	{
		return;
	}
	for (UBSCombatComponent* Unit : Units)
	{
		if (!Unit)
		{
			continue;
		}
		const bool bDead = Unit->IsDead();
		const float Absorb = bDead ? 0.f : Unit->GetAbsorb();
		uint8 Bits = 0;
		if (!bDead)
		{
			const bool bStunned = Unit->IsStunned();
			Bits |= Unit->IsGuarding() ? 1 : 0;
			Bits |= Absorb > 0.f ? Ward : 0;
			Bits |= bStunned ? 4 : 0;
			Bits |= (Unit->IsRooted() && !bStunned) ? 8 : 0;
			Bits |= Unit->GetSpeedShare() < 0.999f ? 16 : 0;
		}
		FBSFxUnitWatch* Watch = Watches.Find(Unit);
		if (!Watch)
		{
			if (Bits == 0)
			{
				continue;
			}
			Watch = &Watches.Add(Unit);
		}
		const uint8 Changed = Bits ^ Watch->Bits;
		const uint8 Before = Watch->Bits;
		const float AbsorbBefore = Watch->Absorb;
		const float WardAge = Watch->WardSeconds;
		const float WardTotal = Watch->WardTotal;
		Watch->Bits = Bits;
		Watch->Absorb = Absorb;
		Watch->BlockAt = FMath::Max(Watch->BlockAt, Unit->GetWardHitTime());
		// A remote unit carries the remaining points, without the cause of a change to zero.
		if (GetWorld()->GetNetMode() == NM_Client && AbsorbBefore > Absorb && Absorb > 0.f)
		{
			Watch->BlockAt = GetWorld()->GetTimeSeconds();
		}
		Watch->WardSeconds = (Bits & Ward) ? ((Before & Ward) ? WardAge + DeltaTime : 0.f) : 0.f;
		if ((Bits & Ward) && !(Before & Ward))
		{
			Watch->WardTotal = Unit->GetAbsorbSecondsLeft();   // each shell's own length (a Mender's glow, a War Pig's mud)
		}
		// One colour for a skill (ground-001): what a unit is under takes the colour family of the skill that laid it.
		// Combat does not say which skill that was; it is the newest of the skills that struck or healed the unit just
		// now that is known to lay this state (the table's "colours"), or else the unit's own last one. Neither: the
		// row's own. "Just now": a state laid long after either skill is someone else's doing (a friend's shell on one
		// who wore mud a minute ago), and keeps the row's own colour.
		// What this does not know (the judge's read of ground-001; an open question on the wiki's Combat page): a state
		// that is laid AGAIN while it lasts keeps the colour it began with, whoever laid it the second time; and two
		// skills that lay the same state on one unit within a second are told apart only by which struck last. Both
		// need combat to say, with the state, which skill laid it.
		const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		const FName OwnSkill = Watch->HitSkill;
		const bool bOwnNow = Now - Watch->OwnAt < 1.5;
		FName Tints[UE_ARRAY_COUNT(StateRows)];
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(StateRows)); ++Index)
		{
			const uint8 Bit = static_cast<uint8>(1 << Index);
			if ((Changed & Bit) && (Bits & Bit))
			{
				FName Tint = (bOwnNow && GivesState(OwnSkill, Bit)) ? TintOf(OwnSkill) : FName();
				for (int32 Blow = 0; Blow < FBSFxUnitWatch::MaxStruck; ++Blow)
				{
					if (Now - Watch->StruckAt[Blow] < 1.0 && GivesState(Watch->StruckBy[Blow], Bit))
					{
						Tint = TintOf(Watch->StruckBy[Blow]);
						break;
					}
				}
				Watch->StateTint[Index] = Tint;
				Watch->StateAt[Index] = Now;
			}
			Tints[Index] = Watch->StateTint[Index];
		}
		// Watch is not read below: beginning an effect may not move the map, but nothing here depends on that.
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(StateRows)) && Changed != 0; ++Index)
		{
			const uint8 Bit = static_cast<uint8>(1 << Index);
			const FBSFxRow* Row = (Changed & Bit) ? GetData().Find(StateRows[Index]) : nullptr;
			if (!Row)
			{
				continue;
			}
			if (Bits & Bit)
			{
				BeginTinted(Row, EBSFxMoment::Cast, Unit, Unit, Tints[Index]);
			}
			else
			{
				if (FBSFxInstance* Live = FindLasting(Unit, Row->Id, EBSFxMoment::Cast))
				{
					End(*Live);
				}
				// A shell that ran its whole time only fades; one that blows broke, breaks. The dead keep nothing.
				const bool bQuiet = bDead || (Bit == Ward && WardTotal > 0.f && WardAge >= WardTotal - 0.3f);
				if (!bQuiet && HasMoment(Row, EBSFxMoment::Release))
				{
					BeginTinted(Row, EBSFxMoment::Release, Unit, Unit, Tints[Index]);
				}
			}
		}
		if ((Bits & Ward) && (Before & Ward) && Absorb < AbsorbBefore - 0.5f)
		{
			// The shell soaked up a blow (combat announces none for it): it ripples.
			if (const FBSFxRow* Row = GetData().Find(StateRows[1]))
			{
				BeginTinted(Row, EBSFxMoment::Impact, Unit, Unit, Tints[1]);
			}
		}
	}
}

void UBSEffectsSubsystem::NoteStruck(UBSCombatComponent* Target, FName SkillId)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	static const FName StateRows[] = { TEXT("state_guard"), TEXT("state_ward"), TEXT("state_stun"), TEXT("state_root"), TEXT("state_slow") };
	if (!Target || SkillId.IsNone())
	{
		return;
	}
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	FName Late[UE_ARRAY_COUNT(StateRows)];
	uint8 LateBits = 0;
	{
		FBSFxUnitWatch& Struck = Watches.FindOrAdd(Target);
		for (int32 Blow = FBSFxUnitWatch::MaxStruck - 1; Blow > 0; --Blow)
		{
			Struck.StruckBy[Blow] = Struck.StruckBy[Blow - 1];
			Struck.StruckAt[Blow] = Struck.StruckAt[Blow - 1];
		}
		Struck.StruckBy[0] = SkillId;
		Struck.StruckAt[0] = Now;
		// The state can be seen before the blow that laid it is heard (in an online game its bit and the blow's event
		// travel apart; here WatchStates may run first). A state that began in the last half second with no skill known
		// for it, and that this skill lays, is this skill's: its effect begins again in this skill's colour.
		const FName Tint = TintOf(SkillId);
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(StateRows)) && !Tint.IsNone(); ++Index)
		{
			const uint8 Bit = static_cast<uint8>(1 << Index);
			if ((Struck.Bits & Bit) && Struck.StateTint[Index].IsNone() && Now - Struck.StateAt[Index] < 0.5 && GivesState(SkillId, Bit))
			{
				Struck.StateTint[Index] = Tint;
				Late[Index] = Tint;
				LateBits |= Bit;
			}
		}
	}
	// (The watch is not read below: beginning an effect may move the map.)
	for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(StateRows)) && LateBits != 0; ++Index)
	{
		const FBSFxRow* Row = (LateBits & (1 << Index)) ? GetData().Find(StateRows[Index]) : nullptr;
		if (!Row)
		{
			continue;
		}
		if (!HasNiagaraTint(Row, EBSFxMoment::Cast, Late[Index]))
		{
			continue;   // the row has nothing made for this colour: what plays is right as it is
		}
		if (FBSFxInstance* Live = FindLasting(Target, Row->Id, EBSFxMoment::Cast))
		{
			if (Live->Tint == Late[Index])
			{
				continue;
			}
			End(*Live);
		}
		BeginTinted(Row, EBSFxMoment::Cast, Target, Target, Late[Index]);
	}
}

void UBSEffectsSubsystem::TickAimRings()
{
	static const FName SoftRow(TEXT("aim_soft"));
	static const FName GroundRow(TEXT("aim_ground"));
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	// The soft target's ring: under the unit a skill for one foe would take now, while nobody is chosen.
	UBSCombatComponent* Soft = (bEnabled && Combat) ? Combat->GetShownSoftTarget() : nullptr;
	if (Soft != SoftRingUnit.Get())
	{
		if (UBSCombatComponent* Old = SoftRingUnit.Get())
		{
			if (FBSFxInstance* Live = FindLasting(Old, SoftRow, EBSFxMoment::Cast))
			{
				End(*Live);
			}
		}
		SoftRingUnit = Soft;
		if (const FBSFxRow* Row = Soft ? GetData().Find(SoftRow) : nullptr)
		{
			Begin(Row, EBSFxMoment::Cast, Soft, Soft, nullptr);
		}
	}
	// The held circle's ring: where it would fall, moved with the pointer until the key is let go.
	FVector Point = FVector::ZeroVector;
	float Radius = 0.f;
	const bool bHeld = bEnabled && Combat && Player && Combat->GetHeldGroundAim(Point, Radius);
	FBSFxInstance* Ring = Player ? FindLasting(Player, GroundRow, EBSFxMoment::Ground) : nullptr;
	if (Ring && Ring->bEnding)
	{
		Ring = nullptr;
	}
	if (bHeld && !Ring)
	{
		if (const FBSFxRow* Row = GetData().Find(GroundRow))
		{
			Ring = Begin(Row, EBSFxMoment::Ground, Player, nullptr, &Point);
			if (Ring)
			{
				Ring->Radius = FMath::Max(Radius, 50.f);
				Ring->Duration = 0.f;
				Ring->TotalLife = 600.f;
			}
		}
	}
	if (Ring)
	{
		if (bHeld)
		{
			Ring->TargetPlace = Point;
			Ring->bHasTargetPlace = true;
			Ring->Radius = FMath::Max(Radius, 50.f);
		}
		else
		{
			End(*Ring);
		}
	}
	bGroundRing = bHeld;
}

void UBSEffectsSubsystem::WatchDashes(float DeltaTime)
{
	for (int32 Index = DashWatch.Num() - 1; Index >= 0; --Index)
	{
		FBSFxDashWatch& Watch = DashWatch[Index];
		UBSCombatComponent* Unit = Watch.Unit.Get();
		const FBSFxRow* Row = GetData().Find(Watch.RowId);
		if (!Unit || !Row || Unit->IsDead())
		{
			DashWatch.RemoveAtSwap(Index);
			continue;
		}
		if (Unit->IsDashing())
		{
			if (!Watch.bBegun)
			{
				Watch.bBegun = true;
				Begin(Row, EBSFxMoment::Rush, Unit, Unit->GetTarget(), nullptr);
			}
			continue;
		}
		if (Watch.bBegun)
		{
			if (FBSFxInstance* Live = FindLasting(Unit, Row->Id, EBSFxMoment::Rush))
			{
				End(*Live);
			}
			DashWatch.RemoveAtSwap(Index);
			continue;
		}
		Watch.Left -= DeltaTime;
		if (Watch.Left <= 0.f)
		{
			DashWatch.RemoveAtSwap(Index);
		}
	}
}

void UBSEffectsSubsystem::TickFans(float DeltaTime)
{
	for (int32 Index = Fans.Num() - 1; Index >= 0; --Index)
	{
		Fans[Index].Wait -= DeltaTime;
		if (Fans[Index].Wait > 0.f)
		{
			continue;
		}
		const FBSFxFan Fan = Fans[Index];
		Fans.RemoveAtSwap(Index);
		UBSCombatComponent* Unit = Fan.Unit.Get();
		const FBSFxRow* Row = GetData().Find(Fan.RowId);
		const AActor* Owner = Unit ? Unit->GetOwner() : nullptr;
		if (!Owner || !Row || Row->FanCount <= 0 || Unit->IsDead() || !HasMoment(Row, EBSFxMoment::Travel))
		{
			continue;
		}
		const FVector Origin = Unit->GetUnitLocation();
		const FVector Ahead = Owner->GetActorForwardVector().GetSafeNormal2D();
		const float Yaw = static_cast<float>(Ahead.Rotation().Yaw);
		// The slots of the fan, and which of them combat's own flyers took.
		const int32 Number = FMath::Min(Row->FanCount, 9);
		bool bTaken[9] = {};
		int32 Real = 0;
		for (const FBSFxInstance& Instance : Instances)
		{
			const UBSCombatComponent* At = Instance.Target.Get();
			if (Instance.Moment != EBSFxMoment::Travel || Instance.Row != Row || Instance.Source.Get() != Unit || Instance.bFree || Instance.Age > 0.35f || !At)
			{
				continue;
			}
			++Real;
			const float Off = FMath::FindDeltaAngleDegrees(Yaw, static_cast<float>((At->GetUnitLocation() - Origin).Rotation().Yaw));
			int32 Best = INDEX_NONE;
			float BestGap = 1.e9f;
			for (int32 Slot = 0; Slot < Number; ++Slot)
			{
				const float Angle = Number > 1 ? (static_cast<float>(Slot) / (Number - 1) - 0.5f) * Row->FanDegrees * 0.84f : 0.f;
				if (!bTaken[Slot] && FMath::Abs(Angle - Off) < BestGap)
				{
					BestGap = FMath::Abs(Angle - Off);
					Best = Slot;
				}
			}
			if (Best != INDEX_NONE)
			{
				bTaken[Best] = true;
			}
		}
		int32 Added = 0;
		for (int32 Slot = 0; Slot < Number; ++Slot)
		{
			if (bTaken[Slot])
			{
				continue;
			}
			const float Angle = (Number > 1 ? (static_cast<float>(Slot) / (Number - 1) - 0.5f) * Row->FanDegrees * 0.84f : 0.f) + Random.FRandRange(-2.f, 2.f);
			const FVector Way = Ahead.RotateAngleAxis(Angle, FVector::UpVector);
			FVector Goal = Origin + Way * (Row->FanRange * Random.FRandRange(0.82f, 1.06f));
			FVector Normal;
			FVector Ground;
			if (FindGround(Goal, Ground, Normal))
			{
				Goal = Ground;
			}
			FBSFxInstance* Flight = Begin(Row, EBSFxMoment::Travel, Unit, nullptr, &Goal);
			if (!Flight)
			{
				continue;
			}
			FVector From = Origin;
			ResolveAnchor(*Flight, Row->TravelFrom, From);
			Flight->bFree = true;
			Flight->FreeFrom = From;
			Flight->FreeTo = Goal;
			Flight->FreeSeconds = static_cast<float>(FVector::Dist(From, Goal)) / FMath::Max(Row->FanSpeed, 100.f);
			Flight->MoverPlace = From;
			Flight->MoverWay = (Goal - From).GetSafeNormal(UE_SMALL_NUMBER, Way);
			++Added;
		}
		if (Real == 0 && Added > 0 && HasMoment(Row, EBSFxMoment::Release))
		{
			Begin(Row, EBSFxMoment::Release, Unit, nullptr, nullptr);
		}
		Note(FString::Printf(TEXT("the fan of %s: %d of combat's, %d more to the ground"), *Row->Id.ToString(), Real, Added));
	}
}

void UBSEffectsSubsystem::BindUnits(float DeltaTime)
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (!Combat)
	{
		return;
	}
	BindCombat(Combat);
	// A cast's start and end are told by each unit, not by combat as a whole: every unit is listened to, a new one
	// from its first frame. One that began a cast before it was heard (a boar set down beside the hero opens with its
	// rush in the frame it appears) is taken up now, a frame late: its cast's end will be heard.
	TArray<UBSCombatComponent*> Units;
	Combat->GetUnits(Units);
	for (UBSCombatComponent* Unit : Units)
	{
		if (Unit && !BoundUnits.Contains(Unit))
		{
			Unit->OnCastStarted.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleCastStarted);
			Unit->OnCastEnded.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleCastEnded);
			if (Unit->GetCreatureId().IsNone())
			{
				Unit->OnExperienceGained.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleExperience);
				Unit->OnLootReceived.AddUniqueDynamic(this, &UBSEffectsSubsystem::HandleLoot);
				LastLevels.Add(Unit, Unit->GetLevel());
			}
			BoundUnits.Add(Unit);
			if (Unit->IsCasting() && !Unit->GetCreatureId().IsNone())
			{
				HandleCastStarted(Unit, Unit->GetCastSkillId(), 1.f);
			}
		}
		else if (Unit)
		{
			// A level that was set and not gained (a save read after the hero appeared, an AI player given its level, a
			// test's BSCombatLevel) is taken as it is, every frame: only a level that rises with experience is a level
			// gained. Without this the first kill after such a change played the level's light (21 Nov 2026: the zone's
			// pictures showed a column of light on a mage of level 4 for one boar).
			if (int32* Last = LastLevels.Find(Unit))
			{
				*Last = Unit->GetLevel();
			}
		}
	}
	if (BoundUnits.Num() > Units.Num() + 32)
	{
		for (auto It = BoundUnits.CreateIterator(); It; ++It)
		{
			if (!It->IsValid())
			{
				It.RemoveCurrent();
			}
		}
		for (auto It = Watches.CreateIterator(); It; ++It)
		{
			if (!It->Key.IsValid())
			{
				It.RemoveCurrent();
			}
		}
	}
	WatchStates(Units, DeltaTime);
}

float UBSEffectsSubsystem::HitMomentOf(const UBSCombatComponent* Unit, FName SkillId, float CastSeconds) const
{
	if (CastSeconds > 0.f)
	{
		return CastSeconds;   // a cast's clip is timed by combat so that its blow is the cast's end
	}
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	if (const FBSSkillSpec* Skill = Combat ? SkillOf(Unit, SkillId) : nullptr)
	{
		if (const float* Seconds = Combat->GetData().ClipHitSeconds.Find(Skill->Clip))
		{
			return *Seconds;
		}
	}
	return UBSCombatSettings::Get()->SwingSeconds;
}

void UBSEffectsSubsystem::HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!bEnabled || !Unit)
	{
		return;
	}
	{
		// The blows of this use are counted from here.
		FBSFxUnitWatch& Watch = Watches.FindOrAdd(Unit);
		Watch.HitSkill = SkillId;
		Watch.HitCount = 0;
		Watch.OwnAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		Watch.ActiveSkill = SkillId;
		Watch.WindSeconds = Seconds;
		Watch.bWinding = Seconds > 0.f;
		Watch.bSignature = SkillId == TEXT("sk_ringing_blow") || SkillId == TEXT("sk_drawn_shot") ||
			SkillId == TEXT("sk_rune_ring") || SkillId == TEXT("sk_quiet_ground") || SkillId == TEXT("sk_six_cuts");
		Watch.ReleaseAt = -100.;
		Watch.StrikeAt = -100.;
		if (Unit->IsPlayer() && Watch.bSignature && Watch.bWinding)
		{
			FrameCast(Unit, SkillId);
		}
	}
	const FBSFxRow* Row = GetData().Find(SkillId);
	if (!Row)
	{
		return;
	}
	const bool bCreature = !Unit->GetCreatureId().IsNone();
	UBSCombatComponent* Target = Unit->GetTarget();
	if (HasMoment(Row, EBSFxMoment::Begin))
	{
		Begin(Row, EBSFxMoment::Begin, Unit, Target, nullptr);
	}
	if (!bCreature && HasMoment(Row, EBSFxMoment::Rush))
	{
		FBSFxDashWatch& Dash = DashWatch.AddDefaulted_GetRef();
		Dash.Unit = Unit;
		Dash.RowId = SkillId;
	}
	if (Row->FanCount > 0)
	{
		FBSFxFan& Fan = Fans.AddDefaulted_GetRef();
		Fan.Unit = Unit;
		Fan.RowId = SkillId;
		Fan.Wait = HitMomentOf(Unit, SkillId, Seconds) + 0.05f;
	}
	if (Seconds > 0.f)
	{
		const EBSFxMoment Moment = bCreature ? EBSFxMoment::Tell : EBSFxMoment::Cast;
		if (HasMoment(Row, Moment))
		{
			if (FBSFxInstance* Gathering = Begin(Row, Moment, Unit, Target, nullptr))
			{
				Gathering->Duration = Seconds;
			}
		}
		if (bCreature && HasMoment(Row, EBSFxMoment::Rush))
		{
			if (AActor* Creature = Unit->GetOwner(); Cast<IBSCombatBrain>(Creature))
			{
				RushWatch.AddUnique(Creature);
			}
		}
	}
	if (HasMoment(Row, EBSFxMoment::Swing))
	{
		if (FBSFxInstance* Swing = Begin(Row, EBSFxMoment::Swing, Unit, Target, nullptr))
		{
			Swing->Zero = HitMomentOf(Unit, SkillId, Seconds);
			Swing->TotalLife += Swing->Zero;
		}
	}
}

void UBSEffectsSubsystem::HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (FBSFxUnitWatch* W = Unit ? Watches.Find(Unit) : nullptr; W && W->ActiveSkill == SkillId)
	{
		W->bWinding = false;
		if (bCompleted && GetWorld())
		{
			W->ReleaseAt = GetWorld()->GetTimeSeconds();
		}
		else
		{
			W->ActiveSkill = NAME_None;
			W->ReleaseAt = W->StrikeAt = -100.;
		}
	}
	if (!Unit)
	{
		return;
	}
	for (int32 Index = Instances.Num() - 1; Index >= 0; --Index)
	{
		FBSFxInstance& Instance = Instances[Index];
		if (Instance.Source.Get() != Unit || !Instance.Row || Instance.Row->Id != SkillId)
		{
			continue;
		}
		if (Instance.Moment == EBSFxMoment::Cast || Instance.Moment == EBSFxMoment::Tell)
		{
			End(Instance);
		}
		else if (Instance.Moment == EBSFxMoment::Swing && !bCompleted)
		{
			// A wind-up that was broken leaves no arc.
			Note(FString::Printf(TEXT("swing of %s cut short: its arc is taken away"), *SkillId.ToString()));
			Instances.RemoveAtSwap(Index);
		}
	}
}

void UBSEffectsSubsystem::HandleProjectile(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!bEnabled || !Source || !Projectile)
	{
		return;
	}
	const FBSFxRow* Row = GetData().Find(SkillId);
	if (!Row)
	{
		return;
	}
	if (HasMoment(Row, EBSFxMoment::Release))
	{
		// One glint for a fan of several that leave in the same frame.
		bool bJustNow = false;
		for (const FBSFxInstance& Instance : Instances)
		{
			bJustNow |= Instance.Moment == EBSFxMoment::Release && Instance.Row == Row && Instance.Source.Get() == Source && Instance.Age < 0.04f;
		}
		if (!bJustNow)
		{
			Begin(Row, EBSFxMoment::Release, Source, Target, nullptr);
		}
	}
	if (!HasMoment(Row, EBSFxMoment::Travel))
	{
		return;
	}
	FBSFxInstance* Flight = Begin(Row, EBSFxMoment::Travel, Source, Target, nullptr);
	if (!Flight)
	{
		return;
	}
	// Combat's own dart is the flight's truth and stays; only its plain shape is put away, the row draws what is seen.
	if (USceneComponent* Shape = Projectile->GetRootComponent())
	{
		Shape->SetVisibility(false, true);
	}
	Flight->Mover = Projectile;
	const FVector Actual = Projectile->GetActorLocation();
	FVector From = Actual;
	ResolveAnchor(*Flight, Row->TravelFrom, From);
	const FVector Goal = Target ? Target->GetUnitLocation() : Actual + Projectile->GetActorForwardVector() * 1000.f;
	Flight->MoverStartOffset = From - Actual;
	Flight->MoverStartDistance = static_cast<float>(FVector::Dist(Actual, Goal));
	Flight->MoverPlace = From;
	Flight->MoverWay = (Goal - From).GetSafeNormal(UE_SMALL_NUMBER, Projectile->GetActorForwardVector());
}

void UBSEffectsSubsystem::HandleMiss(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, EBSMissKind Kind)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	// A blow that went past: a pale whiff where it would have landed. One that met a creature running home shows nothing.
	static const FName MissRow(TEXT("miss"));
	if (bEnabled && Target && Kind == EBSMissKind::Miss)
	{
		if (const FBSFxRow* Row = GetData().Find(MissRow))
		{
			Begin(Row, EBSFxMoment::Impact, Source, Target, nullptr);
		}
	}
}

void UBSEffectsSubsystem::HandleGroundEffect(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!bEnabled)
	{
		return;
	}
	if (const FBSFxRow* Row = GetData().Find(SkillId))
	{
		if (FBSFxInstance* Circle = Begin(Row, EBSFxMoment::Ground, Source, nullptr, &Location))
		{
			Circle->TotalLife = FMath::Max(Seconds, 0.1f);
			Circle->Radius = Radius;
			Circle->Duration = Seconds;
		}
	}
}

void UBSEffectsSubsystem::HandleLoot(UBSCombatComponent* Unit, FName ItemId, int32 Count)
{
	static const FName LootRow(TEXT("loot"));
	const UWorld* World = GetWorld();
	if (!bEnabled || !Unit || !World)
	{
		return;
	}
	FBSFxUnitWatch& Watch = Watches.FindOrAdd(Unit);
	if (World->GetTimeSeconds() - Watch.LootAt < UBSEffectsSettings::Get()->LootEverySeconds)
	{
		return;
	}
	Watch.LootAt = World->GetTimeSeconds();
	if (const FBSFxRow* Row = GetData().Find(LootRow))
	{
		Begin(Row, EBSFxMoment::Impact, Unit, Unit, nullptr);
	}
}

void UBSEffectsSubsystem::HandleThingUsed(FName ObjectId, int32 Point)
{
	static const FName UseRow(TEXT("quest_use"));
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (bEnabled && Player)
	{
		// Seen and heard as his hand is on the thing (AN, Animation/BSHandWork.h); at once when he plays no clip for it.
		TWeakObjectPtr<UBSEffectsSubsystem> Weak(this);
		TWeakObjectPtr<UBSCombatComponent> Unit(Player);
		UBSHandWorkSubsystem::AtContact(this, Player->GetOwner(), [Weak, Unit]()
		{
			UBSEffectsSubsystem* Self = Weak.Get();
			const FBSFxRow* Row = Self && Unit.IsValid() ? Self->GetData().Find(UseRow) : nullptr;
			if (Row)
			{
				Self->Begin(Row, EBSFxMoment::Impact, Unit.Get(), Unit.Get(), nullptr);
			}
		});
	}
}

void UBSEffectsSubsystem::HandleQuestCompleted(FName QuestId)
{
	static const FName DoneRow(TEXT("quest_done"));
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(this);
	UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	if (bEnabled && Player)
	{
		if (const FBSFxRow* Row = GetData().Find(DoneRow))
		{
			Begin(Row, EBSFxMoment::Impact, Player, Player, nullptr);
		}
	}
}

void UBSEffectsSubsystem::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	if (!bEnabled || !Target)
	{
		return;
	}
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	static const FName DefaultRow(TEXT("default_hit"));
	static const FName CritRow(TEXT("crit"));
	static const FName GuardRow(TEXT("state_guard"));
	const FBSFxRow* Row = GetData().Find(SkillId);
	if (!Row)
	{
		++Counters.NoRow;
		Row = GetData().Find(DefaultRow);
	}
	if (!Row)
	{
		return;
	}
	// Which blow of its skill this is, and whether it is the last of several.
	int32 HitIndex = 0;
	bool bLast = false;
	if (Source)
	{
		FBSFxUnitWatch& Watch = Watches.FindOrAdd(Source);
		if (Watch.HitSkill != SkillId)
		{
			Watch.HitSkill = SkillId;
			Watch.HitCount = 0;
		}
		HitIndex = Watch.HitCount++;
		if (GetWorld() && Watch.ActiveSkill == SkillId)
		{
			Watch.StrikeAt = GetWorld()->GetTimeSeconds();
		}
		const int32 Hits = HitsOf(Source, SkillId);
		bLast = Hits > 1 && HitIndex >= Hits - 1;
	}
	if (Amount > 0.f)
	{
		Contact(Source, Target, SkillId, bKilled, bCritical, bLast);
	}
	float Strength = bCritical ? Settings->CritSizeScale : 1.f;
	if (bLast && Row->bShakeOnLastHitOnly)
	{
		Strength *= Settings->LastHitSizeScale;
	}
	if (HasMoment(Row, EBSFxMoment::Impact))
	{
		if (FBSFxInstance* Impact = Begin(Row, EBSFxMoment::Impact, Source, Target, nullptr))
		{
			Impact->HitIndex = HitIndex;
			Impact->Strength = Strength;
		}
	}
	// (ground-001: what this unit is under after this blow takes this skill's colour; see WatchStates)
	NoteStruck(Target, SkillId);
	const FName GuardTint = Watches.FindOrAdd(Target).StateTint[0];
	if (bCritical)
	{
		if (const FBSFxRow* Crit = GetData().Find(CritRow))
		{
			// The critical hit's star in its skill's own colour.
			BeginTinted(Crit, EBSFxMoment::Impact, Source, Target, TintOf(SkillId));
		}
		Note(FString::Printf(TEXT("a critical hit of %s"), *SkillId.ToString()));
	}
	if (Target->IsGuarding())
	{
		// A blow on a planted shield: the shield flashes.
		Watches.FindOrAdd(Target).BlockAt = GetWorld()->GetTimeSeconds();
		if (const FBSFxRow* Guard = GetData().Find(GuardRow))
		{
			BeginTinted(Guard, EBSFxMoment::Impact, Target, Target, GuardTint);
		}
	}

	const bool bPlayerStruck = Target->IsPlayer();
	const bool bPlayerStrikes = Source && Source->IsPlayer();
	const FVector TargetPlace = Target->GetUnitLocation();
	const FVector SourcePlace = Source ? Source->GetUnitLocation() : TargetPlace;

	// The hold: both bodies for a blow at arm's length, the struck one alone for what flew there.
	if (Row->HoldSeconds > 0.f
		&& (bPlayerStruck || bPlayerStrikes || FVector::DistSquared(TargetPlace, CameraPlace) < FMath::Square(Settings->HoldMaxDistance)))
	{
		const FVector Way = (TargetPlace - SourcePlace).GetSafeNormal2D();
		// Keep the accent on contact brief even on a critical. Never hold a ranged caster at a distance.
		const float Beat = bLast && SkillId == TEXT("sk_six_cuts") ? .08f : Row->HoldSeconds;
		const float Seconds = FMath::Min(Beat * (bCritical ? Settings->CritHoldScale : 1.f), .085f);
		// A cast keeps its clip in time with the rule clock even under a hit. Its spine still reacts.
		if (!Target->IsCasting())
		{
			HoldUnit(Target, Seconds, Way);
		}
		const bool bMiddleCut = SkillId == TEXT("sk_six_cuts") && !bLast;
		if (Source && Source != Target && !bMiddleCut && (!Source->IsCasting() || (bLast && SkillId == TEXT("sk_six_cuts") && Source->GetCastSkillId() == SkillId))
			&& FVector::DistSquared2D(TargetPlace, SourcePlace) < FMath::Square(450.f))
		{
			HoldUnit(Source, Seconds);
		}
	}

	// The tremble: only the player's own blows and the blows he takes.
	if (bPlayerStrikes || bPlayerStruck)
	{
		EBSFxShake Level = Row->Shake;
		if (Row->bShakeOnLastHitOnly && !bLast)
		{
			Level = EBSFxShake::None;
		}
		if (bCritical && bPlayerStrikes && Settings->bCritShakesHarder)
		{
			Level = static_cast<EBSFxShake>(FMath::Min(static_cast<int32>(Level) + 1, static_cast<int32>(EBSFxShake::Heavy)));
		}
		if (bPlayerStruck)
		{
			const EBSFxShake Least = FBSEffectsData::ParseShake(Settings->ShakeWhenStruck.ToString());
			Level = static_cast<EBSFxShake>(FMath::Max(static_cast<int32>(Level), static_cast<int32>(Least)));
		}
		ShakeCamera(Level);
	}
}

void UBSEffectsSubsystem::HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId)
{
	SkillId = FBSActionData::LooksOf(SkillId);
	// A heal lands as a blow does: the skill's impact part, on whoever is healed.
	if (bEnabled && Target)
	{
		// (a shell laid with it takes this skill's colour; see WatchStates)
		NoteStruck(Target, SkillId);
	}
	if (bEnabled && Target && Amount > 0.f)
	{
		if (const FBSFxRow* Row = GetData().Find(SkillId))
		{
			Begin(Row, EBSFxMoment::Impact, Source, Target, nullptr);
		}
	}
}

void UBSEffectsSubsystem::HandleUnitDied(UBSCombatComponent* Unit, UBSCombatComponent* Killer)
{
	static const FName DeathRow(TEXT("death"));
	if (bEnabled && Unit && (Unit->GetCreatureId().IsNone() || !UBSEffectsSettings::Get()->NoDeathDust.Contains(Unit->GetCreatureId())))
	{
		if (const FBSFxRow* Row = GetData().Find(DeathRow))
		{
			Begin(Row, EBSFxMoment::Impact, Killer, Unit, nullptr);
		}
	}
}

void UBSEffectsSubsystem::HandleExperience(UBSCombatComponent* Unit, int32 Amount, int32 Experience, int32 Level)
{
	static const FName LevelRow(TEXT("level_up"));
	static const FName ColumnRow(TEXT("level_up_column"));
	if (!Unit)
	{
		return;
	}
	int32& Last = LastLevels.FindOrAdd(Unit, Level);
	if (Level > Last && bEnabled)
	{
		if (const FBSFxRow* Row = GetData().Find(LevelRow))
		{
			// One cue for the one who gained it, and it goes with him.
			Begin(Row, EBSFxMoment::Impact, Unit, Unit, nullptr);
		}
		// And the column of light that rises round him: a row of its own, so that the ring on the
		// ground stays what it was. Its Niagara system is in effects_niagara.json; without it the row draws nothing.
		if (const FBSFxRow* Row = GetData().Find(ColumnRow); Row && HasMoment(Row, EBSFxMoment::Impact))
		{
			Begin(Row, EBSFxMoment::Impact, Unit, Unit, nullptr);
		}
	}
	Last = Level;
}

void UBSEffectsSubsystem::WatchRushes()
{
	for (int32 Index = RushWatch.Num() - 1; Index >= 0; --Index)
	{
		const IBSCombatBrain* Creature = Cast<IBSCombatBrain>(RushWatch[Index].Get());
		UBSCombatComponent* Unit = Creature ? Creature->GetCombat() : nullptr;
		if (!Unit || Unit->IsDead())
		{
			RushWatch.RemoveAtSwap(Index);
			continue;
		}
		const EBSRushPhase Phase = Creature->GetRushPhase();
		const FName RowId = UBSCombatSettings::Get()->RushAbility;
		const FBSFxRow* Row = GetData().Find(RowId);
		FBSFxInstance* Live = Row ? FindLasting(Unit, RowId, EBSFxMoment::Rush) : nullptr;
		if (Phase == EBSRushPhase::Rush)
		{
			if (Row && !Live)
			{
				Begin(Row, EBSFxMoment::Rush, Unit, Unit->GetTarget(), nullptr);
			}
		}
		else
		{
			if (Live && !Live->bEnding)
			{
				End(*Live);
			}
			if (Phase != EBSRushPhase::Tell)
			{
				RushWatch.RemoveAtSwap(Index);
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------ the hold and the tremble

void UBSEffectsSubsystem::HoldUnit(UBSCombatComponent* Unit, float Seconds, const FVector& RecoilWay)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	const ACharacter* Owner = Unit ? Cast<ACharacter>(Unit->GetOwner()) : nullptr;
	USkeletalMeshComponent* Body = Owner ? Owner->GetMesh() : nullptr;
	Seconds = FMath::Min(Seconds * Settings->HoldScale, Settings->MaxHoldSeconds);
	if (!Body || !Body->GetSkeletalMeshAsset() || Seconds <= 0.f || !bEnabled || !IsHitHoldOn())
	{
		return;
	}
	FBSFxHold* Hold = Holds.FindByPredicate([Body](const FBSFxHold& Each) { return Each.Body.Get() == Body; });
	if (!Hold)
	{
		Hold = &Holds.AddDefaulted_GetRef();
		Hold->Body = Body;
	}
	if (!Hold->bRateHeld)
	{
		Hold->SavedRate = Body->GlobalAnimRateScale;
		Body->GlobalAnimRateScale = Hold->SavedRate * Settings->HoldRate;
		Hold->bRateHeld = true;
		++Counters.Holds;
	}
	Hold->Left = FMath::Max(Hold->Left, Seconds);
	if (!RecoilWay.IsNearlyZero() && Settings->RecoilDistance > 0.f && !Unit->IsDead())
	{
		Hold->bRecoil = true;
		Hold->RecoilWay = RecoilWay;
		Hold->RecoilAge = 0.f;
	}
	Note(FString::Printf(TEXT("hold %s for %.0f ms%s"), *Unit->GetUnitName(), Seconds * 1000.f, Hold->bRecoil ? TEXT(", with a recoil") : TEXT("")));
}

void UBSEffectsSubsystem::TickHolds(float DeltaTime)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	for (int32 Index = Holds.Num() - 1; Index >= 0; --Index)
	{
		FBSFxHold& Hold = Holds[Index];
		USkeletalMeshComponent* Body = Hold.Body.Get();
		if (!Body)
		{
			Holds.RemoveAtSwap(Index);
			continue;
		}
		if (Hold.bRateHeld)
		{
			Hold.Left -= DeltaTime;
			if (Hold.Left <= 0.f)
			{
				Body->GlobalAnimRateScale = Hold.SavedRate;
				Hold.bRateHeld = false;
			}
		}
		if (Hold.bRecoil)
		{
			// Out fast, back slower, a small lobe the other way, still: the body only, its place in the world untouched.
			Hold.RecoilAge += DeltaTime;
			const float Peak = Settings->RecoilPeakSeconds;
			const float Whole = FMath::Max(Settings->RecoilSeconds, Peak + 0.02f);
			const float Back = Peak + (Whole - Peak) * 0.55f;
			float Share = 0.f;
			if (Hold.RecoilAge < Peak)
			{
				Share = FMath::Sin(Hold.RecoilAge / Peak * UE_HALF_PI);
			}
			else if (Hold.RecoilAge < Back)
			{
				Share = 0.5f + 0.5f * FMath::Cos((Hold.RecoilAge - Peak) / (Back - Peak) * UE_PI);
			}
			else if (Hold.RecoilAge < Whole)
			{
				Share = -0.11f * FMath::Sin((Hold.RecoilAge - Back) / (Whole - Back) * UE_PI);
			}
			const USceneComponent* Parent = Body->GetAttachParent();
			const FVector World = Hold.RecoilWay * (Share * Settings->RecoilDistance);
			const FVector Wanted = Parent ? Parent->GetComponentTransform().InverseTransformVectorNoScale(World) : World;
			Body->AddRelativeLocation(Wanted - Hold.Applied);
			Hold.Applied = Wanted;
			if (Hold.RecoilAge >= Whole)
			{
				Body->AddRelativeLocation(-Hold.Applied);
				Hold.Applied = FVector::ZeroVector;
				Hold.bRecoil = false;
			}
		}
		if (!Hold.bRateHeld && !Hold.bRecoil)
		{
			Holds.RemoveAtSwap(Index);
		}
	}
}

void UBSEffectsSubsystem::ReleaseHolds()
{
	for (FBSFxHold& Hold : Holds)
	{
		if (USkeletalMeshComponent* Body = Hold.Body.Get())
		{
			if (Hold.bRateHeld)
			{
				Body->GlobalAnimRateScale = Hold.SavedRate;
			}
			if (!Hold.Applied.IsZero())
			{
				Body->AddRelativeLocation(-Hold.Applied);
			}
		}
	}
	Holds.Reset();
}

void UBSEffectsSubsystem::ShakeCamera(EBSFxShake Level, float Scale)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	float Degrees = 0.f;
	switch (Level)
	{
	case EBSFxShake::Light: Degrees = Settings->ShakeLightDegrees; break;
	case EBSFxShake::Medium: Degrees = Settings->ShakeMediumDegrees; break;
	case EBSFxShake::Heavy: Degrees = Settings->ShakeHeavyDegrees; break;
	default: break;
	}
	Degrees *= Scale;
	if (Degrees <= 0.f || !bEnabled || !IsCameraShakeOn())
	{
		return;
	}
	const UWorld* World = GetWorld();
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (Controller && Controller->PlayerCameraManager)
	{
		Controller->PlayerCameraManager->StartCameraShake(UBSEffectsShake::StaticClass(), Degrees);
		++Counters.Shakes;
		Note(FString::Printf(TEXT("the camera trembles: %.2f degrees"), Degrees));
	}
}

// ------------------------------------------------------------------------------------------------ every frame

void UBSEffectsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bSetUp)
	{
		return;
	}
	const double TickBegan = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		const double Took = FPlatformTime::Seconds() - TickBegan;
		Counters.TickSeconds += Took;
		Counters.PeakTickSeconds = FMath::Max(Counters.PeakTickSeconds, Took);
		++Counters.TickFrames;
	};
	const UWorld* World = GetWorld();
	const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	BindWorld();
	BindUnits(DeltaTime);
	WatchRushes();
	WatchDashes(DeltaTime);
	TickFans(DeltaTime);
	TickHolds(DeltaTime);
	TickCasters(DeltaTime);
	TickAimRings();
	TickGroundFigures(DeltaTime);
	if (bWaitingForShaders && !BSEffectsMaterial::IsCompiling(BaseMaterial))
	{
		bWaitingForShaders = false;
		Sheet.SetVisible(true);
		UE_LOG(LogBrokenSky, Display, TEXT("Effects: the material's shaders are compiled, effects show from now (%.1f s into the level)"), World ? World->GetTimeSeconds() : 0.0);
	}
	if (bWaitingForLifeShaders && !BSEffectsMaterial::IsCompiling(LifeLook == 2 ? LifeMaterialDepth.Get() : LifeMaterialMasked.Get()))
	{
		bWaitingForLifeShaders = false;
		LifeSheet.SetVisible(true);
		UE_LOG(LogBrokenSky, Display, TEXT("Effects: small life's material (look %d) is compiled, it shows from now (%.1f s into the level)"), LifeLook, World ? World->GetTimeSeconds() : 0.0);
	}
	if (!Sheet.IsReady() || !Controller || !Controller->PlayerCameraManager)
	{
		return;
	}
	CameraPlace = Controller->PlayerCameraManager->GetCameraLocation();
	Sheet.BeginFrame(CameraPlace, Controller->PlayerCameraManager->GetCameraRotation());
	LifeSheet.BeginFrame(CameraPlace, Controller->PlayerCameraManager->GetCameraRotation());
	{
		// The screen as the camera sees it: what a size in centimetres comes to in pixels (small life's least size on it).
		FVector2D ViewportSize(0.0, 0.0);
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->GetViewportSize(ViewportSize);
		}
		const float HalfAngle = FMath::DegreesToRadians(FMath::Clamp(Controller->PlayerCameraManager->GetFOVAngle(), 5.f, 170.f) * 0.5f);
		WorldFx.ViewSize = FIntPoint(FMath::RoundToInt(ViewportSize.X), FMath::RoundToInt(ViewportSize.Y));
		WorldFx.Focal = ViewportSize.X > 0.0 ? static_cast<float>(ViewportSize.X * 0.5 / FMath::Tan(HalfAngle)) : 0.f;
	}
	for (int32 Index = Instances.Num() - 1; Index >= 0; --Index)
	{
		if (!Advance(Instances[Index], DeltaTime))
		{
			Instances.RemoveAtSwap(Index);
		}
	}
	SweepNiagara();
	// What a step asked for (an arrow of a fan reached the ground): begun now, when no instance is held.
	if (Deferred.Num() > 0)
	{
		const TArray<FBSFxDeferred> Asked = MoveTemp(Deferred);
		Deferred.Reset();
		for (const FBSFxDeferred& Each : Asked)
		{
			PlayAt(Each.RowId, Each.Place, Each.Strength);
		}
	}
	TickWorld(DeltaTime);
	// What lies on the ground first, then the rest over it; the world's loose pieces under the skills' effects.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		DrawMotes(Pass);
		for (FBSFxInstance& Instance : Instances)
		{
			if (Pass == 0)
			{
				Instance.QuadsThisFrame = 0;
			}
			if (Instance.FxEntries.Num() == 0)
			{
				Draw(Instance, Pass);
			}
		}
	}
	if (bEnabled)
	{
		DrawCombatFeedback();
	}
	Sheet.EndFrame();
	LifeSheet.EndFrame();
	FlushGroundPictures();
}

FString UBSEffectsSubsystem::SetLifeLook(int32 Look)
{
	Look = FMath::Clamp(Look, 0, 2);
	if (Look > 0)
	{
		TObjectPtr<UMaterialInterface>& Material = Look == 2 ? LifeMaterialDepth : LifeMaterialMasked;
		Material = BSEffectsMaterial::ResolveLife(Look, LifeMaterialSource);
		if (!Material)
		{
			// A packaged build without the asset: small life on the effects' own sheet (the log said so).
			Look = 0;
		}
		else
		{
			LifeSheet.SetMaterial(Material, (WorldFx.LifeDebug.bOneLevel && OneLevelTexture) ? OneLevelTexture.Get() : AtlasTexture.Get());
			bWaitingForLifeShaders = BSEffectsMaterial::IsCompiling(Material);
			LifeSheet.SetVisible(!bWaitingForLifeShaders);
		}
	}
	LifeLook = Look;
	return Look == 0 ? FString(TEXT("on the effects' own sheet (look 0)"))
		: FString::Printf(TEXT("its own sheet, look %d: %s%s"), Look, *LifeMaterialSource, bWaitingForLifeShaders ? TEXT(", its shaders are compiling") : TEXT(""));
}

FString UBSEffectsSubsystem::DescribeStats() const
{
	FString Parts;
	for (int32 Index = 0; Index < static_cast<int32>(EBSFxMoment::Count); ++Index)
	{
		if (Counters.Played[Index] > 0)
		{
			Parts += FString::Printf(TEXT("%s%s %d"), Parts.IsEmpty() ? TEXT("") : TEXT(", "), FBSEffectsData::MomentWord(static_cast<EBSFxMoment>(Index)), Counters.Played[Index]);
		}
	}
	return FString::Printf(TEXT("played=%d (%s) dropped_by_cap=%d skipped_far=%d no_row=%d | live=%d peak_live=%d of %d | quads_now=%d peak=%d of %d refused=%d | holds=%d shakes=%d | step %.3f ms a frame, worst %.3f ms, over %d frames | %s | material: %s"),
		Counters.PlayedTotal, Parts.IsEmpty() ? TEXT("none") : *Parts, Counters.DroppedByCap, Counters.SkippedFar, Counters.NoRow,
		Instances.Num(), Counters.PeakLive, UBSEffectsSettings::Get()->MaxLiveEffects,
		Sheet.GetQuadsThisFrame(), Sheet.GetPeakQuads(), UBSEffectsSettings::Get()->MaxQuads, Sheet.GetQuadsRefused(),
		Counters.Holds, Counters.Shakes, Counters.TickFrames > 0 ? Counters.TickSeconds / Counters.TickFrames * 1000.0 : 0.0, Counters.PeakTickSeconds * 1000.0, Counters.TickFrames,
		bEnabled ? TEXT("on") : TEXT("OFF"), *MaterialSource);
}

void UBSEffectsSubsystem::ResetStats()
{
	ResetWorldStats();
	Counters = FBSFxCounters();
	Sheet.ResetCounters();
}
