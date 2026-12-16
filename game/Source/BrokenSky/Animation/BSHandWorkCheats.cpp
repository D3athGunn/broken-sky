// Test commands for the hero's hands at work in the world: see BSHandWorkCheats.h.

#include "BSHandWorkCheats.h"
#include "BSActionAnimator.h"
#include "BSHandWork.h"
#include "BSHeroPawn.h"
#include "BSQuestData.h"
#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectIterator.h"

namespace BSHandCheatsLocal
{
	/** One of a check's points: said, and an Error line when it is not so. */
	void Say(const TCHAR* Check, bool bYes, const FString& Line)
	{
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s: yes, %s"), Check, *Line);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s"), Check, *Line);
		}
	}

	const TCHAR* EndWord(EBSHandEnd Why)
	{
		switch (Why)
		{
		case EBSHandEnd::Done: return TEXT("done");
		case EBSHandEnd::Moved: return TEXT("moved");
		case EBSHandEnd::Hit: return TEXT("hit");
		case EBSHandEnd::Taken: return TEXT("taken");
		case EBSHandEnd::Again: return TEXT("again");
		default: return TEXT("none");
		}
	}

	/** A thing he uses in some other way than with a clip of the hands: how; empty for one whose use needs a row. */
	const TCHAR* OtherWay(FName Id, FName Kind)
	{
		static const TMap<FName, const TCHAR*> Kinds = {
			{ TEXT("sit"), TEXT("he sits down on it: the seats' own clips") },
			{ TEXT("ride through"), TEXT("he rides past it") },
			{ TEXT("glide through"), TEXT("he glides through it") },
			{ TEXT("jump"), TEXT("he jumps from it") },
			{ TEXT("land"), TEXT("he lands on it") },
			{ TEXT("attack"), TEXT("he strikes it with his weapon") },
		};
		if (Id == FName(TEXT("ob_fountain_bowl")))
		{
			return TEXT("nobody uses it by hand: an emote before it is the wish");
		}
		const TCHAR* const* Found = Kinds.Find(Kind);
		return Found ? *Found : TEXT("");
	}
}

void UBSHandWorkCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSHandWorkCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSHandWorkCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	// The player's controller may have made its cheat manager already.
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

void UBSHandWorkCheats::BSHandWorkList()
{
	using namespace BSHandCheatsLocal;
	const UBSQuestSubsystem* Quests = UBSQuestSubsystem::Get(GetWorld());
	const APlayerController* Player = GetPlayerController();
	const ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetPawn()) : nullptr;
	IBSActionAnimator* Anim = Hero && Hero->GetMesh() ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
	if (!Quests || !Anim)
	{
		Say(TEXT("BSHandWorkList"), false, TEXT("there are no quests or no hero here"));
		return;
	}
	const FBSQuestData& Data = Quests->GetData();
	int32 Kinds = 0;
	int32 Covered = 0;
	int32 Other = 0;
	const auto Row = [&](FName Id, const FString& What)
	{
		++Kinds;
		const FBSHandRow* Found = UBSHandWorkSubsystem::FindRow(Id);
		const FBSHandClip* Clip = Found ? UBSHandWorkSubsystem::FindClip(Found->Clip) : nullptr;
		const bool bThere = Clip && Anim->HasNamedClip(Found->Clip);
		Covered += bThere ? 1 : 0;
		Say(TEXT("BSHandWorkList"), bThere, FString::Printf(TEXT("%s: %s"), *What, !Found ? TEXT("NO ROW in hand_work.json") : !bThere ? *FString::Printf(TEXT("his body has no clip %s"), *Found->Clip.ToString()) : *Found->Clip.ToString()));
	};
	for (const auto& Pair : Data.Objects)
	{
		if (const TCHAR* Way = OtherWay(Pair.Key, Pair.Value.Kind); *Way)
		{
			++Other;
			UE_LOG(LogBrokenSky, Display, TEXT("BSHandWorkList: %s (%s): %s"), *Pair.Key.ToString(), *Pair.Value.Kind.ToString(), Way);
			continue;
		}
		Row(Pair.Key, FString::Printf(TEXT("%s (%s)"), *Pair.Key.ToString(), *Pair.Value.Kind.ToString()));
	}
	for (const FBSQuestSpec& Quest : Data.Quests)
	{
		for (const FBSQuestStepSpec& Step : Quest.Steps)
		{
			for (const FBSQuestObjectiveSpec& Objective : Step.Objectives)
			{
				const FString Where = FString::Printf(TEXT("%s %s (%s %s)"), *Quest.Id.ToString(), *Objective.Id.ToString(), *Objective.Type.ToString(), *Objective.TargetId.ToString());
				if (Objective.Type == FName(TEXT("interact")) && Objective.TargetKind == FName(TEXT("creature")))
				{
					Row(Objective.TargetId, Where);
				}
				else if ((Objective.Type == FName(TEXT("deliver")) && !Objective.Item.IsNone()) || Objective.Type == FName(TEXT("give")) || !Objective.Gives.IsNone())
				{
					Row(TEXT("person"), Where);
				}
			}
		}
	}
	for (const TCHAR* Place : { TEXT("rune_stone"), TEXT("demon_stone"), TEXT("demon_pentagram"), TEXT("demon_portal"), TEXT("travel_sign"), TEXT("shell_cup"), TEXT("ob_paddock_mount") })
	{
		Row(Place, FString::Printf(TEXT("%s (a place of its own)"), Place));
	}
	Say(TEXT("BSHandWorkList"), Kinds > 0 && Covered == Kinds, FString::Printf(TEXT("%d of %d have their clip; %d more are used in another way"), Covered, Kinds, Other));
}

