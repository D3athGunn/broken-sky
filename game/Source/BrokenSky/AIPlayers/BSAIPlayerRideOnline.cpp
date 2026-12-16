// The AI players' riding and gliding online (piece N of the online plan, lane fx, 12 Dec 2026; the plan is on the wiki
// page tech-online). Piece F is in BSAIPlayerOnline.cpp.
//
// On a server an AI player gets on and off by the server's own choice: the crowd's own rules (SyncMount, WantsRide) on
// the mount component of his hero, as in single player. What the clients see is the hero's replicated mount
// (UBSNetHeroComponent), which every client already shows for another player's hero: getting on, the seat, getting off,
// and at once in the saddle for one who was riding before that client saw him. TellRiders keeps the two the same: at the
// end of the crowd's tick, before the frame's sending, so the mount and his new place go together. No client asks for
// anything here: a cheater has nothing to send.
//
// The wing goes the same way: the crowd's own glide (FlyGlide) on the glide component of his hero, and TellGliders puts it
// in the hero's replicated wing each tick while he is in the air: that he glides, his bank, dive and flare, and how it
// ended. A client shows him under the open wing and moves him by the server's word alone.
//
// A joined client dresses a body that is in the saddle already (one who was riding when he came near). The mount part
// puts his mesh back as it was when he got on, which was before he was dressed: HandleClientMount gives him his own
// height again in that same moment.
//
// The test word BSAINetRide (not in a public build, and heard only by a server started for tests) puts the nearest AI
// players in the saddle and takes them off it, or sends some off the Leap under the wing, and holds the server's riders and
// gliders against every client's own: the same people on the same mounts, or under the open wing, at the same places. The
// tests are online_aiplayers_ride and online_aiplayers_wing (Tools/Tests, each with an _a.txt, a _b.txt and a _check.py).

#include "BSAIPlayerSubsystem.h"
#include "BSAIPlayerController.h"
#include "BSAIPlayerSettings.h"
#include "BSGameSettings.h"
#include "BSGlideComponent.h"
#include "BSHeroCharacter.h"
#include "BSHeroPawn.h"
#include "BSMountComponent.h"
#include "BSNet.h"
#include "BSNetHeroComponent.h"
#include "BSNetRequests.h"
#include "BSNetTools.h"
#include "BrokenSky.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

// ------------------------------------------------------------------------------------------------ the server

void UBSAIPlayerSubsystem::TellRiders()
{
	if (!Settings->bRideOnServer)
	{
		return;   // everybody walks: nothing to tell
	}
	for (const FBSAIPlayer& P : Players)
	{
		ABSHeroCharacter* Hero = P.bOnline ? P.Hero.Get() : nullptr;
		const UBSMountComponent* Mount = Hero ? Hero->GetMountComponent() : nullptr;
		if (!Mount)
		{
			continue;
		}
		// (Against the fields themselves that are sent, not a note of what was last told: whatever else changed one of them,
		// the next tick puts it right.)
		UBSNetHeroComponent* Net = Hero->FindComponentByClass<UBSNetHeroComponent>();
		const FName Rides = Mount->HasMount() ? Mount->GetSpec().Id : FName();
		const bool bOff = Mount->GetState() == EBSMountState::GettingOff;
		bool bSentOff = false;
		const FName Sent = Net ? Net->GetSentMount(bSentOff) : Rides;
		if (Net && (Sent != Rides || bSentOff != bOff) && Net->ServerShowCrowdMount())
		{
			ToldOn += (Sent.IsNone() && !Rides.IsNone()) ? 1 : 0;
			ToldOff += (bOff && !bSentOff) ? 1 : 0;
		}
	}
}

void UBSAIPlayerSubsystem::TellGliders()
{
	if (!Settings->bGlideOnServer)
	{
		return;   // nobody takes the wing: nothing to tell
	}
	for (FBSAIPlayer& P : Players)
	{
		ABSHeroCharacter* Hero = P.bOnline ? P.Hero.Get() : nullptr;
		const UBSGlideComponent* Glide = Hero ? Hero->GetGlideComponent() : nullptr;
		const bool bGlides = Glide && Glide->IsGliding();
		if (!bGlides && !P.bToldGliding)
		{
			continue;   // (nearly everybody, nearly always: no search for his net part)
		}
		UBSNetHeroComponent* Net = Hero ? Hero->FindComponentByClass<UBSNetHeroComponent>() : nullptr;
		const bool bSent = Net && Net->IsGlidingOnServer();
		const bool bTell = Net && (bGlides || bSent);
		const bool bTold = !bTell || Net->ServerShowCrowdGlide();
		if (bTell && bTold)
		{
			ToldWingOn += (bGlides && !bSent) ? 1 : 0;
			ToldWingOff += (!bGlides && bSent) ? 1 : 0;
		}
		// (A close the net part refused is asked for again the next tick: no wing is left open on the clients.)
		P.WingTurnedAt = (bTell && bGlides != bSent) ? Now : P.WingTurnedAt;
		P.bToldGliding = bGlides || !bTold;
	}
}

// ------------------------------------------------------------------------------------------------ a joined client

void UBSAIPlayerSubsystem::HandleClientMount(EBSMountState NewState, FName)
{
	if (NewState != EBSMountState::OnFoot)
	{
		return;
	}
	for (auto It = ClientDressedInSaddle.CreateIterator(); It; ++It)
	{
		ACharacter* Hero = It.Key().Get();
		UBSMountComponent* Mount = Hero ? Hero->FindComponentByClass<UBSMountComponent>() : nullptr;
		if (Mount && Mount->HasMount())
		{
			continue;
		}
		if (Hero && Hero->GetMesh())
		{
			// (The mount part gave him back the size he had when he got on, and that was before he was dressed.)
			Hero->GetMesh()->SetRelativeScale3D(FVector(UBSGameSettings::Get()->HeroMeshScale * It.Value()));
		}
		if (Mount)
		{
			// His own height is his now, and his next ride keeps it by itself.
			Mount->OnStateChanged.RemoveDynamic(this, &UBSAIPlayerSubsystem::HandleClientMount);
		}
		It.RemoveCurrent();
	}
}

