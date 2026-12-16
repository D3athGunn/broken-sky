#include "BSGraphics.h"

#include "BSSettingsCheats.h"
#include "BSText.h"
#include "BrokenSky.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "RHI.h"
#include "UObject/UObjectIterator.h"

namespace
{
	const int32 Epic = 3;

	UGameUserSettings* Engine()
	{
		return GEngine ? GEngine->GetGameUserSettings() : nullptr;
	}

	// Centimetres at which a foliage component's instances end, by the view distance level (0 at Epic: as the map has it),
	// and the share of that for small plants (flowers, bushes, pebbles: a bounding radius under SmallRadius).
	const int32 CullByLevel[4] = { 60000, 110000, 180000, 0 };
	const float SmallShare = 0.4f;
	const float SmallRadius = 220.f;

	const FName GroupView(TEXT("view"));
	const FName GroupShadows(TEXT("shadows"));
	const FName GroupGi(TEXT("gi"));
	const FName GroupReflections(TEXT("reflections"));
	const FName GroupFoliage(TEXT("foliage"));
	const FName GroupEffects(TEXT("effects"));
	const FName GroupPost(TEXT("post"));
	const FName GroupTextures(TEXT("textures"));
	const FName GroupAntiAliasing(TEXT("antialiasing"));

	// The two sections of the player's settings file that the engine writes at every exit (UGameUserSettings::SaveSettings).
	const TCHAR* QualitySection = TEXT("ScalabilityGroups");

	/** A section of the settings file as it was: its lines, a key that stood there several times (a list) as often again. */
	void WriteSection(const TCHAR* Section, const TArray<FString>& Lines)
	{
		GConfig->EmptySection(Section, GGameUserSettingsIni);
		TArray<FString> Keys;
		TMap<FString, TArray<FString>> Values;
		for (const FString& Line : Lines)
		{
			FString Key;
			FString Value;
			if (Line.Split(TEXT("="), &Key, &Value))
			{
				Keys.AddUnique(Key);
				Values.FindOrAdd(Key).Add(Value);
			}
		}
		for (const FString& Key : Keys)
		{
			const TArray<FString>& Of = Values[Key];
			if (Of.Num() == 1)
			{
				GConfig->SetString(Section, *Key, *Of[0], GGameUserSettingsIni);
			}
			else
			{
				GConfig->SetArray(Section, *Key, Of, GGameUserSettingsIni);
			}
		}
	}

	const FName FoliageActor(TEXT("InstancedFoliageActor"));
}

bool UBSGraphicsSubsystem::IsFoliage(const UHierarchicalInstancedStaticMeshComponent* Component, const UWorld* World)
{
	// By the owner's class name, not by a cast: the game does not link the foliage module for one question.
	const AActor* Owner = Component ? Component->GetOwner() : nullptr;
	return Owner && World && Component->GetWorld() == World && Owner->GetClass()->GetFName() == FoliageActor;
}

bool UBSGraphicsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !IsRunningDedicatedServer();
}

UBSGraphicsSubsystem* UBSGraphicsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UBSGraphicsSubsystem>() : nullptr;
}

void UBSGraphicsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	bSaved = (!FApp::IsUnattended() && !GIsEditor) || FParse::Param(FCommandLine::Get(), TEXT("BSUserSettings"));
	// A test's window keeps the size and the mode its command line gave it, also when it uses what is saved;
	// -BSWindowSettings lets one test change its own window (settings_window_size).
	bWindow = (!FApp::IsUnattended() && !GIsEditor) || FParse::Param(FCommandLine::Get(), TEXT("BSWindowSettings"));
	PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UBSGraphicsSubsystem::OnPostLoadMap);
	UBSSettingsCheats::RegisterWithCheatManagers();
	if (UGameUserSettings* Settings = Engine())
	{
		// (In the editor nothing is forced: play in the editor runs at the quality the editor's user chose, as before
		// there were settings. And a person's saved settings are left exactly as the engine loaded them: nothing here
		// changes a level the player did not touch.)
		if (!bSaved && !GIsEditor)
		{
			// A test: what the settings file holds is kept to be given back at the end; then the defaults, whatever
			// a person or another test saved. Nothing is written.
			KeepFile();
			Settings->SetOverallScalabilityLevel(Epic);
			Settings->ScalabilityQuality.ResolutionQuality = 0.f;
			Settings->SetFrameRateLimit(0.f);
			Settings->SetVSyncEnabled(false);
			PutQuality();
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Graphics: %s | %s"), bSaved ? TEXT("the saved settings") : TEXT("the defaults (a test; -BSUserSettings uses what is saved)"), *Describe());
}

void UBSGraphicsSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
	// The game is over: the engine has just written this run's settings to the player's file (UGameEngine::PreExit
	// saves them before it shuts the game instance down). A test's are not the player's: the file gets back what it held.
	GiveFileBack();
	Super::Deinitialize();
}

