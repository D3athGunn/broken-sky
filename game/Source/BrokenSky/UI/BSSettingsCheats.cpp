#include "BSSettingsCheats.h"

#include "BSGraphics.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SWindow.h"

namespace
{
	/**
	 * What BSGraphicsRemember kept: the console variables, and of each foliage component X its start cull distance, Y
	 * its end, Z whether it follows the density scale, W how many of its instances the engine has built to be drawn
	 * (fewer than it holds while the density scale thins it).
	 */
	typedef TMap<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, FIntVector4> FFoliageReading;
	TMap<FString, FString> Remembered;
	FFoliageReading RememberedFoliage;

	/** Every foliage component of the world as it stands now; OutBuilding: how many are still being built by the engine. */
	FFoliageReading FoliageNow(const UWorld* World, int32* OutBuilding = nullptr)
	{
		FFoliageReading Out;
		int32 Building = 0;
		for (TObjectIterator<UHierarchicalInstancedStaticMeshComponent> It; It; ++It)
		{
			if (UBSGraphicsSubsystem::IsFoliage(*It, World))
			{
				Out.Add(*It, FIntVector4(It->InstanceStartCullDistance, It->InstanceEndCullDistance, It->bEnableDensityScaling ? 1 : 0, It->NumBuiltRenderInstances));
				Building += It->IsAsyncBuilding() || !It->IsTreeFullyBuilt() ? 1 : 0;
			}
		}
		if (OutBuilding)
		{
			*OutBuilding = Building;
		}
		return Out;
	}

	/**
	 * How many foliage components stand otherwise than they were remembered (their distances, their flag, or how many
	 * of their instances are built to be drawn), and how many there are. OutThinned: how many have fewer instances
	 * built than they had; OutBuilding: how many the engine is still building.
	 */
	int32 FoliageChanged(const UWorld* World, int32& OutSeen, int32* OutThinned = nullptr, int32* OutBuilding = nullptr)
	{
		const FFoliageReading Now = FoliageNow(World, OutBuilding);
		OutSeen = Now.Num();
		int32 Changed = 0;
		int32 Thinned = 0;
		for (const TPair<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, FIntVector4>& Each : Now)
		{
			const FIntVector4* Was = RememberedFoliage.Find(Each.Key);
			if (!Was || *Was != Each.Value)
			{
				++Changed;
			}
			if (Was && Each.Value.W < Was->W)
			{
				++Thinned;
			}
		}
		// A component that was kept and is gone counts too: "all as they were" is said of the same components.
		for (const TPair<TWeakObjectPtr<UHierarchicalInstancedStaticMeshComponent>, FIntVector4>& Each : RememberedFoliage)
		{
			if (!Now.Contains(Each.Key))
			{
				++Changed;
			}
		}
		if (OutThinned)
		{
			*OutThinned = Thinned;
		}
		return Changed;
	}

	/**
	 * Every console variable that a quality level of the scalability files names (the engine's and the game's, as the
	 * engine merged them), and what the settings drive beside the levels, each with its value now.
	 */
	TMap<FString, FString> QualityValues()
	{
		TMap<FString, FString> Out;
		auto Add = [&Out](const FString& Name)
		{
			if (const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name))
			{
				Out.Add(Name, Variable->GetString());
			}
		};
		TArray<FString> Sections;
		GConfig->GetSectionNames(GScalabilityIni, Sections);
		for (const FString& Section : Sections)
		{
			if (!Section.Contains(TEXT("@")))
			{
				continue;
			}
			TArray<FString> Lines;
			GConfig->GetSection(*Section, Lines, GScalabilityIni);
			for (const FString& Line : Lines)
			{
				FString Key;
				FString Value;
				if (Line.Split(TEXT("="), &Key, &Value))
				{
					Add(Key.TrimStartAndEnd());
				}
			}
		}
		for (const TCHAR* Name : { TEXT("sg.ResolutionQuality"), TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"),
			TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"),
			TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("sg.LandscapeQuality"), TEXT("r.ScreenPercentage"), TEXT("t.MaxFPS"), TEXT("r.VSync") })
		{
			Add(Name);
		}
		Out.KeySort([](const FString& A, const FString& B) { return A < B; });
		return Out;
	}

	/** Error lines for what differs between two readings; returns how many differ. */
	int32 SayDifferences(const TCHAR* Command, const TMap<FString, FString>& Was, const TMap<FString, FString>& Now)
	{
		int32 Differ = 0;
		for (const TPair<FString, FString>& Each : Now)
		{
			const FString* Old = Was.Find(Each.Key);
			if (!Old || !Old->Equals(Each.Value, ESearchCase::CaseSensitive))
			{
				if (++Differ <= 40)
				{
					UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s is %s, it was %s"), Command, *Each.Key, *Each.Value, Old ? **Old : TEXT("(not there)"));
				}
			}
		}
		for (const TPair<FString, FString>& Each : Was)
		{
			if (!Now.Contains(Each.Key) && ++Differ <= 40)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("%s: NO, %s is not there now, it was %s"), Command, *Each.Key, *Each.Value);
			}
		}
		return Differ;
	}

	FString DumpFile(const FString& Name)
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Graphics"), Name + TEXT(".txt"));
	}

	int32 TabOf(FName Tab)
	{
		return Tab == TEXT("general") ? 0 : Tab == TEXT("graphics") ? 1 : Tab == TEXT("controls") ? 2 : INDEX_NONE;
	}
}

void UBSSettingsCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSSettingsCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSSettingsCheats>(Manager));
		}
	};
	UCheatManager::RegisterForOnCheatManagerCreated(FOnCheatManagerCreated::FDelegate::CreateLambda(Add));
	for (TObjectIterator<UCheatManager> It; It; ++It)
	{
		if (!It->HasAnyFlags(RF_ClassDefaultObject))
		{
			Add(*It);
		}
	}
}

void UBSSettingsCheats::BSGraphics()
{
	const UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld());
	auto Value = [](const TCHAR* Name)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetString() : FString(TEXT("?"));
	};
	UE_LOG(LogBrokenSky, Display, TEXT("BSGraphics: %s | %s | r.ViewDistanceScale=%s grass.CullDistanceScale=%s foliage.DensityScale=%s grass.DensityScale=%s r.ShadowQuality=%s vsm.bias=%s vsm.rays=%s fx.Niagara.QualityLevel=%s r.ScreenPercentage=%s t.MaxFPS=%s r.VSync=%s | saved: %s"),
		Graphics ? *Graphics->Describe() : TEXT("no graphics subsystem"), Graphics ? *Graphics->DescribeWorld() : TEXT(""),
		*Value(TEXT("r.ViewDistanceScale")), *Value(TEXT("grass.CullDistanceScale")), *Value(TEXT("foliage.DensityScale")), *Value(TEXT("grass.DensityScale")), *Value(TEXT("r.ShadowQuality")),
		*Value(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional")), *Value(TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional")), *Value(TEXT("fx.Niagara.QualityLevel")),
		*Value(TEXT("r.ScreenPercentage")), *Value(TEXT("t.MaxFPS")), *Value(TEXT("r.VSync")), Graphics && Graphics->UsesSaved() ? TEXT("yes") : TEXT("no"));
}

void UBSSettingsCheats::BSGraphicsPreset(int32 Level)
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->SetPreset(Level);
	}
}

void UBSSettingsCheats::BSGraphicsGroup(FName Group, int32 Level)
{
	UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld());
	if (!Graphics || !UBSGraphicsSubsystem::Groups().Contains(Group))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsGroup: no group '%s'"), *Group.ToString());
		return;
	}
	Graphics->SetGroup(Group, Level);
}

void UBSSettingsCheats::BSGraphicsScale(int32 Percent)
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->SetResolutionPercent(Percent);
	}
}

void UBSSettingsCheats::BSGraphicsCap(int32 Frames)
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->SetFrameCap(Frames);
	}
}

void UBSSettingsCheats::BSGraphicsVSync(int32 On)
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->SetVSync(On != 0);
	}
}

void UBSSettingsCheats::BSGraphicsWindow(int32 Mode)
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->SetWindowMode(Mode);
	}
}

void UBSSettingsCheats::BSGraphicsSize(int32 Width, int32 Height)
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->SetResolution(FIntPoint(Width, Height));
	}
}

void UBSSettingsCheats::BSGraphicsReset()
{
	if (UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld()))
	{
		Graphics->ResetToDefaults();
	}
}

