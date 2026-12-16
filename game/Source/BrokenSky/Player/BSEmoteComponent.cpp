#include "BSEmoteComponent.h"
#include "BSActionAnimator.h"
#include "BSCombatComponent.h"
#include "BSCombatSubsystem.h"
#include "BSEmoteSettings.h"
#include "BSGlideComponent.h"
#include "BSHandWork.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetCheater.h"
#include "BSQuestSubsystem.h"
#include "BSSwimComponent.h"
#include "BrokenSky.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "BSKeyMap.h"

namespace
{
	/** A clip of hero_clips.json: how long it is, and whether it loops. */
	struct FBSEmoteClipFacts
	{
		float Seconds = 0.f;
		bool bLoop = false;
	};

	TSharedPtr<FJsonObject> ReadEmoteData(const TCHAR* Name)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data"), Name);
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Emotes: no %s"), *Path);
			return nullptr;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Emotes: %s is not JSON the game can read"), *Path);
			return nullptr;
		}
		return Root;
	}

	/** The hero's clips, read once (FName: capitals do not count). */
	const TMap<FName, FBSEmoteClipFacts>& EmoteClips()
	{
		static TMap<FName, FBSEmoteClipFacts> Clips;
		static bool bRead = false;
		if (bRead)
		{
			return Clips;
		}
		bRead = true;
		if (const TSharedPtr<FJsonObject> Root = ReadEmoteData(TEXT("hero_clips.json")))
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Root->TryGetArrayField(TEXT("clips"), List) && List)
			{
				for (const TSharedPtr<FJsonValue>& Value : *List)
				{
					const TSharedPtr<FJsonObject>* Object = nullptr;
					FString Name;
					if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !(*Object)->TryGetStringField(TEXT("name"), Name))
					{
						continue;
					}
					FBSEmoteClipFacts Clip;
					double Seconds = 0.0;
					(*Object)->TryGetNumberField(TEXT("seconds"), Seconds);
					Clip.Seconds = static_cast<float>(Seconds);
					(*Object)->TryGetBoolField(TEXT("loop"), Clip.bLoop);
					Clips.Add(FName(*Name), Clip);
				}
			}
		}
		return Clips;
	}

	/** lines.json's emotes, each with its clip from hero_clips.json (the clip has the emote's name: wave plays Wave). */
	void ReadEmoteSpecs(TMap<FName, FBSEmoteSpec>& Out)
	{
		const TMap<FName, FBSEmoteClipFacts>& Clips = EmoteClips();
		const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
		const TSharedPtr<FJsonObject> Lines = ReadEmoteData(TEXT("lines.json"));
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (!Lines.IsValid() || !Lines->TryGetArrayField(TEXT("emotes"), List) || !List)
		{
			UE_LOG(LogBrokenSky, Warning, TEXT("Emotes: lines.json has no emotes"));
			return;
		}
		TArray<FString> Left;
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			FString Command;
			if (!Value.IsValid() || !Value->TryGetObject(Object) || !Object || !(*Object)->TryGetStringField(TEXT("command"), Command))
			{
				continue;
			}
			Command = Command.ToLower();
			Command.RemoveFromStart(TEXT("/"));
			if (Command.IsEmpty())
			{
				continue;
			}
			FBSEmoteSpec Spec;
			Spec.Id = FName(*Command);
			Spec.bSit = Spec.Id == Settings->SitEmote;
			Spec.Clip = Spec.bSit ? Settings->SitLoopClip : Spec.Id;
			const FBSEmoteClipFacts* Clip = Clips.Find(Spec.Clip);
			const bool bSitWhole = !Spec.bSit || (Clips.Contains(Settings->SitDownClip) && Clips.Contains(Settings->SitUpClip));
			if (!Clip || !bSitWhole)
			{
				Left.Add(Command);
				continue;
			}
			Spec.Seconds = Clip->Seconds;
			Spec.bLoop = Clip->bLoop;
			if (!Spec.bLoop && !Spec.bSit && Spec.Seconds <= 0.f)
			{
				// A once-only emote is ended by the server after its clip's seconds: without them it would end at once.
				Left.Add(Command + TEXT(" (its clip has no seconds)"));
				continue;
			}
			Out.Add(Spec.Id, Spec);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("Emotes: %d of lines.json's emotes have their clips%s%s"), Out.Num(),
			Left.Num() > 0 ? TEXT("; left out, no clip in hero_clips.json or no length for it: ") : TEXT(""), *FString::Join(Left, TEXT(", ")));
	}

	const TMap<FName, FBSEmoteSpec>& EmoteSpecs()
	{
		static TMap<FName, FBSEmoteSpec> Table;
		static bool bRead = false;
		if (!bRead)
		{
			bRead = true;
			ReadEmoteSpecs(Table);
		}
		return Table;
	}

	FString NameOrNone(FName Name)
	{
		return Name.IsNone() ? FString(TEXT("none")) : Name.ToString();
	}
}

UBSEmoteComponent::UBSEmoteComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;   // only while an emote is wanted or shown
	PrimaryComponentTick.TickGroup = TG_PostPhysics;      // after the move: this frame's speed is read
	SetIsReplicatedByDefault(true);
}

void UBSEmoteComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// To every machine, the owner's too: the owner shows the emote when the server's word arrives.
	DOREPLIFETIME(UBSEmoteComponent, State);
}

void UBSEmoteComponent::BeginPlay()
{
	Super::BeginPlay();
	if (const ACharacter* Hero = GetHero())
	{
		Mount = Hero->FindComponentByClass<UBSMountComponent>();
		Glide = Hero->FindComponentByClass<UBSGlideComponent>();
		Swim = Hero->FindComponentByClass<UBSSwimComponent>();
	}
	// A blow ends an emote, on the machine that runs the fight (the server online; the game itself in single player).
	if (UBSCombatComponent* Unit = GetCombat())
	{
		Unit->OnDamageTaken.AddDynamic(this, &UBSEmoteComponent::OnDamageTaken);
		HeardCombat = Unit;
	}
	// A hero that comes with an emote already set (one who joins while another dances) shows it.
	if (!State.Id.IsNone())
	{
		CameWithSerial = State.Serial;
		WakeTick();
	}
}

void UBSEmoteComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UBSCombatComponent* Unit = HeardCombat.Get())
	{
		Unit->OnDamageTaken.RemoveDynamic(this, &UBSEmoteComponent::OnDamageTaken);
	}
	HeardCombat.Reset();
	SetSitLock(false);
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------------------------- the data

const FBSEmoteSpec* UBSEmoteComponent::FindSpec(FName Id)
{
	return Id.IsNone() ? nullptr : EmoteSpecs().Find(Id);
}

void UBSEmoteComponent::GetKnownEmotes(TArray<FName>& Out)
{
	EmoteSpecs().GetKeys(Out);
}

float UBSEmoteComponent::GetClipSeconds(FName Clip)
{
	const FBSEmoteClipFacts* Facts = EmoteClips().Find(Clip);
	return Facts ? Facts->Seconds : 0.f;
}

// ---------------------------------------------------------------------------------------------- asking

EBSEmoteRefusal UBSEmoteComponent::RequestEmote(FName Id)
{
	if (Id.IsNone())
	{
		RequestStop();
		return EBSEmoteRefusal::None;
	}
	if (UBSHandWorkSubsystem* Hands = IsPlayersHero() ? UBSHandWorkSubsystem::Get(this) : nullptr)
	{
		Hands->Cancel(EBSHandEnd::Again);   // (what his hands are at never refuses him an emote)
	}
	const EBSEmoteRefusal Why = CheckCanBegin(Id);
	if (Why != EBSEmoteRefusal::None)
	{
		Refuse(Why);
		return Why;
	}
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		// Online: the server decides; the emote shows here when its word comes back.
		ServerEmote(Id, ++RequestSerial, false);
		bStartAsked = true;
		WakeTick();
		return EBSEmoteRefusal::None;
	}
	// Single player (or the server's own hero): taken and shown at once.
	SetState(Id, TEXT("its player asked"));
	FollowState();
	return EBSEmoteRefusal::None;
}

void UBSEmoteComponent::RequestStop()
{
	EndShown(true, TEXT("its player ended it"));
	// A start asked of the server and not yet answered is ended too: otherwise it would begin after this.
	if (State.Id.IsNone() && !bStartAsked)
	{
		return;
	}
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		ServerEmote(FName(), ++RequestSerial, true);
		bStartAsked = false;
	}
	else
	{
		SetState(NAME_None, TEXT("its player ended it"), true);
	}
}

void UBSEmoteComponent::AskServerUnchecked(FName Id)
{
	if (FBSNet::IsJoinedClient(GetWorld()))
	{
		ServerEmote(Id, ++RequestSerial, false);
		bStartAsked = !Id.IsNone();
		WakeTick();
		return;
	}
	// No server to ask: its own check, here.
	ServerEmote_Implementation(Id, ++RequestSerial, false);
	FollowState();
}

EBSEmoteRefusal UBSEmoteComponent::CheckCanBegin(FName Id) const
{
	const ACharacter* Hero = GetHero();
	if (!Hero || !FindSpec(Id))
	{
		return EBSEmoteRefusal::Unknown;
	}
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	if (IsPlayersHero())
	{
		const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
		if (Quests && !Quests->GetPlayerSeat().IsNone())
		{
			return EBSEmoteRefusal::Seated;
		}
	}
	if (Body && Body->IsSeatLocked() && !bSitLock)
	{
		return EBSEmoteRefusal::Seated;
	}
	const UBSMountComponent* M = Mount.Get();
	if (M && M->GetState() != EBSMountState::OnFoot)
	{
		return EBSEmoteRefusal::Riding;
	}
	if (const UBSGlideComponent* G = Glide.Get(); G && G->IsGliding())
	{
		return EBSEmoteRefusal::Gliding;
	}
	if (const UBSSwimComponent* S = Swim.Get(); S && S->IsSwimming())
	{
		return EBSEmoteRefusal::Swimming;
	}
	if (const UBSCombatComponent* Unit = GetCombat())
	{
		if (Unit->IsDead())
		{
			return EBSEmoteRefusal::Dead;
		}
		if (Unit->IsCasting())
		{
			return EBSEmoteRefusal::Casting;
		}
	}
	if (const UCharacterMovementComponent* Move = Hero->GetCharacterMovement(); Move && Move->IsFalling())
	{
		return EBSEmoteRefusal::InAir;
	}
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	const float Limit = ControlsHero() ? Settings->MoveStopSpeed : Settings->ServerMoveStopSpeed;
	// (A wish to move is a player's, read each frame from his keys. An AI player's is the last push his controller gave him
	// and is never taken back, so it would refuse everyone who ever walked: his speed alone says whether he goes.)
	if (Hero->GetVelocity().SizeSquared2D() > FMath::Square(Limit) || (IsPlayersHero() && Body && Body->GetMoveIntent().SizeSquared() > FMath::Square(Settings->MoveIntentLeast)))
	{
		return EBSEmoteRefusal::Moving;
	}
	return EBSEmoteRefusal::None;
}

