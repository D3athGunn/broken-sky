#include "BSLightCheats.h"
#include "BSFarTrees.h"
#include "BSFigures.h"
#include "BSLanterns.h"
#include "BSLightSubsystem.h"
#include "BSSky.h"
#include "BSSun.h"
#include "Components/VolumetricCloudComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "BrokenSky.h"
#include "HAL/IConsoleManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** Near enough for a value that went through a float and back: a thousandth of it, or 0.002. */
	bool Near(double Is, double Wanted)
	{
		return FMath::Abs(Is - Wanted) <= FMath::Max(0.002, 0.001 * FMath::Abs(Wanted));
	}

	FString Listed(const TArray<double>& Numbers)
	{
		FString Out;
		for (const double Number : Numbers)
		{
			Out += (Out.IsEmpty() ? TEXT("") : TEXT(" ")) + FString::SanitizeFloat(Number);
		}
		return Out;
	}
}

void UBSLightCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSLightCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSLightCheats>(Manager));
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

void UBSLightCheats::BSLight()
{
	if (const UBSLightSubsystem* Light = UBSLightSubsystem::Get(this))
	{
		Light->LogState();
	}
}

void UBSLightCheats::BSLightOwn(int32 On)
{
	if (UBSLightSubsystem* Light = UBSLightSubsystem::Get(this))
	{
		Light->SetApplied(On == 0);
	}
}

void UBSLightCheats::BSLightReload()
{
	if (UBSLightSubsystem* Light = UBSLightSubsystem::Get(this))
	{
		Light->Reload();
	}
	// The lanterns and the fires read the same file (and the same variant).
	if (UBSLanternSubsystem* Lanterns = UBSLanternSubsystem::Get(GetWorld()))
	{
		Lanterns->Reload();
	}
}

void UBSLightCheats::BSLightSet(const FString& Target, const FString& Name, const FString& Values)
{
	UBSLightSubsystem* Light = UBSLightSubsystem::Get(this);
	if (!Light)
	{
		return;
	}
	FString Why;
	if (Light->SetValue(Target, Name, Values, Why))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightSet %s %s = %s"), *Target, *Name, *Values);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightSet %s %s %s: refused: %s"), *Target, *Name, *Values, *Why);
	}
}

namespace
{
	// BSSun::Sky checks the world before it looks (the judge's read of the merge, 11 Dec 2026).
	ABSSky* PlacedSky(const UObject* Context)
	{
		return BSSun::Sky(Context ? Context->GetWorld() : nullptr);
	}

	/** The sky's own tuning values only: a number, a true or false, a name, a colour or another plain struct declared
	 * on ABSSky itself; never a component, an object or a value of the actor class it inherits. */
	bool IsTuning(const FProperty* Property)
	{
		return Property && Property->GetOwnerClass() == ABSSky::StaticClass() && !CastField<FObjectPropertyBase>(Property)
			&& !CastField<FArrayProperty>(Property) && !CastField<FMapProperty>(Property) && !CastField<FSetProperty>(Property)
			&& !CastField<FDelegateProperty>(Property) && !CastField<FMulticastDelegateProperty>(Property)
			&& !CastField<FInterfaceProperty>(Property);
	}
}

void UBSLightCheats::BSSkySet(const FString& Name, const FString& Value)
{
	ABSSky* Sky = PlacedSky(this);
	FProperty* Property = Sky ? FindFProperty<FProperty>(ABSSky::StaticClass(), *Name) : nullptr;
	if (!IsTuning(Property))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSkySet %s %s: refused: %s"), *Name, *Value,
			!Sky ? TEXT("no sky is placed") : Property ? TEXT("that is not one of the sky's own tuning values") : TEXT("the sky has no such value"));
		return;
	}
	if (!Property->ImportText_Direct(*Value, Property->ContainerPtrToValuePtr<void>(Sky), Sky, PPF_None))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSkySet %s %s: refused: the value cannot be read"), *Name, *Value);
		return;
	}
	Sky->Apply();
	FString Now;
	Property->ExportTextItem_Direct(Now, Property->ContainerPtrToValuePtr<void>(Sky), nullptr, Sky, PPF_None);
	UE_LOG(LogBrokenSky, Display, TEXT("BSSkySet %s = %s"), *Name, *Now);
}

