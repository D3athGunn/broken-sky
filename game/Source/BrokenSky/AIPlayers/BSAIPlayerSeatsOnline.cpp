// The tests' words for the AI players' seats and sitting on a dedicated server (piece N of the online plan, lane gear,
// 12 Dec 2026). What the crowd does there by itself is elsewhere: who takes which seat in BSAIPlayerSeats.cpp, the steps
// of a seat and the word to the clients in BSAIPlayerController.cpp (TickSeat, TellSeat), the ground in
// BSAIPlayerEmotesOnline.cpp (ServerSit), and what a client shows in Quests/BSNetSeatComponent.cpp (lane light, piece I).
//
// The tests are Tools/Tests/online_aiplayers_sit_a.txt and _b.txt with online_aiplayers_sit_check.py. None of the words is
// in a public build, and a server that was not started for tests does not hear them. (On one that was, any joined client
// may say them, as every other test's words of the game.)

#include "BSAIPlayerSubsystem.h"

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build

#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSActionAnimator.h"
#include "BSEmoteComponent.h"
#include "BSGameSettings.h"
#include "BSHeroCharacter.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetRequests.h"
#include "BSNetSeatComponent.h"
#include "BSNetTools.h"
#include "BSPlayerKeys.h"
#include "BSQuestSettings.h"
#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"

// (Named apart from the other files' own, with which a unity build may join this one.)
namespace BSAISitTest
{
	/** A client's test to the server; the words are in the text. */
	const FName AskKind(TEXT("aiplayers.sit_test"));
	/** The server to every client: write your line about the test's AI player now. */
	const FName SeeKind(TEXT("aiplayers.sit_see"));
	/** The emotes' notice (BSAIPlayerEmotesOnline.cpp): whom BSAINetEmoteWatch's camera looks at. */
	const FName WatchKind(TEXT("aiplayers.emote_see"));
	const FName SitWord(TEXT("sit"));

	/** How long a client waits for what the server named before it writes what it has (seconds). */
	constexpr double WaitSeconds = 6.0;

	/** How often the server looks for what is asked before it says it has not come (four looks a second): he may have to
	 *  walk to his seat. */
	constexpr int32 MostLooks = 180;

	/** The lines this client has written, by their tags (its script waits for them). */
	TSet<FString> Written;

	/** The test's AI player and the seat the server last named, on this client. */
	FString WhoLast;
	FName SeatLast;

	UBSEmoteComponent* SitEmoteOf(const AActor* Hero)
	{
		return Hero ? Hero->FindComponentByClass<UBSEmoteComponent>() : nullptr;
	}