void UBSAIPlayerSubsystem::NoteDressedInSaddle(ACharacter& Hero, float Height)
{
	UBSMountComponent* Mount = Hero.FindComponentByClass<UBSMountComponent>();
	if (Mount && Mount->HasMount())
	{
		// (Those whose bodies went away in the saddle leave the list here.)
		for (auto It = ClientDressedInSaddle.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		Mount->OnStateChanged.AddUniqueDynamic(this, &UBSAIPlayerSubsystem::HandleClientMount);
		ClientDressedInSaddle.Add(&Hero, Height);
	}
}

// ------------------------------------------------------------------------------------------------ the test word

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build

namespace
{
	/** A client's test word to the server's crowd, and the server's word on its riders to every client. */
	const FName RideTestKind(TEXT("aiplayers.ridetest"));
	const FName RideSeenKind(TEXT("aiplayers.riders"));
	/** The server's word names at most so many (a notice's text has a ceiling). */
	constexpr int32 MostRidersTold = 20;
	/** In a row of that word, in the place of his mount's state (EBSMountState, 0 to 3): he glides. */
	constexpr int32 UnderTheWing = 4;
	/** A client holds the word against its own bodies for so long: what it shows is the server's a moment ago. */
	constexpr double RideWordSeconds = 4.0;
	/** One who moves is looked for where this client showed him so long back too: a lost word is sent again and comes late,
	 *  and he has ridden on by then (a run with 5 percent loss, 12 Dec 2026). */
	constexpr double RidePastSeconds = 1.5;

	FVector FeetOf(const ACharacter& Hero)
	{
		return Hero.GetActorLocation() - FVector(0.0, 0.0, Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	}

	/** Is his body where his state says? Under the wing: the wing is open and shown. On a mount: the mount's own mesh stands on his capsule, and his body is on its saddle,
	 *  where the stable seats him (3 cm). On foot: his body is on his capsule again, where it stands for a walker (3 cm), and
	 *  no mount's mesh is left. Empty when right. */
	FString BodyFault(const ACharacter& Hero, const UBSMountComponent& Mount, bool bGlides = false, bool bWingOpen = false)
	{
		if (bGlides)
		{
			return bWingOpen ? FString() : TEXT(" with no open wing shown");
		}
		const USkeletalMeshComponent* Body = Hero.GetMesh();
		const USceneComponent* Parent = Body ? Body->GetAttachParent() : nullptr;
		if (Mount.HasMount())
		{
			const USkeletalMeshComponent* Under = Cast<USkeletalMeshComponent>(Parent);
			const bool bRight = Under && Under->GetOwner() == &Hero && Under->GetAttachParent() == Hero.GetCapsuleComponent() && Under->GetSkeletalMeshAsset()
				&& FSoftObjectPath(Under->GetSkeletalMeshAsset()) == Mount.GetSpec().Mesh;
			if (!bRight || Body->GetAttachSocketName() != Mount.GetSpec().RiderSocket || !Under->DoesSocketExist(Mount.GetSpec().RiderSocket))
			{
				return TEXT(" with no mount shown under him");
			}
			const double Slid = FVector::Dist(Body->GetRelativeLocation(), FVector(Mount.GetSpec().RiderLocation));
			return Slid <= 3.0 ? FString() : FString::Printf(TEXT(" with his body %.0f cm off the saddle"), Slid);
		}
		TInlineComponentArray<USkeletalMeshComponent*> Meshes(&Hero);
		for (const USkeletalMeshComponent* Mesh : Meshes)
		{
			if (Mesh != Body && Mesh->GetName().StartsWith(TEXT("MountMesh")))
			{
				return TEXT(" with his mount still shown");
			}
		}
		if (!Body || Parent != Hero.GetCapsuleComponent())
		{
			return TEXT(" with his body still off his capsule");
		}
		const double Off = FVector::Dist(Body->GetRelativeLocation(), Hero.GetBaseTranslationOffset());
		return Off <= 3.0 ? FString() : FString::Printf(TEXT(" with his body %.0f cm from where it stands"), Off);
	}

	/** Did this client show him riding along: half a metre or more in its looks at him, and no one step most of the way? */
	bool RodeAlong(const TArray<FBSAIRideShown>& Past)
	{
		double Way = 0.0;
		double Longest = 0.0;
		for (int32 Index = 1; Index < Past.Num(); ++Index)
		{
			const double Step = FVector::Dist(Past[Index - 1].Feet, Past[Index].Feet);
			Way += Step;
			Longest = FMath::Max(Longest, Step);
		}
		return Way >= 50.0 && Longest <= 0.5 * Way;
	}

	const TCHAR* WordOf(EBSMountState State)
	{
		return State == EBSMountState::GettingOn ? TEXT(" getting on") : State == EBSMountState::GettingOff ? TEXT(" getting off") : TEXT("");
	}

	/** This machine's bodies of the server's bots, by name. */
	void BotsHere(const UWorld* World, TMap<FString, ABSHeroCharacter*>& Out)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		for (int32 Index = 0; GameState && Index < GameState->PlayerArray.Num(); ++Index)
		{
			const APlayerState* State = GameState->PlayerArray[Index];
			ABSHeroCharacter* Hero = (State && State->IsABot()) ? State->GetPawn<ABSHeroCharacter>() : nullptr;
			if (Hero && Hero->GetPlayerState() == State)
			{
				Out.Add(Hero->Identity.Name, Hero);
			}
		}
	}
}

void UBSAIPlayerSubsystem::RegisterRideWords()
{
	// (Heard only by a server started for tests, -BSNetTests: on any other one no player puts anybody on a mount.)
	FBSNetRequests::Handle(RideTestKind, [](APlayerController* From, APawn* Hero, const FBSNetArgs& Args)
	{
		UBSAIPlayerSubsystem* Self = From ? Get(From->GetWorld()) : nullptr;
		if (!Self || !Hero || !FBSNetTools::TestsAllowed() || !Self->bServerCrowd)
		{
			FBSNetRequests::Refuse(From, RideTestKind, TEXT("a test's word, and this server was not started for tests or runs no crowd: not heard"));
			return;
		}
		Self->RunRideTest(*Hero, Args.Text);
	});
	FBSNetRequests::HandleNotice(RideSeenKind, [](UWorld* World, const FBSNetArgs& Args)
	{
		if (UBSAIPlayerSubsystem* Self = FBSNetTools::TestsAllowed() ? Get(World) : nullptr)
		{
			Self->TakeRideWord(Args.Text);
		}
	});
}

void UBSAIPlayerSubsystem::RunRideTest(const APawn& Asker, const FString& Words)
{
	TArray<FString> Args;
	Words.ParseIntoArrayWS(Args);
	const FString Verb = Args.IsValidIndex(0) ? Args[0] : FString();
	if (Verb == TEXT("refused"))
	{
		// The crowd's calls on the asking player's own hero: each must say no and change nothing of him.
		UBSNetHeroComponent* Net = Asker.FindComponentByClass<UBSNetHeroComponent>();
		const FString Before = Net ? Net->DescribeState() : FString();
		const bool bTaken = !Net || Net->ServerShowCrowdMount() || Net->ServerShowCrowdGlide();
		const bool bSame = Net && Net->DescribeState() == Before;
		if (bTaken || !bSame)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide refused (server): NO, the crowd's calls on %s, a player's hero: %s, %s"), *IBSHeroPawn::NameOf(&Asker), bTaken ? TEXT("taken") : TEXT("refused"), bSame ? TEXT("unchanged") : TEXT("changed"));
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide refused (server): yes, each of the crowd's calls on %s, a player's hero, is refused and he is unchanged (%s)"), *IBSHeroPawn::NameOf(&Asker), *Before);
		return;
	}
	if (Verb == TEXT("saddle"))
	{
		const int32 Count = Args.IsValidIndex(1) ? FCString::Atoi(*Args[1]) : 0;
		const FVector Eye = Asker.GetActorLocation();
		TArray<int32> Chosen;
		const int32 Asked = SaddleNear(Count, Args.IsValidIndex(2) ? FName(*Args[2]) : FName(), &Eye, &Chosen);
		FString Names;
		for (const int32 Id : Chosen)
		{
			TestRiders.AddUnique(Id);
			Names += FString::Printf(TEXT("%s%s on %s"), Names.IsEmpty() ? TEXT("") : TEXT(", "), *Players[Id].Entry.Identity.Name, *Players[Id].MountId.ToString());
		}
		if (Asked < Count)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide saddle (server): NO, only %d of %d AI players with a mount stand near %s: %s"), Asked, Count, *IBSHeroPawn::NameOf(&Asker), *Names);
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide saddle (server): %d AI players near %s get on their own mounts: %s"), Asked, *IBSHeroPawn::NameOf(&Asker), *Names);
	}
	else if (Verb == TEXT("glide"))
	{
		const int32 Count = Args.IsValidIndex(1) ? FCString::Atoi(*Args[1]) : 0;
		if (Count < 1 || Graph.GlidePath.Num() < 2)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide glide (server): NO, want a number from 1, and a glide line in this level (%d points here)"), Graph.GlidePath.Num());
			return;
		}
		if (!RideWaits.IsEmpty())
		{
			// (They wait for the gliders of the last run by their number in it.)
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide glide (server): NO, %d looks at the last run's gliders are still to come"), RideWaits.Num());
			return;
		}
		TestGliders.Reset();
		const int32 Sent = SendGliders(Count, &TestGliders);
		FString Names;
		for (const int32 Id : TestGliders)
		{
			Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + Players[Id].Entry.Identity.Name;
		}
		if (Sent < Count)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide glide (server): NO, only %d of %d AI players take the wing at the Leap: %s"), Sent, Count, *Names);
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide glide (server): %d AI players take the wing at the Leap (%s; the line ends at %s): %s"), Sent, *Graph.GlidePath[0].ToCompactString(), *Graph.GlidePath.Last().ToCompactString(), *Names);
	}
	else if (Verb == TEXT("bench"))
	{
		// (Only where the sit is open: until then nobody sits on a server.)
		const int32 Id = SaddleFromSeat(Asker.GetActorLocation(), false);
		if (Id == INDEX_NONE)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide bench (server): NO, no AI player with a body sits on a seat"));
			return;
		}
		TestRiders.AddUnique(Id);
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide bench (server): %s gets up from his seat and on his %s"), *Players[Id].Entry.Identity.Name, *Players[Id].MountId.ToString());
	}
	else if (Verb == TEXT("off"))
	{
		for (const int32 Id : TestRiders)
		{
			Players[Id].bStayMounted = false;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide off (server): the %d test riders get off"), TestRiders.Num());
	}
	else if (Verb == TEXT("again"))
	{
		// Off and straight on again: his mount part gets him off, and the crowd, which still wants him in the saddle, puts him
		// back on it in the next tick after it. Between two messages to a client he is never on foot.
		int32 Off = 0;
		for (const int32 Id : TestRiders)
		{
			UBSMountComponent* Mount = Players[Id].Hero.IsValid() ? Players[Id].Hero->GetMountComponent() : nullptr;
			if (Mount && Mount->GetState() == EBSMountState::Mounted)
			{
				Mount->Dismount();
				++Off;
			}
		}
		if (Off < TestRiders.Num())
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide again (server): NO, only %d of the %d test riders sat in the saddle"), Off, TestRiders.Num());
			return;
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide again (server): the %d test riders get off and straight on again"), Off);
	}
	else if (Verb == TEXT("go"))
	{
		SendTestRider(Asker);
	}
	else if (Verb == TEXT("count") && Args.IsValidIndex(1))
	{
		// Every client counts at this one moment, whatever its own script's clock says.
		TellEveryClient(TEXT("count;") + Args[1]);
	}
	else if (Verb == TEXT("see") && Args.IsValidIndex(2) && (Args[2].StartsWith(TEXT("air=")) || Args[2].StartsWith(TEXT("down="))))
	{
		// Not now: when the test's n-th glider (from 1) is in the air near this hero, or down (TickRideWaits).
		FBSAIRideWait& Wait = RideWaits.AddDefaulted_GetRef();
		Wait.Asker = &Asker;
		Wait.bInTheAir = Args[2].StartsWith(TEXT("air="));
		Wait.Glider = FCString::Atoi(*Args[2].RightChop(Wait.bInTheAir ? 4 : 5)) - 1;
		Wait.GiveUpAt = Now + 60.0;
		Wait.Args = Args;
		Wait.Args.RemoveAt(2);
	}
	else if (Verb == TEXT("see") && Args.IsValidIndex(1))
	{
		SendRideWord(Asker, Args);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide (server): no such word: %s"), *Words);
	}
}

