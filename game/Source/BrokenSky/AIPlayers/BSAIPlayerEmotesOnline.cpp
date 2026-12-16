// The AI players' emotes on a dedicated server (piece N of the online plan, lane gear, 12 Dec 2026).
//
// In single player an AI player's controller plays the clip on his body. A server draws no bodies, and no client would
// see a clip played there: so on a server the crowd says the emote through the hero's own emote component, with the two
// words only a server has (UBSEmoteComponent::BeginByServer, EndByServer). From there it is a player's emote: the state
// goes to every machine that has his body, each plays the clip, one who comes near later sees it, and the server ends it
// when he moves or falls, or when a once-only clip is over (a blow and a death end it too, as a player's: no AI player of a
// server has a part in a fight yet, EBSAIOnlinePart::PartyFight).
//
// What an AI player does of his own accord on a server:
//   - he dances where the design's word for his step says so, for as long as it says so (ServerDance);
//   - one of a talking circle near a player laughs now and then, as often as in single player (ServerCircleLaugh);
//   - he sits on the ground where his step says so and before he logs out (ServerSit). The level's seats are told through
//     the hero's seat component, as a player's is (ABSAIPlayerController::TellSeat, Quests/BSNetSeatComponent.h).
// Only the emotes of the game's list are taken (lines.json's with a clip). "talk", which is not on it, stays unseen. No
// player's request reaches any of this, and nothing here answers a player: whether an AI player answers a wave is not
// decided here. His laugh has no line in the chat (his lines are shut on a server: EBSAIOnlinePart::Chat).
//
// The tests' words are at the end of this file (Tools/Tests/online_aiplayers_emote_a.txt and _b.txt); none of them is in
// a public build, and a server that was not started for tests does not hear them. (On one that was, any joined client may
// say them, as every other test's words of the game: there, and only there, a client has an AI player begin an emote.)

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSActionAnimator.h"
#include "BSChatSubsystem.h"
#include "BSEmoteComponent.h"
#include "BSHeroCharacter.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BSPlayerKeys.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"

namespace
{
	const FName OnlineDance(TEXT("dance"));
	const FName OnlineLaugh(TEXT("laugh"));
	const FName OnlineSit(TEXT("sit"));

	UBSEmoteComponent* EmoteOf(const AActor* Hero)
	{
		return Hero ? Hero->FindComponentByClass<UBSEmoteComponent>() : nullptr;
	}
}

// ------------------------------------------------------------------------------------------------ the crowd's emotes

EBSEmoteRefusal UBSAIPlayerSubsystem::ServerEmote(FBSAIPlayer& P, FName EmoteName)
{
	// (Sitting on the ground is an emote of the list too, and a part of its own with the seats.)
	const FBSEmoteSpec* Spec = UBSEmoteComponent::FindSpec(EmoteName);
	if (!bServerCrowd || !PartRunsHere(Spec && Spec->bSit ? EBSAIOnlinePart::Sit : EBSAIOnlinePart::Emotes))
	{
		return EBSEmoteRefusal::NotServers;
	}
	UBSEmoteComponent* Emote = EmoteOf(P.Hero.Get());
	if (!Emote)
	{
		return EBSEmoteRefusal::Unknown;   // nobody sees one who has no body
	}
	const EBSEmoteRefusal Why = Emote->BeginByServer(EmoteName);
	if (Why == EBSEmoteRefusal::None)
	{
		++ServerEmotesBegun.FindOrAdd(EmoteName);
	}
	else
	{
		++ServerEmotesRefused.FindOrAdd(FName(UBSEmoteComponent::RefusalName(Why)));
	}
	return Why;
}

void UBSAIPlayerSubsystem::ServerDance(FBSAIPlayer& P, bool bWants)
{
	ABSHeroCharacter* Hero = P.Hero.Get();
	if (!bWants)
	{
		if (Hero && P.DanceBody.Get() == Hero)
		{
			UBSEmoteComponent* Emote = EmoteOf(Hero);
			if (Emote && Emote->GetWanted() == OnlineDance)
			{
				Emote->EndByServer(TEXT("his dance is over"));
			}
		}
		P.DanceBody.Reset();
		return;
	}
	if (!Hero)
	{
		return;
	}
	if (P.DanceBody.Get() == Hero)
	{
		// Once for each time the word comes, as in single player (a body made anew dances again), but one who had to step
		// aside goes on when he stands again.
		const UBSEmoteComponent* Emote = EmoteOf(Hero);
		if (!Emote || !Emote->EndedByMove(OnlineDance))
		{
			return;
		}
	}
	if (ServerEmote(P, OnlineDance) == EBSEmoteRefusal::None)
	{
		P.DanceBody = Hero;
	}
	// (Not begun, whatever the reason, most often because he still comes to a stand: asked again on his next thinking step.)
}