const TCHAR* UBSEmoteComponent::WhyNotServers() const
{
	const ACharacter* Hero = GetHero();
	const APlayerState* Who = Hero ? Hero->GetPlayerState() : nullptr;
	if (!FBSNet::IsDedicatedServer(GetWorld()))
	{
		return TEXT("this is not a dedicated server");
	}
	if (!Hero || Hero->IsPlayerControlled())
	{
		return TEXT("a player has this hero");
	}
	// (A player who has just gone, or is not here yet, has a hero without a controller too: only a bot's own is the server's.)
	return (Who && Who->IsABot()) ? nullptr : TEXT("he is not an AI player");
}

EBSEmoteRefusal UBSEmoteComponent::BeginByServer(FName Id)
{
	if (const TCHAR* Not = WhyNotServers())
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Emote: the server's own word (%s) is not for %s: %s"), *Id.ToString(), *IBSHeroPawn::NameOf(GetHero()), Not);
		return EBSEmoteRefusal::NotServers;
	}
	const EBSEmoteRefusal Why = CheckCanBegin(Id);
	if (Why == EBSEmoteRefusal::None)
	{
		SetState(Id, TEXT("the server's own word"));
	}
	return Why;
}

bool UBSEmoteComponent::EndByServer(const TCHAR* Why, bool bRise)
{
	if (State.Id.IsNone() || WhyNotServers())
	{
		return false;
	}
	SetState(NAME_None, Why, bRise);
	return true;
}

void UBSEmoteComponent::SetClipFor(FName Id, FName Clip)
{
	if (ClipsFor.FindRef(Id) == Clip)
	{
		return;
	}
	if (Clip.IsNone())
	{
		ClipsFor.Remove(Id);
	}
	else
	{
		ClipsFor.Add(Id, Clip);
	}
	if (Phase == EPhase::Loop && ShownId == Id)
	{
		ShowNow(Id, false);
	}
}

void UBSEmoteComponent::ServerEmote_Implementation(const FBSNetName& InId, uint8 Serial, bool bRise)
{
	const FBSNetAudit::FScope Audit(GetOwner(), TEXT("call.emote"));
	const FName Id = InId.Value;   // (one the server does not know arrives as none: it ends what he does, no more)
	if (Id.IsNone())
	{
		if (!State.Id.IsNone())
		{
			SetState(NAME_None, TEXT("its player ended it"), bRise);
		}
		FBSNetRequests::NoteDone();
		return;
	}
	// (Beginnings only are held to the limit of a player's calls: an end always arrives.)
	if (!FBSNetRequests::TakeCall(GetOwner(), TEXT("call.emote")))
	{
		ClientEmoteRefused(static_cast<uint8>(EBSEmoteRefusal::Moving), Serial);
		return;
	}
	const EBSEmoteRefusal Why = CheckCanBegin(Id);
	if (Why != EBSEmoteRefusal::None)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("Emote: the server refuses %s's %s (request %d): %s"), *IBSHeroPawn::NameOf(GetHero()), *Id.ToString(), Serial, RefusalName(Why));
		FBSNetRequests::Refuse(GetOwner(), TEXT("call.emote"), RefusalName(Why), true);
		ClientEmoteRefused(static_cast<uint8>(Why), Serial);
		return;
	}
	SetState(Id, TEXT("its player asked"));
	FBSNetRequests::NoteDone();
}

void UBSEmoteComponent::ClientEmoteRefused_Implementation(uint8 Reason, uint8 Serial)
{
	const uint8 Last = static_cast<uint8>(EBSEmoteRefusal::InAir);
	bStartAsked = false;
	Refuse(static_cast<EBSEmoteRefusal>(FMath::Min(Reason, Last)));
}

void UBSEmoteComponent::Refuse(EBSEmoteRefusal Reason)
{
	LastRefusal = Reason;
	++RefusalCount;
	UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s cannot: %s (refusal %d)"), *IBSHeroPawn::NameOf(GetHero()), RefusalName(Reason), RefusalCount);
}

void UBSEmoteComponent::OnRep_State()
{
	// The server's word on a start has come (an emote it took; its end, if it is already over, comes the same way).
	if (!State.Id.IsNone())
	{
		bStartAsked = false;
	}
	WakeTick();
}