void UBSGraphicsSubsystem::KeepFile()
{
	const UGameUserSettings* Settings = Engine();
	if (!Settings || !GConfig)
	{
		return;
	}
	KeptQuality.Reset();
	KeptSettings.Reset();
	GConfig->GetSection(QualitySection, KeptQuality, GGameUserSettingsIni);
	GConfig->GetSection(*Settings->GetClass()->GetPathName(), KeptSettings, GGameUserSettingsIni);
	bFileKept = true;
}

void UBSGraphicsSubsystem::GiveFileBack()
{
	const UGameUserSettings* Settings = Engine();
	if (!bFileKept || !Settings || !GConfig)
	{
		return;
	}
	bFileKept = false;
	WriteSection(QualitySection, KeptQuality);
	WriteSection(*Settings->GetClass()->GetPathName(), KeptSettings);
	GConfig->Flush(false, GGameUserSettingsIni);
	UE_LOG(LogBrokenSky, Display, TEXT("Graphics: a test's settings are not kept: the settings file holds again what it held at the start (%d and %d lines)"), KeptQuality.Num(), KeptSettings.Num());
}

const TArray<FName>& UBSGraphicsSubsystem::Groups()
{
	static const TArray<FName> List = { GroupView, GroupShadows, GroupGi, GroupReflections, GroupFoliage, GroupEffects, GroupPost, GroupTextures, GroupAntiAliasing };
	return List;
}

FString UBSGraphicsSubsystem::GroupName(FName Group)
{
	if (Group == GroupView) { return BSLOC("View distance"); }
	if (Group == GroupShadows) { return BSLOC("Shadows"); }
	if (Group == GroupGi) { return BSLOC("Global illumination"); }
	if (Group == GroupReflections) { return BSLOC("Reflections"); }
	if (Group == GroupFoliage) { return BSLOC("Grass and plants"); }
	if (Group == GroupEffects) { return BSLOC("Effects"); }
	if (Group == GroupPost) { return BSLOC("Post-processing"); }
	if (Group == GroupTextures) { return BSLOC("Textures"); }
	if (Group == GroupAntiAliasing) { return BSLOC("Anti-aliasing"); }
	return Group.ToString();
}

FString UBSGraphicsSubsystem::LevelName(int32 Level)
{
	switch (Level)
	{
	case 0: return BSLOC("Low");
	case 1: return BSLOC("Medium");
	case 2: return BSLOC("High");
	case 3: return BSLOC("Epic");
	default: return BSLOC("Custom");
	}
}

int32 UBSGraphicsSubsystem::GetGroup(FName Group) const
{
	return FMath::Clamp(GetGroupRaw(Group), 0, Epic);
}

int32 UBSGraphicsSubsystem::GetGroupRaw(FName Group) const
{
	const UGameUserSettings* Settings = Engine();
	if (!Settings)
	{
		return Epic;
	}
	int32 Level = Epic;
	if (Group == GroupView) { Level = Settings->GetViewDistanceQuality(); }
	else if (Group == GroupShadows) { Level = Settings->GetShadowQuality(); }
	else if (Group == GroupGi) { Level = Settings->GetGlobalIlluminationQuality(); }
	else if (Group == GroupReflections) { Level = Settings->GetReflectionQuality(); }
	else if (Group == GroupFoliage) { Level = Settings->GetFoliageQuality(); }
	else if (Group == GroupEffects) { Level = Settings->GetVisualEffectQuality(); }
	else if (Group == GroupPost) { Level = Settings->GetPostProcessingQuality(); }
	else if (Group == GroupTextures) { Level = Settings->GetTextureQuality(); }
	else if (Group == GroupAntiAliasing) { Level = Settings->GetAntiAliasingQuality(); }
	return FMath::Max(Level, 0);
}