void UBSAIPlayerSubsystem::ServerSit(FBSAIPlayer& P, bool bWants)
{
	ABSHeroCharacter* Hero = P.Hero.Get();
	UBSEmoteComponent* Emote = EmoteOf(Hero);
	if (!bWants)
	{
		if (Hero && P.SitBody.Get() == Hero && Emote && Emote->GetWanted() == OnlineSit)
		{
			// As in single player: one who stays where he is gets up with the clip; one who sets off at once goes from the
			// ground into his first steps.
			Emote->EndByServer(TEXT("he gets up"), P.Move == EBSAIMove::None);
		}
		P.SitBody.Reset();
		if (P.Controller.IsValid())
		{
			P.Controller->bSitsOnline = false;
		}
		return;
	}
	if (!P.Controller.IsValid() || P.Controller->HasSeatBusiness())
	{
		return;   // (he still rises from a seat of the level, to leave the world where he stands then: the ground after it)
	}
	P.Controller->bSitsOnline = Emote && Emote->GetWanted() == OnlineSit;
	// Once on each body, and again when something moved him and he stands still again (ServerDance's rule).
	if (!Emote || (P.SitBody.Get() == Hero && !Emote->EndedByMove(OnlineSit)))
	{
		return;
	}
	if (ServerEmote(P, OnlineSit) == EBSEmoteRefusal::None)
	{
		if (P.Activity == EBSAIActivity::LoggingOut && P.SitBody.Get() != Hero && Now < P.LeaveLatest)
		{
			P.PhaseEnd = Now + Settings->LogoutSeconds;   // his time seated begins now, all of it
		}
		P.SitBody = Hero;
		P.Controller->bSitsOnline = true;
	}
}

void UBSAIPlayerSubsystem::ServerCircleLaugh(const TArray<int32>& There)
{
	// In single player this share of the lines a circle says in the player's earshot is followed by somebody's laugh. On a
	// server a circle's lines are shut, so each of its turns to talk is asked instead, near any real player's hero.
	if (There.Num() == 0 || !PartRunsHere(EBSAIOnlinePart::Emotes, false) || Random.FRand() >= CircleLaughChance)
	{
		return;
	}
	FBSAIPlayer& Laughs = Players[There[Random.RandRange(0, There.Num() - 1)]];
	// (One whose step has him dance there dances on: a laugh would end his dance for the rest of the step.)
	if (Laughs.Hero.IsValid() && !ABSAIPlayerController::IsDanceWord(Laughs.Word) && DistanceToWatcher(Laughs.Pos) <= UBSChatSettings::Get()->SayRadius)
	{
		const UBSEmoteComponent* Part = EmoteOf(Laughs.Hero.Get());
		const int32 Was = Part ? Part->GetStateNumber() : 0;
		Emote(Laughs, OnlineLaugh, false);
		UE_CLOG(Part && Part->GetStateNumber() != Was && Part->GetWanted() == OnlineLaugh, LogBrokenSky, Display, TEXT("AI players (server): %s laughs in his circle"), *Laughs.Entry.Identity.Name);
	}
}

FString UBSAIPlayerSubsystem::ServerSeatSummary() const
{
	FString Who;
	int32 OnSeats = 0;
	int32 OnGround = 0;
	int32 OnTheWay = 0;
	for (const FBSAIPlayer& P : Players)
	{
		if (!P.bOnline)
		{
			continue;
		}
		const ABSAIPlayerController* Controller = P.Controller.Get();
		const UBSEmoteComponent* Emote = EmoteOf(P.Hero.Get());
		const bool bSeat = LevelSeats.IsValidIndex(P.Seat);
		if (bSeat && P.Phase == 1)
		{
			++OnTheWay;
		}
		else if (bSeat && Controller && Controller->IsOnSeat())
		{
			++OnSeats;
			Who += FString::Printf(TEXT("%s%s=%s"), Who.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, *LevelSeats[P.Seat].Id.ToString());
		}
		else if (Emote && Emote->GetWanted() == OnlineSit)
		{
			++OnGround;
			Who += FString::Printf(TEXT("%s%s=ground"), Who.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name);
		}
	}
	return FString::Printf(TEXT("%d with a body on a seat, %d on the ground, %d on their way to a seat: %s; players on %d seats; since the start %d set off for a seat, %d sat down, %d rose, %d gave one up to a player, %d found somebody there; looks (%d) with two on one spot %d, with one at a kept seat %d, with one at a player's seat %d, with one standing on a thing's top %d"),
		OnSeats, OnGround, OnTheWay, Who.IsEmpty() ? TEXT("nobody sits") : *Who, ServerPlayerSeats.Num(), Stats.SeatWalks, Stats.SeatSits, Stats.SeatRises, Stats.SeatYieldsToPlayer,
		Stats.SeatYieldsBlocked, Stats.SeatSamples, Stats.SeatSharedSamples, Stats.SeatKeptSamples, Stats.SeatPlayerSamples, Stats.SeatOnTopSamples);
}