	/** This machine's body of that name: an AI player's; with bAnyBody also one that has no player state any more (a body
	 *  left behind is not "gone"). */
	ACharacter* BotByName(const UWorld* World, const FString& Name, bool bAnyBody = false)
	{
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			if ((bAnyBody || (State && State->IsABot())) && IBSHeroPawn::NameOf(*It) == Name)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** The clip of sitting his body plays now, asked of the body itself ("none": none of them). */
	FString SitClipOn(const ACharacter* Hero)
	{
		const USkeletalMeshComponent* Mesh = Hero ? Hero->GetMesh() : nullptr;
		const IBSActionAnimator* Anim = Mesh ? Cast<IBSActionAnimator>(Mesh->GetAnimInstance()) : nullptr;
		for (const TCHAR* Clip : { TEXT("SitSeat"), TEXT("SitSeatDown"), TEXT("SitSeatUp"), TEXT("Sit"), TEXT("SitDown"), TEXT("SitUp") })
		{
			if (Anim && Anim->IsActionPlaying(Clip))
			{
				return Clip;
			}
		}
		return Anim ? TEXT("none") : TEXT("no_body");
	}

	/** Where that clip plays on his body: its slot's name ("none": it does not play). A seat's belongs on the whole body. */
	FString SlotOfSitClip(const ACharacter* Hero)
	{
		const UAnimInstance* Anim = (Hero && Hero->GetMesh()) ? Hero->GetMesh()->GetAnimInstance() : nullptr;
		const FString Clip = SitClipOn(Hero);
		for (const FAnimMontageInstance* Each : Anim ? Anim->MontageInstances : TArray<FAnimMontageInstance*>())
		{
			if (Each && Each->IsActive() && Each->Montage && Each->Montage->SlotAnimTracks.Num() > 0 && Clip != TEXT("none"))
			{
				const FSlotAnimationTrack& Track = Each->Montage->SlotAnimTracks[0];
				const UAnimSequenceBase* Of = Track.AnimTrack.AnimSegments.Num() > 0 ? Track.AnimTrack.AnimSegments[0].GetAnimReference() : nullptr;
				if (Of && Of->GetName().EndsWith(Clip))
				{
					return Track.SlotName.ToString();
				}
			}
		}
		return TEXT("none");
	}

	/** What his body's own animation last noted of him: "saddle" or "foot". */
	const TCHAR* NotedOf(const ACharacter* Hero)
	{
		const UAnimInstance* Anim = (Hero && Hero->GetMesh()) ? Hero->GetMesh()->GetAnimInstance() : nullptr;
		const FBoolProperty* Note = Anim ? FindFProperty<FBoolProperty>(Anim->GetClass(), TEXT("bOnMount")) : nullptr;
		return !Note ? TEXT("none") : Note->GetPropertyValue_InContainer(Anim) ? TEXT("saddle") : TEXT("foot");
	}

	/** How far his body is raised from where a hero's body rests in his capsule (BSGameSettings, HeroMeshLocation), in cm:
	 *  measured on the body, whatever a component says it did. */
	double RaisedOf(const ACharacter* Hero)
	{
		return Hero->GetMesh()->GetRelativeLocation().Z - UBSGameSettings::Get()->HeroMeshLocation.Z;
	}

	/** The lift a hero of his legs has on this seat, as single player gives it (ABSAIPlayerController::TickSeat); 0 on no
	 *  seat of the level. */
	double LiftWanted(const ACharacter* Hero, const FBSQuestSeat* Row)
	{
		const UBSQuestSettings* Seats = UBSQuestSettings::Get();
		const IBSHeroPawn* Pawn = Cast<IBSHeroPawn>(Hero);
		return Row ? (Row->SeatHeight - Seats->SeatClipHeight * (Pawn ? Pawn->GetStrideScale() : 1.f)) * Seats->SeatFitShare : 0.0;
	}

	const FBSQuestSeat* RowOf(const UBSQuestSubsystem* Quests, FName Seat)
	{
		return (Quests && !Seat.IsNone()) ? Quests->GetSeats().FindByPredicate([Seat](const FBSQuestSeat& Each) { return Each.Id == Seat; }) : nullptr;
	}

	const TCHAR* WayWord(EBSSeatShownWay Way)
	{
		return Way == EBSSeatShownWay::Down ? TEXT("down") : Way == EBSSeatShownWay::Loop ? TEXT("loop") : Way == EBSSeatShownWay::Rise ? TEXT("rise")
			: Way == EBSSeatShownWay::Stop ? TEXT("stop") : TEXT("none");
	}

	/** Every other AI player this machine has on a seat or sitting on the ground, by the server's word: name:where, and on
	 *  a client how it shows him, the clip of sitting his body plays, how far his body is raised and how far it is to be.
	 *  Held together by online_aiplayers_sit_check.py. */
	FString OthersWhoSit(const UWorld* World, const FString& But)
	{
		TArray<FString> Others;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			const FString Name = (State && State->IsABot()) ? IBSHeroPawn::NameOf(*It) : FString();
			const UBSNetSeatComponent* Seat = Name.IsEmpty() ? nullptr : UBSNetSeatComponent::Of(*It);
			const UBSEmoteComponent* Emote = Name.IsEmpty() ? nullptr : SitEmoteOf(*It);
			const bool bSeat = Seat && !Seat->GetSeat().IsNone();
			const bool bGround = Emote && Emote->GetWanted() == SitWord;
			if (Name != But && (bSeat || bGround))
			{
				Others.Add(FString::Printf(TEXT("%s:%s:%s:%s:%.1f:%.1f"), *Name, bSeat ? *Seat->GetSeat().ToString() : TEXT("ground"),
					bSeat ? *FString(Seat->ShownWord()).Replace(TEXT(" "), TEXT("_")) : Emote->GetPhaseName(), *SitClipOn(*It), RaisedOf(*It),
					LiftWanted(*It, bSeat ? RowOf(UBSQuestSubsystem::Get(World), Seat->GetSeat()) : nullptr)));
			}
		}
		Others.Sort();
		return FString::Join(Others, TEXT(", "));
	}

