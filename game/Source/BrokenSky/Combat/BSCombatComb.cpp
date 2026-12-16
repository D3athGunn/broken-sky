#include "BSCombatComb.h"
#include "BSGameSettings.h"
#include "BSCombatSight.h"
#include "BSCombatCheats.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSCombatSettings.h"
#include "BSCreature.h"
#include "BSCreatureSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSActionAnimator.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/OutputDevice.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"

/** Catches the effects' and the sound's own log lines (written only with BSVfxLog 1 and BSAudioLog 1) while the comb runs. */
class FBSCombLogCatch : public FOutputDevice
{
public:
	FBSCombLogCatch() = default;

	virtual void Serialize(const TCHAR* Text, ELogVerbosity::Type Verbosity, const FName& Category) override
	{
		static const FName Ours(TEXT("LogBrokenSky"));
		if (!Text || Category != Ours)
		{
			return;
		}
		if (FCString::Strncmp(Text, TEXT("Effects "), 8) != 0 && FCString::Strncmp(Text, TEXT("BSAudioEvent "), 13) != 0)
		{
			return;
		}
		// No clock here: a line may come from any thread. Each is numbered under the lock; a use keeps the number.
		FScopeLock Lock(&Guard);
		Lines.Emplace(++Count, FString(Text));
		if (Lines.Num() > 6000)
		{
			Lines.RemoveAt(0, 2000);
		}
	}
	virtual bool CanBeUsedOnAnyThread() const override { return true; }
	virtual bool CanBeUsedOnMultipleThreads() const override { return true; }

	/** The number of the last line caught. */
	int64 Mark() const { FScopeLock Lock(&Guard); return Count; }

	mutable FCriticalSection Guard;
	TArray<TPair<int64, FString>> Lines;
	int64 Count = 0;
};

namespace
{
	const TCHAR* const CombRaces[] = { TEXT("light_elf"), TEXT("human"), TEXT("orc"), TEXT("dark_elf"), TEXT("draconid") };
	const TCHAR* const CombMoments[] = { TEXT("cast"), TEXT("swing"), TEXT("release"), TEXT("travel"), TEXT("impact"), TEXT("rush"), TEXT("begin"), TEXT("ground") };

	TSharedPtr<FJsonObject> ReadJson(const FString& Relative)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectContentDir(), Relative)))
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
		}
		return Root;
	}

	float Num(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, float Fallback = 0.f)
	{
		double Value = 0.0;
		return (Object.IsValid() && Object->TryGetNumberField(Key, Value)) ? static_cast<float>(Value) : Fallback;
	}

	bool Pair(const TSharedPtr<FJsonObject>& Object, const TCHAR* Key, float& OutLow, float& OutHigh)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Object.IsValid() && Object->TryGetArrayField(Key, List) && List && List->Num() >= 2)
		{
			OutLow = static_cast<float>((*List)[0]->AsNumber());
			OutHigh = static_cast<float>((*List)[1]->AsNumber());
			return true;
		}
		return false;
	}

	bool Close(float A, float B, float Slack)
	{
		return FMath::Abs(A - B) <= Slack;
	}
}

// ------------------------------------------------------------------------------------------------ beginning and end

void UBSCombatComb::Start(UWorld* InWorld, FName InClass, int32 InLevel, FName InKind, const FString& InBodies, const FString& InPictures, bool bInQuit)
{
	World = InWorld;
	ClassId = InClass;
	Level = FMath::Clamp(InLevel, 1, 10);
	Kind = InKind.IsNone() ? FName(TEXT("cr_cliff_wyrmling")) : InKind;
	Pictures = InPictures.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? FString() : InPictures;
	bQuit = bInQuit;
	Bodies.Reset();
	for (const TCHAR* Race : CombRaces)
	{
		for (const TCHAR* Sex : { TEXT("m"), TEXT("f") })
		{
			const FString Body = FString::Printf(TEXT("%s_%s"), Race, Sex);
			if (InBodies.IsEmpty() || InBodies.Equals(TEXT("all"), ESearchCase::IgnoreCase) || InBodies.Equals(Body, ESearchCase::IgnoreCase))
			{
				Bodies.Add(Body);
			}
		}
	}
	UBSCombatSubsystem* Combat = InWorld ? UBSCombatSubsystem::Get(InWorld) : nullptr;
	UBSCombatComponent* Player = GetPlayer();
	ReadData();
	if (!Combat || !Player || !Combat->GetData().FindClass(ClassId) || !JClass.IsValid() || Bodies.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatComb %s: NO, it cannot begin (a player %d, the class in the game's data %d, in classes.json %d, bodies %d)"), *ClassId.ToString(),
			Player ? 1 : 0, (Combat && Combat->GetData().FindClass(ClassId)) ? 1 : 0, JClass.IsValid() ? 1 : 0, Bodies.Num());
		return;
	}
	Combat->OnHit.AddUniqueDynamic(this, &UBSCombatComb::HandleHit);
	Combat->OnHeal.AddUniqueDynamic(this, &UBSCombatComb::HandleHeal);
	Combat->OnProjectileLaunched.AddUniqueDynamic(this, &UBSCombatComb::HandleShot);
	Combat->OnGroundEffect.AddUniqueDynamic(this, &UBSCombatComb::HandleGround);
	if (!Catch)
	{
		Catch = new FBSCombLogCatch();
		GLog->AddOutputDevice(Catch);
	}
	const AActor* Hero = Player->GetOwner();
	Home = Hero->GetActorLocation();
	HomeYaw = static_cast<float>(Hero->GetActorRotation().Yaw);
	Yes = No = 0;
	Faults.Reset();
	Steps.Reset();
	BodyIndex = -1;
	bOn = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatComb %s: begins, level %d, on %s, %d bodies, at x=%.0f y=%.0f facing %.0f"), *ClassId.ToString(), Level, *Kind.ToString(), Bodies.Num(), Home.X, Home.Y, HomeYaw);
	BeginBody();
}

void UBSCombatComb::BeginDestroy()
{
	if (Catch)
	{
		if (GLog)
		{
			GLog->RemoveOutputDevice(Catch);
		}
		delete Catch;
		Catch = nullptr;
	}
	Super::BeginDestroy();
}

void UBSCombatComb::Finish()
{
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get()))
	{
		Creatures->ClearAll();
	}
	if (Yes + No == 0)
	{
		++No;
		Faults.Add(TEXT("nothing was checked"));
	}
	if (No == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatComb %s: done, %d yes and 0 NO on %d bodies"), *ClassId.ToString(), Yes, Bodies.Num());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatComb %s: done, %d yes and %d NO on %d bodies; the NO: %s"), *ClassId.ToString(), Yes, No, Bodies.Num(), *FString::Join(Faults, TEXT("; ")));
	}
	if (Catch)
	{
		GLog->RemoveOutputDevice(Catch);
		delete Catch;
		Catch = nullptr;
	}
	if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get()))
	{
		Combat->OnHit.RemoveDynamic(this, &UBSCombatComb::HandleHit);
		Combat->OnHeal.RemoveDynamic(this, &UBSCombatComb::HandleHeal);
		Combat->OnProjectileLaunched.RemoveDynamic(this, &UBSCombatComb::HandleShot);
		Combat->OnGroundEffect.RemoveDynamic(this, &UBSCombatComb::HandleGround);
	}
	if (UBSCombatComponent* Player = GetPlayer())
	{
		Player->OnCastStarted.RemoveDynamic(this, &UBSCombatComb::HandleCastStarted);
		Player->OnCastEnded.RemoveDynamic(this, &UBSCombatComb::HandleCastEnded);
	}
	if (bQuit)
	{
		QuitAt = World.IsValid() ? World->GetTimeSeconds() + 3.0 : 0.0;
	}
	else
	{
		bOn = false;
	}
}

// ------------------------------------------------------------------------------------------------ the design's numbers

void UBSCombatComb::ReadData()
{
	JSkills.Reset();
	JPowers.Reset();
	JClass.Reset();
	Looks.Reset();
	SoundWords.Reset();
	if (const TSharedPtr<FJsonObject> Classes = ReadJson(TEXT("BrokenSky/Data/classes.json")))
	{
		JGcd = Num(Classes, TEXT("global_cooldown_s"), 1.f);
		const TSharedPtr<FJsonObject>* Levels = nullptr;
		if (Classes->TryGetObjectField(TEXT("levels"), Levels) && Levels)
		{
			JHealth1 = Num(*Levels, TEXT("health_at_level_1"), 100.f);
			JHealthPer = Num(*Levels, TEXT("health_per_level"), 20.f);
			JPowerPer = Num(*Levels, TEXT("power_per_level"), 0.08f);
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Classes->TryGetArrayField(TEXT("classes"), List) && List)
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject> Class = Value->AsObject();
				FString Id;
				if (!Class.IsValid() || !Class->TryGetStringField(TEXT("id"), Id) || FName(*Id) != ClassId)
				{
					continue;
				}
				JClass = Class;
				const TArray<TSharedPtr<FJsonValue>>* Skills = nullptr;
				if (Class->TryGetArrayField(TEXT("skills"), Skills) && Skills)
				{
					for (const TSharedPtr<FJsonValue>& SkillValue : *Skills)
					{
						const TSharedPtr<FJsonObject> Skill = SkillValue->AsObject();
						FString SkillId;
						if (Skill.IsValid() && Skill->TryGetStringField(TEXT("id"), SkillId))
						{
							JSkills.Add(FName(*SkillId), Skill);
							const TSharedPtr<FJsonObject>* Power = nullptr;
							JPowers.Add(FName(*SkillId), (Skill->TryGetObjectField(TEXT("power"), Power) && Power) ? *Power : TSharedPtr<FJsonObject>());
						}
					}
				}
			}
		}
	}
	if (const TSharedPtr<FJsonObject> Effects = ReadJson(TEXT("BrokenSky/Data/effects.json")))
	{
		const TSharedPtr<FJsonObject>* Rows = nullptr;
		if (Effects->TryGetObjectField(TEXT("rows"), Rows) && Rows)
		{
			for (const auto& Row : (*Rows)->Values)
			{
				const TSharedPtr<FJsonObject> Object = Row.Value.IsValid() ? Row.Value->AsObject() : TSharedPtr<FJsonObject>();
				if (!Object.IsValid())
				{
					continue;
				}
				FLook Look;
				for (const TCHAR* Moment : CombMoments)
				{
					const TArray<TSharedPtr<FJsonValue>>* Parts = nullptr;
					if (Object->TryGetArrayField(Moment, Parts) && Parts && Parts->Num() > 0)
					{
						Look.Moments.Add(Moment);
					}
				}
				Look.HitStopMs = FMath::RoundToInt32(Num(Object, TEXT("hit_stop_ms"), 0.f));
				Object->TryGetStringField(TEXT("shake"), Look.Shake);
				Looks.Add(FName(*Row.Key), Look);
			}
		}
	}
	if (const TSharedPtr<FJsonObject> Audio = ReadJson(TEXT("BrokenSky/Data/audio.json")))
	{
		const TSharedPtr<FJsonObject>* Weapons = nullptr;
		if (Audio->TryGetObjectField(TEXT("weapons"), Weapons) && Weapons)
		{
			for (const auto& Word : (*Weapons)->Values)
			{
				SoundWords.Add(FName(*Word.Key), Word.Value.IsValid() ? Word.Value->AsString() : FString());
			}
		}
	}
}