FString UBSAIPlayerSubsystem::ServerEmoteSummary() const
{
	auto Counted = [](const TMap<FName, int32>& Counts)
	{
		TArray<FName> Names;
		Counts.GetKeys(Names);
		Names.Sort(FNameLexicalLess());
		FString Said;
		for (const FName Name : Names)
		{
			Said += FString::Printf(TEXT("%s%s %d"), Said.IsEmpty() ? TEXT("") : TEXT(", "), *Name.ToString(), Counts[Name]);
		}
		return Said.IsEmpty() ? FString(TEXT("none")) : Said;
	};
	FString Shows;
	int32 Showing = 0;
	for (const FBSAIPlayer& P : Players)
	{
		const UBSEmoteComponent* Emote = P.bOnline ? EmoteOf(P.Hero.Get()) : nullptr;
		if (Emote && !Emote->GetWanted().IsNone())
		{
			++Showing;
			if (Showing <= 12)
			{
				Shows += FString::Printf(TEXT("%s%s=%s"), Shows.IsEmpty() ? TEXT("") : TEXT(", "), *P.Entry.Identity.Name, *Emote->GetWanted().ToString());
			}
		}
	}
	return FString::Printf(TEXT("since the start begun: %s; asked of one with a body and not begun: %s; now %d: %s"), *Counted(ServerEmotesBegun), *Counted(ServerEmotesRefused), Showing,
		Shows.IsEmpty() ? TEXT("nobody") : *Shows);
}

// ------------------------------------------------------------------------------------------------ the tests' words

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build

namespace
{
	/** A client's test to the server; the words are in the text (a name the server does not know would come as none). */
	const FName EmoteTestKind(TEXT("aiplayers.emote_test"));
	/** The server to every client: write your line about the test's AI player now. */
	const FName EmoteSeeKind(TEXT("aiplayers.emote_see"));

	/** How long a client waits for the state the server named before it writes what it has (seconds). */
	constexpr double SeeWaitSeconds = 6.0;

	/** A line a client still owes: it looks every tick until the state the server named is shown, or the wait is over. */
	struct FBSEmoteSeeAsked
	{
		TWeakObjectPtr<UWorld> World;
		FString Tag;
		/** An emote, "none", or "absent" (his body is not sent to this client). */
		FString Want;
		FString Who;
		int32 Serial = 0;
		double Asked = 0.0;
	};

	/** Whom the last line was about, on this client: the test's camera looks at him. */
	FString SeenLast;

	/** How many AI players the server has picked for the test, as this client heard it (its script waits for it). */
	int32 PicksHeard = 0;

	/** How often the server looks for one to pick before it says that there is none (four looks a second). */
	constexpr int32 MostPickLooks = 120;

	/** The AI player of that name this machine has a body of (a bot's player state); the one there is, or none. */
	ACharacter* FindBotByName(const UWorld* World, const FString& Name)
	{
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			if (State && State->IsABot() && IBSHeroPawn::NameOf(*It) == Name)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** Every other AI player this machine has in an emote: name:emote:state number, and on a client the clip and whether
	 *  it plays. Compared between the machines by Tools/Tests/online_aiplayers_emote_check.py. */
	FString OthersInEmotes(const UWorld* World, const FString& But)
	{
		TArray<FString> Others;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			const UBSEmoteComponent* Emote = (State && State->IsABot()) ? EmoteOf(*It) : nullptr;
			const FString Name = Emote ? IBSHeroPawn::NameOf(*It) : FString();
			if (Emote && Name != But && !Emote->GetWanted().IsNone())
			{
				Others.Add(FString::Printf(TEXT("%s:%s:%d:%s:%d"), *Name, *Emote->GetWanted().ToString(), Emote->GetStateNumber(),
					*Emote->GetShownClip().ToString(), Emote->IsShownClipPlaying() ? 1 : 0));
			}
		}
		Others.Sort();
		return FString::Join(Others, TEXT(", "));
	}

	/** The emote's clip his body plays now, asked of the body itself ("none": none of them). */
	FString EmoteClipOn(const ACharacter* Hero)
	{
		const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
		const IBSActionAnimator* Anim = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
		TArray<FName> Clips = { FName(TEXT("Dance2")), FName(TEXT("SitDown")), FName(TEXT("SitUp")) };
		TArray<FName> Known;
		UBSEmoteComponent::GetKnownEmotes(Known);
		for (const FName Id : Known)
		{
			Clips.Add(UBSEmoteComponent::FindSpec(Id)->Clip);
		}
		for (const FName Clip : Clips)
		{
			if (Anim && Anim->IsActionPlaying(Clip))
			{
				return Clip.ToString();
			}
		}
		return Anim ? TEXT("none") : TEXT("no_body");
	}

