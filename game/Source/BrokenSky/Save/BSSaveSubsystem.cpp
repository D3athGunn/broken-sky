#include "BSSaveSubsystem.h"
#include "BSSavePlace.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSHeroCharacter.h"
#include "BSMountComponent.h"
#include "BSMoveSubsystem.h"
#include "BSWorldEdge.h"
#include "BSNet.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Return/BSReturnSettings.h"
#include "Return/BSReturnSubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "PlatformFeatures.h"
#include "SaveGameSystem.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	const int32 SaveFormat = 1;
	const TCHAR* const HeadWord = TEXT("BSSAVE");
	const FName HeroSection(TEXT("hero"));

	ISaveGameSystem* SaveSystem()
	{
		return IPlatformFeaturesModule::Get().GetSaveGameSystem();
	}

	FString Condensed(const TSharedPtr<FJsonObject>& Object)
	{
		FString Out;
		if (Object.IsValid())
		{
			const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
			FJsonSerializer::Serialize(Object.ToSharedRef(), Writer);
		}
		return Out;
	}

	void SummaryToJson(const FBSSaveSummary& Summary, FJsonObject& Out)
	{
		Out.SetStringField(TEXT("name"), Summary.Name);
		Out.SetStringField(TEXT("race"), Summary.RaceId.ToString());
		Out.SetBoolField(TEXT("female"), Summary.bFemale);
		Out.SetStringField(TEXT("class"), Summary.ClassId.ToString());
		Out.SetNumberField(TEXT("level"), Summary.Level);
		Out.SetStringField(TEXT("place"), Summary.Place);
		Out.SetStringField(TEXT("level_name"), Summary.LevelName);
		Out.SetNumberField(TEXT("seconds_played"), FMath::RoundToDouble(Summary.SecondsPlayed));
	}

	void SummaryFromJson(const FJsonObject& In, FBSSaveSummary& Out)
	{
		FString Text;
		In.TryGetStringField(TEXT("name"), Out.Name);
		if (In.TryGetStringField(TEXT("race"), Text))
		{
			Out.RaceId = FName(*Text);
		}
		In.TryGetBoolField(TEXT("female"), Out.bFemale);
		if (In.TryGetStringField(TEXT("class"), Text))
		{
			Out.ClassId = FName(*Text);
		}
		In.TryGetNumberField(TEXT("level"), Out.Level);
		Out.Level = FMath::Clamp(Out.Level, 1, 99);
		In.TryGetStringField(TEXT("place"), Out.Place);
		In.TryGetStringField(TEXT("level_name"), Out.LevelName);
		In.TryGetNumberField(TEXT("seconds_played"), Out.SecondsPlayed);
		Out.SecondsPlayed = FMath::Max(Out.SecondsPlayed, 0.0);
	}
}

UBSSaveSubsystem* UBSSaveSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UBSSaveSubsystem>() : nullptr;
}

void UBSSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// The slot of this run: a named one, else the player's when a person started the game, else none.
	const TCHAR* CommandLine = FCommandLine::Get();
	FString Named;
	if (FParse::Value(CommandLine, TEXT("BSSaveSlot="), Named) && !Named.IsEmpty())
	{
		Slot = Named;
	}
	else if (!FApp::IsUnattended() && !GIsEditor)
	{
		Slot = TEXT("Hero");
	}
	bContinueFlag = FParse::Param(CommandLine, TEXT("BSContinue"));
	UE_LOG(LogBrokenSky, Display, TEXT("Save: the slot is %s%s"), Slot.IsEmpty() ? TEXT("none: nothing is read or written (an unattended run, or the editor's play)") : *Slot,
		bContinueFlag ? TEXT("; -BSContinue") : TEXT(""));
	// The dummy section that proves the frame.
	RegisterSection(this, this, 900);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UBSSaveSubsystem::Tick));
}

void UBSSaveSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	// The game ends: one last write if the hero is still there to be asked.
	if (bInWorld && HasSlot())
	{
		SaveNow(TEXT("the game ends"));
	}
	Entries.Reset();
	Super::Deinitialize();
}

bool UBSSaveSubsystem::HasSlot() const
{
	const UGameInstance* Instance = GetGameInstance();
	return !Slot.IsEmpty() && FBSNet::IsSinglePlayer(Instance ? Instance->GetWorld() : nullptr);
}

void UBSSaveSubsystem::RegisterSection(UObject* Owner, IBSSaveSection* Section, int32 Order)
{
	if (!Owner || !Section)
	{
		return;
	}
	Entries.RemoveAll([Section](const FEntry& Entry) { return Entry.Section == Section || !Entry.Owner.IsValid(); });
	FEntry Entry;
	Entry.Owner = Owner;
	Entry.Section = Section;
	Entry.Order = Order;
	Entries.Add(Entry);
	Entries.StableSort([](const FEntry& A, const FEntry& B) { return A.Order < B.Order; });
	// A hero was loaded or made before this system came (another level): it gets its part now.
	if (bApplied && !bLoading && Section != this)
	{
		bLoading = true;
		ApplyOne(Entry);
		bLoading = false;
	}
}

void UBSSaveSubsystem::UnregisterSection(IBSSaveSection* Section)
{
	Entries.RemoveAll([Section](const FEntry& Entry) { return Entry.Section == Section; });
}

void UBSSaveSubsystem::RequestSave(const FString& Why)
{
	if (bRehearsing || !HasSlot() || !bInWorld || bLoading)
	{
		return;
	}
	if (!bRequested)
	{
		bRequested = true;
		RequestedAt = Clock;
		RequestedWhy = Why;
	}
}