void UBSEmoteComponent::OnDamageTaken(UBSCombatComponent* Source, UBSCombatComponent* Target, float Amount, FName SkillId, bool bKilled)
{
	if (Amount > 0.f && (!State.Id.IsNone() || Phase != EPhase::None))
	{
		bStruck = true;
		WakeTick();
	}
}

void UBSEmoteComponent::SetState(FName Id, const TCHAR* Why, bool bRise)
{
	const UWorld* World = GetWorld();
	MovedOutOf = NAME_None;
	State.Id = Id;
	State.bRise = Id.IsNone() && bRise;
	++State.Serial;
	OnceEndsAt = 0.0;
	if (!Id.IsNone())
	{
		bStruck = false;   // a blow before it began does not end it
	}
	const FBSEmoteSpec* Spec = FindSpec(Id);
	if (Spec && !Spec->bLoop && !Spec->bSit && World)
	{
		OnceEndsAt = World->GetTimeSeconds() + Spec->Seconds + UBSEmoteSettings::Get()->OnceSlackSeconds;
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s %s (%s; state %d)"), *IBSHeroPawn::NameOf(GetHero()), Id.IsNone() ? TEXT("ends") : *FString::Printf(TEXT("begins %s"), *Id.ToString()), Why, State.Serial);
	WakeTick();
}

// ---------------------------------------------------------------------------------------------- the tick

void UBSEmoteComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ACharacter* Hero = GetHero();
	const UWorld* World = GetWorld();
	if (!Hero || !World || !Hero->HasActorBegunPlay())
	{
		return;
	}
	const double Now = World->GetTimeSeconds();
	const bool bJoined = FBSNet::IsJoinedClient(World);

	// The machine that moves him ends the emote at once when he moves; online it tells the server.
	if (ControlsHero())
	{
		bool bRise = false;
		if (const TCHAR* Why = LocalEndReason(bRise))
		{
			EndShown(bRise, Why);
			if (!State.Id.IsNone())
			{
				if (bJoined)
				{
					ServerEmote(FName(), ++RequestSerial, bRise);
				}
				else
				{
					SetState(NAME_None, Why, bRise);
				}
			}
		}
	}

	// The rules' own end, on the authority (the server, or single player), for every hero whoever moves him (a player
	// here or on a client, an AI player on a dedicated server) and whether or not this machine draws the emote: a
	// once-only emote by its clip's length; death, a mount, the wing, the water, a skill, a blow, a jump or a move.
	if (!bJoined && !State.Id.IsNone())
	{
		if (OnceEndsAt > 0.0 && Now >= OnceEndsAt)
		{
			SetState(NAME_None, TEXT("its clip is over"));
		}
		else
		{
			bool bRise = false;
			if (const TCHAR* Why = ServerEndReason(bRise))
			{
				const FName Was = State.Id;
				SetState(NAME_None, Why, bRise);
				MovedOutOf = bRise ? Was : FName();   // (there bRise is set by his move alone)
			}
		}
	}

	FollowState();
	TickShown();
	ShowAgain();

	// Asleep while there is nothing to do.
	if (State.Id.IsNone() && Phase == EPhase::None && ShownSerial == State.Serial && !bSitLock && !bStartAsked)
	{
		SetComponentTickEnabled(false);
	}
}

const TCHAR* UBSEmoteComponent::LocalEndReason(bool& bRise) const
{
	bRise = false;
	const ACharacter* Hero = GetHero();
	if (!Hero || Phase == EPhase::None || Phase == EPhase::SitUp)
	{
		return nullptr;
	}
	if (IsPlayersHero())
	{
		const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
		if (Quests && !Quests->GetPlayerSeat().IsNone())
		{
			return TEXT("a seat");
		}
	}
	if (const UBSMountComponent* M = Mount.Get(); M && M->GetState() != EBSMountState::OnFoot)
	{
		return TEXT("a mount");
	}
	if (const UBSGlideComponent* G = Glide.Get(); G && G->IsGliding())
	{
		return TEXT("the wing");
	}
	if (const UBSSwimComponent* S = Swim.Get(); S && S->IsSwimming())
	{
		return TEXT("the water");
	}
	if (const UBSCombatComponent* Unit = GetCombat())
	{
		if (Unit->IsDead())
		{
			return TEXT("death");
		}
		if (Unit->IsCasting())
		{
			return TEXT("a skill");
		}
		if (bStruck)
		{
			return TEXT("a blow");
		}
	}
	if (const UCharacterMovementComponent* Move = Hero->GetCharacterMovement(); Move && Move->IsFalling())
	{
		return TEXT("a jump or a fall");
	}
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	bool bWish = Body && Body->GetMoveIntent().SizeSquared() > FMath::Square(UBSEmoteSettings::Get()->MoveIntentLeast);
	if (!bWish && (Phase == EPhase::SitDown || Phase == EPhase::Sit))
	{
		// Held in place, he turns with no move to show for it: a turn key or a jump stands him up, as on a quest's seat
		// (the player's own keys, UBSKeyMap).
		if (const APlayerController* Controller = Cast<APlayerController>(Hero->GetController()))
		{
			bWish = UBSKeyMap::IsKeyDown(Controller, EBSKey::TurnLeft) || UBSKeyMap::IsKeyDown(Controller, EBSKey::TurnRight)
				|| UBSKeyMap::IsKeyDown(Controller, EBSKey::Jump);
		}
	}
	if (bWish)
	{
		bRise = true;
		return TEXT("a move");
	}
	if (Hero->GetVelocity().SizeSquared2D() > FMath::Square(UBSEmoteSettings::Get()->MoveStopSpeed))
	{
		return TEXT("he moves");
	}
	return nullptr;
}