	/** A client's look at the test's AI player: true when it is as the server named it. */
	bool LookAtSubject(const FBSEmoteSeeAsked& Asked, FString& OutLine)
	{
		UWorld* World = Asked.World.Get();
		const ACharacter* Hero = World ? FindBotByName(World, Asked.Who) : nullptr;
		if (!Hero)
		{
			OutLine = TEXT("he has no body here");
			return Asked.Want == TEXT("absent");
		}
		const UBSEmoteComponent* Emote = EmoteOf(Hero);
		const APlayerController* Own = World->GetFirstPlayerController();
		const APawn* Eye = Own ? Own->GetPawn() : nullptr;
		const FString Plays = EmoteClipOn(Hero);
		OutLine = FString::Printf(TEXT("emote=%s state=%d shown=%s phase=%s clip=%s playing=%d body_plays=%s rounds=%.2f away_m=%.1f"),
			Emote ? *Emote->GetWanted().ToString() : TEXT("no_part"), Emote ? Emote->GetStateNumber() : -1, Emote ? *Emote->GetShown().ToString() : TEXT("no_part"),
			Emote ? Emote->GetPhaseName() : TEXT("none"), Emote ? *Emote->GetShownClip().ToString() : TEXT("None"), (Emote && Emote->IsShownClipPlaying()) ? 1 : 0,
			*Plays, Emote ? Emote->GetShownRounds() : 0.f, Eye ? FVector::Dist(Eye->GetActorLocation(), Hero->GetActorLocation()) / 100.0 : -1.0);
		if (!Emote || Asked.Want == TEXT("absent") || Emote->GetStateNumber() != Asked.Serial)
		{
			return false;
		}
		const FName Want = Asked.Want == TEXT("none") ? FName() : FName(*Asked.Want);
		// What everyone is to show, what this machine shows, and the clip itself on his body.
		return Emote->GetWanted() == Want && Emote->GetShown() == Want && Emote->IsShownClipPlaying() == !Want.IsNone()
			&& FName(*Plays) == (Want.IsNone() ? FName(TEXT("none")) : Emote->GetShownClip());
	}