void UBSLightCheats::BSSkyCloud(const FString& Name, float Value)
{
	ABSSky* Sky = PlacedSky(this);
	UMaterialInterface* Material = Sky && Sky->Clouds ? Sky->Clouds->GetMaterial() : nullptr;
	if (!Material)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSkyCloud %s %.4f: refused: the sky has no cloud material"), *Name, Value);
		return;
	}
	UMaterialInstanceDynamic* Own = Cast<UMaterialInstanceDynamic>(Material);
	if (!Own)
	{
		Own = UMaterialInstanceDynamic::Create(Material, Sky, TEXT("CloudsTried"));
		Sky->CloudMaterial = Own;
	}
	float Was = 0.f;
	if (!Own->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(*Name)), Was))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSSkyCloud %s %.4f: refused: the cloud material has no such scalar"), *Name, Value);
		return;
	}
	Own->SetScalarParameterValue(FName(*Name), Value);
	Sky->Apply();
	UE_LOG(LogBrokenSky, Display, TEXT("BSSkyCloud %s = %.4f (was %.4f)"), *Name, Value, Was);
}

void UBSLightCheats::BSLightLevel()
{
	if (const UBSLightSubsystem* Light = UBSLightSubsystem::Get(this))
	{
		Light->LogLevel(true);
	}
}

void UBSLightCheats::BSLightExpect(const FString& What, int32 Value)
{
	const UBSLightSubsystem* Light = UBSLightSubsystem::Get(this);
	if (!Light)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpect %s %d: NO (no light subsystem in this world)"), *What, Value);
		return;
	}
	bool bYes = false;
	int32 Is = 0;
	if (What == TEXT("written"))
	{
		Is = Light->IsApplied() ? Light->GetWritten() : 0;
		bYes = Is >= Value;
	}
	else if (What == TEXT("refused"))
	{
		Is = Light->GetRefused();
		bYes = Is == Value;
	}
	else if (What == TEXT("applied"))
	{
		Is = Light->IsApplied() ? 1 : 0;
		bYes = Is == Value;
	}
	else if (What == TEXT("materials"))
	{
		Is = Light->GetMaterialCount();
		bYes = Is == Value;
	}
	else if (What == TEXT("rigid_foliage"))
	{
		Is = Light->GetRigidFoliageCount();
		bYes = Value == 0 ? Is == 0 : Is >= Value;
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpect %s %d: NO (what to expect: written, refused, applied, materials or rigid_foliage)"), *What, Value);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightExpect %s %d: yes (%d)"), *What, Value, Is);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpect %s %d: NO (%d)"), *What, Value, Is);
	}
}

void UBSLightCheats::BSLightExpectValue(const FString& Target, const FString& Name, const FString& Values)
{
	const UBSLightSubsystem* Light = UBSLightSubsystem::Get(this);
	TArray<FString> Parts;
	Values.ParseIntoArrayWS(Parts);
	TArray<double> Is;
	FString Why;
	if (!Light || Parts.Num() == 0 || !Light->ReadValue(Target, Name, Is, Why))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpectValue %s %s %s: NO (%s)"), *Target, *Name, *Values,
			!Light ? TEXT("no light subsystem in this world") : Parts.Num() == 0 ? TEXT("no value to expect") : *Why);
		return;
	}
	bool bYes = Parts.Num() <= Is.Num();
	for (int32 Index = 0; bYes && Index < Parts.Num(); ++Index)
	{
		bYes = Parts[Index].IsNumeric() && Near(Is[Index], FCString::Atod(*Parts[Index]));
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightExpectValue %s %s %s: yes (%s)"), *Target, *Name, *Values, *Listed(Is));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpectValue %s %s %s: NO (%s)"), *Target, *Name, *Values, *Listed(Is));
	}
}