void UBSSettingsCheats::BSGraphicsExpect(FName What, int32 Value)
{
	const UBSGraphicsSubsystem* Graphics = UBSGraphicsSubsystem::Get(GetWorld());
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	if (!Graphics || !Settings)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpect: no graphics subsystem"));
		return;
	}
	int32 Now = MIN_int32;
	if (What == TEXT("preset")) { Now = Graphics->GetPreset(); }
	else if (What == TEXT("scale")) { Now = Graphics->GetResolutionPercent(); }
	else if (What == TEXT("cap")) { Now = Graphics->GetFrameCap(); }
	else if (What == TEXT("vsync")) { Now = Graphics->GetVSync() ? 1 : 0; }
	else if (What == TEXT("window")) { Now = Graphics->GetWindowMode(); }
	else if (What == TEXT("width")) { Now = Graphics->GetResolution().X; }
	else if (What == TEXT("height")) { Now = Graphics->GetResolution().Y; }
	else if (What == TEXT("viewwidth") || What == TEXT("viewheight"))
	{
		// The picture the game really draws now: what the window's size became, not what the settings say.
		const FViewport* Viewport = GEngine && GEngine->GameViewport ? GEngine->GameViewport->Viewport : nullptr;
		const FIntPoint Size = Viewport ? Viewport->GetSizeXY() : FIntPoint::ZeroValue;
		Now = What == TEXT("viewwidth") ? Size.X : Size.Y;
	}
	else if (What == TEXT("viewmode"))
	{
		// The window's mode as it really is now (0 full screen, 1 borderless, 2 a window), not what the settings say.
		const TSharedPtr<SWindow> Window = GEngine && GEngine->GameViewport ? GEngine->GameViewport->GetWindow() : nullptr;
		if (Window.IsValid())
		{
			const EWindowMode::Type Mode = Window->GetWindowMode();
			Now = Mode == EWindowMode::Fullscreen ? 0 : Mode == EWindowMode::WindowedFullscreen ? 1 : 2;
		}
	}
	else if (What == TEXT("shading")) { Now = Settings->GetShadingQuality(); }
	else if (What == TEXT("landscape")) { Now = Settings->GetLandscapeQuality(); }
	else if (UBSGraphicsSubsystem::Groups().Contains(What)) { Now = Graphics->GetGroup(What); }
	if (Now == Value)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsExpect: ok, %s is %d"), *What.ToString(), Now);
	}
	else if (Now == MIN_int32)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpect: NO, there is no setting '%s'"), *What.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpect: NO, %s is %d, not %d"), *What.ToString(), Now, Value);
	}
}

void UBSSettingsCheats::BSGraphicsExpectFoliage(int32 Some)
{
	// Read from the components themselves, against what BSGraphicsRemember kept of each: not from the subsystem's count.
	if (RememberedFoliage.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectFoliage: NO, no foliage component was kept (BSGraphicsRemember first, on a level with placed foliage)"));
		return;
	}
	int32 Seen = 0;
	const int32 Changed = FoliageChanged(GetWorld(), Seen);
	if (Seen > 0 && (Changed > 0) == (Some != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsExpectFoliage: ok, %d of %d foliage components stand otherwise than the map has them (their cull distances or their density flag)"), Changed, Seen);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectFoliage: NO, %d of %d foliage components stand otherwise than the map has them (asked: %s)"), Changed, Seen, Some != 0 ? TEXT("some") : TEXT("none"));
	}
}

void UBSSettingsCheats::BSGraphicsExpectThinned(int32 Some)
{
	// What the density scale really did: how many instances the engine has built to be drawn, component by component.
	if (RememberedFoliage.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectThinned: NO, no foliage component was kept (BSGraphicsRemember first, on a level with placed foliage)"));
		return;
	}
	int32 Seen = 0;
	int32 Thinned = 0;
	int32 Building = 0;
	FoliageChanged(GetWorld(), Seen, &Thinned, &Building);
	if (Building > 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectThinned: NO, the engine is still building %d of %d foliage components: ask later"), Building, Seen);
	}
	else if ((Thinned > 0) == (Some != 0))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsExpectThinned: ok, %d of %d foliage components have fewer instances built to be drawn than at the start"), Thinned, Seen);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectThinned: NO, %d of %d foliage components have fewer instances built to be drawn than at the start (asked: %s)"), Thinned, Seen, Some != 0 ? TEXT("some") : TEXT("none"));
	}
}

