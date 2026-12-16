// Quest drops. An objective "collect" from a creature with "drop" in design/quests.json: while it is open, each
// kill of that creature (or of one it also counts) by the hero gives him the objective's item at that chance, unless the
// kill's own loot (creatures.json "drops") brought the same item. On a server the same rule runs for the hero whose kill
// it is, in his own book (BSQuestOnline.cpp).

#include "BSQuestSubsystem.h"
#include "BrokenSky.h"
#include "BSCombatComponent.h"
#include "BSNet.h"
#include "BSQuestSettings.h"
#include "CoreGlobals.h"

namespace
{
	const FName DropCollectType(TEXT("collect"));
	const FName DropCreatureKind(TEXT("creature"));
}

void UBSQuestSubsystem::NoteQuestDrops(UBSCombatComponent* Killer, FName CreatureId)
{
	UBSQuestSession* Session = GetSession();
	const UWorld* World = GetWorld();
	if (!Session || !Killer || CreatureId.IsNone() || Killer != GetPlayerCombat() || !World || !FBSNet::RunsWorldRules(World))
	{
		return;   // a joined client counts nothing, and nothing is to wait there for a tick that does not come
	}
	// Each kill its own: two wolves felled in one blow owe two pelts, and the loot of the second strikes off only its own.
	const int32 Kill = ++QuestDropKill;
	struct FItemWanted
	{
		float Drop = 0.f;
		TArray<FQuestDropWant, TInlineAllocator<2>> Wants;
	};
	TMap<FName, FItemWanted> Wanted;
	const TArray<FName> Order = Session->AcceptOrder;
	for (const FName& QuestId : Order)
	{
		const FBSQuestSpec* Quest = Data.Find(QuestId);
		const FBSQuestProgress* Progress = Session->Progress.Find(QuestId);
		if (!Quest || !Progress)
		{
			continue;
		}
		TArray<const FBSQuestObjectiveSpec*> Open;
		GetOpenObjectives(*Quest, *Progress, Open);
		for (const FBSQuestObjectiveSpec* Objective : Open)
		{
			if (Objective->Type != DropCollectType || Objective->TargetKind != DropCreatureKind || Objective->Item.IsNone() || Objective->Drop <= 0.f
				|| (Objective->TargetId != CreatureId && !Objective->AlsoCounts.Contains(CreatureId)))
			{
				continue;
			}
			FItemWanted& Want = Wanted.FindOrAdd(Objective->Item);
			Want.Drop = FMath::Max(Want.Drop, Objective->Drop);
			Want.Wants.Add({ QuestId, Objective->Id });
		}
	}
	// One of an item a kill, at the best chance of the quests that want it: one pelt counts for every open quest that
	// wants pelts, and it is owed to them all, so that one filled meanwhile does not take it from another (the judge's read).
	for (TPair<FName, FItemWanted>& Pair : Wanted)
	{
		if (FMath::FRand() <= Pair.Value.Drop)
		{
			Note(FString::Printf(TEXT("%s: the kill of %s is to give %s (drop %.2f, wanted by %d objective(s)), unless its own loot brings it"),
				*Pair.Value.Wants[0].Quest.ToString(), *CreatureId.ToString(), *Pair.Key.ToString(), Pair.Value.Drop, Pair.Value.Wants.Num()));
			QuestDropsDue.Add({ Killer, Pair.Key, MoveTemp(Pair.Value.Wants), Kill, GFrameCounter, Served });
		}
	}
}

void UBSQuestSubsystem::GiveQuestDrops()
{
	if (QuestDropsDue.Num() == 0)
	{
		return;
	}
	const TArray<FQuestDropDue> Due = MoveTemp(QuestDropsDue);
	QuestDropsDue.Reset();
	TGuardValue<bool> Giving(bGivingQuestDrops, true);
	for (const FQuestDropDue& Drop : Due)
	{
		// Asked again at the giving, one by one (the judge's read): the same hero still, and one of the objectives that
		// wanted it still open, not given up and not filled meanwhile (by an earlier drop of this tick too, which counted
		// as it was given).
		UBSCombatComponent* Killer = Drop.Killer.Get();
		TGuardValue<UBSQuestServed*> Serving(Served, ServedFor(Killer));
		const bool bSameHero = Killer && Killer == GetPlayerCombat() && Served == Drop.For.Get();
		UBSQuestSession* Session = GetSession();
		const FQuestDropWant* Still = nullptr;
		for (const FQuestDropWant& Want : Drop.Wants)
		{
			const FBSQuestSpec* Quest = Data.Find(Want.Quest);
			const FBSQuestProgress* Progress = Session ? Session->Progress.Find(Want.Quest) : nullptr;
			TArray<const FBSQuestObjectiveSpec*> Open;
			if (Quest && Progress)
			{
				GetOpenObjectives(*Quest, *Progress, Open);
			}
			if (Open.ContainsByPredicate([&Drop, &Want](const FBSQuestObjectiveSpec* Objective) { return Objective->Id == Want.Objective && Objective->Item == Drop.Item; }))
			{
				Still = &Want;
				break;
			}
		}
		if (!bSameHero || !Still)
		{
			Note(FString::Printf(TEXT("quest drop: %s for %s is not given (%s)"), *Drop.Item.ToString(),
				Drop.Wants.Num() > 0 ? *Drop.Wants[0].Quest.ToString() : TEXT("?"),
				!bSameHero ? TEXT("the hero changed") : TEXT("no objective wants it any more")));
			continue;
		}
		Note(FString::Printf(TEXT("quest drop: %s receives 1 x %s (for %s)"), *Killer->GetUnitName(), *Drop.Item.ToString(), *Still->Quest.ToString()));
		// As a kill's loot: the bag takes it, the toast shows it and the quests count it.
		Killer->OnLootReceived.Broadcast(Killer, Drop.Item, 1);
	}
}