	/** Every tick of a client's world while a line is owed. */
	bool TickSeeAsked(const FBSEmoteSeeAsked& Asked)
	{
		UWorld* World = Asked.World.Get();
		if (!World)
		{
			return false;
		}
		FString Line;
		const bool bYes = LookAtSubject(Asked, Line);
		const double Waited = World->GetTimeSeconds() - Asked.Asked;
		if (!bYes && Waited < SeeWaitSeconds)
		{
			return true;
		}
		const FString Others = OthersInEmotes(World, Asked.Who);
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmoteSee %s client who='%s' want=%s state %d: %s after=%.2f others=[%s] yes"), *Asked.Tag, *Asked.Who, *Asked.Want, Asked.Serial, *Line, Waited, *Others);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmoteSee %s client who='%s' want=%s state %d: %s after=%.2f others=[%s] NO"), *Asked.Tag, *Asked.Who, *Asked.Want, Asked.Serial, *Line, Waited, *Others);
		}
		return false;
	}

	void SendEmoteTest(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 1 || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote: want pick | say <emote> | word <dance|none> | nudge | nudged | go | refused, on a client joined to a server started for tests"));
			return;
		}
		FBSNetRequests::Send(World, EmoteTestKind, FBSNetArgs().SetText(FString::Join(Args, TEXT(" "))));
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmote: a test's word to the server: %s"), *FString::Join(Args, TEXT(" ")));
		if (IBSPlayerKeys* Keys = Args[0] == TEXT("pick") ? Cast<IBSPlayerKeys>(World->GetFirstPlayerController()) : nullptr)
		{
			// (The script goes on once he is picked: the server may have to wait for one who stands.)
			Keys->HoldTestUntil([Was = PicksHeard]() { return PicksHeard > Was; }, 0.01f, MostPickLooks * 0.25f + 10.f, TEXT("the server's pick"),
				[]() { UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote pick: NO, the server picked nobody (the script went on)")); });
		}
		if (Args[0] == TEXT("refused"))
		{
			// This client's own try at the server's two words, on the test's AI player while he is in an emote: both are refused
			// here, and he goes on.
			UBSEmoteComponent* Emote = EmoteOf(FindBotByName(World, SeenLast));
			const FName Had = Emote ? Emote->GetWanted() : FName();
			const int32 Was = Emote ? Emote->GetStateNumber() : INDEX_NONE;
			const EBSEmoteRefusal Why = Emote ? Emote->BeginByServer(OnlineLaugh) : EBSEmoteRefusal::None;
			const bool bEnded = Emote && Emote->EndByServer(TEXT("a joined client says so"));
			const bool bYes = Emote && !Had.IsNone() && Why == EBSEmoteRefusal::NotServers && !bEnded && Emote->GetWanted() == Had && Emote->GetStateNumber() == Was && Emote->IsShownClipPlaying();
			const FString Line = FString::Printf(TEXT("a joined client says begin and end on %s, in %s: %s, %s"), SeenLast.IsEmpty() ? TEXT("nobody") : *SeenLast, *Had.ToString(),
				UBSEmoteComponent::RefusalName(Why), bEnded ? TEXT("ended") : TEXT("not ended"));
			UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetEmoteRefused client %s yes"), *Line);
			UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetEmoteRefused client %s NO"), *Line);
		}
	}

	void SendEmoteSee(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() != 2 || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmoteSee: want <tag> <emote|none>[/<what the other client has, if it is not the same: absent>], on a client joined to a server started for tests"));
			return;
		}
		FBSNetRequests::Send(World, EmoteTestKind, FBSNetArgs().SetText(FString::Printf(TEXT("see %s %s"), *Args[0], *Args[1])));
	}

	/** This window alone loses the clip of the test's AI player: another clip takes his body (clip), or the body's
	 *  animation is made anew as when his own mesh arrives (body). The server still has him in his emote. */
	void LoseEmote(const TArray<FString>& Args, UWorld* World)
	{
		ACharacter* Hero = (Args.Num() == 1 && FBSNet::IsJoinedClient(World) && FBSNetTools::TestsAllowed()) ? FindBotByName(World, SeenLast) : nullptr;
		USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
		IBSActionAnimator* Anim = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
		UBSEmoteComponent* Emote = EmoteOf(Hero);
		if (!Anim || !Emote || !Emote->IsShownClipPlaying())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmoteLose: NO, want clip | body | dress, on a joined client whose window shows the test's AI player in an emote"));
			return;
		}
		if (Args[0] == TEXT("body"))
		{
			Mesh->InitAnim(true);
		}
		else if (Args[0] == TEXT("dress"))
		{
			// He is dressed while his body has no animation (a hero just come into view): his clip for the dance changes then,
			// and the body can play again a second later. His own clip for it stays what it was.
			static const FName Dance(TEXT("Dance"));
			const bool bPlain = Emote->GetShownClip() == Dance;
			UClass* Was = Mesh->GetAnimClass();
			Mesh->SetAnimInstanceClass(nullptr);
			Emote->SetClipFor(OnlineDance, bPlain ? FName(TEXT("Dance2")) : FName());
			Emote->SetClipFor(OnlineDance, bPlain ? FName() : FName(TEXT("Dance2")));
			const TWeakObjectPtr<USkeletalMeshComponent> Body = Mesh;
			const TWeakObjectPtr<UClass> His = Was;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Body, His](float)
			{
				if (Body.IsValid() && His.IsValid())
				{
					Body->SetAnimInstanceClass(His.Get());
				}
				return false;
			}), 1.f);
		}
		else
		{
			Anim->PlayAction(TEXT("Bow"));
		}
		const bool bLost = !Emote->IsShownClipPlaying();
		UE_CLOG(bLost, LogBrokenSky, Display, TEXT("BSAINetEmoteLose %s: %s's clip is gone from this window"), *Args[0], *SeenLast);
		UE_CLOG(!bLost, LogBrokenSky, Error, TEXT("BSAINetEmoteLose %s: NO, %s's clip still plays"), *Args[0], *SeenLast);
	}

	/** A fixed camera before the test's AI player (the one the last line was about), or back to the hero's own. */
	void WatchEmote(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* Own = World ? World->GetFirstPlayerController() : nullptr;
		static TWeakObjectPtr<ACameraActor> Camera;
		if (!Own || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmoteWatch: want <cm away> <degrees round from his front> [cm up], or 0, on a client joined to a server started for tests"));
			return;
		}
		const float Away = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 450.f;
		if (Away <= 0.f)
		{
			if (Own->GetPawn())
			{
				Own->SetViewTarget(Own->GetPawn());
			}
			return;
		}
		const ACharacter* Hero = FindBotByName(World, SeenLast);
		if (!Hero)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmoteWatch: NO, the test's AI player (%s) has no body here"), SeenLast.IsEmpty() ? TEXT("nobody yet") : *SeenLast);
			return;
		}
		const float Round = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
		const float Up = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 60.f;
		const FVector At = Hero->GetActorLocation();
		const FVector Eye = At + FRotator(0.f, Hero->GetActorRotation().Yaw + Round, 0.f).Vector() * Away + FVector(0.f, 0.f, Up);
		if (!Camera.IsValid() || Camera->GetWorld() != World)
		{
			Camera = World->SpawnActor<ACameraActor>(Eye, FRotator::ZeroRotator);
		}
		if (Camera.IsValid())
		{
			Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(60.f);
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Own->SetViewTarget(Camera.Get());
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmoteWatch: a fixed camera %.0f cm from %s, %.0f degrees round from his front"), Away, *SeenLast, Round);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GBSAINetEmote(TEXT("BSAINetEmote"),
		TEXT("BSAINetEmote pick [odd|even] | say <emote> | word <dance|none> | nudge | nudged | go | refused: the server takes the nearest AI player who stands by himself as the test's (odd, even: of such a row of the roster), has him begin an emote as the crowd does, gives his step the dance word or takes it, pushes him aside while he dances and says whether he danced on, lets him go on his way, or tries what must be refused."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SendEmoteTest));
	FAutoConsoleCommandWithWorldAndArgs GBSAINetEmoteSee(TEXT("BSAINetEmoteSee"),
		TEXT("BSAINetEmoteSee <tag> <emote|none>[/absent]: the server and every client write what they have of the test's AI player (his emote, what is shown, whether its clip plays), with yes or NO; /absent: every client but the asker has no body of him."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SendEmoteSee));
	FAutoConsoleCommandWithWorldAndArgs GBSAINetEmoteLose(TEXT("BSAINetEmoteLose"),
		TEXT("BSAINetEmoteLose clip | body | dress: this window alone loses the clip of the AI player the last BSAINetEmoteSee was about (another clip takes his body, its animation is made anew, or he is dressed while it has none)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LoseEmote));
	FAutoConsoleCommandWithWorldAndArgs GBSAINetEmoteWatch(TEXT("BSAINetEmoteWatch"),
		TEXT("BSAINetEmoteWatch <cm away> <degrees round from his front> [cm up] | 0: a fixed camera before the AI player the last BSAINetEmoteSee was about, or the hero's own again."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&WatchEmote));
}

void UBSAIPlayerSubsystem::RegisterEmoteTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	FBSNetRequests::Handle(EmoteTestKind, [](APlayerController* From, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSAIPlayerSubsystem* Self = From ? Get(From) : nullptr;
		if (!Self || !Hero || !FBSNetTools::TestsAllowed())
		{
			FBSNetRequests::Refuse(From, EmoteTestKind, TEXT("a test's word, and this server was not started for tests: not heard"));
			return;
		}
		TArray<FString> Words;
		Args.Text.Left(200).ParseIntoArrayWS(Words);
		Self->RunEmoteTest(*From, *Hero, Words);
	});
	FBSNetRequests::HandleNotice(EmoteSeeKind, [](UWorld* World, const FBSNetArgs& Args)
	{
		TArray<FString> Parts;
		Args.Text.ParseIntoArray(Parts, TEXT("|"), false);
		if (!World || !FBSNetTools::TestsAllowed() || Parts.Num() != 3)
		{
			return;
		}
		FBSEmoteSeeAsked Asked;
		Asked.World = World;
		Asked.Tag = Parts[0];
		Asked.Want = Parts[1];
		Asked.Who = Parts[2];
		Asked.Serial = Args.Int(0);
		Asked.Asked = World->GetTimeSeconds();
		SeenLast = Asked.Who;
		PicksHeard += Asked.Tag == TEXT("pick") ? 1 : 0;
		if (!Asked.Want.IsEmpty())
		{
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Asked](float) { return TickSeeAsked(Asked); }));
		}
	});
}