void UBSLightCheats::BSLightExpectVariable(const FString& Name, float Value, const FString& SetBy)
{
	const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(*Name);
	const FString By = Variable ? FString(GetConsoleVariableSetByName(Variable->GetFlags())) : FString();
	const bool bByRight = SetBy.IsEmpty() || SetBy.Equals(TEXT("any"), ESearchCase::IgnoreCase) || SetBy.Equals(By, ESearchCase::IgnoreCase);
	if (Variable && Near(Variable->GetFloat(), Value) && bByRight)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightExpectVariable %s %s %s: yes (%s, set by %s)"), *Name, *FString::SanitizeFloat(Value), *SetBy, *Variable->GetString(), *By);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpectVariable %s %s %s: NO (%s%s%s)"), *Name, *FString::SanitizeFloat(Value), *SetBy,
			Variable ? *Variable->GetString() : TEXT("no such variable"), Variable ? TEXT(", set by ") : TEXT(""), *By);
	}
}

void UBSLightCheats::BSLightExpectRefused(const FString& Target, const FString& Name, const FString& Values)
{
	UBSLightSubsystem* Light = UBSLightSubsystem::Get(this);
	FString Why;
	if (Light && !Light->SetValue(Target, Name, Values, Why))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightExpectRefused %s %s %s: yes (%s)"), *Target, *Name, *Values, *Why);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightExpectRefused %s %s %s: NO (%s)"), *Target, *Name, *Values, Light ? TEXT("it was written") : TEXT("no light subsystem in this world"));
	}
}

void UBSLightCheats::BSLightPoke(const FString& Target, const FString& Name, const FString& Values)
{
	UBSLightSubsystem* Light = UBSLightSubsystem::Get(this);
	FString Why;
	if (Light && Light->PokeValue(Target, Name, Values, Why))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLightPoke %s %s = %s (written as another system would: nothing kept)"), *Target, *Name, *Values);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLightPoke %s %s %s: refused: %s"), *Target, *Name, *Values, Light ? *Why : TEXT("no light subsystem in this world"));
	}
}

void UBSLightCheats::BSFoliage(const FString& What, const FString& Part, int32 Value)
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const bool bList = What.Equals(TEXT("list"), ESearchCase::IgnoreCase);
	const bool bKnown = bList || What.Equals(TEXT("show"), ESearchCase::IgnoreCase) || What.Equals(TEXT("shadow"), ESearchCase::IgnoreCase)
		|| What.Equals(TEXT("cull"), ESearchCase::IgnoreCase) || What.Equals(TEXT("wpo"), ESearchCase::IgnoreCase)
		|| What.Equals(TEXT("cache"), ESearchCase::IgnoreCase);
	if (!bKnown)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFoliage %s: not known (list, show, shadow, cull, wpo, cache)"), *What);
		return;
	}
	int32 Components = 0;
	int64 Instances = 0;
	for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
	{
		UInstancedStaticMeshComponent* Comp = *It;
		const AActor* Owner = Comp ? Comp->GetOwner() : nullptr;
		if (!Owner || Comp->GetWorld() != World || !Comp->GetStaticMesh())
		{
			continue;
		}
		// The placed foliage (the engine's foliage actor; compared by name, no cast) and the far trees' copies.
		const FString OwnerClass = Owner->GetClass()->GetName();
		if (OwnerClass != TEXT("InstancedFoliageActor") && !Owner->IsA(ABSFarTrees::StaticClass()))
		{
			continue;
		}
		const FString Mesh = Comp->GetStaticMesh()->GetName();
		if (!Part.Equals(TEXT("all"), ESearchCase::IgnoreCase) && !Mesh.Contains(Part))
		{
			continue;
		}
		++Components;
		Instances += Comp->GetInstanceCount();
		if (bList)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSFoliage: %s (%s) instances=%d visible=%d shadow=%d cull=%d-%d wpo=%d/%d cache=%d"), *Mesh,
				*OwnerClass, Comp->GetInstanceCount(), Comp->IsVisible() ? 1 : 0, Comp->CastShadow ? 1 : 0,
				Comp->InstanceStartCullDistance, Comp->InstanceEndCullDistance, Comp->bEvaluateWorldPositionOffset ? 1 : 0,
				Comp->GetWorldPositionOffsetDisableDistance(), static_cast<int32>(Comp->ShadowCacheInvalidationBehavior));
		}
		else if (What.Equals(TEXT("show"), ESearchCase::IgnoreCase))
		{
			Comp->SetVisibility(Value != 0);
		}
		else if (What.Equals(TEXT("shadow"), ESearchCase::IgnoreCase))
		{
			Comp->SetCastShadow(Value != 0);
		}
		else if (What.Equals(TEXT("cull"), ESearchCase::IgnoreCase))
		{
			Comp->SetCullDistances(Value > 0 ? Value * 3 / 4 : 0, FMath::Max(Value, 0));
		}
		else if (What.Equals(TEXT("cache"), ESearchCase::IgnoreCase))
		{
			// The shadow's cache (light-006): 0 the engine's own (a swaying tree draws its shadow anew each frame), 2 rigid
			// (the shadow is kept while the tree sways), 1 always, 3 static.
			Comp->ShadowCacheInvalidationBehavior = static_cast<EShadowCacheInvalidationBehavior>(FMath::Clamp(Value, 0, 3));
			Comp->MarkRenderStateDirty();
		}
		else
		{
			Comp->SetEvaluateWorldPositionOffset(Value >= 0);
			if (Value >= 0)
			{
				Comp->SetWorldPositionOffsetDisableDistance(Value);
			}
		}
	}
	UE_LOG(LogBrokenSky, Display, TEXT("BSFoliage %s %s %d: %d components, %lld instances"), *What, *Part, Value, Components, Instances);
}