float UBSCombatComb::Power() const
{
	const UBSCombatComponent* Player = GetPlayer();
	return (1.f + JPowerPer * FMath::Max(Level - 1, 0)) * (Player ? Player->GetGearPower() : 1.f);
}

UBSCombatComponent* UBSCombatComb::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

// ------------------------------------------------------------------------------------------------ a body, a step

void UBSCombatComb::BeginBody()
{
	++BodyIndex;
	if (BodyIndex >= Bodies.Num())
	{
		Finish();
		return;
	}
	BodyName = Bodies[BodyIndex];
	FString Race = BodyName;
	FString Sex;
	BodyName.Split(TEXT("_"), &Race, &Sex, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	if (APlayerController* Controller = World.IsValid() ? World->GetFirstPlayerController() : nullptr)
	{
		Controller->ConsoleCommand(FString::Printf(TEXT("BSBody %s %s %s"), *Race, *Sex, *ClassId.ToString()), true);
	}
	PutHeroHome();
	BodyYes = BodyNo = 0;
	StepIndex = -1;
	Phase = EPhase::Body;
	PhaseBegan = World->GetTimeSeconds();
}

void UBSCombatComb::PutHeroHome() const
{
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	if (!Hero)
	{
		return;
	}
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);
}

void UBSCombatComb::BeginStep()
{
	UBSCombatComponent* Player = GetPlayer();
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	if (!Player || !Creatures)
	{
		Say(false, TEXT("prerequisites"), FString::Printf(TEXT("a player %d, the creatures %d"), Player ? 1 : 0, Creatures ? 1 : 0));
		Finish();
		return;
	}
	if (StepIndex == -1)
	{
		// The body is on: the hero anew, of his class and level, with every cooldown clear.
		Player->SetupHero(ClassId, Level, Player->GetUnitName());
		Player->SetLevel(Level, true);
		if (IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Player->GetOwner()))
		{
			Hero->EditIdentity().ClassId = ClassId;
		}
		Player->OnCastStarted.AddUniqueDynamic(this, &UBSCombatComb::HandleCastStarted);
		Player->OnCastEnded.AddUniqueDynamic(this, &UBSCombatComb::HandleCastEnded);
		const float Bonus = Num(JClass, TEXT("health_bonus"), 0.f);
		const float Wanted = FMath::RoundToFloat((JHealth1 + JHealthPer * (Level - 1)) * (1.f + Bonus));
		const ACharacter* Body = Cast<ACharacter>(Player->GetOwner());
		Info(FString::Printf(TEXT("the body: mesh %s, gear power %.2f, the skills' power %.2f"), Body && Body->GetMesh() ? *GetNameSafe(Body->GetMesh()->GetSkeletalMeshAsset()) : TEXT("none"),
			Player->GetGearPower(), Power()));
		Say(Close(Player->GetMaxHealth(), Wanted, 0.5f), TEXT("health"), FString::Printf(TEXT("%.0f at level %d, the design's %.0f (%.0f and %.0f a level, %+.0f%% for the class)"),
			Player->GetMaxHealth(), Level, Wanted, JHealth1, JHealthPer, Bonus * 100.f));
		// Every skill's clip on this body (none: the hero plays nothing when he uses it).
		IBSActionAnimator* Anim = (Body && Body->GetMesh()) ? Cast<IBSActionAnimator>(Body->GetMesh()->GetAnimInstance()) : nullptr;
		TArray<FString> Missing;
		int32 Known = 0;
		for (int32 Slot = 1; Slot <= 10; ++Slot)
		{
			FBSSkillSpec Skill;
			if (Player->GetSkillInSlot(Slot, Skill))
			{
				++Known;
				if (!Anim || Skill.Clip.IsNone() || !Anim->HasNamedClip(Skill.Clip))
				{
					Missing.Add(FString::Printf(TEXT("%s (%s)"), *Skill.Id.ToString(), *Skill.Clip.ToString()));
				}
			}
		}
		Say(Anim && Missing.Num() == 0, TEXT("clips"), Missing.Num() == 0 ? FString::Printf(TEXT("the body has the clip of each of its %d skills"), Known)
			: FString::Printf(TEXT("%s: no clip on this body for %s"), Anim ? TEXT("the hero's animation") : TEXT("no hero animation"), *FString::Join(Missing, TEXT(", "))));
		if (Steps.Num() == 0)
		{
			const UBSCombatSettings* Settings = UBSCombatSettings::Get();
			for (int32 Slot = 1; Slot <= 10; ++Slot)
			{
				FStep Step;
				if (!Player->GetSkillInSlot(Slot, Step.Skill))
				{
					continue;
				}
				Step.Slot = Slot;
				const FBSSkillSpec& Skill = Step.Skill;
				switch (Skill.Target)
				{
				case EBSSkillTarget::Cone: Step.Count = 3; Step.Gap = 900.f; break;
				case EBSSkillTarget::SelfArea: Step.Count = 3; Step.Gap = 150.f; break;
				case EBSSkillTarget::Ground: Step.Gap = 300.f; break;
				case EBSSkillTarget::AllyOrSelf: Step.Gap = 600.f; break;
				case EBSSkillTarget::Self: Step.Gap = 300.f; break;
				default:
					if (Skill.MinRange > 0.f) { Step.Gap = (Skill.MinRange + Skill.Range) * 0.5f; }
					else if (Skill.Radius > 0.f) { Step.Gap = 1200.f; Step.Count = 3; }
					else { Step.Gap = Skill.Range <= 400.f ? Skill.Range * 0.5f : FMath::Min(Skill.Range * 0.4f, 1400.f); }
					break;
				}
				Step.bHolds = Skill.StunSeconds > 0.f || Skill.RootSeconds > 0.f || Skill.SlowSeconds > 0.f;
				const float Travel = Skill.ProjectileSpeed > 0.f ? Step.Gap / Skill.ProjectileSpeed : 0.f;
				const float Dash = (Skill.bCharge || Skill.bDashThrough || Skill.MoveDistance != 0.f)
					? FMath::Abs(Skill.MoveDistance != 0.f ? Skill.MoveDistance : Step.Gap) / FMath::Max(Settings->DashSpeed, 100.f) + 0.3f : 0.f;
				const float Fall = (Skill.Radius > 0.f && Skill.Target == EBSSkillTarget::Enemy) ? Settings->AreaFallSeconds : 0.f;
				const float Hold = FMath::Max3(Skill.StunSeconds, Skill.RootSeconds, Skill.SlowSeconds);
				Step.Watch = Skill.CastTime + 1.5f + Travel + Dash + Fall + (Hold > 0.f ? Hold + 0.8f : 0.f);
				if (Skill.DamageTakenMultiplier > 0.f)
				{
					Step.Watch = FMath::Max(Step.Watch, Skill.BuffSeconds + 1.0f);
				}
				if (Skill.Target == EBSSkillTarget::Ground)
				{
					Step.Watch = 3.6f;
				}
				Steps.Add(Step);
			}
			FStep Plain;
			Plain.Slot = 0;
			Player->GetSkillInSlot(1, Plain.Skill);
			Plain.Gap = Plain.Skill.Range <= 400.f ? Plain.Skill.Range * 0.5f : 1000.f;
			Plain.Watch = 7.f;
			Steps.Add(Plain);
		}
	}
	++StepIndex;
	Creatures->ClearAll();
	Player->CancelCast();
	Player->SetAutoAttack(false);
	Player->ClearTarget();
	Player->SetHealthForTest(Player->GetMaxHealth());
	PutHeroHome();
	Targets.Reset();
	if (StepIndex >= Steps.Num())
	{
		const bool bClean = BodyNo == 0;
		if (bClean)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSCombatComb %s %s: body done, %d yes and 0 NO"), *ClassId.ToString(), *BodyName, BodyYes);
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSCombatComb %s %s: body done, %d yes and %d NO (the NO lines above)"), *ClassId.ToString(), *BodyName, BodyYes, BodyNo);
		}
		BeginBody();
		return;
	}
	const FStep& Step = Steps[StepIndex];
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	Creatures->AddCamp(Kind, Home + Way * (Step.Gap + 300.f), Step.Count > 1 ? 150.f : 50.f, Step.Count);
	Phase = EPhase::Bodies;
	PhaseBegan = World->GetTimeSeconds();
	LongestFrame = 0.f;
}

void UBSCombatComb::FindBodies()
{
	const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	const FStep& Step = Steps[StepIndex];
	if (!Creatures || Targets.Num() >= Step.Count)
	{
		return;
	}
	TArray<ABSCreature*> Near;
	Creatures->GetCreaturesNear(Home, 6000.f, Near);
	for (ABSCreature* Body : Near)
	{
		UBSCombatComponent* Unit = Body ? Body->GetCombat() : nullptr;
		if (Unit && !Unit->IsDead() && Body->GetCreatureId() == Kind && !Targets.Contains(Unit) && Targets.Num() < Step.Count)
		{
			Targets.Add(Unit);
			// It stands where it is put (a stun) until a skill that holds is used on it.
			Unit->ApplyStun(40.f);
		}
	}
}

void UBSCombatComb::PlaceAtGap(UBSCombatComponent* Unit, const FVector& Way, float Gap, float Side) const
{
	UBSCombatComponent* Player = GetPlayer();
	AActor* Body = Unit ? Unit->GetOwner() : nullptr;
	const AActor* Hero = Player ? Player->GetOwner() : nullptr;
	if (!Body || !Hero)
	{
		return;
	}
	const FVector From = Hero->GetActorLocation();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
	double Along = FVector::DotProduct(Body->GetActorLocation() - From, Way);
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		FVector To = From + Way * Along + Right * Side;
		To.Z = Body->GetActorLocation().Z;
		const float Yaw = static_cast<float>((From - To).GetSafeNormal2D().Rotation().Yaw);
		Body->SetActorLocationAndRotation(To, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Along += Gap - Player->GetDistanceTo(Unit);
	}
	FVector To = From + Way * Along + Right * Side;
	To.Z = Body->GetActorLocation().Z;
	Body->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
}