const TCHAR* UBSEmoteComponent::ServerEndReason(bool& bRise) const
{
	bRise = false;
	const ACharacter* Hero = GetHero();
	if (!Hero)
	{
		return TEXT("no hero");
	}
	if (const UBSMountComponent* M = Mount.Get(); M && M->GetState() != EBSMountState::OnFoot)
	{
		return TEXT("a mount");
	}
	if (const UBSGlideComponent* G = Glide.Get(); G && G->IsGliding())
	{
		return TEXT("the wing");
	}
	if (const UBSSwimComponent* S = Swim.Get(); S && S->IsSwimming())
	{
		return TEXT("the water");
	}
	if (const UBSCombatComponent* Unit = GetCombat())
	{
		if (Unit->IsDead())
		{
			return TEXT("death");
		}
		if (Unit->IsCasting())
		{
			return TEXT("a skill");
		}
	}
	if (bStruck)
	{
		return TEXT("a blow");
	}
	if (const UCharacterMovementComponent* Move = Hero->GetCharacterMovement(); Move && Move->IsFalling())
	{
		return TEXT("a jump or a fall");
	}
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	// The hero this machine moves is held to its own, finer speed (its LocalEndReason ends it first in practice).
	const float Limit = ControlsHero() ? Settings->MoveStopSpeed : Settings->ServerMoveStopSpeed;
	if (Hero->GetVelocity().SizeSquared2D() > FMath::Square(Limit))
	{
		bRise = true;   // he goes: a sitting hero is seen getting up
		return TEXT("the server saw him move");
	}
	return nullptr;
}

// ---------------------------------------------------------------------------------------------- what is shown

void UBSEmoteComponent::FollowState()
{
	if (ShownSerial == State.Serial)
	{
		return;
	}
	ShowAgainAt = 0.0;
	ShownAgain = 0;
	if (!ShowsHere())
	{
		ShownSerial = State.Serial;
		return;
	}
	if (State.Id.IsNone())
	{
		// Ended by the server: a sitting hero gets up when the end was a wish to move or his own; death, a mount and
		// the rest end it without getting up, so their own clip is not covered.
		ShownSerial = State.Serial;
		EndShown(State.bRise, TEXT("the server's word"));
		return;
	}
	if (!GetAnimator())
	{
		// His body is not ready to play yet (a hero just come into view): tried again next tick; the number is not
		// marked shown until the clip has had its chance.
		WakeTick();
		return;
	}
	ShownSerial = State.Serial;
	ShowNow(State.Id, State.Serial == CameWithSerial);
}

void UBSEmoteComponent::ShowNow(FName Id, bool bAgain)
{
	BeginShown(Id, bAgain);
	if (Phase == EPhase::None && WatchesLoop())
	{
		ShowAgainAt = GetWorld()->GetTimeSeconds() + ShowAgainWait();   // his body could not play it: tried again, later
		WakeTick();
	}
}

bool UBSEmoteComponent::WatchesLoop() const
{
	const FBSEmoteSpec* Spec = FindSpec(State.Id);
	return Spec && (Spec->bLoop || Spec->bSit) && ShownSerial == State.Serial && FBSNet::IsJoinedClient(GetWorld()) && !ControlsHero();
}

double UBSEmoteComponent::ShowAgainWait() const
{
	return FMath::Min(UBSEmoteSettings::Get()->ShowAgainSeconds * FMath::Pow(2.0, FMath::Min(ShownAgain, 6)), 8.0);
}

void UBSEmoteComponent::ShowAgain()
{
	const UWorld* World = GetWorld();
	if (ShowAgainAt <= 0.0 || !World || World->GetTimeSeconds() < ShowAgainAt || Phase != EPhase::None || !GetAnimator())
	{
		return;
	}
	ShowAgainAt = 0.0;
	if (!WatchesLoop())
	{
		return;   // the server has ended it since, or this machine has the hero now
	}
	++ShownAgain;
	ShowNow(State.Id, true);
}