void UBSLightCheats::BSFarTrees()
{
	if (const ABSFarTrees* Far = ABSFarTrees::Find(GetWorld()))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFarTrees: %s"), *Far->Describe());
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFarTrees: this level has no far trees (no BSFarTrees actor)"));
	}
}

void UBSLightCheats::BSFarTreesExpect(const FString& What, int32 Value)
{
	const ABSFarTrees* Far = ABSFarTrees::Find(GetWorld());
	if (!Far)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFarTreesExpect %s %d: NO (this level has no BSFarTrees actor)"), *What, Value);
		return;
	}
	// Only a look: the actor is not asked to put anything right first.
	int32 Kinds, Trees, Copies, Copied, Nearest, Farthest, Wrong;
	Far->Count(Kinds, Trees, Copies, Copied, Nearest, Farthest, Wrong);
	bool bYes = false;
	if (What == TEXT("copies"))
	{
		bYes = Value == 0 ? Copies == 0 : Copies >= Value;
	}
	else if (What == TEXT("start"))
	{
		bYes = Copies > 0 && Nearest == Value && Farthest == Value;
	}
	else if (What == TEXT("trees"))
	{
		bYes = Trees >= Value;
	}
	else if (What == TEXT("whole"))
	{
		bYes = Copies > 0 && Copies == Kinds && Copied == Trees;
	}
	else if (What == TEXT("wrong"))
	{
		bYes = Wrong == Value;
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFarTreesExpect %s %d: NO (ask for copies, start, trees, whole or wrong)"), *What, Value);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFarTreesExpect %s %d: yes (%s)"), *What, Value, *Far->Describe());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFarTreesExpect %s %d: NO (%s)"), *What, Value, *Far->Describe());
	}
}

void UBSLightCheats::BSFigures()
{
	if (const UBSFigureSubsystem* Figures = UBSFigureSubsystem::Get(GetWorld()))
	{
		int32 Unmarked, Others;
		Figures->Count(NotedPawns, NotedMarked, Unmarked, Others);
		NotedNew = Figures->GetMarkedWhenNew();
		UE_LOG(LogBrokenSky, Display, TEXT("BSFigures: %s"), *Figures->Describe());
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFigures: this world marks no figures (no subsystem: a dedicated server, or no game world)"));
	}
}