void UBSSaveSubsystem::SetSlot(const FString& NewSlot)
{
	Slot = NewSlot;
	bSummaryFresh = false;
	UE_LOG(LogBrokenSky, Display, TEXT("Save: the slot is now %s"), Slot.IsEmpty() ? TEXT("none") : *Slot);
}

void UBSSaveSubsystem::SetInWorld(bool bNowInWorld)
{
	bInWorld = bNowInWorld;
	if (!bInWorld)
	{
		bRequested = false;
	}
}

FString UBSSaveSubsystem::LevelNameOf(const UWorld* World)
{
	return World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
}

ACharacter* UBSSaveSubsystem::FindHero(UWorld*& OutWorld) const
{
	const UGameInstance* Instance = GetGameInstance();
	OutWorld = Instance ? Instance->GetWorld() : nullptr;
	const APlayerController* Controller = OutWorld ? OutWorld->GetFirstPlayerController() : nullptr;
	return Controller ? IBSHeroPawn::CharacterOf(Controller->GetPawn()) : nullptr;
}

bool UBSSaveSubsystem::HandleStart(UWorld* World)
{
	if (!bStartHandled)
	{
		bStartHandled = true;
		if (GEngine && GEngine->GameViewport && !GEngine->GameViewport->OnWindowCloseRequested().IsBound())
		{
			GEngine->GameViewport->OnWindowCloseRequested().BindUObject(this, &UBSSaveSubsystem::OnWindowClose);
			bWindowCloseBound = true;
		}
		if (bContinueFlag)
		{
			if (!Continue())
			{
				UE_LOG(LogBrokenSky, Display, TEXT("Save: -BSContinue, but the slot '%s' has nothing to continue (%s): the game starts as without the flag"), *Slot,
					Slot.IsEmpty() ? TEXT("no slot") : (GetSummary().bExists ? *GetSummary().Problem : TEXT("no file")));
			}
		}
	}
	return bHeroThisRun || bPendingApply;
}

bool UBSSaveSubsystem::OnWindowClose()
{
	if (bInWorld && HasSlot())
	{
		SaveNow(TEXT("the window closes"));
	}
	return true;
}

bool UBSSaveSubsystem::Tick(float DeltaSeconds)
{
	Clock += DeltaSeconds;
	UWorld* World = nullptr;
	ACharacter* Hero = FindHero(World);
	if (!Hero || !World || !World->HasBegunPlay())
	{
		return true;
	}
	if (GroundWorld.Get() != World)
	{
		GroundWorld = World;
		bHasLastGround = false;
	}
	// The interface decides the start (it calls HandleStart before it shows or skips the title). Where there is no
	// interface, the frame does it itself a second after the hero is there.
	HeroSeconds += DeltaSeconds;
	if (!bStartHandled && HeroSeconds > 1.f)
	{
		HandleStart(World);
	}
	if (bPendingApply)
	{
		Apply(World, Hero);
	}
	// The last ground he stood on, for a save made in the air.
	if (Hero->GetCharacterMovement()->IsMovingOnGround())
	{
		LastGround = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		LastGroundYaw = Hero->GetActorRotation().Yaw;
		bHasLastGround = true;
	}
	if (!bInWorld)
	{
		return true;
	}
	SecondsPlayed += DeltaSeconds;
	if (!HasSlot())
	{
		return true;
	}
	if (bRequested && Clock - RequestedAt >= 0.5)
	{
		SaveNow(RequestedWhy);
	}
	else if (Clock - LastWrite >= 60.0)
	{
		// Once a minute, when nothing is at stake: on the ground, alive, out of combat.
		const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
		const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
		const bool bCalm = !Player || (!Player->IsDead() && !Player->IsInCombat());
		if (bCalm && Hero->GetCharacterMovement()->IsMovingOnGround())
		{
			SaveNow(TEXT("a minute passed"));
		}
	}
	return true;
}

// ---------------------------------------------------------------------------------------------- the hero's own section