void UBSHandWorkCheats::BSHandWorkExpect(FName Row, float MaxCm)
{
	const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld());
	if (!Hands)
	{
		return;
	}
	const UBSHandWorkSubsystem::FReport& Was = Hands->GetOwnReport();
	const FString Name = FString::Printf(TEXT("BSHandWorkExpect %s"), *Row.ToString());
	const auto Say = [&Name](bool bYes, const FString& Line) { BSHandCheatsLocal::Say(*Name, bYes, Line); };
	if (Was.Row != Row || !Was.bPlayed)
	{
		Say(false, FString::Printf(TEXT("his last work was for %s, %s (%s); the last refusal: %s"), *Was.Row.ToString(), Was.bPlayed ? TEXT("played") : TEXT("not played"),
			BSHandCheatsLocal::EndWord(Was.End), *Hands->GetLastRefusal()));
		return;
	}
	Say(Was.End == EBSHandEnd::Done && Was.bContact, FString::Printf(TEXT("%s played to its end (%s), the hand there %.2f s after the press, over at %.2f s (%.2f s of it his step, %.0f cm)"),
		*Was.Clip.ToString(), BSHandCheatsLocal::EndWord(Was.End), Was.ContactAfter, Was.EndAfter, Was.StepSeconds, Was.StepCm));
	Say(Was.EndAfter - Was.StepSeconds <= 1.02, FString::Printf(TEXT("the clip took %.2f s (a second at most)"), Was.EndAfter - Was.StepSeconds));
	if (Was.ShortCm > 0.0)
	{
		Say(false, FString::Printf(TEXT("the thing was %.0f cm farther than his arms go from where his step ended"), Was.ShortCm));
	}
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FBSHandClip* Clip = UBSHandWorkSubsystem::FindClip(Was.Clip);
		if (Clip && Clip->bHand[Side])
		{
			Say(Was.Off[Side] >= 0.0 && Was.Off[Side] <= MaxCm, FString::Printf(TEXT("the %s hand was %.1f cm from its place (%.1f at most), %.0f cm over his soles"),
				Side == 0 ? TEXT("left") : TEXT("right"), Was.Off[Side], MaxCm, Was.GripUp));
		}
	}
	Say(Was.Slide <= 4.0, FString::Printf(TEXT("the boot he stands on moved %.1f cm (4 at most)"), Was.Slide));
	Say(Was.LowestFinger >= -1.0, FString::Printf(TEXT("his lowest fingertip was %.1f cm over the ground (1 under it at most)"), Was.LowestFinger));
	Say(Was.bPosed && Was.Stale <= 1, FString::Printf(TEXT("his bones were posed anew for %d of the clip's %d frames (one may repeat) and at the contact (without graphics: BSHandWorkPose 1)"),
		Was.Frames, Was.Frames + Was.Stale));
	const bool bKnees = (Was.Sampled & 3) == 3;
	const bool bToes = (Was.Sampled & 12) == 12;
	Say(bKnees && Was.LowestKnee >= -1.0, bKnees ? FString::Printf(TEXT("the front of his lowest knee was %.1f cm over the ground (1 under it at most)"), Was.LowestKnee)
		: FString(TEXT("his knees were not both measured (no knee, or no ground under it)")));
	Say(bToes && Was.LowestToe >= -1.0, bToes ? FString::Printf(TEXT("his lowest toe's joint was %.1f cm over the ground (1 under it at most)"), Was.LowestToe)
		: FString(TEXT("his toes were not both measured (no toe, or no ground under it)")));