	/** On a client: every AI player who stands still on his own feet here, with no seat and no seat's clip, while his body is
	 *  not at its rest on his capsule: name:raised. Nobody stays in this list (online_aiplayers_sit_check.py): a seat's share
	 *  left on a body, or taken off twice, stays for good. */
	FString OffRest(const UWorld* World)
	{
		TArray<FString> Who;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			const USkeletalMeshComponent* Mesh = It->GetMesh();
			const UBSNetSeatComponent* Seat = UBSNetSeatComponent::Of(*It);
			if (State && State->IsABot() && Mesh && Mesh->GetAttachParent() == It->GetRootComponent() && It->GetVelocity().SizeSquared() < 1.0
				&& !(Seat && (!Seat->GetSeat().IsNone() || !FMath::IsNearlyZero(Seat->GetShownLift()))) && !SitClipOn(*It).StartsWith(TEXT("SitSeat")) && FMath::Abs(RaisedOf(*It)) > 0.5)
			{
				Who.Add(FString::Printf(TEXT("%s:%.2f"), *IBSHeroPawn::NameOf(*It), RaisedOf(*It)));
			}
		}
		Who.Sort();
		return FString::Join(Who, TEXT(", "));
	}

	/** On a client: every AI player who is on his own feet here, with no seat and no sitting on the ground, while a clip of
	 *  sitting still plays on his body, with each montage of his: name:clip:seconds into it/its length:weight:playing. */
	FString LeftClips(const UWorld* World)
	{
		TArray<FString> Who;
		for (TActorIterator<ACharacter> It(World); It; ++It)
		{
			const APlayerState* State = It->GetPlayerState();
			const USkeletalMeshComponent* Mesh = It->GetMesh();
			const UAnimInstance* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
			const UBSNetSeatComponent* Seat = UBSNetSeatComponent::Of(*It);
			const UBSEmoteComponent* Emote = SitEmoteOf(*It);
			const FString Clip = (State && State->IsABot() && Anim) ? SitClipOn(*It) : FString(TEXT("none"));
			const bool bSits = (Seat && (!Seat->GetSeat().IsNone() || FCString::Strcmp(Seat->ShownWord(), TEXT("on his feet")) != 0)) || (Emote && (Emote->GetWanted() == SitWord || Emote->GetShown() == SitWord));
			if (bSits || Clip == TEXT("none") || Clip == TEXT("no_body"))
			{
				continue;
			}
			FString Montages;
			for (const FAnimMontageInstance* Each : Anim->MontageInstances)
			{
				if (Each && Each->Montage)
				{
					const TArray<FSlotAnimationTrack>& Tracks = Each->Montage->SlotAnimTracks;
					const UAnimSequenceBase* Of = (Tracks.Num() > 0 && Tracks[0].AnimTrack.AnimSegments.Num() > 0) ? Tracks[0].AnimTrack.AnimSegments[0].GetAnimReference() : nullptr;
					Montages += FString::Printf(TEXT("|%s:%.2f/%.2f:w%.2f:%s%s"), *GetNameSafe(Of), Each->GetPosition(), Each->Montage->GetPlayLength(), Each->GetWeight(),
						Each->IsPlaying() ? TEXT("plays") : TEXT("still"), Each->IsStopped() ? TEXT("_out") : TEXT(""));
				}
			}
			Who.Add(FString::Printf(TEXT("%s:%s:ended_%s:moves_%.0f:rendered_%d%s"), *IBSHeroPawn::NameOf(*It), *Clip, Seat ? WayWord(Seat->GetEndedWith()) : TEXT("no_part"), It->GetVelocity().Size2D(),
				Mesh->WasRecentlyRendered(0.2f) ? 1 : 0, *Montages));
		}
		Who.Sort();
		return FString::Join(Who, TEXT(", "));
	}

	struct FSeeAsked
	{
		TWeakObjectPtr<UWorld> World;
		FString Tag;
		/** A seat's id, "ground", "none" (on his feet) or "absent" (no body of his here). */
		FString Want;
		FString Who;
		double Asked = 0.0;
	};

	/** A client's look at the test's AI player: true when he is as the server named it, on his body too. */
	bool Look(const FSeeAsked& Asked, FString& OutLine)
	{
		UWorld* World = Asked.World.Get();
		const bool bAbsent = Asked.Want == TEXT("absent");
		const ACharacter* Hero = World ? BotByName(World, Asked.Who, bAbsent) : nullptr;
		if (!Hero)
		{
			OutLine = TEXT("he has no body here");
			return bAbsent;
		}
		const UBSNetSeatComponent* Seat = UBSNetSeatComponent::Of(Hero);
		const UBSEmoteComponent* Emote = SitEmoteOf(Hero);
		const FName On = Seat ? Seat->GetSeat() : FName();
		const FName Shown = Seat ? Seat->GetShownSeat() : FName();
		const FString Plays = SitClipOn(Hero);
		const double Raised = RaisedOf(Hero);
		UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(World);
		const FBSQuestSeat* Row = RowOf(Quests, On);
		const double Wanted = LiftWanted(Hero, Row);
		// Where the bottom of his capsule is beside the seat's point on this machine's ground: across, and over it (a whole
		// body in the air would be raised rightly in its capsule).
		const FVector Foot = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight());
		FVector Stand = Foot;
		float StandYaw = 0.f;
		const bool bStandKnown = Row && Quests->GetSeatPoint(On, Stand, StandYaw);
		const double Off = FVector::Dist2D(Foot, Stand);
		const double Over = Foot.Z - Stand.Z;
		const APlayerController* Own = World->GetFirstPlayerController();
		const APawn* Eye = Own ? Own->GetPawn() : nullptr;
		OutLine = FString::Printf(TEXT("seat=%s shown=%s word=%s began=%s ended=%s emote=%s phase=%s body_plays=%s on_slot=%s noted=%s raised=%.2f wanted=%.2f off_cm=%.0f over_cm=%.1f away_m=%.1f"),
			*On.ToString(), *Shown.ToString(), Seat ? *FString(Seat->ShownWord()).Replace(TEXT(" "), TEXT("_")) : TEXT("no_part"), Seat ? WayWord(Seat->GetBegunWith()) : TEXT("none"),
			Seat ? WayWord(Seat->GetEndedWith()) : TEXT("none"), Emote ? *Emote->GetWanted().ToString() : TEXT("no_part"), Emote ? Emote->GetPhaseName() : TEXT("none"), *Plays, *SlotOfSitClip(Hero), NotedOf(Hero), Raised, Wanted, Off, Over,
			Eye ? FVector::Dist(Eye->GetActorLocation(), Hero->GetActorLocation()) / 100.0 : -1.0);
		if (bAbsent || !Emote)
		{
			return false;
		}
		const bool bRaisedRight = FMath::Abs(Raised - Wanted) < 0.5;
		if (Asked.Want == TEXT("none"))
		{
			return On.IsNone() && Shown.IsNone() && Emote->GetWanted().IsNone() && Plays == TEXT("none") && bRaisedRight;
		}
		if (Asked.Want == TEXT("ground"))
		{
			return On.IsNone() && Emote->GetWanted() == SitWord && Emote->GetShown() == SitWord && Plays == TEXT("Sit") && bRaisedRight;
		}
		return bStandKnown && On == FName(*Asked.Want) && Shown == On && Plays == TEXT("SitSeat") && SlotOfSitClip(Hero) == TEXT("DefaultSlot") && bRaisedRight && Off < 25.0 && FMath::Abs(Over) < 8.0;
	}

	bool TickSee(const FSeeAsked& Asked)
	{
		UWorld* World = Asked.World.Get();
		if (!World)
		{
			return false;
		}
		FString Line;
		const bool bYes = Look(Asked, Line);
		const double Waited = World->GetTimeSeconds() - Asked.Asked;
		if (!bYes && Waited < WaitSeconds)
		{
			return true;
		}
		Written.Add(Asked.Tag);
		const FString Said = FString::Printf(TEXT("BSAINetSitSee %s client who='%s' want=%s: %s after=%.2f left_clip=[%s] off_rest=[%s] others=[%s]"), *Asked.Tag, *Asked.Who, *Asked.Want, *Line, Waited, *LeftClips(World), *OffRest(World), *OthersWhoSit(World, Asked.Who));
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("%s yes"), *Said);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("%s NO"), *Said);
		return false;
	}

	void SendTest(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() < 1 || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSit: want free <id> | seat <id> [race|rider] | ride | foot | look | up | ground | logout | ask | body | refused | yield <id> | yielded, on a client joined to a server started for tests"));
			return;
		}
		if (Args[0] == TEXT("ask"))
		{
			// What his client would not send, because it sees the seat taken: the request itself, for the AI player's seat.
			FBSNetRequests::Send(World, TEXT("quest.sit"), FBSNetArgs().AddName(SeatLast).AddInt(9001));
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetSit ask: the server is asked for %s, which %s has"), *SeatLast.ToString(), *WhoLast);
			return;
		}
		if (Args[0] == TEXT("look"))
		{
			// This window alone: his body has one update while he rides, as when somebody looks at him for a moment. The
			// script waits until he sits in the saddle here.
			static const FString LookTag(TEXT("look"));
			Written.Remove(LookTag);
			const TWeakObjectPtr<UWorld> Here(World);
			const double Asked = World->GetTimeSeconds();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Here, Asked](float)
			{
				UWorld* Now = Here.Get();
				if (!Now)
				{
					return false;
				}
				ACharacter* His = BotByName(Now, WhoLast);
				const UBSMountComponent* Mount = His ? His->FindComponentByClass<UBSMountComponent>() : nullptr;
				const bool bRides = Mount && Mount->GetState() == EBSMountState::Mounted && His->GetMesh();
				if (!bRides && Now->GetTimeSeconds() - Asked < 10.0)
				{
					return true;
				}
				if (bRides)
				{
					His->GetMesh()->TickAnimation(0.f, false);
				}
				const bool bYes = bRides && FCString::Strcmp(NotedOf(His), TEXT("saddle")) == 0;
				UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetSit look: %s rides here, his body's own note says %s yes"), *WhoLast, NotedOf(His));
				UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetSit look: %s %s here, his body's own note says %s NO"), *WhoLast, bRides ? TEXT("rides") : TEXT("does not ride"), NotedOf(His));
				Written.Add(LookTag);
				return false;
			}));
			if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(World->GetFirstPlayerController()))
			{
				Keys->HoldTestUntil([]() { return Written.Contains(LookTag); }, 0.01f, 12.f, TEXT("the look at the rider"),
					[]() { UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSit look: NO, the script went on")); });
			}
			return;
		}
		if (Args[0] == TEXT("body"))
		{
			// This window alone: his body is chosen and put in its place again while he sits, as when who he is comes after his
			// seat (a hero just come into view; with a delay that happens by itself). The seat's share is off it now, and is to
			// be on it again in the next line, and off it once, not twice, when he has risen.
			ABSHeroCharacter* His = nullptr;
			for (TActorIterator<ABSHeroCharacter> It(World); It && !His; ++It)
			{
				His = IBSHeroPawn::NameOf(*It) == WhoLast ? *It : nullptr;
			}
			const double Was = His ? RaisedOf(His) : 0.0;
			if (His)
			{
				const FVector Size = His->GetMesh()->GetRelativeScale3D();
				His->RefreshBody();
				His->GetMesh()->SetRelativeScale3D(Size);   // (the crowd's own height, which the crowd's dress gives him)
			}
			const double Now = His ? RaisedOf(His) : 0.0;
			const bool bYes = His && FMath::Abs(Was) > 1.0 && FMath::Abs(Now) < 0.01;
			const FString Line = FString::Printf(TEXT("%s, raised %.2f cm on his seat, is given his body again: raised %.2f cm (to show anything the first must be over 1 cm)"), *WhoLast, Was, Now);
			UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetSit body: %s yes"), *Line);
			UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetSit body: %s NO"), *Line);
			return;
		}
		FBSNetRequests::Send(World, AskKind, FBSNetArgs().SetText(FString::Join(Args, TEXT(" "))));
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetSit: a test's word to the server: %s"), *FString::Join(Args, TEXT(" ")));
	}

	void SendSee(const TArray<FString>& Args, UWorld* World)
	{
		if (Args.Num() != 2 || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSitSee: want <tag> <seat id|ground|none|way|gone>[/<what the other client has, if it is not the same: absent>], on a client joined to a server started for tests"));
			return;
		}
		FBSNetRequests::Send(World, AskKind, FBSNetArgs().SetText(FString::Printf(TEXT("see %s %s"), *Args[0], *Args[1])));
		// This window's script goes on once its own line is written (the server waits until he is there).
		if (IBSPlayerKeys* Keys = Cast<IBSPlayerKeys>(World->GetFirstPlayerController()))
		{
			const FString Tag = Args[0];
			Keys->HoldTestUntil([Tag]() { return Written.Contains(Tag); }, 0.01f, MostLooks * 0.25f + WaitSeconds + 5.f, FString::Printf(TEXT("the line %s"), *Tag),
				[Tag]() { UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSitSee %s: NO, no word of the server's came (the script went on)"), *Tag); });
		}
	}

	FAutoConsoleCommandWithWorldAndArgs GSit(TEXT("BSAINetSit"),
		TEXT("BSAINetSit free <id> | seat <id> [race|rider] | ride | foot | look | up | ground | logout | ask | body | refused | yield <id> | yielded: the server has whoever of the crowd sits on this seat of the level get up, sends an AI player to it, has one with a mount of his own ride and get off it, has him rise from it, has one who stands by himself sit on the ground as his step would, has him log out where he is, is asked for his seat by this player (and says that nobody got it), or sends him to a seat this player takes first (and says that he gave it up)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SendTest));
	FAutoConsoleCommandWithWorldAndArgs GSitSee(TEXT("BSAINetSitSee"),
		TEXT("BSAINetSitSee <tag> <seat id|ground|none|way|gone>[/absent]: the server and every client write where they have the test's AI player (his seat, how he is shown, the clip his body plays, how far it is raised), with yes or NO; /absent: every client but the asker has no body of him."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SendSee));

	/** Every client knows from now on whom the test is about, and its camera word too. */
	void TellWho(const UWorld* World, const FString& Who, FName Seat)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			FBSNetRequests::Notify(It->Get(), WatchKind, FBSNetArgs().AddInt(0).SetText(FString::Printf(TEXT("pick||%s"), *Who)));
			FBSNetRequests::Notify(It->Get(), SeeKind, FBSNetArgs().AddName(Seat).SetText(FString::Printf(TEXT("pick||%s"), *Who)));
		}
	}
}

void UBSAIPlayerSubsystem::RegisterSitTest()
{
	static bool bDone = false;
	if (bDone)
	{
		return;
	}
	bDone = true;
	FBSNetRequests::Handle(BSAISitTest::AskKind, [](APlayerController* From, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSAIPlayerSubsystem* Self = From ? Get(From) : nullptr;
		if (!Self || !Hero || !FBSNetTools::TestsAllowed())
		{
			FBSNetRequests::Refuse(From, BSAISitTest::AskKind, TEXT("a test's word, and this server was not started for tests: not heard"));
			return;
		}
		TArray<FString> Words;
		Args.Text.Left(200).ParseIntoArrayWS(Words);
		Self->RunSitTest(*From, *Hero, Words);
	});
	FBSNetRequests::HandleNotice(BSAISitTest::SeeKind, [](UWorld* World, const FBSNetArgs& Args)
	{
		TArray<FString> Parts;
		Args.Text.ParseIntoArray(Parts, TEXT("|"), false);
		if (!World || !FBSNetTools::TestsAllowed() || Parts.Num() != 3)
		{
			return;
		}
		BSAISitTest::WhoLast = Parts[2];
		BSAISitTest::SeatLast = Args.Name(0);
		if (!Parts[1].IsEmpty())
		{
			BSAISitTest::FSeeAsked Asked;
			Asked.World = World;
			Asked.Tag = Parts[0];
			Asked.Want = Parts[1];
			Asked.Who = Parts[2];
			Asked.Asked = World->GetTimeSeconds();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Asked](float) { return BSAISitTest::TickSee(Asked); }));
		}
	});
}