void UBSCombatComb::CheckRules()
{
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	const FStep& Step = Steps[StepIndex];
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Player || !Hero || !Main)
	{
		return;
	}
	Player->SetTarget(Main);
	const TSharedPtr<FJsonObject>* Json = JSkills.Find(Step.Skill.Id);
	if (Step.Slot > 0 && Step.Skill.Target == EBSSkillTarget::Enemy && Json)
	{
		const float Range = Num(*Json, TEXT("range_cm"), 0.f);
		const float MinRange = Num(*Json, TEXT("min_range_cm"), 0.f);
		PlaceAtGap(Main, Way, Range + 40.f);
		const EBSSkillResult Far = Player->CanUseSkill(Step.Slot);
		PlaceAtGap(Main, Way, Range - 40.f);
		const EBSSkillResult Inside = Player->CanUseSkill(Step.Slot);
		Say(Far == EBSSkillResult::OutOfRange && Inside == EBSSkillResult::Started, TEXT("range"), FString::Printf(TEXT("at %.0f cm: %s; at %.0f cm: %s (the design's range %.0f cm)"),
			Range + 40.f, *UBSCombatComponent::ResultText(Far), Range - 40.f, *UBSCombatComponent::ResultText(Inside), Range));
		if (MinRange > 0.f)
		{
			PlaceAtGap(Main, Way, MinRange - 40.f);
			const EBSSkillResult Near = Player->CanUseSkill(Step.Slot);
			PlaceAtGap(Main, Way, MinRange + 40.f);
			const EBSSkillResult Beyond = Player->CanUseSkill(Step.Slot);
			Say(Near == EBSSkillResult::TooClose && Beyond == EBSSkillResult::Started, TEXT("least range"), FString::Printf(TEXT("at %.0f cm: %s; at %.0f cm: %s (the design's least %.0f cm)"),
				MinRange - 40.f, *UBSCombatComponent::ResultText(Near), MinRange + 40.f, *UBSCombatComponent::ResultText(Beyond), MinRange));
		}
		PlaceAtGap(Main, Way, Step.Gap);
		Hero->SetActorRotation(FRotator(0.f, HomeYaw + 180.f, 0.f));
		const EBSSkillResult Behind = Player->CanUseSkill(Step.Slot);
		Hero->SetActorRotation(FRotator(0.f, HomeYaw, 0.f));
		Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);
		Say(Behind == EBSSkillResult::NotFacing, TEXT("facing"), FString::Printf(TEXT("with his back to it: %s"), *UBSCombatComponent::ResultText(Behind)));
		if (Range > UBSCombatSettings::Get()->SightFromRange && UBSCombatSettings::Get()->bPlayerNeedsSight)
		{
			// A wall between them (20 cm of stone, 4 m wide and high): what the rules say then.
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			const FVector Mid = (Hero->GetActorLocation() + Main->GetOwner()->GetActorLocation()) * 0.5f;
			AStaticMeshActor* Wall = Cube ? World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Mid, FRotator(0.f, HomeYaw, 0.f)) : nullptr;
			if (Wall)
			{
				Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				Wall->GetStaticMeshComponent()->SetStaticMesh(Cube);
				Wall->SetActorScale3D(FVector(0.2f, 4.f, 4.f));
				Wall->SetActorEnableCollision(true);
				const EBSSkillResult Walled = Player->CanUseSkill(Step.Slot);
				Say(Walled == EBSSkillResult::NotInSight, TEXT("sight"), FString::Printf(TEXT("a wall of stone between them (20 cm, 4 m wide and high): %s (refused wanted)"),
					*UBSCombatComponent::ResultText(Walled)));
				Wall->Destroy();
			}
		}
	}
	PlaceForUse();
}

void UBSCombatComb::PlaceForUse()
{
	// Placed again just before the use, and stopped where put: the mage's Rune Ring met two of its three when the
	// third, found late, still had its walk to its waiting place on it (22 Nov 2026).
	const FStep& Step = Steps[StepIndex];
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Main)
	{
		return;
	}
	// Where they stand for the use.
	PlaceAtGap(Main, Way, Step.Gap);
	for (int32 Index = 1; Index < Targets.Num(); ++Index)
	{
		UBSCombatComponent* Other = Targets[Index].Get();
		if (!Other)
		{
			continue;
		}
		if (Step.Skill.Target == EBSSkillTarget::SelfArea)
		{
			PlaceAtGap(Other, FRotator(0.f, HomeYaw + 120.f * Index, 0.f).Vector(), Step.Gap);
		}
		else
		{
			const float Side = (Step.Skill.Target == EBSSkillTarget::Cone ? 250.f : 150.f) * (Index == 1 ? -1.f : 1.f);
			PlaceAtGap(Other, Way, Step.Gap, Side);
		}
	}
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : Targets)
	{
		if (ACharacter* Body = Weak.IsValid() ? Cast<ACharacter>(Weak->GetOwner()) : nullptr)
		{
			Body->GetCharacterMovement()->StopMovementImmediately();
		}
	}
}

// ------------------------------------------------------------------------------------------------ the use and what it did

void UBSCombatComb::Use()
{
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get());
	UBSCombatComponent* Player = GetPlayer();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	const FStep& Step = Steps[StepIndex];
	UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Combat || !Player || !Hero || !Main)
	{
		return;
	}
	PlaceForUse();
	const bool bHeals = Step.Skill.HealMax > 0.f || Step.Skill.HealPerSecond > 0.f;
	Player->SetHealthForTest(Player->GetMaxHealth() * (bHeals ? 0.5f : 1.f));
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : Targets)
	{
		if (UBSCombatComponent* Unit = Weak.Get())
		{
			Unit->SetHealthForTest(Unit->GetMaxHealth());
		}
	}
	if (Step.bHolds)
	{
		Main->ClearHoldsForTest();
	}
	Player->SetTarget(Main);
	const float Yaw = static_cast<float>((Main->GetUnitLocation() - Hero->GetActorLocation()).GetSafeNormal2D().Rotation().Yaw);
	const bool bAims = Step.Skill.Target == EBSSkillTarget::Enemy || Step.Slot == 0;
	Hero->SetActorRotation(FRotator(0.f, bAims ? Yaw : HomeYaw, 0.f));
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(bAims ? Yaw : HomeYaw);
	Seen = FSeen();
	bPictured = bGuardTried = bGuardOffLooked = bGuardOff = false;
	HoldBegan = HoldEnded = -1.0;
	GuardTaken = WardBefore = WardAfter = HealthBeforeWard = HealthAfterWard = -1.f;
	HeroFrom = Hero->GetActorLocation();
	TargetsFrom.Reset();
	for (const TWeakObjectPtr<UBSCombatComponent>& Weak : Targets)
	{
		TargetsFrom.Add(Weak.IsValid() && Weak->GetOwner() ? Weak->GetOwner()->GetActorLocation() : FVector::ZeroVector);
	}
	// What the use itself sets off counts: the watch begins before it (the reviewer's read, 22 Nov 2026).
	Phase = EPhase::Watch;
	UsedAt = World->GetTimeSeconds();
	UsedMark = Catch ? Catch->Mark() : 0;
	if (Step.Slot == 0)
	{
		Player->SetAutoAttack(true);
		Info(FString::Printf(TEXT("plain attack: auto-attack on, %s at %.0f cm, nothing pressed"), *Main->GetUnitName(), Player->GetDistanceTo(Main)));
		return;
	}
	const EBSSkillResult Result = Combat->UsePlayerSkill(Step.Slot);
	Say(Result == EBSSkillResult::Started, TEXT("starts"), FString::Printf(TEXT("%s, %s at %.0f cm"), *UBSCombatComponent::ResultText(Result), *Main->GetUnitName(), Player->GetDistanceTo(Main)));
	if (Result != EBSSkillResult::Started)
	{
		return;
	}
	const TSharedPtr<FJsonObject>* Json = JSkills.Find(Step.Skill.Id);
	const float Cooldown = Json ? Num(*Json, TEXT("cooldown_s"), 0.f) : 0.f;
	const float Cast = Json ? Num(*Json, TEXT("cast_time_s"), 0.f) : 0.f;
	TArray<FBSSkillView> Views;
	Player->GetSkillViews(Views);
	float Left = -1.f;
	for (const FBSSkillView& View : Views)
	{
		if (View.Spec.Id == Step.Skill.Id)
		{
			Left = View.CooldownLeft;
		}
	}
	Say(Close(Player->GetGlobalCooldownLeft(), JGcd, 0.02f) && Close(Left, FMath::Max(Cooldown, JGcd), 0.05f), TEXT("cooldown"),
		FString::Printf(TEXT("the button waits %.2f s, the global pause %.2f s (the design's cooldown %.0f s, pause %.1f s)"), Left, Player->GetGlobalCooldownLeft(), Cooldown, JGcd));
	if (Cast > 0.f)
	{
		Say(Player->IsCasting() && Close(Seen.CastSeconds, Cast, 0.01f), TEXT("cast begins"), FString::Printf(TEXT("casting %d, a cast of %.2f s (the design's %.2f s)"), Player->IsCasting() ? 1 : 0, Seen.CastSeconds, Cast));
	}
	const EBSSkillResult Again = Combat->UsePlayerSkill(Step.Slot);
	Say(Again != EBSSkillResult::Started, TEXT("pressed again at once"), UBSCombatComponent::ResultText(Again));
	// What a step measures is the one use: the auto-attack an attack starts is the plain attack's own step.
	Player->SetAutoAttack(false);
}

void UBSCombatComb::WatchTick(double Now)
{
	UBSCombatComponent* Player = GetPlayer();
	const FStep& Step = Steps[StepIndex];
	UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Player)
	{
		return;
	}
	const FBSSkillSpec& Skill = Step.Skill;
	const double FirstHit = Seen.HitTimes.Num() > 0 ? UsedAt + Seen.HitTimes[0] : -1.0;
	const double FirstHeal = Seen.HealTimes.Num() > 0 ? UsedAt + Seen.HealTimes[0] : -1.0;
	// A picture once there is something to see.
	if (!bPictured && (FirstHit > 0.0 ? Now >= FirstHit + 0.04 : FirstHeal > 0.0 ? Now >= FirstHeal + 0.04 : Now >= UsedAt + FMath::Max(Skill.CastTime, 0.f) + 0.45))
	{
		bPictured = true;
		Picture(Step.Slot == 0 ? TEXT("plain") : *Skill.Id.ToString().RightChop(3));
	}
	// The hold it puts on its target: when it shows, and when it is gone again.
	if (Step.bHolds && Main)
	{
		const bool bHeld = (Skill.StunSeconds <= 0.f || Main->IsStunned()) && (Skill.RootSeconds <= 0.f || Main->IsRooted())
			&& (Skill.SlowSeconds <= 0.f || Close(Main->GetSpeedShare(), Skill.Slow, 0.01f));
		const bool bFree = !Main->IsRooted() && Main->GetSpeedShare() >= 0.999f;
		if (HoldBegan < 0.0 && bHeld)
		{
			HoldBegan = Now;
		}
		else if (HoldBegan > 0.0 && HoldEnded < 0.0 && bFree)
		{
			HoldEnded = Now;
		}
	}
	// A guard: half of a blow of 20, and over when its time is up.
	if (Skill.DamageTakenMultiplier > 0.f && Main)
	{
		if (!bGuardTried && Now >= UsedAt + 0.3)
		{
			bGuardTried = true;
			const float Before = Player->GetHealth();
			const bool bGuarding = Player->IsGuarding();
			Player->ApplyDamage(20.f, Main, TEXT("comb_test"));
			GuardTaken = bGuarding ? Before - Player->GetHealth() : -1.f;
			Player->SetHealthForTest(Player->GetMaxHealth());
		}
		if (!bGuardOffLooked && Now >= UsedAt + Skill.BuffSeconds + 0.4)
		{
			bGuardOffLooked = true;
			bGuardOff = !Player->IsGuarding();
		}
	}
	// A ward: a blow of 20 soaked up whole.
	if (Skill.Absorb > 0.f && Main && WardBefore < 0.f && Now >= UsedAt + 0.3)
	{
		WardBefore = Player->GetAbsorb();
		HealthBeforeWard = Player->GetHealth();
		Player->ApplyDamage(20.f, Main, TEXT("comb_test"));
		WardAfter = Player->GetAbsorb();
		HealthAfterWard = Player->GetHealth();
	}
}

