#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BSQuestSubsystem.h"
#include "BSNetQuestComponent.generated.h"

/** One objective's count in a quest of his. */
USTRUCT()
struct FBSNetQuestCount
{
	GENERATED_BODY()

	UPROPERTY()
	FName Objective;

	UPROPERTY()
	int32 Count = 0;
};

/** One quest of his book: how far he is with it, or that it left the book (given up). */
USTRUCT()
struct FBSNetQuestRow
{
	GENERATED_BODY()

	UPROPERTY()
	FName Quest;

	UPROPERTY()
	bool bGone = false;

	UPROPERTY()
	EBSQuestState State = EBSQuestState::Active;

	UPROPERTY()
	int32 Step = 0;

	UPROPERTY()
	TArray<FBSNetQuestCount> Counts;

	/** What he has seen through a glass (FBSQuestProgress::Sights). */
	UPROPERTY()
	TArray<FName> Sights;
};

/**
 * What the server tells a hero's own client of his quests, reliably and in order: the rows of his book that changed, the
 * order of his log, his titles and what the quests unlocked, and then what the rules said (ids and numbers: his client
 * writes the text). The first one a player gets has the whole book (bWhole).
 */
USTRUCT()
struct FBSNetQuestNews
{
	GENERATED_BODY()

	UPROPERTY()
	bool bWhole = false;

	UPROPERTY()
	TArray<FBSNetQuestRow> Rows;

	UPROPERTY()
	TArray<FName> Order;

	UPROPERTY()
	TArray<FName> Titles;

	UPROPERTY()
	TArray<FString> Unlocks;

	/** The lamps he lit and the like (UBSQuestSession::UsedPoints). */
	UPROPERTY()
	TArray<FName> UsedPoints;

	UPROPERTY()
	TArray<FBSQuestWord> Words;
};

/**
 * A hero's quests online (stage 3, part 3; task online-003). Part of every hero; in single player it does nothing.
 *
 * The server's quests keep his book (UBSQuestSubsystem::ServeHero) and run the rules of single player in it. This
 * component hands them what he asks (quest.talk, quest.accept, quest.turnin, quest.abandon, quest.use: BSNetQuestComponent.cpp,
 * each checked as a cheater's) and tells his own client what changed. Nobody else is told: another player's quests are
 * not shown.
 */
UCLASS(ClassGroup = (BrokenSky))
class BROKENSKY_API UBSNetQuestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBSNetQuestComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The hero's quest part, if he has one. */
	static UBSNetQuestComponent* Of(const AActor* Hero);

	/** Once for the whole process: what the server does with a player's requests. */
	static void RegisterOnce();

	/** The server: his quests there (null until he is a unit of combat with a bag). */
	UBSQuestServed* GetServed() const;
	/** The server: the answer to a request that named a person, behind what the rules said of it. */
	void Answer(FName NpcId, bool bDone, int32 Ask);
	/** He is told why, where his own window could not know yet (he died, or the person is out of his reach here). */
	void TellWhy(const FString& Why);
	/** The same of a thing he used. */
	void AnswerUse(FName ObjectId, int32 Point, bool bDone, int32 Ask);
	/** On the server: his client has this hero anew and knows nothing of the book: it is told the whole at the next tick. */
	void TellAgain() { Told = nullptr; }

	/**
	 * For the tests' snapshots (BSNetSee), where this machine knows it (the server and his own client; na on the others):
	 * quests: each quest of his book in the order of their ids: the id, a (active), r (ready to hand in) or d (done), the
	 * step, and each objective's count ("q_the_reeves_welcome:r:1:o1.1", "-" for none yet); none for an empty book; wait
	 * on his client before the server's first word. qlog: the order of his log.
	 */
	FString DescribeState() const;

private:
	UFUNCTION(Client, Reliable)
	void ClientNews(const FBSNetQuestNews& News);

	/** The server: what changed since his client was last told, or all of it to a player who has not been told yet. */
	void TellClient(UBSQuestServed& Served);

	/** His client: told, and not shown yet (the quests' data or the level's people are not here yet). */
	UPROPERTY()
	TArray<FBSNetQuestNews> Waiting;
	/** His client: this copy of his hero has asked for the whole book. */
	bool bAskedBook = false;
	void ShowWaiting();

	/** The server: whom it told, and the book as that player has it. */
	TWeakObjectPtr<const AController> Told;
	/** The server: his record, looked up again twice a second (a body may change its bag or its player). */
	TWeakObjectPtr<UBSQuestServed> Mine;
	double NextLook = 0.0;
	TMap<FName, FBSNetQuestRow> ToldRows;
};