void UBSSaveSubsystem::WriteHero(const ACharacter* Hero, FJsonObject& Out, FBSSaveSummary& OutSummary) const
{
	const UWorld* World = Hero->GetWorld();
	const FBSHeroIdentity& Who = Cast<IBSHeroPawn>(Hero)->GetIdentity();
	const UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
	const UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr;
	const int32 Level = Player ? Player->GetLevel() : Who.Level;

	// Where: always ground, always on foot. A rider beside his mount, a faller on the last ground, the dead where they will stand.
	const float HalfHeight = Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Feet = Hero->GetActorLocation() - FVector(0.0, 0.0, HalfHeight);
	float Yaw = Hero->GetActorRotation().Yaw;
	FString Place = CurrentPlace;
	const TCHAR* Rule = TEXT("where he stands");
	const bool bMounted = Hero->FindComponentByClass<UBSMountComponent>() && Hero->FindComponentByClass<UBSMountComponent>()->HasMount();
	if (Player && Player->IsDead() && Combat)
	{
		FString ReviveName;
		Feet = Combat->FindRevivePoint(Hero->GetActorLocation(), ReviveName);
		int32 Bracket = INDEX_NONE;
		if (ReviveName.FindChar(TEXT('('), Bracket))
		{
			ReviveName = ReviveName.Left(Bracket).TrimEnd();
		}
		if (!ReviveName.IsEmpty() && !ReviveName.StartsWith(TEXT("where")))
		{
			Place = ReviveName;
		}
		Rule = TEXT("dead: where he will stand again");
	}
	else if (Hero->GetCharacterMovement()->IsFalling() && bHasLastGround)
	{
		Feet = LastGround;
		Yaw = LastGroundYaw;
		Rule = TEXT("in the air: the last ground he stood on");
	}
	else if (bMounted)
	{
		Rule = TEXT("mounted: on foot where the mount stands");
	}
	if (TestFeet.IsSet())
	{
		Feet = TestFeet.GetValue();
		Rule = TEXT("a test's place (BSReturnSaveAt)");
	}

	Out.SetStringField(TEXT("name"), Who.Name);
	Out.SetStringField(TEXT("race"), Who.RaceId.ToString());
	Out.SetBoolField(TEXT("female"), Who.bFemale);
	Out.SetStringField(TEXT("class"), Who.ClassId.ToString());
	Out.SetNumberField(TEXT("level"), Level);
	Out.SetStringField(TEXT("guild"), Who.Guild);
	Out.SetStringField(TEXT("level_name"), LevelNameOf(World));
	Out.SetNumberField(TEXT("x"), FMath::RoundToDouble(Feet.X));
	Out.SetNumberField(TEXT("y"), FMath::RoundToDouble(Feet.Y));
	Out.SetNumberField(TEXT("z"), FMath::RoundToDouble(Feet.Z));
	Out.SetNumberField(TEXT("yaw"), FMath::RoundToDouble(Yaw));
	Out.SetStringField(TEXT("place"), Place);
	Out.SetStringField(TEXT("placed_by"), Rule);
	Out.SetNumberField(TEXT("seconds_played"), FMath::RoundToDouble(SecondsPlayed));

	OutSummary = FBSSaveSummary();
	OutSummary.bExists = true;
	OutSummary.bReadable = true;
	OutSummary.Name = Who.Name;
	OutSummary.RaceId = Who.RaceId;
	OutSummary.bFemale = Who.bFemale;
	OutSummary.ClassId = Who.ClassId;
	OutSummary.Level = Level;
	OutSummary.Place = Place;
	OutSummary.LevelName = LevelNameOf(World);
	OutSummary.SecondsPlayed = SecondsPlayed;
}

void UBSSaveSubsystem::ReadHero(UWorld* World, ACharacter* Hero, const FJsonObject& In)
{
	// Who he is: the body and the class first, everything else hangs on them.
	FBSHeroIdentity Who = Cast<IBSHeroPawn>(Hero)->GetIdentity();
	FString Text;
	In.TryGetStringField(TEXT("name"), Who.Name);
	if (In.TryGetStringField(TEXT("race"), Text) && !Text.IsEmpty())
	{
		Who.RaceId = FName(*Text);
	}
	In.TryGetBoolField(TEXT("female"), Who.bFemale);
	if (In.TryGetStringField(TEXT("class"), Text) && !Text.IsEmpty())
	{
		Who.ClassId = FName(*Text);
	}
	In.TryGetNumberField(TEXT("level"), Who.Level);
	Who.Level = FMath::Clamp(Who.Level, 1, 99);
	In.TryGetStringField(TEXT("guild"), Who.Guild);
	Who.bIsPlayer = true;
	if (Hero->FindComponentByClass<UBSMountComponent>() && Hero->FindComponentByClass<UBSMountComponent>()->HasMount())
	{
		Hero->FindComponentByClass<UBSMountComponent>()->Dismount();
	}
	Cast<IBSHeroPawn>(Hero)->SetIdentity(Who);
	UBSCombatSubsystem* Combat = UBSCombatSubsystem::Get(World);
	if (UBSCombatComponent* Player = Combat ? Combat->GetPlayerCombat() : nullptr)
	{
		Player->SetupHero(Who.ClassId, Who.Level, Who.Name);
	}
	// A rehearsal borrows this hero's body and save sections at the current camera mark.
	// Continue and BeginNewHero both end rehearsal before restoring ordinary play.
	if (bRehearsing) return;
	In.TryGetNumberField(TEXT("seconds_played"), SecondsPlayed);
	SecondsPlayed = FMath::Max(SecondsPlayed, 0.0);
	In.TryGetStringField(TEXT("place"), CurrentPlace);

	// Where he stands: only if this is the level he was saved in. The ground is found again by a trace, so a
	// terrain that changed a little does not bury him.
	double X = 0.0, Y = 0.0, Z = 0.0, Yaw = 0.0;
	FString SavedLevel;
	In.TryGetStringField(TEXT("level_name"), SavedLevel);
	const bool bHasPlace = In.TryGetNumberField(TEXT("x"), X) && In.TryGetNumberField(TEXT("y"), Y) && In.TryGetNumberField(TEXT("z"), Z);
	In.TryGetNumberField(TEXT("yaw"), Yaw);
	if (!bHasPlace || !FMath::IsFinite(X) || !FMath::IsFinite(Y) || !FMath::IsFinite(Z) || SavedLevel != LevelNameOf(World))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Save: %s stays where this level starts him (saved in '%s', this is '%s')"), *Who.Name, *SavedLevel, *LevelNameOf(World));
		return;
	}
	// The ground is found again: the world may have changed under him, and from some places he could never leave.
	const FBSSavePlace Found = FBSSavePlace::Find(World, Hero, Who.Name, FVector(X, Y, Z));
	bVillagePending = Found.bVillage;
	bTrapWatch = Found.bTrap;
	VillageFrom = Found.From;
	VillageWhy = Found.Why;
	if (bVillagePending)
	{
		return;   // (Apply puts him there once every section is read, so that the villages he has found are his own)
	}
	const FVector Ground = Found.Ground;
	FBSSavePlace::Stand(Hero, Ground, static_cast<float>(Yaw));
	LastGround = Ground;
	LastGroundYaw = static_cast<float>(Yaw);
	bHasLastGround = true;
}