int32 UBSAIPlayerSubsystem::SaddleFromSeat(const FVector& Eye, bool bOldWay)
{
	FBSAIPlayer* Best = nullptr;
	for (FBSAIPlayer& P : Players)
	{
		const ABSAIPlayerController* Controller = P.bOnline && P.Hero.IsValid() ? P.Controller.Get() : nullptr;
		if (Controller && Controller->IsSeatedOnSeat() && P.Phase == 2 && (!Best || FVector::DistSquared2D(P.Pos, Eye) < FVector::DistSquared2D(Best->Pos, Eye)))
		{
			Best = &P;
		}
	}
	if (!Best)
	{
		return INDEX_NONE;
	}
	if (Best->MountId.IsNone())
	{
		Best->MountId = TEXT("RidingHorse");   // (the test's: not everybody has a mount of his own)
	}
	// As when his next step is a ride that begins at the bench: the seat lets him go, so he begins to rise, and the mount is
	// asked for in the same moment.
	ReleaseSeat(*Best);
	Best->Pose = EBSAIPose::Standing;
	Best->bStayMounted = true;
	Best->PhaseEnd = FMath::Max(Best->PhaseEnd, Now + 120.0);
	if (bOldWay)
	{
		Best->Hero->GetMountComponent()->MountById(Best->MountId);
	}
	return Best->Id;
}