void UBSSettingsCheats::BSCVarExpect(const FString& Name, float Value)
{
	const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name);
	if (!Variable)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCVarExpect: NO, there is no console variable '%s'"), *Name);
		return;
	}
	const float Now = Variable->GetFloat();
	if (FMath::Abs(Now - Value) < 0.006f)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSCVarExpect: ok, %s is %.2f"), *Name, Now);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSCVarExpect: NO, %s is %.2f, not %.2f"), *Name, Now, Value);
	}
}

void UBSSettingsCheats::BSGraphicsRemember()
{
	Remembered = QualityValues();
	int32 Building = 0;
	RememberedFoliage = FoliageNow(GetWorld(), &Building);
	UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsRemember: %d console variables of the quality levels kept, and %d foliage components' distances, density flags and built instances (%d still being built)"), Remembered.Num(), RememberedFoliage.Num(), Building);
}

void UBSSettingsCheats::BSGraphicsExpectSame()
{
	if (Remembered.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectSame: NO, nothing was kept (BSGraphicsRemember first)"));
		return;
	}
	const TMap<FString, FString> Now = QualityValues();
	const int32 Differ = SayDifferences(TEXT("BSGraphicsExpectSame"), Remembered, Now);
	if (Differ == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsExpectSame: ok, all %d console variables of the quality levels are as they were"), Now.Num());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectSame: NO, %d of %d console variables differ from what was kept"), Differ, Now.Num());
	}
	// The world's foliage too, component by component: its distances, its flag and how many instances are built to be drawn.
	int32 Seen = 0;
	int32 Thinned = 0;
	int32 Building = 0;
	const int32 Changed = FoliageChanged(GetWorld(), Seen, &Thinned, &Building);
	if (Changed == 0 && Building == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsExpectSame: ok, all %d foliage components have the distances, the density flag and the number of built instances they had"), Seen);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectSame: NO, %d of %d foliage components differ from what was kept (%d with fewer instances built, %d still being built)"), Changed, Seen, Thinned, Building);
	}
}

void UBSSettingsCheats::BSGraphicsDump(const FString& Name)
{
	const TMap<FString, FString> Now = QualityValues();
	FString Text;
	for (const TPair<FString, FString>& Each : Now)
	{
		Text += Each.Key + TEXT("=") + Each.Value + LINE_TERMINATOR;
	}
	const FString File = DumpFile(Name);
	if (FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsDump: %d console variables of the quality levels written to %s"), Now.Num(), *File);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsDump: NO, %s could not be written"), *File);
	}
}

void UBSSettingsCheats::BSGraphicsExpectFile(const FString& Name)
{
	const FString File = DumpFile(Name);
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectFile: NO, there is no %s (BSGraphicsDump %s in the other run first)"), *File, *Name);
		return;
	}
	TMap<FString, FString> Was;
	for (const FString& Line : Lines)
	{
		FString Key;
		FString Value;
		if (Line.Split(TEXT("="), &Key, &Value))
		{
			Was.Add(Key, Value);
		}
	}
	const TMap<FString, FString> Now = QualityValues();
	const int32 Differ = SayDifferences(TEXT("BSGraphicsExpectFile"), Was, Now);
	if (Differ == 0)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSGraphicsExpectFile: ok, all %d console variables of the quality levels are as in %s"), Now.Num(), *Name);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSGraphicsExpectFile: NO, %d of %d console variables differ from %s"), Differ, Now.Num(), *Name);
	}
}

void UBSSettingsCheats::BSSettingsTab(FName Tab)
{
	UBSUISubsystem* UI = UBSUISubsystem::Get(GetWorld());
	const int32 Index = TabOf(Tab);
	if (!UI || Index == INDEX_NONE)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSettingsTab: no tab '%s' (general, graphics, controls)"), *Tab.ToString());
		return;
	}
	UI->SetSettingsTab(Index);
	UE_LOG(LogBrokenSky, Display, TEXT("BSSettingsTab: %s"), *Tab.ToString());
}

void UBSSettingsCheats::BSSettingsTabExpect(FName Tab)
{
	const UBSUISubsystem* UI = UBSUISubsystem::Get(GetWorld());
	const int32 Index = TabOf(Tab);
	const int32 Now = UI ? UI->GetModel().SettingsTab : INDEX_NONE;
	if (UI && Index != INDEX_NONE && Now == Index)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSSettingsTabExpect: ok, the tab is %s"), *Tab.ToString());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSettingsTabExpect: NO, the tab is %d, not %s"), Now, *Tab.ToString());
	}
}