// ---------------------------------------------------------------------------------------------- ground to stand on

bool UBSSaveSubsystem::HasRoomAt(const UWorld* World, const AActor* Ignore, const FVector& Ground, float HalfHeight, float Radius, const UPrimitiveComponent* Floor)
{
	if (!World)
	{
		return false;
	}
	// The body a hand's breadth over the ground, so a slope he can stand on does not count as standing in it.
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(TEXT("BSSaveRoom"), false, Ignore);
	World->OverlapMultiByObjectType(Overlaps, Ground + FVector(0.0, 0.0, HalfHeight + 20.0), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
		FCollisionShape::MakeCapsule(Radius, HalfHeight), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		if (Component && Component != Floor && Component->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
		{
			return false;
		}
	}
	return true;
}

bool UBSSaveSubsystem::FindLandAt(const UWorld* World, const AActor* Ignore, const FVector2D& At, float HalfHeight, float Radius, FVector& OutGround, bool& bOutLand, bool& bOutOpen, FString* OutOver)
{
	bOutLand = false;
	bOutOpen = false;
	if (!World)
	{
		return false;
	}
	TArray<FHitResult> Hits;
	FCollisionQueryParams Params(TEXT("BSSaveLand"), false, Ignore);
	const FVector Top(At.X, At.Y, 100000.0);
	World->LineTraceMultiByObjectType(Hits, Top, Top - FVector(0.0, 0.0, 200000.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	if (Hits.Num() == 0)
	{
		return false;
	}
	Hits.Sort([](const FHitResult& A, const FHitResult& B) { return A.ImpactPoint.Z > B.ImpactPoint.Z; });
	int32 Land = INDEX_NONE;
	for (int32 Index = 0; Index < Hits.Num() && Land == INDEX_NONE; ++Index)
	{
		const UPrimitiveComponent* Component = Hits[Index].GetComponent();
		if (Component && Component->GetClass()->GetName().StartsWith(TEXT("Landscape")))
		{
			Land = Index;
		}
	}
	if (Land == INDEX_NONE)
	{
		OutGround = Hits[0].ImpactPoint;
		return true;
	}
	bOutLand = true;
	OutGround = Hits[Land].ImpactPoint;
	if (OutOver && Land > 0)
	{
		const UPrimitiveComponent* Over = Hits[0].GetComponent();
		*OutOver = FString::Printf(TEXT("%s of %s, %.1f m over the land"), Over ? *Over->GetClass()->GetName() : TEXT("something"),
			Hits[0].GetActor() ? *Hits[0].GetActor()->GetName() : TEXT("no actor"), (Hits[0].ImpactPoint.Z - OutGround.Z) / 100.0);
	}
	// Open: the land is the first thing under the sky, flat enough to stand on, a hero's body has room on it, and
	// it is not the bed of a water.
	const UBSMoveSubsystem* Waters = UBSMoveSubsystem::Get(World);
	bOutOpen = Land == 0 && Hits[Land].ImpactNormal.Z > 0.85f && HasRoomAt(World, Ignore, OutGround, HalfHeight, Radius, Hits[Land].GetComponent())
		&& !(Waters && Waters->DepthAt(OutGround) > 20.f);
	return true;
}

bool UBSSaveSubsystem::FindOpenGroundNear(const UWorld* World, const AActor* Ignore, const FVector2D& At, float HalfHeight, float Radius, float MaxAway, FVector& OutGround, float& OutAway, bool& bOutOpen)
{
	static const float Rings[] = { 0.f, 300.f, 600.f, 900.f, 1200.f, 1800.f, 2400.f, 3600.f, 4800.f };
	bool bFound = false;
	bOutOpen = false;
	OutAway = 0.f;
	for (int32 Ring = 0; Ring < UE_ARRAY_COUNT(Rings) && Rings[Ring] <= MaxAway && !bOutOpen; ++Ring)
	{
		const int32 Steps = Ring == 0 ? 1 : 12;
		for (int32 Step = 0; Step < Steps && !bOutOpen; ++Step)
		{
			const float Angle = 2.f * UE_PI * static_cast<float>(Step) / static_cast<float>(Steps);
			FVector Candidate;
			bool bLand = false;
			bool bOpen = false;
			if (FindLandAt(World, Ignore, At + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Rings[Ring], HalfHeight, Radius, Candidate, bLand, bOpen) && (bOpen || !bFound))
			{
				OutGround = Candidate;
				OutAway = Rings[Ring];
				bOutOpen = bOpen;
				bFound = true;
			}
		}
	}
	return bFound;
}

// ---------------------------------------------------------------------------------------------- the file

bool UBSSaveSubsystem::IsRecordingSlot(const FString& Name) const
{
	if (!HasSlot() || Name.IsEmpty() || Name.Contains(TEXT("/")) || Name.Contains(TEXT("\\"))) return false;
	// An unattended run sees its own slot and explicitly related fixtures only.
	return IsTestSlot(Slot) ? (Name == Slot || Name.StartsWith(Slot + TEXT("_"))) : !IsTestSlot(Name);
}

void UBSSaveSubsystem::ListRecordingHeroes(TArray<TPair<FString, FBSSaveSummary>>& Out) const
{
	Out.Reset();
	ISaveGameSystem* System = SaveSystem();
	if (!HasSlot() || !System) return;
	TArray<FString> Names;
	System->GetSaveGameNames(Names, 0);
	Names.Remove(Slot);
	Names.Sort();
	Names.Insert(Slot, 0);
	for (const FString& Name : Names)
	{
		if (!IsRecordingSlot(Name)) continue;
		TSharedPtr<FJsonObject> Body;
		FBSSaveSummary Info;
		if (ReadFile(Body, Info, nullptr, &Name)) Out.Emplace(Name, MoveTemp(Info));
	}
}

bool UBSSaveSubsystem::RehearseHero(const FString& Name, TFunctionRef<bool()> BeginSwitch)
{
	if (bLoading || !IsRecordingSlot(Name)) return false;
	UWorld* World = nullptr;
	ACharacter* Hero = FindHero(World);
	TSharedPtr<FJsonObject> Body;
	FBSSaveSummary Info;
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	const TSharedPtr<FJsonObject>* Section = nullptr;
	const TSharedPtr<FJsonObject>* Data = nullptr;
	if (!Hero || !World || !ReadFile(Body, Info, nullptr, &Name)
		|| !Body->TryGetObjectField(TEXT("sections"), Sections) || !Sections
		|| !(*Sections)->TryGetObjectField(HeroSection.ToString(), Section) || !Section
		|| !(*Section)->TryGetObjectField(TEXT("data"), Data) || !Data) return false;
	// The roster can be stale. Do not stop combat, dismount or pause saving until this slot is usable.
	// Beginning a rehearsal saves the active hero. Keep that live state if this is the same slot.
	const bool bAlreadyHere = !bRehearsing && Name == Slot && IsInWorld();
	if (!BeginSwitch() || !bRehearsing) return false;
	if (bAlreadyHere) return true;
	Loaded = MoveTemp(Body);
	Apply(World, Hero);
	return true;
}

bool UBSSaveSubsystem::ReadFile(TSharedPtr<FJsonObject>& OutBody, FBSSaveSummary& OutSummary, TArray<uint8>* OutRaw, const FString* OtherSlot) const
{
	OutBody.Reset();
	OutSummary = FBSSaveSummary();
	const FString& Source = OtherSlot ? *OtherSlot : Slot;
	ISaveGameSystem* System = SaveSystem();
	if (!HasSlot() || !System || !System->DoesSaveGameExist(*Source, 0))
	{
		return false;
	}
	OutSummary.bExists = true;
	TArray<uint8> Bytes;
	if (!System->LoadGame(false, *Source, 0, Bytes) || Bytes.Num() < 16)
	{
		OutSummary.Problem = BSLOC("the file is empty or cannot be opened");
		return false;
	}
	if (OutRaw)
	{
		*OutRaw = Bytes;
	}
	// The head line: BSSAVE <format> <crc32 of the body, hex> <bytes of the body>
	const int32 LineEnd = Bytes.IndexOfByKey(static_cast<uint8>('\n'));
	if (LineEnd == INDEX_NONE || LineEnd > 80)
	{
		OutSummary.Problem = BSLOC("it is not a save of this game");
		return false;
	}
	const FString Head = FString(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), LineEnd)).TrimStartAndEnd();
	TArray<FString> Words;
	Head.ParseIntoArray(Words, TEXT(" "), true);
	if (Words.Num() != 4 || Words[0] != HeadWord || !Words[1].IsNumeric() || !Words[3].IsNumeric())
	{
		OutSummary.Problem = BSLOC("it is not a save of this game");
		return false;
	}
	if (FCString::Atoi(*Words[1]) > SaveFormat)
	{
		OutSummary.Problem = BSLOC("it was written by a newer version of the game");
		return false;
	}
	const int32 BodyBytes = Bytes.Num() - LineEnd - 1;
	const uint32 Crc = FCrc::MemCrc32(Bytes.GetData() + LineEnd + 1, BodyBytes);
	if (BodyBytes != FCString::Atoi(*Words[3]) || Crc != static_cast<uint32>(FCString::Strtoui64(*Words[2], nullptr, 16)))
	{
		OutSummary.Problem = BSLOC("the file is damaged");
		return false;
	}
	const FString BodyText(FUTF8ToTCHAR(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + LineEnd + 1), BodyBytes));
	TSharedPtr<FJsonObject> Body;
	const TSharedRef<TJsonReader<TCHAR>> Reader = TJsonReaderFactory<TCHAR>::Create(BodyText);
	const TSharedPtr<FJsonObject>* SummaryObject = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Body) || !Body.IsValid() || !Body->TryGetObjectField(TEXT("summary"), SummaryObject) || !SummaryObject)
	{
		OutSummary.Problem = BSLOC("the file is damaged");
		return false;
	}
	SummaryFromJson(**SummaryObject, OutSummary);
	Body->TryGetStringField(TEXT("saved_utc"), OutSummary.SavedUtc);
	if (OutSummary.Name.IsEmpty() || OutSummary.ClassId.IsNone() || OutSummary.RaceId.IsNone())
	{
		OutSummary.Problem = BSLOC("it names no hero");
		return false;
	}
	OutSummary.bReadable = true;
	OutBody = Body;
	return true;
}

