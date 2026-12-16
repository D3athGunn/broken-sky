// A realm server's word about itself, for whoever runs the machine (stage 7, server/realms.py health): one small file, written
// anew every five seconds. A server that stands still writes none, and that is the first thing looked at.
#include "BSNetRealm.h"
#include "BrokenSky.h"
#include "BSAIPlayerSubsystem.h"
#include "BSNetLine.h"
#include "BSNetRequests.h"
#include "BSNetSettings.h"
#include "Async/Async.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/FileHelper.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	/** The disk is another thread's business: a slow one holds no tick, and no world's end either. One for the process: a next
	 *  world's realm writes the same file, and only when this one is done. */
	TFuture<bool> StateWrite;
}

void UBSNetRealm::TickState(double Time)
{
	constexpr double StateSeconds = 5.0;
	constexpr double LateMs = 100.0;   // three ticks of a server that thinks 30 times a second: what a player feels
	// From one tick to the next by the real clock, as the players feel it: the work and the wait for the machine's turn.
	const double Ms = TickedAt > 0.0 ? (Time - TickedAt) * 1000.0 : 0.0;
	TickedAt = Time;
	if (TickCountUntil <= 0.0 || Time - TickCountUntil > StateSeconds * UE_ARRAY_COUNT(TickCounts))
	{
		TickCountUntil = Time + StateSeconds;   // (the first one; or it stood still for longer than all of them hold)
		for (FTickCount& Each : TickCounts)
		{
			Each = FTickCount();
		}
	}
	for (; Time >= TickCountUntil; TickCountUntil += StateSeconds)   // (by the clock, not by the writing, which may wait)
	{
		TickCountNow = (TickCountNow + 1) % UE_ARRAY_COUNT(TickCounts);
		TickCounts[TickCountNow] = FTickCount();
	}
	FTickCount& Here = TickCounts[TickCountNow];
	++Here.Ticks;
	Here.SumMs += Ms;
	Here.WorstMs = FMath::Max(Here.WorstMs, Ms);
	Here.Late += Ms > LateMs ? 1 : 0;
	if (Time < NextState || (StateWrite.IsValid() && !StateWrite.IsReady()))
	{
		return;
	}
	NextState = Time + StateSeconds;
	FTickCount Minute;
	for (const FTickCount& Each : TickCounts)
	{
		Minute.Ticks += Each.Ticks;
		Minute.Late += Each.Late;
		Minute.SumMs += Each.SumMs;
		Minute.WorstMs = FMath::Max(Minute.WorstMs, Each.WorstMs);
	}

	double Unwritten = 0.0;
	int32 Players = 0;
	for (const FHeroPtr& Hero : Heroes)
	{
		Players += Hero->bLoaded && !Hero->bLeaving ? 1 : 0;
		Unwritten = Hero->bLoaded ? FMath::Max(Unwritten, Time - Hero->SettledAt) : Unwritten;
	}
	const UBSAIPlayerSubsystem* Crowd = UBSAIPlayerSubsystem::Get(this);
	const TSharedRef<FJsonObject> Out = MakeShared<FJsonObject>();
	Out->SetNumberField(TEXT("at"), static_cast<double>(FDateTime::UtcNow().ToUnixTimestamp()));
	Out->SetNumberField(TEXT("realm"), Realm);
	Out->SetBoolField(TEXT("known"), bReady);
	Out->SetBoolField(TEXT("ending"), bEnding || bOver);
	Out->SetNumberField(TEXT("players"), Players);
	Out->SetNumberField(TEXT("ai_players"), Crowd ? Crowd->GetOnlineCount() : 0);
	Out->SetNumberField(TEXT("ticks"), Minute.Ticks);
	Out->SetNumberField(TEXT("late"), Minute.Late);
	Out->SetNumberField(TEXT("tick_ms"), FMath::RoundToDouble(Minute.SumMs / FMath::Max(Minute.Ticks, 1)));
	Out->SetNumberField(TEXT("tick_ms_most"), FMath::RoundToDouble(Minute.WorstMs));
	Out->SetNumberField(TEXT("memory_mb"), static_cast<double>(FPlatformMemory::GetStats().UsedVirtual / (1024 * 1024)));
	Out->SetNumberField(TEXT("service_silent_s"), FMath::RoundToDouble(Time - AnsweredAt));
	Out->SetNumberField(TEXT("unwritten_s"), FMath::RoundToDouble(Unwritten));
	Out->SetNumberField(TEXT("save_every_s"), UBSNetSettings::Get()->RealmSaveSeconds);
	Out->SetNumberField(TEXT("refused"), static_cast<double>(FBSNetRequests::Refused));
	Out->SetNumberField(TEXT("door_closed"), DoorClosed);
	Out->SetNumberField(TEXT("line_dropped"), static_cast<double>(FBSNetLine::CountDropped()));
	FString Text;
	FJsonSerializer::Serialize(Out, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
	StateWrite = Async(EAsyncExecution::ThreadPool, [File = StateFile, Text]()
	{
		// (Whole from its first moment; where a reader holds the old one open this once, the next one comes in five seconds.)
		const FString Part = File + TEXT(".part");
		return FFileHelper::SaveStringToFile(Text, *Part, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) && IFileManager::Get().Move(*File, *Part, true, true, false, true);
	});
}