void UBSGraphicsSubsystem::SetGroup(FName Group, int32 Level)
{
	UGameUserSettings* Settings = Engine();
	if (!Settings)
	{
		return;
	}
	Level = FMath::Clamp(Level, 0, Epic);
	if (Group == GroupView) { Settings->SetViewDistanceQuality(Level); }
	else if (Group == GroupShadows) { Settings->SetShadowQuality(Level); }
	else if (Group == GroupGi) { Settings->SetGlobalIlluminationQuality(Level); }
	else if (Group == GroupReflections) { Settings->SetReflectionQuality(Level); }
	else if (Group == GroupFoliage) { Settings->SetFoliageQuality(Level); }
	else if (Group == GroupEffects) { Settings->SetVisualEffectQuality(Level); }
	else if (Group == GroupPost) { Settings->SetPostProcessingQuality(Level); }
	else if (Group == GroupTextures) { Settings->SetTextureQuality(Level); }
	else if (Group == GroupAntiAliasing) { Settings->SetAntiAliasingQuality(Level); }
	else
	{
		return;
	}
	FollowPreset();
	ApplyQuality();
}

void UBSGraphicsSubsystem::FollowPreset()
{
	UGameUserSettings* Settings = Engine();
	const int32 Level = NineAgree();
	if (Settings && Level >= 0)
	{
		Settings->SetShadingQuality(Level);
		Settings->SetLandscapeQuality(Level);
	}
}

int32 UBSGraphicsSubsystem::NineAgree() const
{
	// By the levels as the engine has them: a group over Epic (Cinematic, from the console) is no preset of the window's.
	const int32 First = GetGroupRaw(Groups()[0]);
	if (First > Epic)
	{
		return INDEX_NONE;
	}
	for (const FName Group : Groups())
	{
		if (GetGroupRaw(Group) != First)
		{
			return INDEX_NONE;
		}
	}
	return First;
}

int32 UBSGraphicsSubsystem::GetPreset() const
{
	// A preset is every group of the engine at one level, the two the window does not show too: with those set
	// otherwise by hand no button is lit, and a click on one makes it whole.
	const UGameUserSettings* Settings = Engine();
	const int32 Level = NineAgree();
	return Settings && Level >= 0 && Settings->GetShadingQuality() == Level && Settings->GetLandscapeQuality() == Level ? Level : INDEX_NONE;
}

void UBSGraphicsSubsystem::SetPreset(int32 Level)
{
	if (UGameUserSettings* Settings = Engine())
	{
		// Every group of the engine, also the two the window does not show one by one (shading, landscape).
		const float Scale = Settings->ScalabilityQuality.ResolutionQuality;
		Settings->SetOverallScalabilityLevel(FMath::Clamp(Level, 0, Epic));
		Settings->ScalabilityQuality.ResolutionQuality = Scale;   // the preset does not change the player's resolution scale
		ApplyQuality();
	}
}

int32 UBSGraphicsSubsystem::GetResolutionPercent() const
{
	const UGameUserSettings* Settings = Engine();
	const int32 Percent = Settings ? FMath::RoundToInt(Settings->ScalabilityQuality.ResolutionQuality) : 0;
	return Percent < 50 ? 0 : FMath::Min(Percent, 100);
}

void UBSGraphicsSubsystem::SetResolutionPercent(int32 Percent)
{
	if (UGameUserSettings* Settings = Engine())
	{
		// 0 is the engine's own choice (r.ScreenPercentage 0): what the game has always run at. It is the default.
		Settings->ScalabilityQuality.ResolutionQuality = Percent < 50 ? 0.f : static_cast<float>(FMath::Min(Percent, 100));
		ApplyQuality();
	}
}

int32 UBSGraphicsSubsystem::GetWindowMode() const
{
	const UGameUserSettings* Settings = Engine();
	switch (Settings ? Settings->GetFullscreenMode() : EWindowMode::Windowed)
	{
	case EWindowMode::Fullscreen: return 0;
	case EWindowMode::WindowedFullscreen: return 1;
	default: return 2;
	}
}