void UBSAIPlayerSubsystem::CommandBenchRide(const TArray<FString>& Args, UWorld* World)
{
	UBSAIPlayerSubsystem* Self = Get(World);
	const FString Verb = Args.IsValidIndex(0) ? Args[0] : FString();
	const ACharacter* Player = Self ? Self->PlayerHero.Get() : nullptr;
	if (!Player || !FBSNet::IsSinglePlayer(World))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIBenchRide: NO, only in single player with a hero"));
		return;
	}
	if (Verb == TEXT("on") || Verb == TEXT("old"))
	{
		Self->TestBench = Self->SaddleFromSeat(Player->GetActorLocation(), Verb == TEXT("old"));
		if (Self->TestBench == INDEX_NONE)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAIBenchRide %s: NO, no AI player with a body sits on a seat"), *Verb);
			return;
		}
		const FBSAIPlayer& P = Self->Players[Self->TestBench];
		UE_LOG(LogBrokenSky, Display, TEXT("BSAIBenchRide %s: %s gets up from his seat and on his %s"), *Verb, *P.Entry.Identity.Name, *P.MountId.ToString());
		return;
	}
	if (!Self->Players.IsValidIndex(Self->TestBench) || !Self->Players[Self->TestBench].Hero.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAIBenchRide %s: NO, nobody was put from a seat into the saddle, or his body is gone"), *Verb);
		return;
	}
	FBSAIPlayer& P = Self->Players[Self->TestBench];
	if (Verb == TEXT("off"))
	{
		P.bStayMounted = false;
		return;
	}
	if (Verb == TEXT("saddle") || Verb == TEXT("foot"))
	{
		// In the saddle, or on his feet: his body where that puts it (BodyFault), and he, or his mount, on the ground. With the
		// word "fault" behind it: his body must be in the wrong place (the control, the old way).
		const bool bWantFault = Args.IsValidIndex(1) && Args[1] == TEXT("fault");
		const UBSMountComponent* Mount = P.Hero->GetMountComponent();
		const EBSMountState Want = Verb == TEXT("saddle") ? EBSMountState::Mounted : EBSMountState::OnFoot;
		const FString Fault = BodyFault(*P.Hero, *Mount);
		const FVector Feet = FeetOf(*P.Hero);
		FVector Ground = Feet;
		const bool bGround = Self->TraceGroundNear(Feet, static_cast<float>(Feet.Z), Ground);
		const double Over = Feet.Z - Ground.Z;
		// (The ground here is the land: the paving beside a bench lies up to 18 cm over it, and he and his mount stand on that.)
		const bool bRight = Mount->GetState() == Want && Fault.IsEmpty() && bGround && FMath::Abs(Over) <= 30.0;
		const bool bYes = bWantFault ? (Mount->GetState() == Want && !Fault.IsEmpty()) : bRight;
		const FString Line = FString::Printf(TEXT("BSAIBenchRide %s%s: %s, %s%s%s, %.0f cm over the ground"), *Verb, bWantFault ? TEXT(" fault") : TEXT(""), *P.Entry.Identity.Name,
			Mount->HasMount() ? *(TEXT("on ") + Mount->GetSpec().Id.ToString()) : TEXT("on foot"), WordOf(Mount->GetState()), Fault.IsEmpty() ? TEXT(" with his body in its place") : *Fault, Over);
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s yes"), *Line);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s NO"), *Line);
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSAIBenchRide: want on | old | off | saddle [fault] | foot"));
}

void UBSAIPlayerSubsystem::TickRideWaits()
{
	// A look at a glider by the clock comes too late when a client took long to load the green (12 Dec 2026: 4 s, and each
	// had landed half a second before). So the server asks when it is so: he is in the air within 45 m of the hero who
	// asked, or he has come down there by a landing, out of the air, a second and a half ago.
	for (int32 Index = 0; Index < RideWaits.Num(); ++Index)
	{
		FBSAIRideWait& Wait = RideWaits[Index];
		const APawn* Asker = Wait.Asker.Get();
		const int32 Id = TestGliders.IsValidIndex(Wait.Glider) ? TestGliders[Wait.Glider] : INDEX_NONE;
		const FBSAIPlayer* P = Players.IsValidIndex(Id) ? &Players[Id] : nullptr;
		const UBSGlideComponent* Glide = P && P->Hero.IsValid() ? P->Hero->GetGlideComponent() : nullptr;
		const bool bAir = Glide && Glide->IsGliding();
		const bool bNear = Asker && Glide && FVector::Dist2D(P->Hero->GetActorLocation(), Asker->GetActorLocation()) < 4500.0;
		Wait.bWasInTheAir |= bAir;
		const bool bLanded = Glide && !bAir && Wait.bWasInTheAir && Glide->GetLastReport().Reason == EBSGlideEnd::Landed;
		// (Near as he touched down: he may walk on in the second and a half.)
		const bool bSo = Wait.bInTheAir ? bAir && bNear : bLanded && (bNear || Wait.SoSince >= 0.0);
		Wait.SoSince = !bSo ? -1.0 : Wait.SoSince < 0.0 ? Now : Wait.SoSince;
		if (bSo && Now - Wait.SoSince >= (Wait.bInTheAir ? 0.25 : 1.5))
		{
			const TArray<FString> Args = Wait.Args;
			RideWaits.RemoveAt(Index--);
			SendRideWord(*Asker, Args, Id);
		}
		else if (Now >= Wait.GiveUpAt || !Asker)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide see %s (server): NO, the test's glider %d was never %s near the hero who asked"), Wait.Args.IsValidIndex(1) ? *Wait.Args[1] : TEXT("?"),
				Wait.Glider + 1, Wait.bInTheAir ? TEXT("in the air") : TEXT("down"));
			RideWaits.RemoveAt(Index--);
		}
	}
}

void UBSAIPlayerSubsystem::HoldTestRiders()
{
	// The crowd has business of its own for anyone who stands: a house elsewhere, a circle of talkers, a busier square
	// (12 Dec 2026: two of a test's five had walked off before the test looked). Each of these only ends his stay, so the
	// test's own riders are given it back each tick, and count as riders in their town.
	for (const int32 Id : TestRiders)
	{
		FBSAIPlayer& P = Players[Id];
		P.PhaseEnd = FMath::Max(P.PhaseEnd, Now + 60.0);
		P.TravelOrder = INDEX_NONE;
		P.TownDo = EBSAITownDo::Ride;
	}
}