void UBSCombatComb::Verdict()
{
	UBSCombatComponent* Player = GetPlayer();
	const AActor* Hero = Player ? Player->GetOwner() : nullptr;
	const FStep& Step = Steps[StepIndex];
	const FBSSkillSpec& Skill = Step.Skill;
	UBSCombatComponent* Main = Targets.Num() > 0 ? Targets[0].Get() : nullptr;
	if (!Player || !Hero)
	{
		return;
	}
	if (Step.Slot == 0)
	{
		Player->SetAutoAttack(false);
	}
	const TSharedPtr<FJsonObject>* JsonFound = JSkills.Find(Skill.Id);
	const TSharedPtr<FJsonObject>* PowerFound = JPowers.Find(Skill.Id);
	const TSharedPtr<FJsonObject> Json = JsonFound ? *JsonFound : TSharedPtr<FJsonObject>();
	const TSharedPtr<FJsonObject> JPower = PowerFound ? *PowerFound : TSharedPtr<FJsonObject>();
	const float P = Power();
	const float Slack = 0.12f + LongestFrame;
	const UBSCombatSettings* Settings = UBSCombatSettings::Get();
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();

	// The blows and their numbers.
	float Low = 0.f, High = 0.f;
	const bool bDamage = Pair(JPower, TEXT("damage"), Low, High);
	const float SingePerSecond = Num(JPower, TEXT("damage_per_s"), 0.f);
	if (bDamage)
	{
		const int32 JHits = FMath::Max(1, FMath::RoundToInt32(Num(JPower, TEXT("hits"), 1.f)));
		int32 Wanted = JHits;
		if (Skill.Target == EBSSkillTarget::Cone)
		{
			const int32 Most = FMath::RoundToInt32(Num(JPower, TEXT("max_targets"), 0.f));
			Wanted = Most > 0 ? FMath::Min(Step.Count, Most) : Step.Count;
		}
		else if (Skill.Target == EBSSkillTarget::SelfArea || (Skill.Target == EBSSkillTarget::Enemy && Num(JPower, TEXT("radius_cm"), 0.f) > 0.f))
		{
			Wanted = Step.Count;
		}
		if (Step.Slot == 0)
		{
			const float Every = FMath::Max3(Settings->AutoAttackSeconds, Num(Json, TEXT("cooldown_s"), 0.f), Num(Json, TEXT("cast_time_s"), 0.f));
			Wanted = FMath::Max(1, FMath::FloorToInt32((Step.Watch - 1.0f) / Every));
		}
		const int32 Lo = FMath::RoundToInt32(Low * P), Hi = FMath::RoundToInt32(High * P);
		const int32 CritLo = FMath::RoundToInt32(Lo * Settings->CritMultiplier), CritHi = FMath::RoundToInt32(Hi * Settings->CritMultiplier);
		TArray<FString> Odd;
		TArray<FString> Told;
		for (int32 Index = 0; Index < Seen.Hits.Num(); ++Index)
		{
			const int32 Amount = FMath::RoundToInt32(Seen.Hits[Index]);
			Told.Add(FString::Printf(TEXT("%d%s"), Amount, Seen.Crits[Index] ? TEXT("!") : TEXT("")));
			const bool bFits = Seen.Crits[Index] ? (Amount >= CritLo && Amount <= CritHi) : (Amount >= Lo && Amount <= Hi);
			if (!bFits && !Seen.Kills[Index])
			{
				Odd.Add(FString::Printf(TEXT("%d%s"), Amount, Seen.Crits[Index] ? TEXT(" (critical)") : TEXT("")));
			}
		}
		const bool bCount = Step.Slot == 0 ? Seen.Hits.Num() >= Wanted : Seen.Hits.Num() == Wanted;
		const FString WantedText = Step.Slot == 0 ? FString::Printf(TEXT("%d or more in %.0f s"), Wanted, Step.Watch - 1.f) : FString::Printf(TEXT("%d"), Wanted);
		Say(bCount, TEXT("blows"), FString::Printf(TEXT("%d landed%s (%s wanted)"), Seen.Hits.Num(), Seen.Hits.Num() ? *FString::Printf(TEXT(": %s"), *FString::Join(Told, TEXT(" "))) : TEXT(""),
			*WantedText));
		if (Seen.Hits.Num() > 0)
		{
			Say(Odd.Num() == 0, TEXT("damage"), FString::Printf(TEXT("%s; the design's %.0f to %.0f times %.2f is %d to %d, %d to %d when critical"),
				Odd.Num() ? *FString::Printf(TEXT("off the design: %s"), *FString::Join(Odd, TEXT(", "))) : TEXT("every blow within the design's numbers"), Low, High, P, Lo, Hi, CritLo, CritHi));
		}
	}
	else if (SingePerSecond > 0.f)
	{
		const int32 Each = FMath::RoundToInt32(SingePerSecond * P);
		int32 Odd = 0;
		for (int32 Index = 0; Index < Seen.Hits.Num(); ++Index)
		{
			Odd += (FMath::RoundToInt32(Seen.Hits[Index]) != Each && !Seen.Kills[Index]) ? 1 : 0;
		}
		Say(Seen.Hits.Num() >= 3 && Odd == 0, TEXT("singes"), FString::Printf(TEXT("%d singes of its circle in %.1f s, %d off the design's %.0f a second times %.2f (%d)"),
			Seen.Hits.Num(), Step.Watch, Odd, SingePerSecond, P, Each));
	}

	// A heal, and a circle's heals.
	float HealLow = 0.f, HealHigh = 0.f;
	if (Pair(JPower, TEXT("heal"), HealLow, HealHigh))
	{
		const int32 Lo = FMath::RoundToInt32(HealLow * P), Hi = FMath::RoundToInt32(HealHigh * P);
		const float Amount = Seen.Heals.Num() ? Seen.Heals[0] : 0.f;
		const float When = Seen.HealTimes.Num() ? Seen.HealTimes[0] : -1.f;
		const float Cast = Num(Json, TEXT("cast_time_s"), 0.f);
		Say(Seen.Heals.Num() == 1 && Amount >= Lo && Amount <= Hi && When >= Cast - 0.05f && When <= Cast + Slack, TEXT("heal"),
			FString::Printf(TEXT("%d heals, %.0f at %.2f s (the design's %.0f to %.0f times %.2f is %d to %d, at the cast's end, %.1f s)"), Seen.Heals.Num(), Amount, When, HealLow, HealHigh, P, Lo, Hi, Cast));
	}
	const float MendPerSecond = Num(JPower, TEXT("heal_per_s"), 0.f);
	if (MendPerSecond > 0.f)
	{
		const int32 Each = FMath::RoundToInt32(MendPerSecond * P);
		int32 Odd = 0;
		for (const float Amount : Seen.Heals)
		{
			Odd += FMath::RoundToInt32(Amount) != Each ? 1 : 0;
		}
		const float Radius = Num(JPower, TEXT("radius_cm"), 0.f);
		const float Seconds = Num(JPower, TEXT("duration_s"), 0.f);
		Say(Seen.Grounds == 1 && Close(Seen.GroundRadius, Radius, 0.5f) && Close(Seen.GroundSeconds, Seconds, 0.01f) && Seen.Heals.Num() >= 3 && Odd == 0, TEXT("circle"),
			FString::Printf(TEXT("%d circles of %.0f cm for %.0f s (the design's %.0f cm, %.0f s); %d heals of the hero inside it, %d off the design's %.0f a second times %.2f (%d)"),
				Seen.Grounds, Seen.GroundRadius, Seen.GroundSeconds, Radius, Seconds, Seen.Heals.Num(), Odd, MendPerSecond, P, Each));
	}

	// A cast's time, a channel's spread.
	const float Cast = Num(Json, TEXT("cast_time_s"), 0.f);
	bool bChannel = false;
	if (JPower.IsValid())
	{
		JPower->TryGetBoolField(TEXT("channel"), bChannel);
	}
	if (Step.Slot > 0 && Cast > 0.f && !bChannel)
	{
		const float Took = (Seen.CastEnded > 0.0 && Seen.CastBegan > 0.0) ? static_cast<float>(Seen.CastEnded - Seen.CastBegan) : -1.f;
		Say(Seen.bCastDone && Close(Took, Cast, Slack), TEXT("cast"), FString::Printf(TEXT("%s after %.2f s (the design's %.2f s)"), Seen.bCastDone ? TEXT("released") : TEXT("never released"), Took, Cast));
	}
	if (Step.Slot > 0 && bChannel && Seen.HitTimes.Num() >= 2)
	{
		const float Spread = Seen.HitTimes.Last() - Seen.HitTimes[0];
		const int32 Hits = FMath::Max(1, FMath::RoundToInt32(Num(JPower, TEXT("hits"), 1.f)));
		const float Wanted = Cast * (Hits - 1) / Hits;
		Say(Close(Spread, Wanted, Slack + 0.1f), TEXT("channel"), FString::Printf(TEXT("its blows over %.2f s, the last at %.2f s (the design's %d in %.1f s: %.2f s from the first to the last)"),
			Spread, Seen.HitTimes.Last(), Hits, Cast, Wanted));
	}

	// A projectile for each arrow, bolt or spark.
	if (Num(Json, TEXT("projectile_speed_cm_s"), 0.f) > 0.f)
	{
		Say(Seen.Shots >= FMath::Max(1, Seen.Hits.Num()), TEXT("shot"), FString::Printf(TEXT("%d launched for %d blows"), Seen.Shots, Seen.Hits.Num()));
	}

	// What it holds its target in.
	if (Step.bHolds)
	{
		const float Hold = FMath::Max3(Num(JPower, TEXT("stun_s"), 0.f), Num(JPower, TEXT("root_s"), 0.f), Num(JPower, TEXT("slow_s"), 0.f));
		const float Lasted = (HoldBegan > 0.0 && HoldEnded > 0.0) ? static_cast<float>(HoldEnded - HoldBegan) : -1.f;
		Say(HoldBegan > 0.0 && Close(Lasted, Hold, Slack + 0.05f), TEXT("hold"), FString::Printf(TEXT("held from %.2f s after the use for %.2f s (the design's stun %.1f s, root %.1f s, slow to %.0f%% for %.1f s)"),
			HoldBegan > 0.0 ? HoldBegan - UsedAt : -1.0, Lasted, Num(JPower, TEXT("stun_s"), 0.f), Num(JPower, TEXT("root_s"), 0.f), Num(JPower, TEXT("slow"), 0.f) * 100.f, Num(JPower, TEXT("slow_s"), 0.f)));
	}
	const float Multiplier = Num(JPower, TEXT("damage_taken_multiplier"), 0.f);
	if (Multiplier > 0.f)
	{
		const float Wanted = FMath::Max(FMath::RoundToFloat(20.f * Multiplier), 1.f);
		Say(Close(GuardTaken, Wanted, 0.5f) && bGuardOffLooked && bGuardOff, TEXT("guard"), FString::Printf(TEXT("a blow of 20 took %.0f (the design's %.0f%%: %.0f); over after %.0f s %d"),
			GuardTaken, Multiplier * 100.f, Wanted, Num(JPower, TEXT("duration_s"), 0.f), bGuardOff ? 1 : 0));
	}
	const float Absorb = Num(JPower, TEXT("absorb"), 0.f);
	if (Absorb > 0.f)
	{
		const float Wanted = FMath::RoundToFloat(Absorb * P);
		Say(Close(WardBefore, Wanted, 0.5f) && Close(WardAfter, WardBefore - 20.f, 0.5f) && Close(HealthAfterWard, HealthBeforeWard, 0.5f), TEXT("ward"),
			FString::Printf(TEXT("a ward of %.0f (the design's %.0f times %.2f: %.0f); a blow of 20 left it %.0f and the health %.0f of %.0f"), WardBefore, Absorb, P, Wanted, WardAfter, HealthAfterWard, HealthBeforeWard));
	}

	// Moves: a leap, a charge, a dash through.
	const float MoveCm = Num(JPower, TEXT("move_cm"), 0.f);
	FString MoveText;
	if (JPower.IsValid())
	{
		JPower->TryGetStringField(TEXT("move"), MoveText);
	}
	const FVector HeroNow = Hero->GetActorLocation();
	if (MoveCm != 0.f)
	{
		const float Moved = static_cast<float>(FVector::DotProduct(HeroNow - HeroFrom, Way));
		Say(Close(Moved, MoveCm, 80.f), TEXT("leap"), FString::Printf(TEXT("he moved %.0f cm along his facing (the design's %.0f)"), Moved, MoveCm));
	}
	if (Main && Skill.bCharge)
	{
		const float Gap = Player->GetDistanceTo(Main);
		Say(Gap <= Settings->DashGap * 2.f + 60.f && Seen.Hits.Num() > 0, TEXT("charge"), FString::Printf(TEXT("he ends %.0f cm from it, %.0f cm from where he began"), Gap, FVector::Dist2D(HeroNow, HeroFrom)));
	}
	if (Main && Skill.bDashThrough && Main->GetOwner())
	{
		const float Beyond = static_cast<float>(FVector::DotProduct(HeroNow - Main->GetOwner()->GetActorLocation(), Way));
		const float Facing = static_cast<float>(FVector::DotProduct(Hero->GetActorForwardVector().GetSafeNormal2D(), (Main->GetUnitLocation() - HeroNow).GetSafeNormal2D()));
		Say(Beyond > 0.f && Facing > 0.5f && Seen.Hits.Num() > 0, TEXT("dash through"), FString::Printf(TEXT("he ends %.0f cm beyond its middle, facing it %.2f (%s)"), Beyond, Facing, *MoveText));
	}
	const float Throw = Num(JPower, TEXT("knockback_cm"), 0.f);
	if (Throw > 0.f)
	{
		TArray<FString> Thrown;
		int32 Far = 0;
		for (int32 Index = 0; Index < Targets.Num(); ++Index)
		{
			const UBSCombatComponent* Unit = Targets[Index].Get();
			const float Moved = (Unit && Unit->GetOwner() && TargetsFrom.IsValidIndex(Index)) ? static_cast<float>(FVector::Dist2D(Unit->GetOwner()->GetActorLocation(), TargetsFrom[Index])) : 0.f;
			Thrown.Add(FString::Printf(TEXT("%.0f"), Moved));
			Far += Moved >= Throw * 0.6f ? 1 : 0;
		}
		Say(Far == Targets.Num() && Targets.Num() > 0, TEXT("throw"), FString::Printf(TEXT("thrown %s cm (the design's %.0f)"), *FString::Join(Thrown, TEXT(", ")), Throw));
	}

	// The effects and the sound, from their own lines.
	const TArray<FString> Lines = CaughtSince(UsedMark);
	const FString Row = Skill.Id.ToString();
	const FLook* Look = Looks.Find(Skill.Id);
	const bool bStruck = Seen.Hits.Num() > 0;
	if (Look && Step.Slot > 0)
	{
		TArray<FString> Missing;
		TArray<FString> Shown;
		for (const FString& Moment : Look->Moments)
		{
			const FString Needle = FString::Printf(TEXT(": %s of %s"), *Moment, *Row);
			bool bFound = false;
			for (const FString& Line : Lines)
			{
				bFound |= Line.StartsWith(TEXT("Effects ")) && Line.Contains(Needle);
			}
			(bFound ? Shown : Missing).Add(Moment);
		}
		Say(Missing.Num() == 0, TEXT("effect"), FString::Printf(TEXT("%s%s"), Shown.Num() ? *FString::Printf(TEXT("seen: %s"), *FString::Join(Shown, TEXT(", "))) : TEXT("nothing seen"),
			Missing.Num() ? *FString::Printf(TEXT("; never begun: %s (its row in effects.json has them)"), *FString::Join(Missing, TEXT(", "))) : TEXT("")));
		if (Look->HitStopMs > 0 && bStruck)
		{
			// "hold Cliff Wyrmling for 40 ms"; a critical blow holds longer (56 ms for Hew's 40).
			int32 Holds = 0;
			TArray<FString> Lengths;
			for (const FString& Line : Lines)
			{
				FString Rest;
				if (Line.StartsWith(TEXT("Effects ")) && Line.Split(TEXT(": hold "), nullptr, &Rest))
				{
					FString Number;
					Rest.Split(TEXT(" for "), nullptr, &Number);
					const int32 Ms = FCString::Atoi(*Number);
					Lengths.Add(FString::FromInt(Ms));
					Holds += Ms >= Look->HitStopMs ? 1 : 0;
				}
			}
			Say(Holds > 0, TEXT("hit stop"), FString::Printf(TEXT("holds of %s ms (the row's %d ms; longer for a critical blow)"), Lengths.Num() ? *FString::Join(Lengths, TEXT(", ")) : TEXT("none"), Look->HitStopMs));
		}
		if (!Look->Shake.IsEmpty() && !Look->Shake.Equals(TEXT("none")) && bStruck)
		{
			int32 Trembles = 0;
			for (const FString& Line : Lines)
			{
				Trembles += Line.Contains(TEXT("the camera trembles")) ? 1 : 0;
			}
			Say(Trembles > 0, TEXT("tremble"), FString::Printf(TEXT("%d trembles (the row's %s)"), Trembles, *Look->Shake));
		}
		const TCHAR* State = Skill.StunSeconds > 0.f ? TEXT("state_stun") : Skill.RootSeconds > 0.f ? TEXT("state_root") : Skill.SlowSeconds > 0.f ? TEXT("state_slow")
			: Skill.DamageTakenMultiplier > 0.f ? TEXT("state_guard") : Skill.Absorb > 0.f ? TEXT("state_ward") : nullptr;
		if (State)
		{
			const FString Needle = FString::Printf(TEXT(" of %s"), State);
			bool bFound = false;
			for (const FString& Line : Lines)
			{
				bFound |= Line.StartsWith(TEXT("Effects ")) && Line.Contains(Needle);
			}
			Say(bFound, TEXT("state's look"), FString::Printf(TEXT("%s %s"), State, bFound ? TEXT("begun") : TEXT("never begun")));
		}
	}
	{
		const FString* ByClass = SoundWords.Find(ClassId);
		const FString* BySkill = SoundWords.Find(Skill.Id);
		const FString Word = BySkill ? *BySkill : ByClass ? *ByClass : FString();
		TArray<FString> Wanted;
		if (bStruck && !Word.IsEmpty()) { Wanted.Add(TEXT("combat.hit.") + Word); }
		if (Seen.Shots > 0 && !Word.IsEmpty()) { Wanted.Add(TEXT("combat.shot.") + Word); }
		if (Seen.Heals.Num() > 0) { Wanted.Add(TEXT("combat.heal")); }
		// The log names an event with whose it is first ("player.combat.hit.blade"); the interface's own sounds (a
		// refused press is "player.ui.error") and the blow the hero takes are not the skill's.
		TArray<FString> Heard;
		for (const FString& Line : Lines)
		{
			if (Line.StartsWith(TEXT("BSAudioEvent ")))
			{
				TArray<FString> Words;
				Line.ParseIntoArray(Words, TEXT(" "));
				FString Event = Words.Num() >= 3 ? Words[2] : FString();
				Event.RemoveFromStart(TEXT("player."));
				// An AI player's sound is not the hero's (the reviewer's read): only the player's own and the world's count.
				if (Event.StartsWith(TEXT("ai.")))
				{
					continue;
				}
				// A skill that makes no blow, shot or heal of its own is not heard in another's: Warding Glow's "yes" was
				// the comb's own test blow on the ward, and Quiet Ground's circle still singeing (22 Nov 2026).
				if (Wanted.Num() == 0 && (Event.StartsWith(TEXT("combat.hit.")) || Event.StartsWith(TEXT("combat.shot.")) || Event.Equals(TEXT("combat.heal"))
					|| Event.StartsWith(TEXT("creature."))))
				{
					continue;
				}
				if (!Event.IsEmpty() && !Event.StartsWith(TEXT("ui.")) && !Event.Equals(TEXT("combat.taken")))
				{
					Heard.AddUnique(Event);
				}
			}
		}
		TArray<FString> Silent;
		for (const FString& Event : Wanted)
		{
			if (!Heard.Contains(Event))
			{
				Silent.Add(Event);
			}
		}
		if (Wanted.Num() == 0)
		{
			Say(Heard.Num() > 0, TEXT("sound"), Heard.Num() ? FString::Printf(TEXT("heard: %s"), *FString::Join(Heard, TEXT(", ")))
				: FString::Printf(TEXT("nothing is heard when %s is used (no blow, shot or heal of its own, and audio.json has no sound for it)"), *Skill.Name));
		}
		else
		{
			Say(Silent.Num() == 0, TEXT("sound"), FString::Printf(TEXT("heard: %s%s"), Heard.Num() ? *FString::Join(Heard, TEXT(", ")) : TEXT("nothing"),
				Silent.Num() ? *FString::Printf(TEXT("; not heard: %s"), *FString::Join(Silent, TEXT(", "))) : TEXT("")));
		}
	}
	if (Seen.bCastBroken)
	{
		Info(FString::Printf(TEXT("%s: its cast was broken"), *Skill.Id.ToString()));
	}
}