void UBSGraphicsSubsystem::SetWindowMode(int32 Mode)
{
	if (UGameUserSettings* Settings = Engine())
	{
		// A window without borders has the screen's own size. The size the player chose before is kept for the way
		// back (for this run of the game): Windowed after Borderless is the window it was, not one as large as the screen.
		const int32 Was = GetWindowMode();
		if (Mode == 1 && Was != 1)
		{
			ChosenSize = Settings->GetScreenResolution();
		}
		Settings->SetFullscreenMode(Mode == 0 ? EWindowMode::Fullscreen : Mode == 1 ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		if (Mode == 1)
		{
			Settings->SetScreenResolution(Settings->GetDesktopResolution());
		}
		else if (Was == 1 && ChosenSize.X > 0 && ChosenSize.Y > 0)
		{
			Settings->SetScreenResolution(ChosenSize);
		}
		ApplyWindow();
	}
}

const TArray<FIntPoint>& UBSGraphicsSubsystem::GetResolutions()
{
	if (!bResolutionsAsked)
	{
		bResolutionsAsked = true;
		FScreenResolutionArray Found;
		const bool bAnswered = RHIGetAvailableResolutions(Found, true) && Found.Num() > 0;
		for (const FScreenResolutionRHI& Each : Found)
		{
			if (Each.Width >= 1280 && Each.Height >= 720)
			{
				Resolutions.AddUnique(FIntPoint(Each.Width, Each.Height));
			}
		}
		if (!bAnswered)
		{
			// The display could not be asked or named no size at all (a machine with no screen attached): the usual
			// three, so the row has choices. A display that named only smaller sizes gets none: the row then cannot step.
			for (const FIntPoint Usual : { FIntPoint(1280, 720), FIntPoint(1600, 900), FIntPoint(1920, 1080) })
			{
				Resolutions.AddUnique(Usual);
			}
		}
		Resolutions.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X > B.X : A.Y > B.Y; });
	}
	return Resolutions;
}

FIntPoint UBSGraphicsSubsystem::GetResolution() const
{
	const UGameUserSettings* Settings = Engine();
	return Settings ? Settings->GetScreenResolution() : FIntPoint(1920, 1080);
}

void UBSGraphicsSubsystem::SetResolution(FIntPoint Size)
{
	if (UGameUserSettings* Settings = Engine())
	{
		Settings->SetScreenResolution(Size);
		ApplyWindow();
	}
}

bool UBSGraphicsSubsystem::GetVSync() const
{
	const UGameUserSettings* Settings = Engine();
	return Settings && Settings->IsVSyncEnabled();
}

void UBSGraphicsSubsystem::SetVSync(bool bOn)
{
	if (UGameUserSettings* Settings = Engine())
	{
		Settings->SetVSyncEnabled(bOn);
		ApplyQuality();
	}
}

int32 UBSGraphicsSubsystem::GetFrameCap() const
{
	const UGameUserSettings* Settings = Engine();
	return Settings ? FMath::RoundToInt(Settings->GetFrameRateLimit()) : 0;
}

float UBSGraphicsSubsystem::GetFrameCapExact() const
{
	const UGameUserSettings* Settings = Engine();
	return Settings ? FMath::Max(Settings->GetFrameRateLimit(), 0.f) : 0.f;
}

void UBSGraphicsSubsystem::SetFrameCap(int32 Frames)
{
	if (UGameUserSettings* Settings = Engine())
	{
		Settings->SetFrameRateLimit(static_cast<float>(FMath::Max(Frames, 0)));
		ApplyQuality();
	}
}

void UBSGraphicsSubsystem::ResetToDefaults()
{
	if (UGameUserSettings* Settings = Engine())
	{
		Settings->SetOverallScalabilityLevel(Epic);
		Settings->ScalabilityQuality.ResolutionQuality = 0.f;
		Settings->SetFrameRateLimit(0.f);
		Settings->SetVSyncEnabled(false);
		ApplyQuality();
	}
}

void UBSGraphicsSubsystem::PutQuality()
{
	UGameUserSettings* Settings = Engine();
	if (!Settings)
	{
		return;
	}
	Settings->ApplyNonResolutionSettings();
	// The engine does nothing for a resolution quality of 0 ("use the project's default"): after a percentage it
	// would leave that percentage standing. 0 is put back by hand, at the same rank the engine set the percentage.
	if (Settings->ScalabilityQuality.ResolutionQuality <= 0.f)
	{
		static IConsoleVariable* Percentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		if (Percentage && Percentage->GetFloat() > 0.f)
		{
			Percentage->Set(0.f, ECVF_SetByScalability);
			if (Percentage->GetFloat() > 0.f)
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Graphics: r.ScreenPercentage stays %.0f: something of a higher rank than the settings holds it (the console, the command line)"), Percentage->GetFloat());
			}
		}
	}
}

void UBSGraphicsSubsystem::ApplyQuality()
{
	PutQuality();
	Save();
	ApplyWorld(GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr);
	UE_LOG(LogBrokenSky, Display, TEXT("Graphics: %s | %s"), *Describe(), *DescribeWorld());
}