void UBSAIPlayerSubsystem::SendTestRider(const APawn& Asker)
{
	// The test's rider nearest the hero who asked rides off by the crowd's own way of riding across a town (BeginTownStep),
	// to the nearest place 60 m or more away. (The nearest one, so that he is still in sight when the test looks: one who
	// stood at the market's far edge was 80 m off by then, 12 Dec 2026.)
	int32 Goer = INDEX_NONE;
	for (int32 Index = 0; Index < TestRiders.Num(); ++Index)
	{
		if (Goer == INDEX_NONE || FVector::DistSquared2D(Players[TestRiders[Index]].Pos, Asker.GetActorLocation()) < FVector::DistSquared2D(Players[TestRiders[Goer]].Pos, Asker.GetActorLocation()))
		{
			Goer = Index;
		}
	}
	FBSAIPlayer* P = Goer != INDEX_NONE ? &Players[TestRiders[Goer]] : nullptr;
	int32 Best = INDEX_NONE;
	double BestDistance = 0.0;
	for (int32 Index = 0; P && Index < Graph.Places.Num(); ++Index)
	{
		const double Distance = FVector::Dist2D(Graph.Places[Index].Centre, P->Pos);
		if (Distance >= 6000.0 && (Best == INDEX_NONE || Distance < BestDistance))
		{
			Best = Index;
			BestDistance = Distance;
		}
	}
	if (Best == INDEX_NONE || !P->bMounted)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide go (server): NO, no test rider in the saddle, or no place to ride to"));
		return;
	}
	TestGoer = TestRiders[Goer];
	TestRiders.RemoveAt(Goer);
	ReleaseSpot(*P);
	LeaveGathering(*P);
	{
		TGuardValue<bool> AtOnce(bWaySearchesSpread, false);   // (the test looks at him in three seconds: no wait for a way)
		TownTravel(*P, Best, Graph.Places[Best].Centre, P->Yaw, EBSAIActivity::Idle, 120.f, true);
	}
	// (The crowd rides on roads and bridges only and gets off for the first steps across a square; this one's way is ridden
	// from its first metre, for the test is about a rider on the move.)
	for (FBSPathPoint& Point : P->Path.Points)
	{
		Point.bRide = true;
	}
	P->bStayMounted = true;
	UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide go (server): %s rides off on %s to %s, %.0f m away"), *P->Entry.Identity.Name, *P->MountId.ToString(), *Graph.Places[Best].Id.ToString(), BestDistance / 100.0);
}

void UBSAIPlayerSubsystem::SendRideWord(const APawn& Asker, const TArray<FString>& Args, int32 AskedId)
{
	// The test's own first: its riders, on a mount or off it, the one who rode off, its gliders, in the air or down again;
	// then everyone else in the saddle or under the wing within 80 m of the hero who asked.
	struct FRow
	{
		int32 Kind;   // 0 one of the test's standing riders, 1 the one who rode off, 2 one of the test's gliders, 3 another of the crowd
		double Distance;
		FString Text;
	};
	TArray<FRow> Rows;
	int32 Riding = 0;
	int32 OnFoot = 0;
	int32 Moving = 0;
	int32 Gliding = 0;
	for (const FBSAIPlayer& P : Players)
	{
		const ABSHeroCharacter* Hero = P.bOnline ? P.Hero.Get() : nullptr;
		const UBSMountComponent* Mount = Hero ? Hero->GetMountComponent() : nullptr;
		if (!Mount)
		{
			continue;
		}
		const int32 Kind = TestRiders.Contains(P.Id) ? 0 : P.Id == TestGoer ? 1 : TestGliders.Contains(P.Id) ? 2 : 3;
		const EBSMountState Is = Mount->GetState();
		const UBSGlideComponent* Glide = Hero->GetGlideComponent();
		const bool bGlides = Glide && Glide->IsGliding();
		const double Distance = FVector::Dist2D(Hero->GetActorLocation(), Asker.GetActorLocation());
		// (Another of the crowd who is getting on or off just now is neither: a client sees that moment a little later.)
		if (Kind == 3 && ((Is != EBSMountState::Mounted && !bGlides) || Distance > 8000.0))
		{
			continue;
		}
		// (And so is another of the test's gliders whose wing has opened or closed in the last second and a half.)
		if (Kind == 2 && P.Id != AskedId && Now - P.WingTurnedAt < 1.5)
		{
			continue;
		}
		const double Speed = bGlides ? Hero->GetVelocity().Size() : Hero->GetVelocity().Size2D();
		Riding += (Kind == 0 && Is == EBSMountState::Mounted) ? 1 : 0;
		OnFoot += (Kind == 0 && Is == EBSMountState::OnFoot) ? 1 : 0;
		Moving += (Kind == 1 && Is == EBSMountState::Mounted && Speed > 200.0) ? 1 : 0;
		Gliding += (Kind == 2 && bGlides) ? 1 : 0;
		const FVector Feet = FeetOf(*Hero);
		// (A glider's row has one cell more: his bank, in per cent of the most.)
		const FString Bank = bGlides ? FString::Printf(TEXT("|%.0f"), Glide->GetBankShare() * 100.f) : FString();
		Rows.Add({ Kind, Distance, FString::Printf(TEXT("%s|%s|%d|%.0f|%.0f|%.0f|%.0f|%d%s"), *P.Entry.Identity.Name, Mount->HasMount() ? *Mount->GetSpec().Id.ToString() : TEXT("none"),
			bGlides ? UnderTheWing : static_cast<int32>(Is), Feet.X, Feet.Y, Feet.Z, Speed, Kind, *Bank) });
	}
	Rows.Sort([](const FRow& A, const FRow& B) { return A.Kind != B.Kind ? A.Kind < B.Kind : A.Distance < B.Distance; });
	const int32 All = Rows.Num();
	Rows.SetNum(FMath::Min(All, MostRidersTold));
	FString Text = Args[1];
	for (const FRow& Row : Rows)
	{
		Text += TEXT(";") + Row.Text;
	}
	// The script's wants, judged on the server's own riders: riders=<n> of the test's in the saddle, onfoot=<n> off it,
	// moving=<n> riding along (the one sent off), gliding=<n> of the test's under the wing.
	FString Faults;
	for (int32 Index = 2; Index < Args.Num(); ++Index)
	{
		FString Key;
		FString Value;
		Args[Index].Split(TEXT("="), &Key, &Value);
		const int32 Have = (Key == TEXT("riders")) ? Riding : (Key == TEXT("onfoot")) ? OnFoot : (Key == TEXT("moving")) ? Moving : (Key == TEXT("gliding")) ? Gliding : -1;
		if (Have < 0 || Have != FCString::Atoi(*Value))
		{
			Faults += FString::Printf(TEXT("%s%s, have %d"), Faults.IsEmpty() ? TEXT("") : TEXT("; "), *Args[Index], Have);
		}
	}
	const FString Line = FString::Printf(TEXT("BSAINetRide see %s server: %d of the test's %d ride, %d stand on foot, %d of its %d gliders glide; told %d of %d: %s"), *Args[1], Riding, TestRiders.Num(), OnFoot, Gliding, TestGliders.Num(), Rows.Num(), All, *Text);
	if (!Faults.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("%s NO: %s"), *Line, *Faults);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("%s yes"), *Line);
	}
	TellEveryClient(Text);
}