// ------------------------------------------------------------------------------------------------ the ticks and the delegates

void UBSCombatComb::Tick(float DeltaTime)
{
	UWorld* Here = World.Get();
	if (!bOn || !Here)
	{
		return;
	}
	const double Now = Here->GetTimeSeconds();
	if (QuitAt > 0.0)
	{
		if (Now >= QuitAt)
		{
			bOn = false;
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!GetPlayer())
	{
		return;
	}
	LongestFrame = FMath::Max(LongestFrame, DeltaTime);
	switch (Phase)
	{
	case EPhase::Body:
		if (Now - PhaseBegan >= 2.5)
		{
			BeginStep();
		}
		break;
	case EPhase::Bodies:
		FindBodies();
		if (Targets.Num() >= Steps[StepIndex].Count && Now - PhaseBegan >= 1.0)
		{
			CheckRules();
			Phase = EPhase::Use;
			PhaseBegan = Now;
		}
		else if (Now - PhaseBegan >= 5.0)
		{
			Say(false, TEXT("creatures"), FString::Printf(TEXT("%d of %d had a body after 5 s"), Targets.Num(), Steps[StepIndex].Count));
			BeginStep();
		}
		break;
	case EPhase::Use:
		if (Now - PhaseBegan >= 0.2)
		{
			Use();
			Phase = EPhase::Watch;
		}
		break;
	case EPhase::Watch:
		WatchTick(Now);
		if (Now - UsedAt >= Steps[StepIndex].Watch)
		{
			Verdict();
			BeginStep();
		}
		break;
	default:
		break;
	}
}

void UBSCombatComb::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	if (!bOn || Phase != EPhase::Watch || !Steps.IsValidIndex(StepIndex) || Source != GetPlayer() || SkillId != Steps[StepIndex].Skill.Id)
	{
		return;
	}
	Seen.Hits.Add(Amount);
	Seen.Crits.Add(bCritical);
	Seen.Kills.Add(bKilled);
	Seen.Struck.AddUnique(Target);
	Seen.HitTimes.Add(World.IsValid() ? static_cast<float>(World->GetTimeSeconds() - UsedAt) : 0.f);
}