void UBSAIPlayerSubsystem::HoldTestPeople()
{
	// The crowd has business of its own for anyone who stands about (HoldTestRiders says which; 12 Dec 2026: the emotes'
	// dancer was called to a busier square while the second player was away). Each only ends his stay, so the two tests' own
	// people are given it back each tick, and no square asks for them.
	const int32 Held[] = { bEmoteTestHeld ? EmoteTestId : -1, bSitTestHeld ? SitTestId : -1 };
	for (const int32 Id : Held)
	{
		if (!Players.IsValidIndex(Id) || Players[Id].Activity == EBSAIActivity::LoggingOut)
		{
			continue;
		}
		FBSAIPlayer& P = Players[Id];
		P.TravelOrder = INDEX_NONE;
		P.TownRest = FMath::Max(P.TownRest, Now + 60.0);
		P.TownUntil = FMath::Max(P.TownUntil, Now + 60.0);
		if (P.Phase == 2)
		{
			P.PhaseEnd = FMath::Max(P.PhaseEnd, Now + 60.0);
		}
		// The emotes' one only stands (the sit's walks to his seats). Whatever else of the crowd's has him go all the same,
		// he stays, and the log says it: a group scene had called him 4.5 m away in the middle of his laugh.
		if (Id == EmoteTestId && bEmoteTestHeld && (P.Phase != 2 || P.Move != EBSAIMove::None || P.Gathering != INDEX_NONE))
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetEmote server hold: the crowd had %s go (phase %d, move %d, circle %d); he stays"),
				*P.Entry.Identity.Name, P.Phase, static_cast<int32>(P.Move), P.Gathering);
			LeaveGathering(P);
			P.Path.Reset();
			P.Move = EBSAIMove::None;
			P.Phase = 2;
			P.bArrived = false;
			P.Target = P.Pos;
			P.PhaseEnd = Now + 60.0;
		}
	}
}