const FBSSaveSummary& UBSSaveSubsystem::GetSummary()
{
	if (!bSummaryFresh)
	{
		TSharedPtr<FJsonObject> Body;
		ReadFile(Body, Summary);
		bSummaryFresh = true;
	}
	return Summary;
}

bool UBSSaveSubsystem::ReadSectionOfSlot(FName Name, TSharedPtr<FJsonObject>& OutData) const
{
	OutData.Reset();
	TSharedPtr<FJsonObject> Body;
	FBSSaveSummary Read;
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	const TSharedPtr<FJsonObject>* Section = nullptr;
	const TSharedPtr<FJsonObject>* Data = nullptr;
	if (!ReadFile(Body, Read) || !Body.IsValid() || !Body->TryGetObjectField(TEXT("sections"), Sections) || !Sections
		|| !(*Sections)->TryGetObjectField(Name.ToString(), Section) || !Section || !(*Section)->TryGetObjectField(TEXT("data"), Data) || !Data)
	{
		return false;
	}
	OutData = *Data;
	return OutData.IsValid();
}

bool UBSSaveSubsystem::FileHasSection(FName Name) const
{
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	return Loaded.IsValid() && Loaded->TryGetObjectField(TEXT("sections"), Sections) && Sections && (*Sections)->HasField(Name.ToString());
}