void UBSEmoteComponent::BeginShown(FName Id, bool bAgain)
{
	const ACharacter* Hero = GetHero();
	const UWorld* World = GetWorld();
	const FBSEmoteSpec* Spec = FindSpec(Id);
	IBSActionAnimator* Anim = GetAnimator();
	if (Phase != EPhase::None)
	{
		EndShown(false, TEXT("another emote"));
	}
	if (!Hero || !World || !Spec || !Anim)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("Emote: %s cannot show %s (%s)"), *IBSHeroPawn::NameOf(Hero), *Id.ToString(), !Spec ? TEXT("no such emote") : TEXT("no body to play it"));
		return;
	}
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	const UBSCombatComponent* Unit = GetCombat();
	if (!HeardCombat.IsValid() && Unit)
	{
		// The combat part came after BeginPlay (a hero whose fight is set up later): listen to it now.
		const_cast<UBSCombatComponent*>(Unit)->OnDamageTaken.AddUniqueDynamic(this, &UBSEmoteComponent::OnDamageTaken);
		HeardCombat = const_cast<UBSCombatComponent*>(Unit);
	}
	if (FBSNet::IsJoinedClient(World))
	{
		bStruck = false;   // on the authority SetState clears it when the emote begins
	}
	float Seconds = 0.f;
	ShownOn = Hero->GetMesh()->GetAnimInstance();
	ShownMesh = Hero->GetMesh()->GetSkeletalMeshAsset();
	if (Spec->bSit)
	{
		SetSitLock(true);
		Seconds = bAgain ? 0.f : Anim->PlayAction(Settings->SitDownClip, 1.f, Settings->BlendInSeconds, Settings->SitJoinSeconds, 1);
		Phase = EPhase::SitDown;
		PhaseClip = Settings->SitDownClip;
		if (Seconds <= 0.f)
		{
			// (No blend for a copy of one who has sat since before this machine saw him: he is seen sitting from his first frame.)
			Seconds = Anim->PlayAction(Settings->SitLoopClip, 1.f, (bAgain && FBSNet::IsJoinedClient(World)) ? 0.f : Settings->BlendInSeconds, Settings->BlendOutSeconds, 0);
			Phase = EPhase::Sit;
			PhaseClip = Settings->SitLoopClip;
		}
	}
	else
	{
		// A looping clip (Dance) plays until it is ended (Loops 0); the rest once.
		// His own clip for it first, where this machine has one for him (SetClipFor).
		const FName Own = ClipsFor.FindRef(Id);
		PhaseClip = Own.IsNone() ? Spec->Clip : Own;
		Seconds = Anim->PlayAction(PhaseClip, 1.f, Settings->BlendInSeconds, Settings->BlendOutSeconds, Spec->bLoop ? 0 : 1);
		if (Seconds <= 0.f && PhaseClip != Spec->Clip)
		{
			PhaseClip = Spec->Clip;
			Seconds = Anim->PlayAction(PhaseClip, 1.f, Settings->BlendInSeconds, Settings->BlendOutSeconds, Spec->bLoop ? 0 : 1);
		}
		Phase = Spec->bLoop ? EPhase::Loop : EPhase::Once;
	}
	if (Seconds <= 0.f)
	{
		// (Said at the first tries only: one who is shown again may be asked for every 8 s.)
		UE_CLOG(ShownAgain < 4, LogBrokenSky, Warning, TEXT("Emote: %s's body has no clip %s for %s"), *IBSHeroPawn::NameOf(Hero), *PhaseClip.ToString(), *Id.ToString());
		Phase = EPhase::None;
		PhaseClip = NAME_None;
		SetSitLock(false);
		return;
	}
	ShownId = Id;
	PhaseStarted = World->GetTimeSeconds();
	PhaseClipSeconds = Seconds;
	PhaseEnds = PhaseStarted + Seconds;
	UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s shows %s (clip %s, %.2f s a round, %s)"), *IBSHeroPawn::NameOf(Hero), *Id.ToString(), *PhaseClip.ToString(), Seconds, GetPhaseName());
}

