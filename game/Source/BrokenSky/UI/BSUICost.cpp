#include "BSUICost.h"
#include "BrokenSky.h"
#include "HAL/IConsoleManager.h"

std::atomic<bool> FBSUICost::bOn = false;
std::atomic<bool> FBSUICost::bCheck = false;

namespace
{
	struct FBSUICostRow
	{
		uint64 Cycles = 0;
		int64 Times = 0;
	};
	struct FBSUICheckRow
	{
		int64 Times = 0;
		int64 Differed = 0;
		double Most = 0.0;
	};
	TMap<FName, FBSUICostRow> Stretches;
	TMap<FName, FBSUICheckRow> Checks;
	FBSUICostScope* Innermost = nullptr;
	uint64 SinceFrame = 0;

	/** What has to be compared while bs.UICheck is 1: one of them never asked for says "NO" too. */
	void ExpectChecks()
	{
		Checks.Reset();
		for (const TCHAR* What : { TEXT("points in the picture"), TEXT("widths of texts"), TEXT("heights of fonts") })
		{
			Checks.Add(What);
		}
	}

#if !BS_PUBLIC_BUILD // piece L: no test words in a public build
	TAutoConsoleVariable<int32> CVarCost(TEXT("bs.UICost"), 0, TEXT("1: count what each part of the interface costs on the game thread (bs.UICostTell writes it); 0: off."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable* Variable) { FBSUICost::Turn(Variable->GetInt() != 0); }));

	TAutoConsoleVariable<int32> CVarCheck(TEXT("bs.UICheck"), 0, TEXT("1: whatever the interface keeps or works out once for many is worked out the plain way too and compared (bs.UICostTell says the result); 0: off."),
		FConsoleVariableDelegate::CreateLambda([](IConsoleVariable* Variable) { FBSUICost::TurnCheck(Variable->GetInt() != 0); }));

	FAutoConsoleCommand TellCost(TEXT("bs.UICostTell"), TEXT("Writes what each part of the interface has cost a frame since it was counted from, and counts anew."),
		FConsoleCommandDelegate::CreateStatic(&FBSUICost::Tell));
#endif
}

void FBSUICost::Turn(bool bNow)
{
	bOn = bNow;
	Stretches.Reset();
	SinceFrame = GFrameCounter;
}

void FBSUICost::TurnCheck(bool bNow)
{
	bCheck = bNow;
	ExpectChecks();
}

void FBSUICost::Compare(FName What, double Apart)
{
	FBSUICheckRow& Row = Checks.FindOrAdd(What);
	++Row.Times;
	Row.Differed += Apart == 0.0 ? 0 : 1;      // (what is no number is no match either)
	Row.Most = FMath::Max(Row.Most, Apart);
}

void FBSUICost::Tell()
{
	for (const TPair<FName, FBSUICheckRow>& Entry : Checks)
	{
		if (Entry.Value.Times == 0)
		{
			if (bCheck)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("bs.UICheck: %s: nothing was compared: NO"), *Entry.Key.ToString());
			}
		}
		else if (Entry.Value.Differed == 0)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("bs.UICheck: %s: compared %lld times, all the same: yes"), *Entry.Key.ToString(), Entry.Value.Times);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("bs.UICheck: %s: compared %lld times, %lld differed, the most by %g: NO"), *Entry.Key.ToString(), Entry.Value.Times, Entry.Value.Differed, Entry.Value.Most);
		}
	}
	ExpectChecks();
	const double Frames = static_cast<double>(FMath::Max<uint64>(GFrameCounter - SinceFrame, 1));
	Stretches.ValueSort([](const FBSUICostRow& A, const FBSUICostRow& B) { return A.Cycles > B.Cycles; });
	double Whole = 0.0;
	for (const TPair<FName, FBSUICostRow>& Entry : Stretches)
	{
		const double Ms = FPlatformTime::ToMilliseconds64(Entry.Value.Cycles) / Frames;
		Whole += Ms;
		UE_LOG(LogBrokenSky, Display, TEXT("bs.UICost: %-18s %7.4f ms a frame, %7.1f times"), *Entry.Key.ToString(), Ms, Entry.Value.Times / Frames);
	}
	UE_LOG(LogBrokenSky, Display, TEXT("bs.UICost: together %.4f ms a frame over %.0f frames%s"), Whole, Frames, IsOn() ? TEXT("") : TEXT(" (bs.UICost is off: nothing was counted)"));
	Stretches.Reset();
	SinceFrame = GFrameCounter;
}

void FBSUICostScope::Begin(FName Name)
{
	// The loading screen paints on a thread of its own: only the game thread is counted.
	if (!IsInGameThread())
	{
		return;
	}
	Stretch = Name;
	Outer = Innermost;
	Innermost = this;
	bRuns = true;
	Began = FPlatformTime::Cycles64();
}

void FBSUICostScope::End()
{
	const uint64 Took = FPlatformTime::Cycles64() - Began;
	FBSUICostRow& Into = Stretches.FindOrAdd(Stretch);
	Into.Cycles += Took - FMath::Min(Took, Inner);
	++Into.Times;
	Innermost = Outer;
	if (Outer)
	{
		Outer->Inner += Took;
	}
}