void UBSCombatComb::HandleHeal(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId)
{
	if (!bOn || Phase != EPhase::Watch || !Steps.IsValidIndex(StepIndex) || Source != GetPlayer() || SkillId != Steps[StepIndex].Skill.Id || Amount <= 0.f)
	{
		return;
	}
	Seen.Heals.Add(Amount);
	Seen.HealTimes.Add(World.IsValid() ? static_cast<float>(World->GetTimeSeconds() - UsedAt) : 0.f);
}

void UBSCombatComb::HandleShot(UBSCombatComponent* Source, UBSCombatComponent* Target, FName SkillId, AActor* Projectile)
{
	if (bOn && Phase == EPhase::Watch && Steps.IsValidIndex(StepIndex) && Source == GetPlayer() && SkillId == Steps[StepIndex].Skill.Id)
	{
		++Seen.Shots;
	}
}

void UBSCombatComb::HandleGround(UBSCombatComponent* Source, FName SkillId, FVector Location, float Radius, float Seconds)
{
	if (bOn && Phase == EPhase::Watch && Steps.IsValidIndex(StepIndex) && Source == GetPlayer() && SkillId == Steps[StepIndex].Skill.Id)
	{
		++Seen.Grounds;
		Seen.GroundRadius = Radius;
		Seen.GroundSeconds = Seconds;
	}
}

void UBSCombatComb::HandleCastStarted(UBSCombatComponent* Unit, FName SkillId, float Seconds)
{
	// The use happens inside Use(), before the phase is Watch: a cast's beginning is heard in either.
	if (bOn && (Phase == EPhase::Watch || Phase == EPhase::Use) && Steps.IsValidIndex(StepIndex) && Unit == GetPlayer() && SkillId == Steps[StepIndex].Skill.Id && Seen.CastBegan < 0.0)
	{
		Seen.CastSeconds = Seconds;
		Seen.CastBegan = World.IsValid() ? World->GetTimeSeconds() : 0.0;
	}
}

void UBSCombatComb::HandleCastEnded(UBSCombatComponent* Unit, FName SkillId, bool bCompleted)
{
	if (bOn && (Phase == EPhase::Watch || Phase == EPhase::Use) && Steps.IsValidIndex(StepIndex) && Unit == GetPlayer() && SkillId == Steps[StepIndex].Skill.Id && Seen.CastEnded < 0.0)
	{
		Seen.CastEnded = World.IsValid() ? World->GetTimeSeconds() : 0.0;
		Seen.bCastDone = bCompleted;
		Seen.bCastBroken = !bCompleted;
	}
}

// ------------------------------------------------------------------------------------------------ lines and pictures

void UBSCombatComb::Say(bool bYes, const FString& What, const FString& Text)
{
	const FString Skill = (Steps.IsValidIndex(StepIndex) && Phase != EPhase::Body) ? (Steps[StepIndex].Slot == 0 ? FString(TEXT(" plain")) : TEXT(" ") + Steps[StepIndex].Skill.Id.ToString()) : FString();
	if (bYes)
	{
		++Yes;
		++BodyYes;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatComb %s %s%s: %s: yes, %s"), *ClassId.ToString(), *BodyName, *Skill, *What, *Text);
	}
	else
	{
		++No;
		++BodyNo;
		Faults.AddUnique(FString::Printf(TEXT("%s%s %s"), *BodyName, *Skill, *What));
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatComb %s %s%s: %s: NO, %s"), *ClassId.ToString(), *BodyName, *Skill, *What, *Text);
	}
}

void UBSCombatComb::Info(const FString& Text) const
{
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatComb %s %s: %s"), *ClassId.ToString(), *BodyName, *Text);
}

void UBSCombatComb::Picture(const FString& What)
{
	if (Pictures.IsEmpty())
	{
		return;
	}
	const FString Name = FString::Printf(TEXT("%s_%02d_%s_%d_%s"), *Pictures, BodyIndex + 1, *BodyName, Steps.IsValidIndex(StepIndex) ? Steps[StepIndex].Slot : 0, *What);
	FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), Name + TEXT(".png"))), true, false);
}

TArray<FString> UBSCombatComb::CaughtSince(int64 From) const
{
	TArray<FString> Out;
	if (Catch)
	{
		FScopeLock Lock(&Catch->Guard);
		for (const TPair<int64, FString>& Line : Catch->Lines)
		{
			if (Line.Key > From)
			{
				Out.Add(Line.Value);
			}
		}
	}
	return Out;
}

// ------------------------------------------------------------------------------------------------ the test command

void UBSCombatCheats::BSCombatComb(FName InClassId, int32 Level, FName CreatureId, const FString& Bodies, const FString& Pictures, int32 QuitWhenDone)
{
	if (!Comb)
	{
		Comb = NewObject<UBSCombatComb>(this);
	}
	if (Comb->IsOn() || (CombKinds && CombKinds->IsOn()) || (Sight && Sight->IsOn()))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatComb %s: NO, a comb or a sight test runs already"), *InClassId.ToString());
		return;
	}
	Comb->Start(GetWorld(), InClassId, Level, CreatureId, Bodies, Pictures, QuitWhenDone != 0);
}

// ================================================================================================ the creatures' comb

void UBSCombatCombKinds::Start(UWorld* InWorld, const FString& InKinds, const FString& InPictures, bool bInQuit)
{
	World = InWorld;
	Pictures = InPictures.Equals(TEXT("none"), ESearchCase::IgnoreCase) ? FString() : InPictures;
	bQuit = bInQuit;
	Kinds.Reset();
	Voices.Reset();
	if (const TSharedPtr<FJsonObject> Root = ReadJson(TEXT("BrokenSky/Data/creatures.json")))
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Root->TryGetArrayField(TEXT("creatures"), List) && List)
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject> Kind = Value->AsObject();
				FString Id;
				if (Kind.IsValid() && Kind->TryGetStringField(TEXT("id"), Id)
					&& (InKinds.IsEmpty() || InKinds.Equals(TEXT("all"), ESearchCase::IgnoreCase) || InKinds.Equals(Id, ESearchCase::IgnoreCase)))
				{
					Kinds.Add(Kind);
				}
			}
		}
	}
	if (const TSharedPtr<FJsonObject> Audio = ReadJson(TEXT("BrokenSky/Data/audio.json")))
	{
		const TSharedPtr<FJsonObject>* Map = nullptr;
		if (Audio->TryGetObjectField(TEXT("creature_voices"), Map) && Map)
		{
			for (const auto& Voice : (*Map)->Values)
			{
				Voices.Add(FName(*Voice.Key), Voice.Value.IsValid() ? Voice.Value->AsString() : FString());
			}
		}
	}
	UBSCombatSubsystem* Combat = InWorld ? UBSCombatSubsystem::Get(InWorld) : nullptr;
	UBSCombatComponent* Player = GetPlayer();
	if (!Combat || !Player || Kinds.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCombKinds: NO, it cannot begin (a player %d, %d kinds)"), Player ? 1 : 0, Kinds.Num());
		return;
	}
	Combat->OnHit.AddUniqueDynamic(this, &UBSCombatCombKinds::HandleHit);
	Player->OnExperienceGained.AddUniqueDynamic(this, &UBSCombatCombKinds::HandleXp);
	Player->OnLootReceived.AddUniqueDynamic(this, &UBSCombatCombKinds::HandleLoot);
	if (!Catch)
	{
		Catch = new FBSCombLogCatch();
		GLog->AddOutputDevice(Catch);
	}
	Home = Player->GetOwner()->GetActorLocation();
	HomeYaw = static_cast<float>(Player->GetOwner()->GetActorRotation().Yaw);
	Yes = No = 0;
	Faults.Reset();
	KindIndex = -1;
	bOn = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCombKinds: begins, %d kinds, at x=%.0f y=%.0f facing %.0f"), Kinds.Num(), Home.X, Home.Y, HomeYaw);
	BeginKind();
}

void UBSCombatCombKinds::BeginDestroy()
{
	if (Catch)
	{
		if (GLog)
		{
			GLog->RemoveOutputDevice(Catch);
		}
		delete Catch;
		Catch = nullptr;
	}
	Super::BeginDestroy();
}

UBSCombatComponent* UBSCombatCombKinds::GetPlayer() const
{
	const UBSCombatSubsystem* Combat = World.IsValid() ? UBSCombatSubsystem::Get(World.Get()) : nullptr;
	return Combat ? Combat->GetPlayerCombat() : nullptr;
}

AActor* UBSCombatCombKinds::GetBody() const
{
	// The unit's body, if it is a creature's (it has a creature's brain).
	AActor* Owner = Unit.IsValid() ? Unit->GetOwner() : nullptr;
	return Cast<IBSCombatBrain>(Owner) ? Owner : nullptr;
}

void UBSCombatCombKinds::BeginKind()
{
	UBSCombatComponent* Player = GetPlayer();
	UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get());
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetOwner()) : nullptr;
	++KindIndex;
	if (KindIndex >= Kinds.Num() || !Player || !Creatures || !Hero)
	{
		Finish();
		return;
	}
	Json = Kinds[KindIndex];
	FString Id;
	Json->TryGetStringField(TEXT("id"), Id);
	KindId = FName(*Id);
	const int32 Level = FMath::Clamp(FMath::RoundToInt32(Num(Json, TEXT("level"), 1.f)), 1, 10);
	Creatures->ClearAll();
	Player->SetupHero(TEXT("cl_knight"), Level, Player->GetUnitName());
	Player->SetLevel(Level, true);
	Cast<IBSHeroPawn>(Hero)->EditIdentity().ClassId = TEXT("cl_knight");
	Player->CancelCast();
	Player->SetAutoAttack(false);
	Player->ClearTarget();
	Player->SetHealthForTest(Player->GetMaxHealth());
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Cast<IBSHeroPawn>(Hero)->SetFacingYaw(HomeYaw);
	Aggro = Num(Json, TEXT("aggro_radius_cm"), 0.f);
	Warn = Num(Json, TEXT("warn_radius_cm"), 0.f);
	const TSharedPtr<FJsonObject>* Attack = nullptr;
	bFights = Json->TryGetObjectField(TEXT("attack"), Attack) && Attack && Attack->IsValid();
	bWarned = bReturned = bEvaded = bEvadeTried = false;
	Bites.Reset();
	BiteTimes.Reset();
	Tells.Reset();
	TellIds.Reset();
	Gained = -1;
	Loot.Reset();
	KilledAt = -1.0;
	Unit = nullptr;
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	Creatures->AddCamp(KindId, Home + Way * 3000.f, 50.f, 1);
	Part = EPart::Make;
	PartBegan = World->GetTimeSeconds();
}