void UBSAIPlayerSubsystem::TellEveryClient(const FString& Text) const
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* To = It->Get())
		{
			FBSNetRequests::Notify(To, RideSeenKind, FBSNetArgs().SetText(Text));
		}
	}
}

void UBSAIPlayerSubsystem::TakeRideWord(const FString& Text)
{
	FBSAIRideWord Word;
	TArray<FString> Parts;
	Text.ParseIntoArray(Parts, TEXT(";"));
	if (Parts.Num() < 1)
	{
		return;
	}
	bRideTest = true;
	if (Parts[0] == TEXT("count"))
	{
		WriteRideCount(Parts.IsValidIndex(1) ? Parts[1] : FString());
		return;
	}
	Word.Tag = Parts[0];
	Word.Since = FPlatformTime::Seconds();
	for (int32 Index = 1; Index < Parts.Num(); ++Index)
	{
		TArray<FString> Cells;
		Parts[Index].ParseIntoArray(Cells, TEXT("|"), false);
		if (Cells.Num() != 8 && Cells.Num() != 9)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide see %s client: NO, a row of the server's word cannot be read: %s"), *Word.Tag, *Parts[Index]);
			return;
		}
		FBSAIRideRow& Row = Word.Rows.AddDefaulted_GetRef();
		Row.Name = Cells[0];
		Row.Mount = Cells[1] == TEXT("none") ? FName() : FName(*Cells[1]);
		const int32 State = FCString::Atoi(*Cells[2]);
		Row.bGlides = State == UnderTheWing;
		Row.Bank = Cells.IsValidIndex(8) ? FCString::Atof(*Cells[8]) / 100.f : 0.f;
		Row.State = Row.bGlides ? EBSMountState::OnFoot : static_cast<EBSMountState>(FMath::Clamp(State, 0, static_cast<int32>(EBSMountState::GettingOff)));
		Row.Feet = FVector(FCString::Atof(*Cells[3]), FCString::Atof(*Cells[4]), FCString::Atof(*Cells[5]));
		Row.Speed = FCString::Atof(*Cells[6]);
		Row.bTest = Cells[7] == TEXT("0");
		Row.bGoer = Cells[7] == TEXT("1") && Row.Speed > 200.f;
	}
	RideWords.Add(MoveTemp(Word));
}

void UBSAIPlayerSubsystem::WriteRideCount(const FString& Tag)
{
	// What this client has shown since the last count, all of them together and each one by himself. The checker holds the
	// test's own riders to their exact numbers: a passer-by's climb never stands for one of theirs.
	int32 Sum[4] = { 0, 0, 0, 0 };
	FString Each;
	int32 WingSum[2] = { 0, 0 };
	int32 StillOpen = 0;
	FString EachWing;
	for (auto It = RideShown.CreateIterator(); It; ++It)
	{
		FBSAIRideTally& Tally = It.Value();
		int32 Any = 0;
		for (int32 Which = 0; Which < 4; ++Which)
		{
			Sum[Which] += Tally.Counts[Which];
			Any += Tally.Counts[Which];
		}
		if (Any > 0)
		{
			Each += FString::Printf(TEXT("%s%s %d/%d/%d/%d"), Each.IsEmpty() ? TEXT("") : TEXT(", "), *Tally.Name, Tally.Counts[0], Tally.Counts[1], Tally.Counts[2], Tally.Counts[3]);
		}
		FMemory::Memzero(Tally.Counts);
		if (Tally.WingOpened + Tally.WingLanded + Tally.WingElse > 0)
		{
			EachWing += FString::Printf(TEXT("%s%s %d/%d/%d/%d"), EachWing.IsEmpty() ? TEXT("") : TEXT(", "), *Tally.Name, Tally.WingOpened, Tally.WingLanded, Tally.WingElse, Tally.WingInSight);
		}
		WingSum[0] += Tally.WingOpened;
		WingSum[1] += Tally.WingLanded;
		Tally.WingOpened = Tally.WingLanded = Tally.WingElse = Tally.WingInSight = 0;
		const UBSGlideComponent* Glide = It.Key().IsValid() ? It.Key()->FindComponentByClass<UBSGlideComponent>() : nullptr;
		StillOpen += (Glide && !Glide->IsGliding() && Glide->IsWingOpen()) ? 1 : 0;
		if (!It.Key().IsValid())
		{
			It.RemoveCurrent();
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide count %s client: %d got on here, %d were in the saddle at once, %d got off, %d stood on their feet again [%s]"), *Tag,
		Sum[0], Sum[1], Sum[2], Sum[3], *Each);
	UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide wingcount %s client: %d opened the wing here or came into sight under it, %d landed with it, %d have it open and do not glide [%s]"), *Tag,
		WingSum[0], WingSum[1], StillOpen, *EachWing);
}

