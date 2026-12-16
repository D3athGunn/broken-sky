#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/FileHelper.h"
#include "Misc/NetworkVersion.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "BrokenSky.h"

/**
 * Which builds may join each other (online stage 2, task online-003).
 *
 * A packaged build carries its id in BuildId.txt beside BrokenSky.uproject (Tools/Online/package_online.ps1 writes
 * it): the commit and the first hex digits of L_Zone's MD5. The map is not in Git, so this id is what says which
 * map a server and its clients have. Here the id goes into the engine's network version, which the engine compares
 * when a client joins: a client of another build is refused before it loads anything ("incompatible version").
 *
 * Without the file (the editor's own program, a build packaged without this script) the engine's own version stands,
 * as in stage 1. Nothing else is read from the file.
 *
 * For the test that a client of another build is refused (Tools/Online/refuse_build.ps1), a program that is not a
 * shipping build and was started for tests (-BSNetTests) takes -BSNetBuildId=<id> from its command line in place of
 * the file.
 */
namespace
{
	FString ReadBuildId()
	{
		FString Id;
#if !UE_BUILD_SHIPPING
		if (FParse::Param(FCommandLine::Get(), TEXT("BSNetTests")) && FParse::Value(FCommandLine::Get(), TEXT("-BSNetBuildId="), Id))
		{
			Id.TrimStartAndEndInline();
			return Id.Left(64);
		}
#endif
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("BuildId.txt"));
		if (FPaths::FileExists(Path) && FFileHelper::LoadFileToString(Id, *Path))
		{
			Id.TrimStartAndEndInline();
		}
		return Id.Left(64);
	}

	void UseBuildId()
	{
		const FString Id = ReadBuildId();
		if (Id.IsEmpty())
		{
			return;
		}
		// The engine's own checksum (project, its version, the engine's changelist, the network custom versions) with
		// the build's id beside it.
		const uint32 EngineVersion = FNetworkVersion::GetLocalNetworkVersion(false);
		const uint32 Combined = FCrc::StrCrc32(*FString::Printf(TEXT("%u %s"), EngineVersion, *Id.ToLower()));
		FNetworkVersion::GetLocalNetworkVersionOverride.BindLambda([Combined]() { return Combined; });
		FNetworkVersion::InvalidateNetworkChecksum();
		UE_LOG(LogBrokenSky, Display, TEXT("BSNetVersion: build %s, network version %u (the engine's own %u)"), *Id, Combined, EngineVersion);
	}

	// Before the first connection: when the engine has started, and before any map with a network is loaded.
	FDelayedAutoRegisterHelper GBSNetVersion(EDelayedRegisterRunPhase::EndOfEngineInit, []() { UseBuildId(); });
}