void UBSEmoteComponent::EndShown(bool bRise, const TCHAR* Why)
{
	if (Phase == EPhase::None)
	{
		return;
	}
	if (bRise && Phase == EPhase::SitUp)
	{
		return;   // already getting up
	}
	const UWorld* World = GetWorld();
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	IBSActionAnimator* Anim = GetAnimator();
	// Only while the sit still owns the body: a clip that took it (a mount's, a death's) is not covered by SitUp.
	if (bRise && Anim && World && (Phase == EPhase::SitDown || Phase == EPhase::Sit) && !PhaseClip.IsNone() && Anim->IsActionPlaying(PhaseClip))
	{
		const float Seconds = Anim->PlayAction(Settings->SitUpClip, 1.f, Settings->SitJoinSeconds, Settings->BlendOutSeconds, 1);
		if (Seconds > 0.f)
		{
			Phase = EPhase::SitUp;
			PhaseClip = Settings->SitUpClip;
			PhaseStarted = World->GetTimeSeconds();
			PhaseClipSeconds = Seconds;
			PhaseEnds = PhaseStarted + Seconds;
			UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s gets up (%s)"), *IBSHeroPawn::NameOf(GetHero()), Why);
			return;
		}
	}
	// Only our own clip is stopped: StopAction ends whatever the whole body's slot plays (a jump's, a mount's).
	if (Anim && !PhaseClip.IsNone() && Anim->IsActionPlaying(PhaseClip))
	{
		Anim->StopAction(Settings->BlendOutSeconds);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s's %s ends (%s)"), *IBSHeroPawn::NameOf(GetHero()), *NameOrNone(ShownId), Why);
	Phase = EPhase::None;
	PhaseClip = NAME_None;
	ShownId = NAME_None;
	SetSitLock(false);
}

void UBSEmoteComponent::StopUnseenClip(IBSActionAnimator* Anim) const
{
	// The crowd's bodies are posed only while they are drawn (ABSAIPlayerController::PrepareBody), so a clip played once on
	// one that nobody looks at stands still: its seconds are over, and it would show its rest when somebody looks again.
	if (FBSNet::IsJoinedClient(GetWorld()) && !ControlsHero() && Anim && Anim->IsActionPlaying(PhaseClip) && !GetHero()->GetMesh()->WasRecentlyRendered(0.2f))
	{
		Anim->StopAction(0.f);
	}
}

void UBSEmoteComponent::TickShown()
{
	if (Phase == EPhase::None)
	{
		return;
	}
	const UWorld* World = GetWorld();
	IBSActionAnimator* Anim = GetAnimator();
	// A joined client that only watches him, while the server still has him in the emote shown: one that loops is never over
	// here. (Asked only where a clip is gone, before its showing is ended.)
	auto Watches = [this]() { return State.Id == ShownId && WatchesLoop(); };
	if (!World || !Anim)
	{
		if (World && (Phase == EPhase::Loop || Phase == EPhase::Sit || Phase == EPhase::SitDown) && Watches())
		{
			ShowAgainAt = World->GetTimeSeconds();   // as soon as he has a body again
		}
		EndShown(false, TEXT("no body"));
		return;
	}
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	const double Now = World->GetTimeSeconds();
	const bool bSettled = Now - PhaseStarted > Settings->ClipGraceSeconds;
	switch (Phase)
	{
	case EPhase::Once:
		if (Now >= PhaseEnds || (bSettled && !Anim->IsActionPlaying(PhaseClip)))
		{
			const FName Was = ShownId;
			UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s's %s is over"), *IBSHeroPawn::NameOf(GetHero()), *NameOrNone(Was));
			StopUnseenClip(Anim);
			Phase = EPhase::None;
			PhaseClip = NAME_None;
			ShownId = NAME_None;
			if (!FBSNet::IsJoinedClient(World) && State.Id == Was)
			{
				SetState(NAME_None, TEXT("its clip is over"));
			}
		}
		break;
	case EPhase::SitDown:
		if (Now >= PhaseEnds - Settings->SitJoinSeconds)
		{
			const float Seconds = Anim->PlayAction(Settings->SitLoopClip, 1.f, Settings->SitJoinSeconds, Settings->BlendOutSeconds, 0);
			if (Seconds <= 0.f)
			{
				EndShown(false, TEXT("no sitting clip"));
				break;
			}
			Phase = EPhase::Sit;
			PhaseClip = Settings->SitLoopClip;
			PhaseStarted = Now;
			PhaseClipSeconds = Seconds;
			PhaseEnds = Now + Seconds;
		}
		break;
	case EPhase::Loop:
	case EPhase::Sit:
		if (bSettled && !Anim->IsActionPlaying(PhaseClip))
		{
			// Another action took the whole body (a skill's swing, a jump): the emote is over. A machine that only watches
			// him does not decide that: while the server has him in it, it is shown again. At once on a body made anew (a
			// hero who comes into view dancing gets his own body when his name and class arrive, a moment after his emote),
			// after a wait where another clip took it (a landing's), longer each time.
			const USkeletalMeshComponent* Mesh = GetHero()->GetMesh();
			const bool bNewBody = Mesh->GetAnimInstance() != ShownOn.Get() || Mesh->GetSkeletalMeshAsset() != ShownMesh.Get();
			const bool bWatches = Watches();
			EndShown(false, bNewBody ? TEXT("his body was made anew") : TEXT("another clip took the body"));
			if (bWatches)
			{
				ShowAgainAt = Now + (bNewBody ? 0.0 : ShowAgainWait());
			}
			else if (ControlsHero() && !State.Id.IsNone())
			{
				if (FBSNet::IsJoinedClient(World))
				{
					ServerEmote(FName(), ++RequestSerial, false);
				}
				else
				{
					SetState(NAME_None, TEXT("another clip took the body"));
				}
			}
		}
		break;
	case EPhase::SitUp:
		if (Now >= PhaseEnds)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("Emote: %s stands"), *IBSHeroPawn::NameOf(GetHero()));
			StopUnseenClip(Anim);
			Phase = EPhase::None;
			PhaseClip = NAME_None;
			ShownId = NAME_None;
			SetSitLock(false);
		}
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------------------------- the seat lock

void UBSEmoteComponent::SetSitLock(bool bLock)
{
	if (bLock == bSitLock)
	{
		return;
	}
	ACharacter* Hero = GetHero();
	IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	if (bLock)
	{
		// Only where he is moved from, and never over a lock that is not ours (a quest's seat, an AI player's bench).
		if (!Body || !ControlsHero() || Body->IsSeatLocked())
		{
			return;
		}
		Body->SetSeatLock(true, Hero->GetActorRotation().Yaw);
		bSitLock = true;
		return;
	}
	bSitLock = false;
	if (!Body || !Body->IsSeatLocked())
	{
		return;
	}
	// A quest's seat that took him over from the ground keeps its own lock.
	if (IsPlayersHero())
	{
		const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(this);
		if (Quests && !Quests->GetPlayerSeat().IsNone())
		{
			return;
		}
	}
	Body->SetSeatLock(false);
}

// ---------------------------------------------------------------------------------------------- small things

ACharacter* UBSEmoteComponent::GetHero() const
{
	return Cast<ACharacter>(GetOwner());
}

IBSActionAnimator* UBSEmoteComponent::GetAnimator() const
{
	const ACharacter* Hero = GetHero();
	const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
	return Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
}

UBSCombatComponent* UBSEmoteComponent::GetCombat() const
{
	return UBSCombatSubsystem::GetCombatOf(GetOwner());
}

bool UBSEmoteComponent::ControlsHero() const
{
	const ACharacter* Hero = GetHero();
	return Hero && Hero->IsLocallyControlled();
}

bool UBSEmoteComponent::IsShownClipPlaying() const
{
	const IBSActionAnimator* Anim = GetAnimator();
	return Phase != EPhase::None && Anim && !PhaseClip.IsNone() && Anim->IsActionPlaying(PhaseClip);
}

bool UBSEmoteComponent::IsPlayersHero() const
{
	const ACharacter* Hero = GetHero();
	return Hero && Hero->IsPlayerControlled() && Hero->IsLocallyControlled();
}

bool UBSEmoteComponent::ShowsHere() const
{
	const ACharacter* Hero = GetHero();
	return Hero && Hero->GetMesh() && FBSNet::ShowsWorld(GetWorld());
}

void UBSEmoteComponent::WakeTick()
{
	if (!IsComponentTickEnabled())
	{
		SetComponentTickEnabled(true);
	}
}

const TCHAR* UBSEmoteComponent::GetPhaseName() const
{
	switch (Phase)
	{
	case EPhase::Once: return TEXT("once");
	case EPhase::Loop: return TEXT("loop");
	case EPhase::SitDown: return TEXT("sitdown");
	case EPhase::Sit: return TEXT("sit");
	case EPhase::SitUp: return TEXT("situp");
	default: return TEXT("none");
	}
}

float UBSEmoteComponent::GetShownRounds() const
{
	const UWorld* World = GetWorld();
	if (!World || Phase == EPhase::None || PhaseClipSeconds <= 0.f)
	{
		return 0.f;
	}
	return static_cast<float>((World->GetTimeSeconds() - PhaseStarted) / PhaseClipSeconds);
}

FString UBSEmoteComponent::RefusalText(EBSEmoteRefusal Reason)
{
	const UBSEmoteSettings* Settings = UBSEmoteSettings::Get();
	switch (Reason)
	{
	case EBSEmoteRefusal::Riding: return Settings->RidingText;
	case EBSEmoteRefusal::Gliding: return Settings->GlidingText;
	case EBSEmoteRefusal::Swimming: return Settings->SwimmingText;
	case EBSEmoteRefusal::Seated: return Settings->SeatedText;
	case EBSEmoteRefusal::Dead: return Settings->DeadText;
	case EBSEmoteRefusal::Casting: return Settings->CastingText;
	case EBSEmoteRefusal::Moving: return Settings->MovingText;
	case EBSEmoteRefusal::None: return FString();
	default: return Settings->CannotText;
	}
}

const TCHAR* UBSEmoteComponent::RefusalName(EBSEmoteRefusal Reason)
{
	switch (Reason)
	{
	case EBSEmoteRefusal::None: return TEXT("none");
	case EBSEmoteRefusal::Unknown: return TEXT("unknown");
	case EBSEmoteRefusal::Riding: return TEXT("riding");
	case EBSEmoteRefusal::Gliding: return TEXT("gliding");
	case EBSEmoteRefusal::Swimming: return TEXT("swimming");
	case EBSEmoteRefusal::Seated: return TEXT("seated");
	case EBSEmoteRefusal::Dead: return TEXT("dead");
	case EBSEmoteRefusal::Casting: return TEXT("casting");
	case EBSEmoteRefusal::Moving: return TEXT("moving");
	case EBSEmoteRefusal::InAir: return TEXT("in_air");
	case EBSEmoteRefusal::NotServers: return TEXT("not_the_servers");
	default: return TEXT("unknown");
	}
}

FString UBSEmoteComponent::DescribeState() const
{
	return FString::Printf(TEXT("emote=%s"), *NameOrNone(State.Id));
}

FString UBSEmoteComponent::Describe() const
{
	return FString::Printf(TEXT("wanted=%s shown=%s phase=%s clip=%s rounds=%.2f sitlock=%d state=%d shown_state=%d rise=%d asked=%d struck=%d refusals=%d last=%s"),
		*NameOrNone(State.Id), *NameOrNone(ShownId), GetPhaseName(), *NameOrNone(PhaseClip), GetShownRounds(), bSitLock ? 1 : 0,
		State.Serial, ShownSerial, State.bRise ? 1 : 0, bStartAsked ? 1 : 0, bStruck ? 1 : 0, RefusalCount, RefusalName(LastRefusal));
}