void UBSAIPlayerSubsystem::TickRideWords()
{
	const UWorld* World = GetWorld();
	const APlayerController* Own = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Eye = Own ? Own->GetPawn() : nullptr;
	if (!bRideTest || !Eye || !FBSNetTools::TestsAllowed())
	{
		return;
	}
	// A machine that stood still has no frames of that time: what the server said meanwhile cannot be held against anything.
	const double Clock = FPlatformTime::Seconds();
	if (RideTickedAt > 0.0 && Clock - RideTickedAt > 1.0)
	{
		RideStoodStill = Clock - RideTickedAt;
		RideStoodStillUntil = Clock;
	}
	RideTickedAt = Clock;

	TMap<FString, ABSHeroCharacter*> Here;
	BotsHere(World, Here);

	// What this client has shown of each one's riding: the climb, in the saddle at once, the way off, on his feet; and of his
	// wing: opened (or open as he came into sight), and landed with it.
	for (const TPair<FString, ABSHeroCharacter*>& Bot : Here)
	{
		const UBSMountComponent* Mount = Bot.Value->GetMountComponent();
		const EBSMountState Is = Mount ? Mount->GetState() : EBSMountState::OnFoot;
		// (Each body for itself: the same person sent anew is another body, and what its first one did is still counted.)
		FBSAIRideTally& Tally = RideShown.FindOrAdd(Bot.Value);
		Tally.SeenSince = Tally.Name.IsEmpty() ? FPlatformTime::Seconds() : Tally.SeenSince;
		Tally.Name = Bot.Key;
		const UBSGlideComponent* Glide = Bot.Value->GetGlideComponent();
		const bool bGlides = Glide && Glide->IsGliding();
		if (bGlides != Tally.bGlides)
		{
			Tally.bGlides = bGlides;
			Tally.WingOpened += bGlides ? 1 : 0;
			Tally.WingInSight += (bGlides && FPlatformTime::Seconds() - Tally.SeenSince < 0.1) ? 1 : 0;
			const bool bLanded = !bGlides && Glide && Glide->GetLastReport().Reason == EBSGlideEnd::Landed;
			Tally.WingLanded += bLanded ? 1 : 0;
			Tally.WingElse += (!bGlides && !bLanded) ? 1 : 0;
		}
		if (Mount)
		{
			const double At = FPlatformTime::Seconds();
			Tally.Past.RemoveAll([At](const FBSAIRideShown& Old) { return At - Old.At > RidePastSeconds; });
			Tally.Past.Add({ At, FeetOf(*Bot.Value), Mount->HasMount() ? Mount->GetSpec().Id : FName(), Is, bGlides, bGlides ? Glide->GetBankShare() : 0.f, BodyFault(*Bot.Value, *Mount, bGlides, Glide && Glide->IsWingOpen()) });
		}
		if (Tally.Is == Is)
		{
			continue;
		}
		const EBSMountState Before = Tally.Is;
		Tally.Is = Is;
		Tally.Counts[0] += (Is == EBSMountState::GettingOn) ? 1 : 0;
		// (Straight back in the saddle from getting off it is "at once" too: he got off and on between two messages.)
		Tally.Counts[1] += (Is == EBSMountState::Mounted && Before != EBSMountState::GettingOn) ? 1 : 0;
		Tally.Counts[2] += (Is == EBSMountState::GettingOff) ? 1 : 0;
		Tally.Counts[3] += (Is == EBSMountState::OnFoot) ? 1 : 0;
	}

	for (int32 WordIndex = RideWords.Num() - 1; WordIndex >= 0; --WordIndex)
	{
		FBSAIRideWord& Word = RideWords[WordIndex];
		if (RideStoodStillUntil > 0.0 && Word.Since <= RideStoodStillUntil && RideStoodStillUntil - Word.Since < RideStoodStill)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide see %s client: not looked at, this machine stood still for %.1f s as the word came"), *Word.Tag, RideStoodStill);
			RideWords.RemoveAt(WordIndex);
			continue;
		}
		int32 Near = 0;
		int32 Same = 0;
		int32 TestSame = 0;
		int32 TestNear = 0;
		FString Seen;
		FString Faults;
		for (FBSAIRideRow& Row : Word.Rows)
		{
			// (One more than 60 m from this client's hero may not be sent to it at all: its line counts him as far.)
			if (FVector::Dist2D(Row.Feet, Eye->GetActorLocation()) > 6000.0)
			{
				continue;
			}
			++Near;
			TestNear += Row.bTest ? 1 : 0;
			// The test's standing riders are looked at anew each frame until all of them are right in the same one; anyone who
			// moves is right once he was, at any moment of the window.
			if (Row.bTest ? !Word.bTestsSame : !Row.bSame)
			{
				const ABSHeroCharacter* const* Body = Here.Find(Row.Name);
				const FBSAIRideTally* Tally = Body ? RideShown.Find(*Body) : nullptr;
				if (!Tally || Tally->Past.Num() == 0)
				{
					Row.bSame = false;
					Row.Why = TEXT("is not here");
				}
				else
				{
					// A standing one to 15 cm (a body without his mount's capsule stands 28 cm off: the control run of 12 Dec); a
					// moving one within what he goes in a quarter of a second more, at any moment of the window.
					const double May = 15.0 + 0.25 * Row.Speed;
					auto IsRight = [&Row, May](const FBSAIRideShown& Shown)
					{
						return Shown.On == Row.Mount && Shown.State == Row.State && Shown.bGlides == Row.bGlides && FMath::Abs(Shown.Bank - Row.Bank) <= 0.15f && Shown.Fault.IsEmpty() && FVector::Dist(Shown.Feet, Row.Feet) <= May;
					};
					const FBSAIRideShown* Shown = &Tally->Past.Last();
					if (!Row.bTest && !IsRight(*Shown))
					{
						const FBSAIRideShown* Back = Tally->Past.FindByPredicate(IsRight);
						Shown = Back ? Back : Shown;
					}
					const bool bAlong = !Row.bGoer || RodeAlong(Tally->Past);
					Row.bSame = IsRight(*Shown) && bAlong;
					Row.Why = FString::Printf(TEXT("%s%s%s%s, %.0f cm from the server's place (may be %.0f)"), Shown->bGlides ? *FString::Printf(TEXT("under the wing banked %.0f for %.0f"), Shown->Bank * 100.f, Row.Bank * 100.f) : Shown->On.IsNone() ? TEXT("on foot") : *(TEXT("on ") + Shown->On.ToString()),
						WordOf(Shown->State), *Shown->Fault, !bAlong ? TEXT(" and not seen riding along") : Row.bGoer ? TEXT(" riding along") : TEXT(""), FVector::Dist(Shown->Feet, Row.Feet), May);
				}
			}
			Same += Row.bSame ? 1 : 0;
			TestSame += (Row.bSame && Row.bTest) ? 1 : 0;
			FString& Into = Row.bSame ? Seen : Faults;
			Into += FString::Printf(TEXT("%s%s %s"), Into.IsEmpty() ? TEXT("") : TEXT(", "), *Row.Name, *Row.Why);
		}
		Word.bTestsSame = Word.bTestsSame || TestSame == TestNear;
		const double Waited = FPlatformTime::Seconds() - Word.Since;
		if (Same < Near && Waited < RideWordSeconds)
		{
			continue;
		}
		const FString Line = FString::Printf(TEXT("BSAINetRide see %s client: %d of the server's %d near this hero, %d the same here (%d of them the test's) after %.2f s: %s"),
			*Word.Tag, Near, Word.Rows.Num(), Same, TestSame, Waited, *Seen);
		if (Same < Near)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s NO: %s"), *Line, *Faults);
		}
		else
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s yes"), *Line);
		}
		RideWords.RemoveAt(WordIndex);
	}
}