void UBSGraphicsSubsystem::ApplyWindow()
{
	if (UGameUserSettings* Settings = Engine())
	{
		// A test's window keeps the size its command line gave it.
		if (bWindow)
		{
			Settings->ApplyResolutionSettings(false);
		}
		Save();
	}
	UE_LOG(LogBrokenSky, Display, TEXT("Graphics: %s"), *Describe());
}

void UBSGraphicsSubsystem::Save()
{
	if (bSaved)
	{
		if (UGameUserSettings* Settings = Engine())
		{
			Settings->SaveSettings();
		}
	}
}

void UBSGraphicsSubsystem::OnPostLoadMap(UWorld* World)
{
	// Only this game's own world (play in the editor can have several games, each with its subsystem).
	if (!World || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}
	// The old level's components are gone with it; what is kept of them is no use.
	Before.Reset();
	ApplyWorld(World);
}

void UBSGraphicsSubsystem::ApplyWorld(UWorld* World)
{
	Culled = 0;
	Thinned = 0;
	Seen = 0;
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	const int32 View = GetGroup(GroupView);
	const int32 Foliage = GetGroup(GroupFoliage);
	// Nothing is touched now and nothing is asked: leave the map's components alone (the game as it was).
	if (View >= Epic && Foliage >= Epic && Before.Num() == 0)
	{
		return;
	}
	for (TObjectIterator<UHierarchicalInstancedStaticMeshComponent> It; It; ++It)
	{
		UHierarchicalInstancedStaticMeshComponent* Component = *It;
		if (!IsFoliage(Component, World))
		{
			continue;
		}
		++Seen;
		const UStaticMesh* Mesh = Component->GetStaticMesh();
		const bool bSmall = Mesh && Mesh->GetBounds().SphereRadius < SmallRadius;
		FIntVector* Was = Before.Find(Component);
		if (!Was)
		{
			Was = &Before.Add(Component, FIntVector(Component->InstanceStartCullDistance, Component->InstanceEndCullDistance, Component->bEnableDensityScaling ? 1 : 0));
		}
		// The end of its instances: from the view distance level, never farther than the map's own; at Epic the map's own.
		int32 End = Was->Y;
		if (View < Epic)
		{
			const int32 Wanted = FMath::RoundToInt(CullByLevel[View] * (bSmall ? SmallShare : 1.f));
			End = Was->Y > 0 ? FMath::Min(Was->Y, Wanted) : Wanted;
			++Culled;
		}
		if (Component->InstanceEndCullDistance != End)
		{
			Component->SetCullDistances(Was->X, End);
		}
		// Small plants nobody can bump into follow the density scale of the foliage level (foliage.DensityScale);
		// at Epic they are given back as the map has them (the scale is 1 there, so all of them stand again first).
		const bool bThin = Foliage < Epic && bSmall && Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
		if (bThin)
		{
			Component->bEnableDensityScaling = true;
			Component->UpdateDensityScaling();
			++Thinned;
		}
		else if (Was->Z == 0 && Component->bEnableDensityScaling)
		{
			// The flag off first: the engine then builds the component at full density whatever the scale is.
			Component->bEnableDensityScaling = false;
			Component->UpdateDensityScaling();
		}
	}
	// Everything is as the map has it again: nothing is kept, and the next change that is not the world's looks at nothing.
	if (View >= Epic && Foliage >= Epic)
	{
		Before.Reset();
	}
}

FString UBSGraphicsSubsystem::Describe() const
{
	FString Out = FString::Printf(TEXT("preset %s"), *LevelName(GetPreset()));
	for (const FName Group : Groups())
	{
		// (Lower case by hand: a name's letters are those of whoever wrote it first, and the engine has a "View".)
		Out += FString::Printf(TEXT(" %s=%d"), *Group.ToString().ToLower(), GetGroupRaw(Group));
	}
	const UGameUserSettings* Settings = Engine();
	const FIntPoint Size = GetResolution();
	Out += FString::Printf(TEXT(" (shading=%d landscape=%d) | scale %d (0: the engine's own) | mode %d %dx%d | vsync %d | cap %d"),
		Settings ? Settings->GetShadingQuality() : -1, Settings ? Settings->GetLandscapeQuality() : -1,
		GetResolutionPercent(), GetWindowMode(), Size.X, Size.Y, GetVSync() ? 1 : 0, GetFrameCap());
	return Out;
}

FString UBSGraphicsSubsystem::DescribeWorld() const
{
	return FString::Printf(TEXT("foliage components %d, with a cull distance from the view level %d, following the density scale %d"), Seen, Culled, Thinned);
}