bool UBSSaveSubsystem::SaveNowAt(const FVector& Feet, const FString& Why)
{
	TestFeet = Feet;
	const bool bWritten = SaveNow(Why);
	TestFeet.Reset();
	return bWritten;
}

FString UBSSaveSubsystem::DescribeSections(const TSet<FString>& Skip) const
{
	TArray<FString> Parts;
	for (const FEntry& Entry : Entries)
	{
		if (!Entry.Owner.IsValid() || !Entry.Section || Skip.Contains(Entry.Section->GetSaveName().ToString()))
		{
			continue;
		}
		const TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
		Entry.Section->WriteSave(*Data);
		Parts.Add(Entry.Section->GetSaveName().ToString() + TEXT(": ") + Condensed(Data));
	}
	Parts.Sort();
	return FString::Join(Parts, TEXT("\n"));
}

bool UBSSaveSubsystem::SaveNow(const FString& Why)
{
	UWorld* World = nullptr;
	const ACharacter* Hero = FindHero(World);
	ISaveGameSystem* System = SaveSystem();
	if (bRehearsing || !HasSlot() || !Hero || !System || bLoading)
	{
		return false;
	}
	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	const TSharedRef<FJsonObject> Sections = MakeShared<FJsonObject>();
	FString Written;
	auto AddSection = [&Sections, &Written](FName Name, int32 Version, const TSharedRef<FJsonObject>& Data)
	{
		const TSharedRef<FJsonObject> Section = MakeShared<FJsonObject>();
		Section->SetNumberField(TEXT("version"), Version);
		Section->SetObjectField(TEXT("data"), Data);
		Sections->SetObjectField(Name.ToString(), Section);
		Written += FString::Printf(TEXT("%s%s v%d"), Written.IsEmpty() ? TEXT("") : TEXT(", "), *Name.ToString(), Version);
	};

	FBSSaveSummary NewSummary;
	const TSharedRef<FJsonObject> HeroData = MakeShared<FJsonObject>();
	WriteHero(Hero, *HeroData, NewSummary);
	AddSection(HeroSection, 1, HeroData);
	for (const FEntry& Entry : Entries)
	{
		if (Entry.Owner.IsValid() && Entry.Section)
		{
			const TSharedRef<FJsonObject> Data = MakeShared<FJsonObject>();
			Entry.Section->WriteSave(*Data);
			AddSection(Entry.Section->GetSaveName(), Entry.Section->GetSaveVersion(), Data);
		}
	}
	// A section the file had and nobody here wrote (its system is not in this level, or not in this build) is kept as it was.
	const TSharedPtr<FJsonObject>* OldSections = nullptr;
	if (Loaded.IsValid() && Loaded->TryGetObjectField(TEXT("sections"), OldSections) && OldSections)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Old : (*OldSections)->Values)
		{
			// A section whose system is gone for good is not carried on: the interface's stand-in bag of the first
			// saves ("ui_bag"; the bag is the inventory's since, in "combat").
			static const TSet<FString> Retired = { TEXT("ui_bag") };
			if (Retired.Contains(Old.Key))
			{
				continue;
			}
			if (!Sections->HasField(Old.Key) && Old.Value.IsValid())
			{
				Sections->SetField(Old.Key, Old.Value);
				Written += FString::Printf(TEXT(", %s (kept as it was)"), *Old.Key);
			}
		}
	}
	NewSummary.SavedUtc = FDateTime::UtcNow().ToIso8601();
	const TSharedRef<FJsonObject> SummaryObject = MakeShared<FJsonObject>();
	SummaryToJson(NewSummary, *SummaryObject);
	Body->SetStringField(TEXT("game"), TEXT("World of Oldcraft: The Broken Sky"));
	Body->SetStringField(TEXT("saved_utc"), NewSummary.SavedUtc);
	Body->SetStringField(TEXT("why"), Why);
	Body->SetObjectField(TEXT("summary"), SummaryObject);
	Body->SetObjectField(TEXT("sections"), Sections);

	FString BodyText;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&BodyText);
	FJsonSerializer::Serialize(Body, Writer);
	const FTCHARToUTF8 BodyUtf8(*BodyText);
	const uint32 Crc = FCrc::MemCrc32(BodyUtf8.Get(), BodyUtf8.Length());
	const FString Head = FString::Printf(TEXT("%s %d %08x %d\n"), HeadWord, SaveFormat, Crc, BodyUtf8.Length());
	const FTCHARToUTF8 HeadUtf8(*Head);
	TArray<uint8> Bytes;
	Bytes.Append(reinterpret_cast<const uint8*>(HeadUtf8.Get()), HeadUtf8.Length());
	Bytes.Append(reinterpret_cast<const uint8*>(BodyUtf8.Get()), BodyUtf8.Length());

	// A file nobody could read is put aside before it is written over.
	TSharedPtr<FJsonObject> OldBody;
	FBSSaveSummary OldSummary;
	TArray<uint8> OldRaw;
	if (!ReadFile(OldBody, OldSummary, &OldRaw) && OldSummary.bExists && OldRaw.Num() > 0)
	{
		System->SaveGame(false, *(Slot + TEXT("_unreadable")), 0, OldRaw);
		UE_LOG(LogBrokenSky, Display, TEXT("Save: the old file could not be read (%s); it is kept as %s_unreadable"), *OldSummary.Problem, *Slot);
	}
	if (!System->SaveGame(false, *Slot, 0, Bytes))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Save: the slot '%s' could not be written"), *Slot);
		return false;
	}
	Loaded = Body;
	Summary = NewSummary;
	bSummaryFresh = true;
	bApplied = true;
	bHeroThisRun = true;
	bRequested = false;
	LastWrite = Clock;
	UE_LOG(LogBrokenSky, Display, TEXT("Save: written to '%s' (%d bytes; %s): %s, level %d %s, at %s; sections %s"), *Slot, Bytes.Num(), *Why, *NewSummary.Name, NewSummary.Level,
		*NewSummary.ClassId.ToString(), NewSummary.Place.IsEmpty() ? TEXT("no named place") : *NewSummary.Place, *Written);
	return true;
}