void UBSAIPlayerSubsystem::RunEmoteTest(APlayerController& From, const APawn& Asker, const TArray<FString>& Words, int32 Looks)
{
	if (!bServerCrowd || !RunsCrowdHere() || Words.Num() < 1)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote server: NO, no crowd runs here"));
		return;
	}
	const FString& What = Words[0];
	if (What == TEXT("pick"))
	{
		// The nearest to the asker who stands by himself with nothing else on his mind: he stays there for the test. Nobody
		// does: the nearest who stands in a circle, taken out of it. Nobody there either (they walk, or sit): looked at again
		// four times a second, MostPickLooks times at the most.
		// (odd, even: of such a row of the roster, so that a test sees each of the two dances.)
		EmoteTestId = INDEX_NONE;
		const int32 Rest = Words.Num() < 2 ? INDEX_NONE : (Words[1] == TEXT("odd") ? 1 : 0);
		const double Reach = FMath::Square(6000.0);
		double Best = 2.0 * Reach;
		for (const FBSAIPlayer& P : Players)
		{
			const UBSEmoteComponent* Emote = P.bOnline ? EmoteOf(P.Hero.Get()) : nullptr;
			if (!Emote || P.Phase != 2 || P.Move != EBSAIMove::None || P.Pose != EBSAIPose::Standing || P.bWayPending || P.Party != INDEX_NONE
				|| P.Seat != INDEX_NONE || P.Activity == EBSAIActivity::LoggingOut || P.Activity == EBSAIActivity::Roam || ABSAIPlayerController::IsDanceWord(P.Word)
				|| (Rest != INDEX_NONE && P.Id % 2 != Rest) || Emote->CheckCanBegin(OnlineLaugh) != EBSEmoteRefusal::None)
			{
				continue;
			}
			const double Square = FVector::DistSquared2D(P.Pos, Asker.GetActorLocation());
			const double Rank = Square + (P.Gathering != INDEX_NONE ? Reach : 0.0);   // (any who stands by himself comes first)
			if (Square < Reach && Rank < Best)
			{
				Best = Rank;
				EmoteTestId = P.Id;
			}
		}
		if (!Players.IsValidIndex(EmoteTestId))
		{
			if (Looks + 1 < MostPickLooks)
			{
				const TWeakObjectPtr<APlayerController> WhoAsks(&From);
				FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WhoAsks, Words, Looks](float)
				{
					UBSAIPlayerSubsystem* Self = WhoAsks.IsValid() ? Get(WhoAsks.Get()) : nullptr;
					if (Self && WhoAsks->GetPawn())
					{
						Self->RunEmoteTest(*WhoAsks, *WhoAsks->GetPawn(), Words, Looks + 1);
					}
					return false;
				}), 0.25f);
				return;
			}
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote server pick: NO, no AI player stands within 60 m, looked at %d times"), Looks + 1);
			return;
		}
		FBSAIPlayer& P = Players[EmoteTestId];
		Best = FVector::DistSquared2D(P.Pos, Asker.GetActorLocation());
		const bool bFromCircle = P.Gathering != INDEX_NONE;
		LeaveGathering(P);
		P.Word = NAME_None;
		P.PhaseEnd = Now + 600.0;
		bEmoteTestHeld = true;
		P.NextSay = P.PhaseEnd;
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmote server pick: %s, %.1f m from the asker%s, at look %d"), *P.Entry.Identity.Name, FMath::Sqrt(Best) / 100.0,
			bFromCircle ? TEXT(", taken out of a talking circle") : TEXT(""), Looks + 1);
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			FBSNetRequests::Notify(It->Get(), EmoteSeeKind, FBSNetArgs().AddInt(0).SetText(FString::Printf(TEXT("pick||%s"), *P.Entry.Identity.Name)));
		}
		return;
	}
	if (!Players.IsValidIndex(EmoteTestId) || !Players[EmoteTestId].bOnline || !Players[EmoteTestId].Hero.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote server %s: NO, the test has no AI player with a body (pick first)"), *What);
		return;
	}
	FBSAIPlayer& P = Players[EmoteTestId];
	UBSEmoteComponent* Emote = EmoteOf(P.Hero.Get());
	const FString& Who = P.Entry.Identity.Name;
	if (!Emote)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote server %s: NO, %s's body has no emote part"), *What, *Who);
		return;
	}
	if (What == TEXT("say") && Words.Num() == 2)
	{
		// The very call the crowd makes for a laugh in a circle.
		const int32 Was = Emote->GetStateNumber();
		this->Emote(P, FName(*Words[1]), false);
		const bool bBegun = Emote->GetStateNumber() != Was && Emote->GetWanted() == FName(*Words[1]);
		UE_CLOG(bBegun, LogBrokenSky, Display, TEXT("BSAINetEmote server say %s: %s begins it"), *Words[1], *Who);
		UE_CLOG(!bBegun, LogBrokenSky, Error, TEXT("BSAINetEmote server say %s: NO, %s does not begin it"), *Words[1], *Who);
		return;
	}
	if (What == TEXT("word") && Words.Num() == 2)
	{
		// The design's word for his step: the crowd's own rule begins and ends the dance on his next thinking step.
		P.Word = Words[1] == TEXT("none") ? FName() : FName(*Words[1]);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmote server word %s: %s's step has it now"), *Words[1], *Who);
		return;
	}
	if (What == TEXT("nudge"))
	{
		// Somebody needs the room: his controller walks him a step aside for a moment, while his step keeps its word. The
		// dance ends by his move, and the crowd's rule has him dance on when he stands again.
		ABSAIPlayerController* Controller = P.Controller.Get();
		if (!Controller || Emote->GetWanted() != OnlineDance || !ABSAIPlayerController::IsDanceWord(P.Word))
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmoteNudge server: %s does not dance by his step's word: NO"), *Who);
			return;
		}
		EmoteTestState = Emote->GetStateNumber();
		bEmoteTestEnded = false;
		bEmoteTestWordKept = true;
		const TWeakObjectPtr<UBSAIPlayerSubsystem> Crowd(this);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Crowd, State = EmoteTestState, Id = EmoteTestId](float)
		{
			UBSAIPlayerSubsystem* Self = Crowd.Get();
			if (!Self || Self->EmoteTestState != State || !Self->Players.IsValidIndex(Id))
			{
				return false;   // ("nudged" has asked for it)
			}
			const UBSEmoteComponent* Part = EmoteOf(Self->Players[Id].Hero.Get());
			Self->bEmoteTestWordKept &= ABSAIPlayerController::IsDanceWord(Self->Players[Id].Word);
			Self->bEmoteTestEnded |= Part && Part->GetStateNumber() == State + 1 && Part->EndedByMove(OnlineDance);
			return true;
		}));
		const double Until = GetWorld()->GetTimeSeconds() + 0.6;
		const TWeakObjectPtr<ABSAIPlayerController> Moves = Controller;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Moves, Until](float Delta)
		{
			ABSAIPlayerController* Self = Moves.Get();
			const UWorld* World = Self ? Self->GetWorld() : nullptr;
			if (!World || World->GetTimeSeconds() >= Until)
			{
				return false;
			}
			Self->Drive(FVector2D(1.0, 0.0), 220.f, 720.f, Delta);
			return true;
		}));
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmote server nudge: %s is walked a step aside, in state %d"), *Who, EmoteTestState);
		return;
	}
	if (What == TEXT("nudged"))
	{
		const bool bYes = EmoteTestState != INDEX_NONE && bEmoteTestEnded && bEmoteTestWordKept && Emote->GetStateNumber() == EmoteTestState + 2 && Emote->GetWanted() == OnlineDance;
		const FString Line = FString::Printf(TEXT("BSAINetEmoteNudge server: %s was walked aside in state %d; the next state was %s; his step's word %s; now %s, state %d (wanted: ended once and begun once)"),
			*Who, EmoteTestState, bEmoteTestEnded ? TEXT("the dance ended by his move") : TEXT("not seen as ended by his move"), bEmoteTestWordKept ? TEXT("was there all the time") : TEXT("was gone meanwhile"),
			*Emote->GetWanted().ToString(), Emote->GetStateNumber());
		EmoteTestState = INDEX_NONE;
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("%s yes"), *Line);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("%s NO"), *Line);
		return;
	}
	if (What == TEXT("go"))
	{
		// His time there is over: he goes on with his day, dancing or not.
		bEmoteTestHeld = false;
		P.PhaseEnd = Now;
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmote server go: %s goes on with his day"), *Who);
		return;
	}
	if (What == TEXT("refused"))
	{
		auto Verdict = [](bool bYes, const FString& Line)
		{
			UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetEmoteRefused server %s yes"), *Line);
			UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetEmoteRefused server %s NO"), *Line);
		};
		// A hero a player has, in an emote of his player's (the script has him dance): neither word is for him.
		if (UBSEmoteComponent* Theirs = EmoteOf(&Asker))
		{
			const FName Had = Theirs->GetWanted();
			const int32 Was = Theirs->GetStateNumber();
			const EBSEmoteRefusal Why = Theirs->BeginByServer(OnlineLaugh);
			const bool bEnded = Theirs->EndByServer(TEXT("the test says so"));
			Verdict(!Had.IsNone() && Why == EBSEmoteRefusal::NotServers && !bEnded && Theirs->GetWanted() == Had && Theirs->GetStateNumber() == Was,
				FString::Printf(TEXT("begin and end said on a player's hero in %s: %s, %s"), *Had.ToString(), UBSEmoteComponent::RefusalName(Why), bEnded ? TEXT("ended") : TEXT("not ended")));
		}
		else
		{
			Verdict(false, TEXT("said on a player's hero: he has no emote part"));
		}
		// A word that is not on the game's list, though the body has a clip of that name: he stays in the emote he is in.
		const FName Had = Emote->GetWanted();
		const int32 Was = Emote->GetStateNumber();
		const EBSEmoteRefusal Talk = ServerEmote(P, FName(TEXT("talk")));
		Verdict(!Had.IsNone() && Talk == EBSEmoteRefusal::Unknown && Emote->GetWanted() == Had && Emote->GetStateNumber() == Was,
			FString::Printf(TEXT("talk, not on the list, said to %s in %s: %s"), *Who, *Had.ToString(), UBSEmoteComponent::RefusalName(Talk)));
		// One who walks: nobody emotes on the way. (Not one who rides: he is refused for his mount, and that is right too.)
		for (FBSAIPlayer& Walks : Players)
		{
			UBSEmoteComponent* Part = Walks.bOnline ? EmoteOf(Walks.Hero.Get()) : nullptr;
			const UCharacterMovementComponent* Move = Part ? Walks.Hero->GetCharacterMovement() : nullptr;
			const UBSMountComponent* Mount = Move ? Walks.Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
			if (Move && Move->IsMovingOnGround() && (!Mount || Mount->GetState() == EBSMountState::OnFoot) && Walks.Hero->GetVelocity().SizeSquared2D() > FMath::Square(100.0))
			{
				const int32 Before = Part->GetStateNumber();
				const EBSEmoteRefusal Why = ServerEmote(Walks, OnlineLaugh);
				Verdict(Why == EBSEmoteRefusal::Moving && Part->GetStateNumber() == Before, FString::Printf(TEXT("%s walks: %s"), *Walks.Entry.Identity.Name, UBSEmoteComponent::RefusalName(Why)));
				return;
			}
		}
		Verdict(false, TEXT("nobody walks with a body: not tried"));
		return;
	}
	if (What == TEXT("see") && Words.Num() == 3)
	{
		// The server's own line, then every client's (it waits there for the state named here).
		FString Asks;
		FString Others;
		if (!Words[2].Split(TEXT("/"), &Asks, &Others))
		{
			Asks = Words[2];
			Others = Words[2];
		}
		const FName Want = Asks == TEXT("none") ? FName() : FName(*Asks);
		const bool bYes = Emote->GetWanted() == Want;
		const FString Line = FString::Printf(TEXT("BSAINetEmoteSee %s server who='%s' want=%s state %d: emote=%s others=[%s]"), *Words[1], *Who, *Asks, Emote->GetStateNumber(),
			*Emote->GetWanted().ToString(), *OthersInEmotes(GetWorld(), Who));
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("%s yes"), *Line);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("%s NO"), *Line);
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			FBSNetRequests::Notify(It->Get(), EmoteSeeKind, FBSNetArgs().AddInt(Emote->GetStateNumber()).SetText(FString::Printf(TEXT("%s|%s|%s"), *Words[1], It->Get() == &From ? *Asks : *Others, *Who)));
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSAINetEmote server: NO, no such word: %s"), *FString::Join(Words, TEXT(" ")));
}

#endif
