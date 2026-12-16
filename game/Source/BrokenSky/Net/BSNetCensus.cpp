#include "BSNetCensus.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	TMap<FString, FBSNetCensus::FCount>& CensusCounts()
	{
		static TMap<FString, FBSNetCensus::FCount> Counts;
		return Counts;
	}
}

void FBSNetCensus::Add(const TCHAR* Name, FCount Count)
{
#if !UE_BUILD_SHIPPING
	static const bool bAsked = IsRunningDedicatedServer() && FCString::Strifind(FCommandLine::Get(), TEXT("-BSLoadTicks=")) != nullptr;
	if (bAsked)
	{
		CensusCounts().Add(Name, MoveTemp(Count));
	}
#endif
}

TArray<TPair<FString, int32>> FBSNetCensus::Read(const UWorld& World)
{
	TArray<FString> Names;
	CensusCounts().GetKeys(Names);
	Names.Sort();
	TArray<TPair<FString, int32>> Out;
	for (const FString& Name : Names)
	{
		Out.Emplace(Name, CensusCounts()[Name](World));
	}
	return Out;
}