bool UBSSaveSubsystem::Continue()
{
	TSharedPtr<FJsonObject> Body;
	FBSSaveSummary Read;
	if (!ReadFile(Body, Read))
	{
		Summary = Read;
		bSummaryFresh = true;
		return false;
	}
	bRehearsing = false;
	Loaded = Body;
	Summary = Read;
	bSummaryFresh = true;
	bHeroThisRun = true;
	UWorld* World = nullptr;
	ACharacter* Hero = FindHero(World);
	// His level is another one and it exists: go there first; the hero of that level gets the save.
	if (World && !Read.LevelName.IsEmpty() && Read.LevelName != LevelNameOf(World) && FPackageName::DoesPackageExist(Read.LevelName))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Save: %s was saved in %s: travelling there"), *Read.Name, *Read.LevelName);
		bPendingApply = true;
		UGameplayStatics::OpenLevel(World, FName(*Read.LevelName));
		return true;
	}
	if (!Hero)
	{
		bPendingApply = true;
		return true;
	}
	Apply(World, Hero);
	return true;
}

void UBSSaveSubsystem::Apply(UWorld* World, ACharacter* Hero)
{
	bPendingApply = false;
	if (!Loaded.IsValid() || !World || !Hero)
	{
		return;
	}
	bLoading = true;
	bVillagePending = false;
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	const TSharedPtr<FJsonObject>* HeroSectionObject = nullptr;
	const TSharedPtr<FJsonObject>* HeroData = nullptr;
	if (Loaded->TryGetObjectField(TEXT("sections"), Sections) && Sections && (*Sections)->TryGetObjectField(HeroSection.ToString(), HeroSectionObject) && HeroSectionObject
		&& (*HeroSectionObject)->TryGetObjectField(TEXT("data"), HeroData) && HeroData)
	{
		ReadHero(World, Hero, **HeroData);
	}
	else
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Save: the file has no hero section; the level's hero is kept"));
	}
	const TArray<FEntry> Ordered = Entries;
	for (const FEntry& Entry : Ordered)
	{
		ApplyOne(Entry);
	}
	if (bVillagePending)
	{
		// Saved where he could never leave: at the nearest village he has found (the section "return" is read now).
		bVillagePending = false;
		UBSReturnSubsystem* Return = UBSReturnSubsystem::Get(World);
		if (Return && Return->PutAtVillage(Hero, VillageFrom, VillageWhy))
		{
			LastGround = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			LastGroundYaw = Hero->GetActorRotation().Yaw;
			bHasLastGround = true;
		}
	}
	else if (bTrapWatch)
	{
		bTrapWatch = false;
		if (UBSReturnSubsystem* Return = UBSReturnSubsystem::Get(World))
		{
			Return->WatchLoadedInTrap(Hero, VillageWhy);
		}
	}
	bLoading = false;
	bApplied = true;
	bRequested = false;
	LastWrite = Clock;
	const FVector At = Hero->GetActorLocation();
	UE_LOG(LogBrokenSky, Display, TEXT("Save: continued from '%s': %s, level %d %s %s, at x=%.0f y=%.0f z=%.0f yaw=%.0f, %.0f s played"), *Slot, *Cast<IBSHeroPawn>(Hero)->GetIdentity().Name, Cast<IBSHeroPawn>(Hero)->GetIdentity().Level,
		*Cast<IBSHeroPawn>(Hero)->GetIdentity().RaceId.ToString(), *Cast<IBSHeroPawn>(Hero)->GetIdentity().ClassId.ToString(), At.X, At.Y, At.Z, Hero->GetActorRotation().Yaw, SecondsPlayed);
}