void UBSAIPlayerSubsystem::CommandNetRide(const TArray<FString>& Args, UWorld* World)
{
	UBSAIPlayerSubsystem* Self = Get(World);
	const FString Verb = Args.IsValidIndex(0) ? Args[0] : FString();
	if (!Self || !FBSNet::IsJoinedClient(World) || !FBSNetTools::TestsAllowed())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide %s: NO, only on a client joined to a server, both started for tests"), *Verb);
		return;
	}
	Self->bRideTest = true;
	if (Verb == TEXT("saddle") || Verb == TEXT("refused") || Verb == TEXT("off") || Verb == TEXT("see") || Verb == TEXT("again") || Verb == TEXT("go") || Verb == TEXT("glide") || Verb == TEXT("bench") || Verb == TEXT("count"))
	{
		FBSNetRequests::Send(World, RideTestKind, FBSNetArgs().SetText(FString::Join(Args, TEXT(" "))));
		return;
	}
	if (Verb == TEXT("watch"))
	{
		// This client's view on the rider or glider nearest its hero, from a camera <distance> cm away, <side> degrees round from
		// his front: fixed beside a rider, and flying along with a glider.
		const float Distance = Args.IsValidIndex(1) ? FCString::Atof(*Args[1]) : 600.f;
		const float Side = Args.IsValidIndex(2) ? FCString::Atof(*Args[2]) : 60.f;
		const bool bWingOnly = Args.IsValidIndex(3) && Args[3] == TEXT("wing");
		APlayerController* Own = World->GetFirstPlayerController();
		const APawn* Eye = Own ? Own->GetPawn() : nullptr;
		TMap<FString, ABSHeroCharacter*> Here;
		BotsHere(World, Here);
		const ABSHeroCharacter* Best = nullptr;
		for (const TPair<FString, ABSHeroCharacter*>& Bot : Here)
		{
			const UBSMountComponent* Mount = Bot.Value->GetMountComponent();
			const UBSGlideComponent* Glide = Bot.Value->GetGlideComponent();
			if (Eye && ((Mount && Mount->HasMount() && !bWingOnly) || (Glide && Glide->IsGliding()))
				&& (!Best || FVector::DistSquared2D(Bot.Value->GetActorLocation(), Eye->GetActorLocation()) < FVector::DistSquared2D(Best->GetActorLocation(), Eye->GetActorLocation())))
			{
				Best = Bot.Value;
			}
		}
		const FString Picture = Args.IsValidIndex(4) ? Args[4] : FString();
		const int32 Tries = Args.IsValidIndex(5) ? FCString::Atoi(*Args[5]) : 0;
		if (!Best && Eye && bWingOnly && Tries < 240)
		{
			// (A glider may still be on his way here: looked for again four times a second, for a minute.)
			TArray<FString> Again = Args;
			Again.SetNum(6);
			Again[5] = FString::FromInt(Tries + 1);
			FTimerHandle Later;
			World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateLambda([Again, Where = TWeakObjectPtr<UWorld>(World)]()
			{
				if (UWorld* There = Where.Get())
				{
					CommandNetRide(Again, There);
				}
			}), 0.25f, false);
			return;
		}
		if (!Best)
		{
			UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide watch client: NO, no AI player rides or glides near this hero here"));
			return;
		}
		const bool bGlides = Best->GetGlideComponent() && Best->GetGlideComponent()->IsGliding();
		// From the side asked for if he is seen from there, else round him.
		const FVector Feet = FeetOf(*Best);
		const FVector At = Feet + FVector(0.0, 0.0, 130.0);
		const double Yaw = Best->GetActorRotation().Yaw;
		FVector From = Feet + FRotator(0.0, Yaw + Side, 0.0).Vector() * Distance + FVector(0.0, 0.0, 190.0);
		for (const float Turn : { 0.f, 40.f, -40.f, 80.f, -80.f, 120.f, -120.f, 160.f })
		{
			const FVector Try = Feet + FRotator(0.0, Yaw + Side + Turn, 0.0).Vector() * Distance + FVector(0.0, 0.0, 190.0);
			if (Self->IsViewClear(Try, At, Best->Identity.Name))
			{
				From = Try;
				break;
			}
		}
		ACameraActor* Camera = Self->RideCamera.Get();
		if (!Camera)
		{
			Camera = World->SpawnActor<ACameraActor>(From, FRotator::ZeroRotator);
			Self->RideCamera = Camera;
		}
		if (Camera)
		{
			Camera->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
			Camera->SetActorLocationAndRotation(From, (At - From).Rotation());
			if (bGlides)
			{
				Camera->GetRootComponent()->SetMobility(EComponentMobility::Movable);
				Camera->AttachToComponent(Best->GetRootComponent(), FAttachmentTransformRules::KeepWorldTransform);
			}
			Camera->GetCameraComponent()->SetFieldOfView(60.f);
			Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
			Own->SetViewTarget(Camera);
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSAINetRide watch client: this view is on %s %s"), *Best->Identity.Name, bGlides ? TEXT("under the wing") : *(TEXT("on ") + Best->GetMountComponent()->GetSpec().Id.ToString()));
		if (!Picture.IsEmpty())
		{
			// The picture of both windows, once the view has settled on him.
			FTimerHandle Soon;
			World->GetTimerManager().SetTimer(Soon, FTimerDelegate::CreateLambda([Picture, Where = TWeakObjectPtr<UWorld>(World)]()
			{
				if (Where.IsValid() && GEngine)
				{
					GEngine->Exec(Where.Get(), *(TEXT("BSNetShot ") + Picture));
				}
			}), 1.0f, false);
		}
		return;
	}
	if (Verb == TEXT("unwatch"))
	{
		APlayerController* Own = World->GetFirstPlayerController();
		if (Own && Own->GetPawn())
		{
			Own->SetViewTarget(Own->GetPawn());
		}
		return;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("BSAINetRide: want saddle <count> [mount] | refused | go | again | bench | off | glide <count> | see <tag> [riders=<n>] [onfoot=<n>] [moving=<n>] [gliding=<n>] | count <tag> | watch [distance] [side] [wing] | unwatch"));
}

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GBSAINetRide(TEXT("BSAINetRide"),
		TEXT("BSAINetRide saddle <count> [mount] | refused | go | again | bench | off | glide <count> | see <tag> [riders=<n>] [onfoot=<n>] [moving=<n>] [gliding=<n>] | count <tag> | watch [distance] [side] [wing] | unwatch: the server's AI riders, put on and off their mounts or sent off the Leap by a test's script, and held against what every client shows."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&UBSAIPlayerSubsystem::CommandNetRide));
	FAutoConsoleCommandWithWorldAndArgs GBSAIBenchRide(TEXT("BSAIBenchRide"),
		TEXT("BSAIBenchRide on | old | off | saddle [fault] | foot: single player: the AI player nearest the hero who sits on a seat rides off from it, and is looked at in the saddle and on his feet."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&UBSAIPlayerSubsystem::CommandBenchRide));
}

#endif // !BS_PUBLIC_BUILD