#if !UE_BUILD_SHIPPING
	Say(Was.Unmeasured <= 2 && Was.Frames > Was.Unmeasured, FString::Printf(TEXT("a knee or a toe was not measured (no ground under it) on %d of %d frames (2 at most)"), Was.Unmeasured, Was.Frames));
#endif
}

void UBSHandWorkCheats::BSHandWorkMark()
{
	const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld());
	Marked = Hands ? Hands->GetOwnCount() : 0;
	MarkedAt = Hands ? Hands->GetClock() : 0.0;
}

void UBSHandWorkCheats::BSHandWorkExpectNone()
{
	if (const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld()))
	{
		const int32 Since = Hands->GetOwnCount() - Marked;
		BSHandCheatsLocal::Say(TEXT("BSHandWorkExpectNone"), Since == 0 && !Hands->IsWorking(), FString::Printf(TEXT("his hands began %d time(s) since the mark and %s now; the last refusal: %s"),
			Since, Hands->IsWorking() ? TEXT("work") : TEXT("do nothing"), *Hands->GetLastRefusal()));
	}
}

void UBSHandWorkCheats::BSHandWorkExpectCut(FName Why)
{
	if (const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld()))
	{
		const UBSHandWorkSubsystem::FReport& Was = Hands->GetOwnReport();
		const APlayerController* Player = GetPlayerController();
		const ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetPawn()) : nullptr;
		const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
		const IBSActionAnimator* Anim = Hero && Hero->GetMesh() ? Cast<IBSActionAnimator>(Hero->GetMesh()->GetAnimInstance()) : nullptr;
		float Weight = 0.f;
		const bool bShows = Anim && Anim->GetActionTime(Was.Clip, &Weight) >= 0.f && Weight > 0.01f;
		BSHandCheatsLocal::Say(TEXT("BSHandWorkExpectCut"), FName(BSHandCheatsLocal::EndWord(Was.End)) == Why && !Hands->IsWorking(),
			FString::Printf(TEXT("%s for %s ended %.2f s after the press: %s (asked: %s)"), *Was.Clip.ToString(), *Was.Row.ToString(), Was.EndAfter, BSHandCheatsLocal::EndWord(Was.End), *Why.ToString()));
		BSHandCheatsLocal::Say(TEXT("BSHandWorkExpectCut"), !bShows && !(Body && Body->IsSeatLocked()), FString::Printf(TEXT("%.0f%% of the clip still shows, and he is %s"), bShows ? Weight * 100.f : 0.f,
			Body && Body->IsSeatLocked() ? TEXT("HELD") : TEXT("free to move")));
	}
}

void UBSHandWorkCheats::BSHandWorkBusy(int32 Working)
{
	if (const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld()))
	{
		BSHandCheatsLocal::Say(TEXT("BSHandWorkBusy"), Hands->IsWorking() == (Working != 0), Hands->IsWorking() ? TEXT("his hands are at work") : TEXT("his hands do nothing"));
	}
}