void UBSAIPlayerSubsystem::RunSitTest(APlayerController& From, const APawn& Asker, const TArray<FString>& Words, int32 Looks)
{
	using namespace BSAISitTest;
	auto Verdict = [&Words](bool bYes, const FString& Line)
	{
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("BSAINetSit server %s: %s yes"), *Words[0], *Line);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("BSAINetSit server %s: %s NO"), *Words[0], *Line);
	};
	if (!bServerCrowd || !RunsCrowdHere() || Words.Num() < 1)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSit server: NO, no crowd runs here"));
		return;
	}
	const FString& What = Words[0];
	// What is not so yet is looked at again in a quarter of a second, MostLooks times at the most (the count is the server's
	// own: no word of the client's is read as it).
	auto LookAgain = [&From, &Words, Looks]() -> bool
	{
		if (Looks + 1 >= MostLooks)
		{
			return false;
		}
		const TWeakObjectPtr<APlayerController> WhoAsks(&From);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WhoAsks, Words, Looks](float)
		{
			UBSAIPlayerSubsystem* Self = WhoAsks.IsValid() ? Get(WhoAsks.Get()) : nullptr;
			if (Self && WhoAsks->GetPawn())
			{
				Self->RunSitTest(*WhoAsks, *WhoAsks->GetPawn(), Words, Looks + 1);
			}
			return false;
		}), 0.25f);
		return true;
	};
	// One of the crowd may have this seat by his own day's step: he gets up from it (one on his way there: once he sat).
	auto IsFree = [this](FName SeatId)
	{
		const FBSAISeat* Seat = LevelSeats.FindByPredicate([SeatId](const FBSAISeat& Each) { return Each.Id == SeatId; });
		if (Seat && Players.IsValidIndex(Seat->User))
		{
			FBSAIPlayer& User = Players[Seat->User];
			if (User.Pose == EBSAIPose::Sitting && User.PhaseEnd > Now)
			{
				User.PhaseEnd = Now;
			}
			return false;
		}
		return Seat != nullptr;
	};
	const UBSNetSeatComponent* AskerSeat = UBSNetSeatComponent::Of(&Asker);
	const FName AskerOn = AskerSeat ? AskerSeat->GetSeat() : FName();
	if (What == TEXT("free") && Words.Num() >= 2)
	{
		const bool bFree = IsFree(FName(*Words[1]));
		if (bFree || !LookAgain())
		{
			Verdict(bFree, FString::Printf(TEXT("nobody of the crowd has %s"), *Words[1]));
		}
		return;
	}
	if ((What == TEXT("seat") || What == TEXT("yield")) && Words.Num() >= 2)
	{
		if (!IsFree(FName(*Words[1])))
		{
			SitTestId = INDEX_NONE;
			if (LookAgain())
			{
				return;
			}
		}
		// The nearest who is free to sit goes there on his feet, as one whose step it is (SendToSeat: single player's hand). For
		// "yield" from 12 m at least, so that the player can sit down while he is on his way.
		FString Name;
		FName Seat;
		// (rider: the very one who has just ridden for the test.)
		const bool bRider = Words.Num() > 2 && Words[2] == TEXT("rider");
		const int32 OnlyId = bRider ? SitTestId : INDEX_NONE;
		if (bRider && !Players.IsValidIndex(OnlyId))
		{
			Verdict(false, TEXT("nobody has ridden for the test"));
			return;
		}
		SitTestId = INDEX_NONE;
		bSitTestHeld = What == TEXT("seat");
		const bool bSent = SendToSeat(FName(*Words[1]), (Words.Num() > 2 && !bRider) ? Words[2] : FString(), &Name, &Seat, &Asker, What == TEXT("yield") ? 1200.0 : 150.0, OnlyId);
		const int32 Index = bSent ? LevelSeats.IndexOfByPredicate([Seat](const FBSAISeat& Each) { return Each.Id == Seat; }) : INDEX_NONE;
		if (LevelSeats.IsValidIndex(Index))
		{
			SitTestId = LevelSeats[Index].User;
			SitTestSeat = Seat;
			SitTestGaveUp = NAME_None;
			Players[SitTestId].StepSeconds = 600.f;   // (he stays until the test is done with him)
			TellWho(GetWorld(), Name, Seat);
		}
		Verdict(LevelSeats.IsValidIndex(Index), FString::Printf(TEXT("%s goes to sit on %s"), Name.IsEmpty() ? TEXT("nobody") : *Name, *Words[1]));
		return;
	}
	if (What == TEXT("ground") || What == TEXT("ride"))
	{
		// The nearest who stands by himself with nothing else on his mind: his step is to sit where he is now, or (one with a
		// mount of his own) to wait in the saddle there.
		SitTestId = INDEX_NONE;
		double Best = FMath::Square(6000.0);
		for (const FBSAIPlayer& P : Players)
		{
			const UBSEmoteComponent* Emote = P.bOnline ? SitEmoteOf(P.Hero.Get()) : nullptr;
			const double Square = FVector::DistSquared2D(P.Pos, Asker.GetActorLocation());
			if (Emote && P.Phase == 2 && P.Move == EBSAIMove::None && P.Pose == EBSAIPose::Standing && !P.bWayPending && P.Gathering == INDEX_NONE && P.Party == INDEX_NONE && P.Seat == INDEX_NONE
				&& P.Activity != EBSAIActivity::LoggingOut && P.Activity != EBSAIActivity::Roam && !ABSAIPlayerController::IsDanceWord(P.Word)
				&& Emote->CheckCanBegin(SitWord) == EBSEmoteRefusal::None && Square < Best && !IsHeldByTest(P.Id) && (What == TEXT("ground") || (!P.MountId.IsNone() && !P.bMounted)))
			{
				Best = Square;
				SitTestId = P.Id;
			}
		}
		if (!Players.IsValidIndex(SitTestId))
		{
			if (What == TEXT("ride") && LookAgain())
			{
				return;
			}
			Verdict(false, TEXT("no AI player stands by himself within 60 m"));
			return;
		}
		FBSAIPlayer& P = Players[SitTestId];
		if (What == TEXT("ride"))
		{
			P.Word = NAME_None;
			P.bStayMounted = true;   // (the crowd's own rule puts him in the saddle, and "foot" has it get him off)
			bSitTestHeld = true;
			TellWho(GetWorld(), P.Entry.Identity.Name, FName());
			Verdict(true, FString::Printf(TEXT("%s, %.1f m from the asker, gets on his %s"), *P.Entry.Identity.Name, FMath::Sqrt(Best) / 100.0, *P.MountId.ToString()));
			return;
		}
		P.Activity = EBSAIActivity::Sit;
		P.Word = NAME_None;
		P.ArriveSituation = NAME_None;
		P.StepSeconds = 600.f;
		bSitTestHeld = true;
		P.SpotYaw = P.Yaw;
		ArriveHere(P);   // (the crowd's own end of a way: a step that is to sit, at a place with no seat for him)
		TellWho(GetWorld(), P.Entry.Identity.Name, FName());
		Verdict(P.Pose == EBSAIPose::Sitting, FString::Printf(TEXT("%s, %.1f m from the asker, is to sit on the ground"), *P.Entry.Identity.Name, FMath::Sqrt(Best) / 100.0));
		return;
	}
	if (!Players.IsValidIndex(SitTestId))
	{
		if (What == TEXT("see") && Words.Num() >= 3 && LookAgain())
		{
			return;   // (the seat he is to have is not free yet)
		}
		Verdict(false, TEXT("the test has no AI player (seat or ground first)"));
		return;
	}
	FBSAIPlayer& P = Players[SitTestId];
	const FString Who = P.Entry.Identity.Name;
	const UBSNetSeatComponent* Told = UBSNetSeatComponent::Of(P.Hero.Get());
	const FName On = Told ? Told->GetSeat() : FName();
	const FName His = LevelSeats.IsValidIndex(P.Seat) ? LevelSeats[P.Seat].Id : FName();
	if (What == TEXT("foot"))
	{
		const bool bRode = P.bMounted;
		P.bStayMounted = false;
		Verdict(bRode, FString::Printf(TEXT("%s rode, and gets off now"), *Who));
		return;
	}
	if (What == TEXT("up"))
	{
		bSitTestHeld = false;
		P.PhaseEnd = Now;   // his time there is over: he gets up, and goes on with his day
		Verdict(P.Pose == EBSAIPose::Sitting, FString::Printf(TEXT("%s's time on %s is over"), *Who, *His.ToString()));
		return;
	}
	if (What == TEXT("logout"))
	{
		// He leaves the world where he is: seated until he fades (a leaver near the gate may walk out instead: not here).
		bSitTestHeld = false;
		BeginLogout(P);
		if (P.bLeavingByGate)
		{
			LeaveByGateOrSeat(P, false);
		}
		Verdict(P.Activity == EBSAIActivity::LoggingOut && P.Pose == EBSAIPose::Sitting, FString::Printf(TEXT("%s logs out where he is, in %.0f s"), *Who, P.PhaseEnd - Now));
		return;
	}
	if (What == TEXT("refused"))
	{
		// After "ask": the player did not get the seat, and the AI player sits on it as before.
		Verdict(!On.IsNone() && On == His && AskerOn.IsNone() && P.Controller.IsValid() && P.Controller->IsOnSeat(),
			FString::Printf(TEXT("%s sits on %s still (the clients are told %s), the asking player's hero on %s"), *Who, *His.ToString(), *On.ToString(), *AskerOn.ToString()));
		return;
	}
	if (What == TEXT("yielded"))
	{
		// After "yield": the player sits on the very seat this one walked to, this one gave that seat up to a player, and nobody
		// of the crowd is on it or at it.
		int32 There = 0;
		const FBSAISeat* Seat = LevelSeats.FindByPredicate([AskerOn](const FBSAISeat& Each) { return Each.Id == AskerOn; });
		for (const FBSAIPlayer& Other : Players)
		{
			There += (Seat && Other.bOnline && Other.Hero.IsValid() && FVector::DistSquared2D(Other.Hero->GetActorLocation(), Seat->Stand) < FMath::Square(static_cast<double>(Settings->SeatBlockedRadius))) ? 1 : 0;
		}
		Verdict(Seat && AskerOn == SitTestSeat && SitTestGaveUp == SitTestSeat && Seat->User == INDEX_NONE && His != AskerOn && On != AskerOn && There == 0,
			FString::Printf(TEXT("the player's hero sits on %s; %s, who walked to %s, has %s (given up to a player: %s); %d of the crowd at it"), *AskerOn.ToString(), *Who,
				*SitTestSeat.ToString(), *His.ToString(), *SitTestGaveUp.ToString(), There));
		return;
	}
	if (What == TEXT("see") && Words.Num() == 3)
	{
		// The server's own line, then every client's (it waits there for what is named here).
		FString Asks;
		FString Others;
		if (!Words[2].Split(TEXT("/"), &Asks, &Others))
		{
			Asks = Words[2];
			Others = Words[2];
		}
		const UBSEmoteComponent* Emote = SitEmoteOf(P.Hero.Get());
		const bool bOnSeat = P.Controller.IsValid() && P.Controller->IsOnSeat();
		const FName Emotes = Emote ? Emote->GetWanted() : FName();
		const bool bGone = Asks == TEXT("gone");
		const bool bYes = bGone ? (!P.bOnline && !P.Hero.IsValid())
			: Asks == TEXT("way") ? (His == SitTestSeat && !His.IsNone() && P.Phase == 1 && P.Move != EBSAIMove::None && !bOnSeat && On.IsNone())
			: Asks == TEXT("none") ? (Emote && On.IsNone() && !bOnSeat && Emotes.IsNone() && P.Pose != EBSAIPose::Sitting)
			: Asks == TEXT("ground") ? (On.IsNone() && !bOnSeat && Emotes == SitWord && P.Pose == EBSAIPose::Sitting)
			: (On == FName(*Asks) && His == On && bOnSeat && Emotes.IsNone());
		if (!bYes && LookAgain())
		{
			return;   // (he walks to his seat, or has still to get up)
		}
		const FString Line = FString::Printf(TEXT("BSAINetSitSee %s server who='%s' want=%s: seat=%s his=%s on_seat=%d emote=%s body=%d others=[%s]"), *Words[1], *Who, *Asks, *On.ToString(), *His.ToString(),
			bOnSeat ? 1 : 0, *Emotes.ToString(), P.Hero.IsValid() ? 1 : 0, *OthersWhoSit(GetWorld(), Who));
		UE_CLOG(bYes, LogBrokenSky, Display, TEXT("%s yes"), *Line);
		UE_CLOG(!bYes, LogBrokenSky, Error, TEXT("%s NO"), *Line);
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			// (On his way to a seat, "way": on his feet for a client.)
			const FString Want = bGone ? FString(TEXT("absent")) : Asks == TEXT("way") ? FString(TEXT("none")) : (It->Get() == &From ? Asks : Others);
			FBSNetRequests::Notify(It->Get(), SeeKind, FBSNetArgs().AddName(On).SetText(FString::Printf(TEXT("%s|%s|%s"), *Words[1], *Want, *Who)));
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSAINetSit server: NO, no such word: %s"), *FString::Join(Words, TEXT(" ")));
}

#endif