void UBSLightCheats::BSFiguresExpect(const FString& What, int32 Value)
{
	const UBSFigureSubsystem* Figures = UBSFigureSubsystem::Get(GetWorld());
	if (!Figures)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFiguresExpect %s %d: NO (this world marks no figures)"), *What, Value);
		return;
	}
	int32 Pawns, Marked, Unmarked, Others;
	Figures->Count(Pawns, Marked, Unmarked, Others);
	bool bYes = false;
	if (What == TEXT("marked"))
	{
		bYes = Value == 0 ? Marked == 0 : Marked >= Value;
	}
	else if (What == TEXT("unmarked"))
	{
		bYes = Unmarked <= Value;
	}
	else if (What == TEXT("others"))
	{
		bYes = Others <= Value;
	}
	else if (What == TEXT("pawns"))
	{
		bYes = Pawns >= Value;
	}
	else if (What == TEXT("new"))
	{
		bYes = Figures->GetMarkedWhenNew() >= Value;
	}
	else if (What == TEXT("morepawns"))
	{
		bYes = Pawns - NotedPawns >= Value;
	}
	else if (What == TEXT("moremarked"))
	{
		bYes = Marked - NotedMarked >= Value;
	}
	else if (What == TEXT("morenew"))
	{
		bYes = Figures->GetMarkedWhenNew() - NotedNew >= Value;
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFiguresExpect %s %d: NO (ask for marked, unmarked, others, pawns, new, morepawns, moremarked or morenew)"), *What, Value);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSFiguresExpect %s %d: yes (%s; the last BSFigures line noted %d pawns, %d marked, %d when new)"), *What, Value, *Figures->Describe(), NotedPawns, NotedMarked, NotedNew);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSFiguresExpect %s %d: NO (%s; the last BSFigures line noted %d pawns, %d marked, %d when new)"), *What, Value, *Figures->Describe(), NotedPawns, NotedMarked, NotedNew);
	}
}

void UBSLightCheats::BSLanterns(int32 FindAgain)
{
	UBSLanternSubsystem* Lanterns = UBSLanternSubsystem::Get(GetWorld());
	if (!Lanterns)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLanterns: no lantern subsystem in this world"));
		return;
	}
	if (FindAgain != 0)
	{
		Lanterns->Refresh();
	}
	Lanterns->LogState();
}

void UBSLightCheats::BSLanternsSet(const FString& Who, const FString& What, float Value)
{
	UBSLanternSubsystem* Lanterns = UBSLanternSubsystem::Get(GetWorld());
	FString Why;
	if (!Lanterns)
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLanternsSet: no lantern subsystem in this world"));
	}
	else if (!Lanterns->SetLook(Who, What, Value, Why))
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSLanternsSet %s %s %g: refused (%s)"), *Who, *What, Value, *Why);
	}
	else
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanternsSet %s %s %g"), *Who, *What, Value);
	}
}

void UBSLightCheats::BSLanternsExpect(const FString& What, int32 Value)
{
	const UBSLanternSubsystem* Lanterns = UBSLanternSubsystem::Get(GetWorld());
	if (!Lanterns)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLanternsExpect %s %d: NO (no lantern subsystem in this world)"), *What, Value);
		return;
	}
	bool bYes = false;
	int32 Is = 0;
	if (What == TEXT("lights"))
	{
		Is = Lanterns->NumLights();
		bYes = Value == 0 ? Is == 0 : Is >= Value;
	}
	else if (What == TEXT("shining"))
	{
		Is = Lanterns->NumShining();
		bYes = Value == 0 ? Is == 0 : Is >= Value;
	}
	else if (What == TEXT("fires"))
	{
		Is = Lanterns->NumFiresShining();
		bYes = Value == 0 ? Is == 0 : Is >= Value;
	}
	else if (What.StartsWith(TEXT("shining:")))
	{
		// One mesh's lights only (shining:SM_SkystepsLamp_Lit): a lamp a test lights, apart from the zone's others.
		Is = Lanterns->NumShiningOf(What.RightChop(8));
		bYes = Value == 0 ? Is == 0 : Is >= Value;
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLanternsExpect %s %d: NO (ask for lights, shining, shining:<mesh> or fires)"), *What, Value);
		return;
	}
	if (bYes)
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSLanternsExpect %s %d: yes (%d; the sun %.1f degrees up, strength %.2f)"), *What, Value, Is, Lanterns->GetSunDegrees(), Lanterns->GetStrength());
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSLanternsExpect %s %d: NO (%d; the sun %.1f degrees up, strength %.2f)"), *What, Value, Is, Lanterns->GetSunDegrees(), Lanterns->GetStrength());
	}
}