void UBSSaveSubsystem::ApplyOne(const FEntry& Entry)
{
	if (!Entry.Owner.IsValid() || !Entry.Section)
	{
		return;
	}
	const FString Name = Entry.Section->GetSaveName().ToString();
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	const TSharedPtr<FJsonObject>* Section = nullptr;
	const TSharedPtr<FJsonObject>* Data = nullptr;
	int32 Version = 0;
	const bool bFound = Loaded.IsValid() && Loaded->TryGetObjectField(TEXT("sections"), Sections) && Sections && (*Sections)->TryGetObjectField(Name, Section) && Section
		&& (*Section)->TryGetNumberField(TEXT("version"), Version) && (*Section)->TryGetObjectField(TEXT("data"), Data) && Data;
	if (bFound && Version <= Entry.Section->GetSaveVersion())
	{
		Entry.Section->ReadSave(**Data, Version);
		UE_LOG(LogBrokenSky, Display, TEXT("Save: section %s read (written as version %d, the game's is %d)"), *Name, Version, Entry.Section->GetSaveVersion());
	}
	else
	{
		Entry.Section->ResetSave();
		UE_LOG(LogBrokenSky, Display, TEXT("Save: section %s starts fresh (%s)"), *Name, bFound ? TEXT("the file's is from a newer game") : TEXT("the file has none"));
	}
}

void UBSSaveSubsystem::BeginNewHero()
{
	bRehearsing = false;
	bLoading = true;
	const TArray<FEntry> Ordered = Entries;
	for (const FEntry& Entry : Ordered)
	{
		if (Entry.Owner.IsValid() && Entry.Section)
		{
			Entry.Section->ResetSave();
		}
	}
	bLoading = false;
	// Nothing of the hero before is carried into the next file.
	Loaded = MakeShared<FJsonObject>();
	bApplied = true;
	bHeroThisRun = true;
	bPendingApply = false;
	SecondsPlayed = 0.0;
	bRequested = false;
	UE_LOG(LogBrokenSky, Display, TEXT("Save: a new hero: %d sections start fresh"), Ordered.Num());
}

// ---------------------------------------------------------------------------------------------- the dummy section, and tests

void UBSSaveSubsystem::WriteSave(FJsonObject& Out) const
{
	for (const TPair<FString, FString>& Note : Notes)
	{
		Out.SetStringField(Note.Key, Note.Value);
	}
}

void UBSSaveSubsystem::ReadSave(const FJsonObject& In, int32 SavedVersion)
{
	Notes.Reset();
	for (const TPair<FString, TSharedPtr<FJsonValue>> Field : In.Values)
	{
		FString Text;
		if (Field.Value.IsValid() && Field.Value->TryGetString(Text))
		{
			Notes.Add(Field.Key, Text);
		}
	}
}

void UBSSaveSubsystem::Dump()
{
	if (!HasSlot())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSaveDump: no slot (an unattended run saves nothing unless -BSSaveSlot=Test_x names one)"));
		return;
	}
	TSharedPtr<FJsonObject> Body;
	FBSSaveSummary Read;
	if (!ReadFile(Body, Read))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSaveDump: slot '%s': %s"), *Slot, Read.bExists ? *FString::Printf(TEXT("a file that cannot be read: %s"), *Read.Problem) : TEXT("no file"));
		return;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSSaveDump: slot '%s': %s, %s %s, %s, level %d, at '%s' in %s, %.0f s played, written %s"), *Slot, *Read.Name, *Read.RaceId.ToString(),
		Read.bFemale ? TEXT("woman") : TEXT("man"), *Read.ClassId.ToString(), Read.Level, *Read.Place, *Read.LevelName, Read.SecondsPlayed, *Read.SavedUtc);
	const TSharedPtr<FJsonObject>* Sections = nullptr;
	if (Body->TryGetObjectField(TEXT("sections"), Sections) && Sections)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Each : (*Sections)->Values)
		{
			const TSharedPtr<FJsonObject>* Section = nullptr;
			const TSharedPtr<FJsonObject>* Data = nullptr;
			int32 Version = 0;
			if (Each.Value.IsValid() && Each.Value->TryGetObject(Section) && Section)
			{
				(*Section)->TryGetNumberField(TEXT("version"), Version);
				(*Section)->TryGetObjectField(TEXT("data"), Data);
				UE_LOG(LogBrokenSky, Display, TEXT("BSSaveDump: section %s v%d: %s"), *Each.Key, Version, Data ? *Condensed(*Data).Left(700) : TEXT("no data"));
			}
		}
	}
}

bool UBSSaveSubsystem::Wipe()
{
	ISaveGameSystem* System = SaveSystem();
	if (!System || !IsTestSlot(Slot))
	{
		return false;
	}
	for (const FString& Name : { Slot, Slot + TEXT("_unreadable") })
	{
		if (System->DoesSaveGameExist(*Name, 0))
		{
			System->DeleteGame(false, *Name, 0);
		}
	}
	Loaded.Reset();
	bApplied = false;
	bSummaryFresh = false;
	return true;
}

bool UBSSaveSubsystem::Damage()
{
	ISaveGameSystem* System = SaveSystem();
	if (!System || !IsTestSlot(Slot))
	{
		return false;
	}
	const FTCHARToUTF8 Rubbish(TEXT("BSSAVE 1 00000000 31\n{ \"summary\": { \"name\": \"Nobody"));
	TArray<uint8> Bytes;
	Bytes.Append(reinterpret_cast<const uint8*>(Rubbish.Get()), Rubbish.Length());
	System->SaveGame(false, *Slot, 0, Bytes);
	bSummaryFresh = false;
	return true;
}