void UBSHandWorkCheats::BSHandWorkExpectSeen(const FString& Hero, FName Clip, float MaxCm, FName Ended)
{
#if !UE_BUILD_SHIPPING
	const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld());
	const UBSHandWorkSubsystem::FReport* Seen = Hands ? Hands->GetReport(Hero) : nullptr;
	const FString Name = FString::Printf(TEXT("BSHandWorkExpectSeen %s"), *Hero);
	if (Clip.IsNone())
	{
		const bool bSince = Seen && Seen->At > MarkedAt;
		BSHandCheatsLocal::Say(*Name, !bSince, bSince ? FString::Printf(TEXT("played %s here since the mark"), *Seen->Clip.ToString()) : FString(TEXT("no clip of that hero's was seen here since the mark")));
		return;
	}
	if (!Seen || Seen->Clip != Clip || !Seen->bPlayed)
	{
		BSHandCheatsLocal::Say(*Name, false, Seen ? FString::Printf(TEXT("the last clip seen was %s, not %s"), *Seen->Clip.ToString(), *Clip.ToString()) : FString(TEXT("nothing of that hero's hands was seen here")));
		return;
	}
	// (A clip counts once: the next check wants a clip seen after it, and after the last mark.)
	double& Checked = SeenChecked.FindOrAdd(Hero);
	if (Seen->At <= Checked || Seen->Began <= MarkedAt)
	{
		BSHandCheatsLocal::Say(*Name, false, FString::Printf(TEXT("no clip of that hero's was seen here since the last check or the mark (%s, %s)"), *Seen->Clip.ToString(),
			Seen->At <= Checked ? TEXT("already checked") : TEXT("begun before the mark")));
		return;
	}
	Checked = Seen->At;
	const bool bDone = Seen->End == EBSHandEnd::Done;
	double Off = -1.0;
	bool bHands = true;
	for (int32 Side = 0; Side < 2; ++Side)
	{
		if (const FBSHandClip* Played = UBSHandWorkSubsystem::FindClip(Clip); Played && Played->bHand[Side])
		{
			bHands = bHands && Seen->Off[Side] >= 0.0 && Seen->Off[Side] <= MaxCm;   // (each hand that takes part)
			Off = FMath::Max(Off, Seen->Off[Side]);
		}
	}
	TArray<FString> Ends;
	Ended.ToString().ParseIntoArray(Ends, TEXT(","));
	// A clip cut short there must be seen cut short here. Only on a line that is slowed or loses packets on purpose (the
	// engine's own -PktLag, -PktLoss) may it end here as it should: when the server sent the word of the cut before the
	// clip was over here, and the word came after it was. And a clip seen here was posed here (else nothing is known of
	// how it was seen).
	int32 Lag = 0, Loss = 0, LagMost = 0;
	FParse::Value(FCommandLine::Get(), TEXT("PktLag="), Lag);
	FParse::Value(FCommandLine::Get(), TEXT("PktLoss="), Loss);
	FParse::Value(FCommandLine::Get(), TEXT("PktLagMax="), LagMost);
	const bool bBadLine = Lag > 0 || Loss > 0 || LagMost > 0;
	const bool bCutAsked = Ends.ContainsByPredicate([](const FString& End) { return End != TEXT("done"); });
	const bool bLateCut = Seen->StopLate >= 0.0 && Seen->CutAfter >= 0.0 && Seen->CutAfter < Seen->EndAfter;
	const bool bEndOk = !bDone || !bCutAsked || (bBadLine && bLateCut);
	// (Done wants the contact; a clip that came to the contact, cut short after it or not, wants the hands there and posed.)
	BSHandCheatsLocal::Say(*Name, Ends.Contains(BSHandCheatsLocal::EndWord(Seen->End)) && Seen->Frames > 0 && bEndOk && (!bDone || Seen->bContact)
		&& (!Seen->bContact || (bHands && Seen->bPosed)),
		FString::Printf(TEXT("%s seen here, ended so: %s (asked: %s) after %.2f s%s, the hand %.1f cm from its place (%.1f at most), %d frames posed anew, at the contact: %s"), *Clip.ToString(),
			BSHandCheatsLocal::EndWord(Seen->End), *Ended.ToString(), Seen->EndAfter,
			!bDone || !bCutAsked ? TEXT("")
				: !bBadLine ? TEXT(", NOT cut short here on a clean line")
				: bLateCut ? *FString::Printf(TEXT(", the server sent the cut %.2f s after its start and it came %.2f s after the end here"), Seen->CutAfter, Seen->StopLate)
				: *FString::Printf(TEXT(", NO cut sent before the end came after it (sent %.2f s after its start, came %.2f s after the end)"), Seen->CutAfter, Seen->StopLate),
			Off, MaxCm, Seen->Frames, Seen->bPosed ? TEXT("yes") : TEXT("NO")));
#endif
}