void UBSCombatCombKinds::NextPart(EPart InPart)
{
	Part = InPart;
	PartBegan = World->GetTimeSeconds();
}

void UBSCombatCombKinds::Place(float CentreDistance) const
{
	const UBSCombatComponent* Player = GetPlayer();
	AActor* Body = Unit.IsValid() ? Unit->GetOwner() : nullptr;
	if (!Player || !Body)
	{
		return;
	}
	const FVector From = Player->GetOwner()->GetActorLocation();
	const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
	FVector To = From + Way * CentreDistance;
	To.Z = Body->GetActorLocation().Z;
	Body->SetActorLocationAndRotation(To, FRotator(0.f, HomeYaw + 180.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
}

void UBSCombatCombKinds::Tick(float DeltaTime)
{
	UWorld* Here = World.Get();
	if (!bOn || !Here)
	{
		return;
	}
	const double Now = Here->GetTimeSeconds();
	if (QuitAt > 0.0)
	{
		if (Now >= QuitAt)
		{
			bOn = false;
			FPlatformMisc::RequestExit(false);
		}
		return;
	}
	UBSCombatComponent* Player = GetPlayer();
	if (!Player)
	{
		return;
	}
	const double In = Now - PartBegan;
	// Its body gone before the comb is done with it (another test cleared the creatures): a failure, and the next kind.
	if ((Part == EPart::Calm || Part == EPart::Notice || Part == EPart::Fight || Part == EPart::Leash) && !Unit.IsValid())
	{
		Say(false, TEXT("body"), TEXT("its body was gone before the comb was done with it"));
		BeginKind();
		return;
	}
	AActor* Body = GetBody();
	const IBSCombatBrain* Brain = Cast<IBSCombatBrain>(Body);
	const EBSCreatureState State = Brain ? Brain->GetState() : EBSCreatureState::Dead;
	const float Apart = (Body && Player->GetOwner()) ? static_cast<float>(FVector::Dist2D(Body->GetActorLocation(), Player->GetOwner()->GetActorLocation())) : -1.f;
	const FString StateWord = StaticEnum<EBSCreatureState>() ? StaticEnum<EBSCreatureState>()->GetNameStringByValue(static_cast<int64>(State)) : FString::FromInt(static_cast<int32>(State));
	bWarned |= State == EBSCreatureState::Warn;
	if (Player->GetHealth() < Player->GetMaxHealth() * 0.4f && !Player->IsDead())
	{
		Player->SetHealthForTest(Player->GetMaxHealth());
	}
	switch (Part)
	{
	case EPart::Make:
	{
		if (!Unit.IsValid())
		{
			if (const UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(Here))
			{
				TArray<ABSCreature*> Near;
				Creatures->GetCreaturesNear(Home, 6000.f, Near);
				for (ABSCreature* Found : Near)
				{
					if (Found && Found->GetCreatureId() == KindId && Found->GetCombat() && !Found->GetCombat()->IsDead())
					{
						Unit = Found->GetCombat();
						Unit->OnCastStarted.AddUniqueDynamic(this, &UBSCombatCombKinds::HandleCast);
						break;
					}
				}
			}
		}
		if (Unit.IsValid() && In >= 1.0)
		{
			const UBSCombatComponent* It = Unit.Get();
			const FBSCreatureSpec* Spec = It->GetCreatureSpec();
			const float Health = Num(Json, TEXT("health"), 0.f);
			const int32 Level = FMath::RoundToInt32(Num(Json, TEXT("level"), 1.f));
			Say(It->GetLevel() == Level && Close(It->GetMaxHealth(), Health, 0.5f), TEXT("level and health"), FString::Printf(TEXT("level %d, %.0f health (the design's %d, %.0f)"), It->GetLevel(), It->GetMaxHealth(), Level, Health));
			const TSharedPtr<FJsonObject>* Attack = nullptr;
			if (bFights && Json->TryGetObjectField(TEXT("attack"), Attack) && Attack && Spec)
			{
				float Low = 0.f, High = 0.f;
				Pair(*Attack, TEXT("damage"), Low, High);
				const float Reach = Num(*Attack, TEXT("range_cm"), 0.f);
				Say(Close(Spec->Attack.DamageMin, Low, 0.01f) && Close(Spec->Attack.DamageMax, High, 0.01f) && Close(Spec->Attack.Range, Reach, 0.5f) && Close(Spec->AggroRadius, Aggro, 0.5f),
					TEXT("its numbers"), FString::Printf(TEXT("a blow of %.0f to %.0f within %.0f cm, aggro %.0f cm (the design's %.0f to %.0f, %.0f cm, %.0f cm)"),
						Spec->Attack.DamageMin, Spec->Attack.DamageMax, Spec->Attack.Range, Spec->AggroRadius, Low, High, Reach, Aggro));
			}
			Place(Aggro > 0.f ? (Warn > Aggro ? (Aggro + Warn) * 0.5f : Aggro + 300.f) : 700.f);
			NextPart(EPart::Calm);
		}
		else if (In >= 6.0)
		{
			Say(false, TEXT("body"), TEXT("none had a body after 6 s"));
			BeginKind();
		}
		break;
	}
	case EPart::Calm:
		if (In >= 1.6)
		{
			if (Aggro > 0.f)
			{
				Say(State != EBSCreatureState::Fight, TEXT("calm outside its reach"), FString::Printf(TEXT("%s at %.0f cm (its aggro %.0f cm, warning %.0f cm)"), *StateWord, Apart, Aggro, Warn));
				if (Warn > Aggro)
				{
					Say(bWarned, TEXT("warns"), FString::Printf(TEXT("warned %d between %.0f and %.0f cm"), bWarned ? 1 : 0, Aggro, Warn));
				}
				Place(FMath::Max(Aggro - 250.f, 250.f));
				NextPart(EPart::Notice);
			}
			else
			{
				Info(FString::Printf(TEXT("%s at %.0f cm before it is struck (no aggro radius in the design)"), *StateWord, Apart));
				Place(400.f);
				Unit->ApplyDamage(1.f, Player, TEXT("sk_hew"));
				NextPart(bFights ? EPart::Fight : EPart::Notice);
			}
		}
		break;
	case EPart::Notice:
		if (Aggro > 0.f && State == EBSCreatureState::Fight)
		{
			Say(true, TEXT("notices"), FString::Printf(TEXT("fights %.1f s after the hero came within %.0f cm of it"), In, FMath::Max(Aggro - 250.f, 250.f)));
			NextPart(EPart::Fight);
		}
		else if (Aggro <= 0.f && In >= 1.5)
		{
			Say(State == EBSCreatureState::Run, TEXT("runs when struck"), FString::Printf(TEXT("%s, %.0f cm from the hero"), *StateWord, Apart));
			NextPart(EPart::Kill);
		}
		else if (In >= 3.5)
		{
			Say(false, TEXT("notices"), FString::Printf(TEXT("%s after 3.5 s at %.0f cm (its aggro %.0f cm)"), *StateWord, Apart, Aggro));
			NextPart(EPart::Fight);
		}
		break;
	case EPart::Fight:
		if (!bFights)
		{
			NextPart(EPart::Kill);
			break;
		}
		if (In >= 3.0 && In - DeltaTime < 3.0)
		{
			Picture(TEXT("fight"));
		}
		if (In >= 6.0 && In - DeltaTime < 6.0 && Tells.Num() == 0)
		{
			// What closes a gap (a rush, a lunge) is not begun at arm's length: with none begun, the hero steps 6 m back once.
			const TSharedPtr<FJsonObject>* Fought = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
			ACharacter* Hero = IBSHeroPawn::CharacterOf(Player->GetOwner());
			if (Hero && Json->TryGetObjectField(TEXT("attack"), Fought) && Fought && (*Fought)->TryGetArrayField(TEXT("abilities"), Listed) && Listed && Listed->Num() > 0)
			{
				const FVector Away = Body ? (Hero->GetActorLocation() - Body->GetActorLocation()).GetSafeNormal2D() : -FRotator(0.f, HomeYaw, 0.f).Vector();
				Hero->SetActorLocation(Hero->GetActorLocation() + Away * 600.f, false, nullptr, ETeleportType::TeleportPhysics);
				BiteTimes.Add(-1.0);   // its walk after him is no interval between two blows
				Info(TEXT("no ability begun in 6 s at arm's length: the hero steps 6 m back"));
			}
		}
		if (In >= 12.0)
		{
			const TSharedPtr<FJsonObject>* Attack = nullptr;
			Json->TryGetObjectField(TEXT("attack"), Attack);
			float Low = 0.f, High = 0.f;
			if (Attack)
			{
				Pair(*Attack, TEXT("damage"), Low, High);
			}
			const float Every = Attack ? Num(*Attack, TEXT("interval_s"), 2.f) : 2.f;
			TArray<FString> Told;
			int32 Odd = 0;
			for (const float Amount : Bites)
			{
				Told.Add(FString::Printf(TEXT("%.0f"), Amount));
				Odd += (Amount < FMath::RoundToFloat(Low) || Amount > FMath::RoundToFloat(High)) ? 1 : 0;
			}
			Say(Bites.Num() >= 2 && Odd == 0, TEXT("blows"), FString::Printf(TEXT("%d in 12 s on a hero who stands: %s (the design's %.0f to %.0f)"), Bites.Num(), *FString::Join(Told, TEXT(" ")), Low, High));
			// Only two plain blows with nothing between them: an ability begun takes its turn, and the hero's step back
			// makes it walk (each left a mark of -1). Counted across them, Grandmother Tusk's middle was 2.41 s and
			// Cragback's 3.12 s (22 Nov 2026).
			TArray<float> Gaps;
			int32 Across = 0;
			for (int32 Index = 1; Index < BiteTimes.Num(); ++Index)
			{
				if (BiteTimes[Index] < 0.0 || BiteTimes[Index - 1] < 0.0)
				{
					continue;
				}
				Gaps.Add(static_cast<float>(BiteTimes[Index] - BiteTimes[Index - 1]));
			}
			for (const double Time : BiteTimes)
			{
				Across += Time < 0.0 ? 1 : 0;
			}
			Gaps.Sort();
			const float Middle = Gaps.Num() ? Gaps[Gaps.Num() / 2] : -1.f;
			Say(Gaps.Num() >= 1 && Close(Middle, Every, 0.4f), TEXT("interval"), FString::Printf(TEXT("a blow every %.2f s, the middle of %d (the design's %.1f s; %d breaks by an ability or the step back left out)"),
				Middle, Gaps.Num(), Every, Across));
			const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
			TArray<FString> Wanted;
			if (Attack && (*Attack)->TryGetArrayField(TEXT("abilities"), Listed) && Listed)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Listed)
				{
					Wanted.Add(Value->AsString());
				}
			}
			TArray<FString> Strange;
			for (const FName& Begun : TellIds)
			{
				if (!Wanted.Contains(Begun.ToString()))
				{
					Strange.AddUnique(Begun.ToString());
				}
			}
			Say(Strange.Num() == 0 && (Wanted.Num() == 0 || Tells.Num() > 0), TEXT("abilities"), FString::Printf(TEXT("begun: %s; the design's: %s%s"), Tells.Num() ? *FString::Join(Tells, TEXT(", ")) : TEXT("none"),
				Wanted.Num() ? *FString::Join(Wanted, TEXT(", ")) : TEXT("none"), Strange.Num() ? *FString::Printf(TEXT("; not the design's: %s"), *FString::Join(Strange, TEXT(", "))) : TEXT("")));
			// The hero goes far beyond its leash.
			const FVector Way = FRotator(0.f, HomeYaw, 0.f).Vector();
			if (ACharacter* Hero = IBSHeroPawn::CharacterOf(Player->GetOwner()))
			{
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->SetActorLocation(Home - Way * FMath::Min(Num(Json, TEXT("leash_cm"), 3500.f) + 1500.f, 5000.f), false, nullptr, ETeleportType::TeleportPhysics);
			}
			NextPart(EPart::Leash);
		}
		break;
	case EPart::Leash:
	{
		bReturned |= State == EBSCreatureState::Return;
		if (State == EBSCreatureState::Return && !bEvadeTried && Unit.IsValid())
		{
			bEvadeTried = true;
			bEvaded = Unit->ApplyDamage(5.f, Player, TEXT("sk_hew")) <= 0.f;
		}
		const float FromHome = Brain ? static_cast<float>(FVector::Dist2D(Body->GetActorLocation(), Brain->GetHome())) : -1.f;
		const bool bWhole = Unit.IsValid() && Unit->GetHealth() >= Unit->GetMaxHealth() - 0.5f;
		const bool bAtRest = State == EBSCreatureState::Idle || State == EBSCreatureState::Stroll || State == EBSCreatureState::Watch;
		if ((bReturned && bAtRest && FromHome >= 0.f && FromHome < 500.f && bWhole) || In >= 25.0)
		{
			Say(bReturned && bAtRest && FromHome >= 0.f && FromHome < 500.f && bWhole && bEvaded, TEXT("gives up"),
				FString::Printf(TEXT("went home %d, evaded on its way %d, %s %.0f cm from its home with %.0f of %.0f health after %.1f s"), bReturned ? 1 : 0, bEvaded ? 1 : 0, *StateWord,
					FromHome, Unit.IsValid() ? Unit->GetHealth() : 0.f, Unit.IsValid() ? Unit->GetMaxHealth() : 0.f, In));
			if (ACharacter* Hero = IBSHeroPawn::CharacterOf(Player->GetOwner()))
			{
				Hero->SetActorLocationAndRotation(Home, FRotator(0.f, HomeYaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
			}
			NextPart(EPart::Kill);
		}
		break;
	}
	case EPart::Kill:
		if (In >= 0.3 && KilledAt < 0.0 && Unit.IsValid() && !Unit->IsDead())
		{
			Place(400.f);
			Gained = -1;
			Loot.Reset();
			KilledAt = Now;
			KilledMark = Catch ? Catch->Mark() : 0;
			Unit->ApplyDamage(Unit->GetHealth() + 10.f, Player, TEXT("sk_hew"));
			NextPart(EPart::Lie);
		}
		else if (In >= 2.0)
		{
			NextPart(EPart::Lie);
		}
		break;
	case EPart::Lie:
		if (In >= 0.6 && In - DeltaTime < 0.6)
		{
			Picture(TEXT("dead"));
		}
		if (In >= 2.5)
		{
			const int32 Xp = FMath::RoundToInt32(Num(Json, TEXT("xp"), 0.f));
			Say(Unit.IsValid() && Unit->IsDead() && Body != nullptr, TEXT("lies dead"), FString::Printf(TEXT("dead %d, its body there %d, 2.5 s after the blow"), Unit.IsValid() && Unit->IsDead() ? 1 : 0, Body ? 1 : 0));
			Say(FMath::Max(Gained, 0) == Xp, TEXT("experience"), FString::Printf(TEXT("the hero gained %d (the design's %d)"), FMath::Max(Gained, 0), Xp));
			TArray<FString> Droppable;
			TArray<FString> Sure;
			const TArray<TSharedPtr<FJsonValue>>* Drops = nullptr;
			if (Json->TryGetArrayField(TEXT("drops"), Drops) && Drops)
			{
				for (const TSharedPtr<FJsonValue>& Value : *Drops)
				{
					const TSharedPtr<FJsonObject> Drop = Value->AsObject();
					FString Item;
					if (Drop.IsValid() && Drop->TryGetStringField(TEXT("item"), Item))
					{
						Droppable.Add(Item);
						double Chance = 0.0;
						if (Drop->TryGetNumberField(TEXT("chance"), Chance) && Chance >= 1.0)
						{
							Sure.Add(Item);
						}
					}
				}
			}
			TArray<FString> Got;
			int32 Strange = 0;
			for (const FName& Item : Loot)
			{
				Got.Add(Item.ToString());
				Strange += Droppable.Contains(Item.ToString()) ? 0 : 1;
			}
			Say(Strange == 0, TEXT("drops"), FString::Printf(TEXT("got %s (its drops: %s)"), Got.Num() ? *FString::Join(Got, TEXT(", ")) : TEXT("nothing"), Droppable.Num() ? *FString::Join(Droppable, TEXT(", ")) : TEXT("none")));
			if (Sure.Num() > 0)
			{
				TArray<FString> Lost;
				for (const FString& Item : Sure)
				{
					if (!Loot.Contains(FName(*Item)))
					{
						Lost.Add(Item);
					}
				}
				Say(Lost.Num() == 0, TEXT("sure drops"), FString::Printf(TEXT("what always drops (a chance of 1): %s; %s"), *FString::Join(Sure, TEXT(", ")),
					Lost.Num() ? *FString::Printf(TEXT("not dropped: %s"), *FString::Join(Lost, TEXT(", "))) : TEXT("all dropped")));
			}
			const FString* Voice = Voices.Find(KindId);
			bool bHeard = false;
			if (Catch && Voice)
			{
				const FString Needle = FString::Printf(TEXT(" creature.death.%s "), **Voice);
				FScopeLock Lock(&Catch->Guard);
				for (const TPair<int64, FString>& Line : Catch->Lines)
				{
					bHeard |= Line.Key > KilledMark && Line.Value.Contains(Needle);
				}
			}
			Say(Voice && bHeard, TEXT("its death is heard"), Voice ? FString::Printf(TEXT("creature.death.%s %s"), **Voice, bHeard ? TEXT("heard") : TEXT("not heard")) : FString(TEXT("audio.json gives this kind no voice")));
			BeginKind();
		}
		break;
	default:
		break;
	}
}

void UBSCombatCombKinds::HandleHit(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled, bool bCritical)
{
	if (bOn && Part == EPart::Fight && Source && Source == Unit.Get() && Target == GetPlayer() && SkillId == TEXT("attack"))
	{
		Bites.Add(Amount);
		BiteTimes.Add(World.IsValid() ? World->GetTimeSeconds() : 0.0);
	}
}

void UBSCombatCombKinds::HandleXp(UBSCombatComponent* Who, int32 Amount, int32 Experience, int32 NewLevel)
{
	if (bOn && KilledAt > 0.0 && (Part == EPart::Lie || Part == EPart::Kill))
	{
		Gained = FMath::Max(Gained, 0) + Amount;
	}
}

void UBSCombatCombKinds::HandleLoot(UBSCombatComponent* Who, FName ItemId, int32 Count)
{
	if (bOn && KilledAt > 0.0 && (Part == EPart::Lie || Part == EPart::Kill))
	{
		Loot.Add(ItemId);
	}
}

void UBSCombatCombKinds::HandleCast(UBSCombatComponent* Who, FName SkillId, float Seconds)
{
	if (bOn && Who == Unit.Get() && Part == EPart::Fight && SkillId != TEXT("attack"))
	{
		Tells.Add(FString::Printf(TEXT("%s (a tell of %.1f s)"), *SkillId.ToString(), Seconds));
		TellIds.Add(SkillId);
		BiteTimes.Add(-1.0);   // its turn: the plain blows either side of it are no interval
	}
}

void UBSCombatCombKinds::Finish()
{
	if (UBSCreatureSubsystem* Creatures = UBSCreatureSubsystem::Get(World.Get()))
	{
		Creatures->ClearAll();
	}
	if (No == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCombKinds: done, %d yes and 0 NO over %d kinds"), Yes, Kinds.Num());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCombKinds: done, %d yes and %d NO over %d kinds; the NO: %s"), Yes, No, Kinds.Num(), *FString::Join(Faults, TEXT("; ")));
	}
	if (Catch)
	{
		GLog->RemoveOutputDevice(Catch);
		delete Catch;
		Catch = nullptr;
	}
	if (UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World.Get()))
	{
		Combat->OnHit.RemoveDynamic(this, &UBSCombatCombKinds::HandleHit);
	}
	if (bQuit)
	{
		QuitAt = World.IsValid() ? World->GetTimeSeconds() + 3.0 : 0.0;
	}
	else
	{
		bOn = false;
	}
}

void UBSCombatCombKinds::Say(bool bYes, const FString& What, const FString& Text)
{
	if (bYes)
	{
		++Yes;
		UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCombKinds %s: %s: yes, %s"), *KindId.ToString(), *What, *Text);
	}
	else
	{
		++No;
		Faults.AddUnique(FString::Printf(TEXT("%s %s"), *KindId.ToString(), *What));
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCombKinds %s: %s: NO, %s"), *KindId.ToString(), *What, *Text);
	}
}

void UBSCombatCombKinds::Info(const FString& Text) const
{
	UE_LOG(LogBrokenSky, Display, TEXT("BSCombatCombKinds %s: %s"), *KindId.ToString(), *Text);
}

void UBSCombatCombKinds::Picture(const FString& What) const
{
	if (!Pictures.IsEmpty())
	{
		const FString Name = FString::Printf(TEXT("%s_%02d_%s_%s"), *Pictures, KindIndex + 1, *KindId.ToString().RightChop(3), *What);
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Tests"), Name + TEXT(".png"))), true, false);
	}
}

void UBSCombatCheats::BSCombatCombKinds(const FString& Kinds, const FString& Pictures, int32 QuitWhenDone)
{
	if ((Comb && Comb->IsOn()) || (Sight && Sight->IsOn()))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCombKinds: NO, a comb or a sight test runs already"));
		return;
	}
	if (!CombKinds)
	{
		CombKinds = NewObject<UBSCombatCombKinds>(this);
	}
	if (CombKinds->IsOn())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCombatCombKinds: NO, a comb of the creatures runs already"));
		return;
	}
	CombKinds->Start(GetWorld(), Kinds, Pictures, QuitWhenDone != 0);
}