void UBSHandWorkCheats::BSHandWorkPlay(FName Row, float Forward)
{
	const APlayerController* Player = GetPlayerController();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetPawn()) : nullptr;
	const IBSHeroPawn* Body = Cast<IBSHeroPawn>(Hero);
	const FBSHandRow* Found = UBSHandWorkSubsystem::FindRow(Row);
	const FBSHandClip* Clip = Found ? UBSHandWorkSubsystem::FindClip(Found->Clip) : nullptr;
	if (!Hero || !Body || !Clip)
	{
		BSHandCheatsLocal::Say(TEXT("BSHandWorkPlay"), false, FString::Printf(TEXT("no hero, or no row %s"), *Row.ToString()));
		return;
	}
	const double Far = Forward > 0.f ? Forward : FVector2D(Clip->Middle.X, Clip->Middle.Y).Size() * Body->GetStrideScale() + Found->Edge;
	const FVector At = Hero->GetActorLocation() - FVector(0.0, 0.0, Hero->GetSimpleCollisionHalfHeight()) + Hero->GetActorForwardVector().GetSafeNormal2D() * Far;
	const bool bDone = UBSHandWorkSubsystem::Do(Hero, Row, FBSHandPlace(At, Hero->GetActorRotation().Yaw + 180.f));
	BSHandCheatsLocal::Say(TEXT("BSHandWorkPlay"), bDone, FString::Printf(TEXT("%s with %s"), *Row.ToString(), *Found->Clip.ToString()));
}

void UBSHandWorkCheats::BSHandWorkExpectRefused(FName Row)
{
	const APlayerController* Player = GetPlayerController();
	ACharacter* Hero = Player ? IBSHeroPawn::CharacterOf(Player->GetPawn()) : nullptr;
	const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld());
	if (Hero && Hands)
	{
		const bool bBegan = UBSHandWorkSubsystem::Do(Hero, Row, FBSHandPlace(Hero->GetActorLocation() + Hero->GetActorForwardVector() * 60.0));
		BSHandCheatsLocal::Say(TEXT("BSHandWorkExpectRefused"), !bBegan && !Hands->IsWorking(), bBegan ? FString::Printf(TEXT("his hands began for %s"), *Row.ToString()) : Hands->GetLastRefusal());
	}
}

void UBSHandWorkCheats::BSHandWorkNoReach(int32 On)
{
	UBSHandWorkSubsystem::bNoReach = On != 0;
	UE_LOG(LogBrokenSky, Display, TEXT("BSHandWorkNoReach: the clips play %s"), On != 0 ? TEXT("alone") : TEXT("with the hands brought to their places"));
}

void UBSHandWorkCheats::BSHandWorkPose(int32 On)
{
#if !UE_BUILD_SHIPPING
	int32 Heroes = 0;
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (On != 0 && It->Implements<UBSHeroPawn>() && It->GetMesh() && (It->GetController() == GetPlayerController() || It->GetPlayerState()))
		{
			// (Every frame, also far off: each is measured. Each body's own two settings are kept, and given back at 0.)
			USkeletalMeshComponent* Mesh = It->GetMesh();
			if (!PoseBefore.Contains(Mesh))
			{
				const bool bUro = Mesh->bEnableUpdateRateOptimizations != 0;
				const uint8 Tick = static_cast<uint8>(Mesh->VisibilityBasedAnimTickOption);
				PoseBefore.Add(Mesh, TPair<bool, uint8>(bUro, Tick));
			}
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->bEnableUpdateRateOptimizations = false;
			++Heroes;
		}
	}
	if (On == 0)
	{
		// (Every body that was posed and is still there, whoever has it now.)
		for (const TPair<TWeakObjectPtr<USkeletalMeshComponent>, TPair<bool, uint8>>& Was : PoseBefore)
		{
			if (USkeletalMeshComponent* Mesh = Was.Key.Get())
			{
				Mesh->bEnableUpdateRateOptimizations = Was.Value.Key;
				Mesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(Was.Value.Value);
				++Heroes;
			}
		}
		PoseBefore.Reset();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSHandWorkPose: %d heroes are posed %s"), Heroes, On != 0 ? TEXT("always") : TEXT("as ever"));
#endif
}

void UBSHandWorkCheats::BSHandWorkReport()
{
	if (const UBSHandWorkSubsystem* Hands = UBSHandWorkSubsystem::Get(GetWorld()))
	{
		const UBSHandWorkSubsystem::FReport& Was = Hands->GetOwnReport();
		UE_LOG(LogBrokenSky, Display, TEXT("BSHandWorkReport: %d so far; the last: %s for %s, %s, %s; %s now; the last refusal: %s"), Hands->GetOwnCount(), *Was.Clip.ToString(), *Was.Row.ToString(),
			Was.bPlayed ? TEXT("played") : TEXT("not played"), BSHandCheatsLocal::EndWord(Was.End), Hands->IsWorking() ? TEXT("at work") : TEXT("idle"), *Hands->GetLastRefusal());
	}
}
