#include "BSEffectsMaterial.h"
#include "BSEffectsSettings.h"
#include "BrokenSky.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "MaterialShared.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "RHIShaderPlatform.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

namespace
{
	const TCHAR* const VersionParameter = TEXT("GraphVersion");

#if WITH_EDITOR
	template <typename T>
	T* Node(UMaterial* Material, int32 X, int32 Y)
	{
		T* Made = NewObject<T>(Material, NAME_None, RF_Transactional);
		Made->MaterialExpressionEditorX = X;
		Made->MaterialExpressionEditorY = Y;
		Material->GetExpressionCollection().AddExpression(Made);
		return Made;
	}

	UMaterialExpressionMultiply* Multiply(UMaterial* Material, int32 X, int32 Y, UMaterialExpression* A, int32 OutA, UMaterialExpression* B, int32 OutB)
	{
		UMaterialExpressionMultiply* Made = Node<UMaterialExpressionMultiply>(Material, X, Y);
		Made->A.Connect(OutA, A);
		Made->B.Connect(OutB, B);
		return Made;
	}

	UMaterialExpressionComponentMask* Channel(UMaterial* Material, int32 X, int32 Y, UMaterialExpression* From, bool bRed)
	{
		UMaterialExpressionComponentMask* Made = Node<UMaterialExpressionComponentMask>(Material, X, Y);
		Made->Input.Connect(0, From);
		Made->R = bRed;
		Made->G = !bRed;
		Made->B = false;
		Made->A = false;
		return Made;
	}

	UMaterial* GBuiltInMemory = nullptr;
#endif
}

#if WITH_EDITOR
void BSEffectsMaterial::BuildGraph(UMaterial* Material, int32 Stamp, bool bDepthAndVelocity)
{
	if (!Material)
	{
		return;
	}
	Material->PreEditChange(nullptr);
	Material->GetExpressionCollection().Empty();
	UMaterialEditorOnlyData* Outputs = Material->GetEditorOnlyData();
	Outputs->EmissiveColor = FColorMaterialInput();
	Outputs->Opacity = FScalarMaterialInput();
	Outputs->OpacityMask = FScalarMaterialInput();

	Material->MaterialDomain = MD_Surface;
	Material->BlendMode = BLEND_AlphaComposite;
	Material->SetShadingModel(MSM_Unlit);
	Material->TwoSided = true;
	Material->bUseEmissiveForDynamicAreaLighting = false;
	// Small life's look 2: depth and velocity where it covers a third or more, and the responsive anti-aliasing of sparks.
	Material->bOutputTranslucentVelocity = bDepthAndVelocity;
	Material->bEnableResponsiveAA = bDepthAndVelocity;
	Material->OpacityMaskClipValue = bDepthAndVelocity ? 0.33f : 0.3333f;

	// The sheet. Outputs of a texture sample: 0 RGB, 1 R, 2 G, 3 B, 4 A.
	UMaterialExpressionTextureSampleParameter2D* Sheet = Node<UMaterialExpressionTextureSampleParameter2D>(Material, -1400, 0);
	Sheet->ParameterName = TEXT("Atlas");
	Sheet->SamplerType = SAMPLERTYPE_Color;
	// Outputs of the vertex colour: 0 RGB, 1 R, 2 G, 3 B, 4 A.
	UMaterialExpressionVertexColor* Vertex = Node<UMaterialExpressionVertexColor>(Material, -1400, 400);

	UMaterialExpressionTextureCoordinate* Coord1 = Node<UMaterialExpressionTextureCoordinate>(Material, -1400, 600);
	Coord1->CoordinateIndex = 1;
	UMaterialExpressionTextureCoordinate* Coord2 = Node<UMaterialExpressionTextureCoordinate>(Material, -1400, 760);
	Coord2->CoordinateIndex = 2;
	UMaterialExpressionTextureCoordinate* Coord3 = Node<UMaterialExpressionTextureCoordinate>(Material, -1400, 920);
	Coord3->CoordinateIndex = 3;
	UMaterialExpressionComponentMask* Erode = Channel(Material, -1200, 600, Coord1, true);
	UMaterialExpressionComponentMask* Solid = Channel(Material, -1200, 680, Coord1, false);
	UMaterialExpressionComponentMask* Glow = Channel(Material, -1200, 760, Coord2, true);
	UMaterialExpressionComponentMask* Core = Channel(Material, -1200, 840, Coord2, false);
	UMaterialExpressionComponentMask* Shade = Channel(Material, -1200, 920, Coord3, true);

	// cut = saturate((dissolve - erode) x 6): 1 where the shape still stands.
	UMaterialExpressionSubtract* Left = Node<UMaterialExpressionSubtract>(Material, -1000, 200);
	Left->A.Connect(3, Sheet);
	Left->B.Connect(0, Erode);
	UMaterialExpressionMultiply* Sharp = Node<UMaterialExpressionMultiply>(Material, -860, 200);
	Sharp->A.Connect(0, Left);
	Sharp->ConstB = 6.f;
	UMaterialExpressionSaturate* Cut = Node<UMaterialExpressionSaturate>(Material, -720, 200);
	Cut->Input.Connect(0, Sharp);

	UMaterialExpressionMultiply* Shape = Multiply(Material, -560, 0, Sheet, 1, Cut, 0);
	UMaterialExpressionMultiply* Hot = Multiply(Material, -560, 120, Sheet, 2, Cut, 0);
	UMaterialExpressionMultiply* Halo = Multiply(Material, -560, 240, Sheet, 4, Cut, 0);

	// emissive = (tint x shape + towards-white x core x Core) x Glow x fade
	UMaterialExpressionMultiply* Tinted = Multiply(Material, -380, 0, Vertex, 0, Shape, 0);
	UMaterialExpressionConstant* White = Node<UMaterialExpressionConstant>(Material, -720, 440);
	White->R = 1.f;
	UMaterialExpressionLinearInterpolate* Whiter = Node<UMaterialExpressionLinearInterpolate>(Material, -560, 400);
	Whiter->A.Connect(0, Vertex);
	Whiter->B.Connect(0, White);
	Whiter->ConstAlpha = 0.75f;
	UMaterialExpressionMultiply* HotAmount = Multiply(Material, -380, 160, Hot, 0, Core, 0);
	UMaterialExpressionMultiply* HotColour = Multiply(Material, -240, 160, Whiter, 0, HotAmount, 0);
	UMaterialExpressionAdd* Lit = Node<UMaterialExpressionAdd>(Material, -100, 40);
	Lit->A.Connect(0, Tinted);
	Lit->B.Connect(0, HotColour);
	UMaterialExpressionMultiply* Bright = Multiply(Material, 40, 40, Lit, 0, Glow, 0);
	UMaterialExpressionMultiply* Faded = Multiply(Material, 180, 40, Bright, 0, Vertex, 4);

	// The graph's number rides on the emissive as a factor of one, so the parameter is kept and can be asked for.
	UMaterialExpressionScalarParameter* Version = Node<UMaterialExpressionScalarParameter>(Material, 40, 240);
	Version->ParameterName = VersionParameter;
	Version->DefaultValue = static_cast<float>(Stamp);
	UMaterialExpressionSaturate* One = Node<UMaterialExpressionSaturate>(Material, 180, 240);
	One->Input.Connect(0, Version);
	UMaterialExpressionMultiply* Stamped = Multiply(Material, 320, 40, Faded, 0, One, 0);

	// As bright on the screen at noon as in a cellar: the eye's adaptation is taken out again.
	UMaterialExpressionEyeAdaptationInverse* Steady = Node<UMaterialExpressionEyeAdaptationInverse>(Material, 460, 40);
	Steady->LightValueInput.Connect(0, Stamped);
	Outputs->EmissiveColor.Connect(0, Steady);

	// opacity = saturate(shape x Solid + halo x Shade) x fade
	UMaterialExpressionMultiply* Cover = Multiply(Material, -380, 560, Shape, 0, Solid, 0);
	UMaterialExpressionMultiply* Dim = Multiply(Material, -380, 680, Halo, 0, Shade, 0);
	UMaterialExpressionAdd* Both = Node<UMaterialExpressionAdd>(Material, -240, 600);
	Both->A.Connect(0, Cover);
	Both->B.Connect(0, Dim);
	UMaterialExpressionSaturate* Held = Node<UMaterialExpressionSaturate>(Material, -100, 600);
	Held->Input.Connect(0, Both);
	UMaterialExpressionMultiply* Opacity = Multiply(Material, 40, 600, Held, 0, Vertex, 4);
	Outputs->Opacity.Connect(0, Opacity);

	Material->PostEditChange();
}

void BSEffectsMaterial::BuildLifeGraph(UMaterial* Material, int32 Look)
{
	if (!Material)
	{
		return;
	}
	if (Look != 1)
	{
		BuildGraph(Material, LifeStamp(2), true);
		return;
	}
	// Look 1, masked: a piece is solid where its shape is (shape x Solid x fade over the clip, one half), in its colour.
	Material->PreEditChange(nullptr);
	Material->GetExpressionCollection().Empty();
	UMaterialEditorOnlyData* Outputs = Material->GetEditorOnlyData();
	Outputs->EmissiveColor = FColorMaterialInput();
	Outputs->Opacity = FScalarMaterialInput();
	Outputs->OpacityMask = FScalarMaterialInput();
	Material->MaterialDomain = MD_Surface;
	Material->BlendMode = BLEND_Masked;
	Material->OpacityMaskClipValue = 0.5f;
	Material->SetShadingModel(MSM_Unlit);
	Material->TwoSided = true;
	Material->bUseEmissiveForDynamicAreaLighting = false;
	Material->bOutputTranslucentVelocity = false;
	Material->bEnableResponsiveAA = false;

	UMaterialExpressionTextureSampleParameter2D* Sheet = Node<UMaterialExpressionTextureSampleParameter2D>(Material, -1400, 0);
	Sheet->ParameterName = TEXT("Atlas");
	Sheet->SamplerType = SAMPLERTYPE_Color;
	UMaterialExpressionVertexColor* Vertex = Node<UMaterialExpressionVertexColor>(Material, -1400, 400);
	UMaterialExpressionTextureCoordinate* Coord1 = Node<UMaterialExpressionTextureCoordinate>(Material, -1400, 600);
	Coord1->CoordinateIndex = 1;
	UMaterialExpressionTextureCoordinate* Coord2 = Node<UMaterialExpressionTextureCoordinate>(Material, -1400, 760);
	Coord2->CoordinateIndex = 2;
	UMaterialExpressionComponentMask* Erode = Channel(Material, -1200, 600, Coord1, true);
	UMaterialExpressionComponentMask* Solid = Channel(Material, -1200, 680, Coord1, false);
	UMaterialExpressionComponentMask* Glow = Channel(Material, -1200, 760, Coord2, true);
	UMaterialExpressionComponentMask* Core = Channel(Material, -1200, 840, Coord2, false);

	// cut = saturate((dissolve - erode) x 6), as the effects' own graph.
	UMaterialExpressionSubtract* Left = Node<UMaterialExpressionSubtract>(Material, -1000, 200);
	Left->A.Connect(3, Sheet);
	Left->B.Connect(0, Erode);
	UMaterialExpressionMultiply* Sharp = Node<UMaterialExpressionMultiply>(Material, -860, 200);
	Sharp->A.Connect(0, Left);
	Sharp->ConstB = 6.f;
	UMaterialExpressionSaturate* Cut = Node<UMaterialExpressionSaturate>(Material, -720, 200);
	Cut->Input.Connect(0, Sharp);
	UMaterialExpressionMultiply* Shape = Multiply(Material, -560, 0, Sheet, 1, Cut, 0);
	UMaterialExpressionMultiply* Hot = Multiply(Material, -560, 120, Sheet, 2, Cut, 0);

	// emissive = (tint + towards-white x core x Core) x Glow: a solid piece shows its colour, not its coverage.
	UMaterialExpressionConstant* White = Node<UMaterialExpressionConstant>(Material, -720, 440);
	White->R = 1.f;
	UMaterialExpressionLinearInterpolate* Whiter = Node<UMaterialExpressionLinearInterpolate>(Material, -560, 400);
	Whiter->A.Connect(0, Vertex);
	Whiter->B.Connect(0, White);
	Whiter->ConstAlpha = 0.75f;
	UMaterialExpressionMultiply* HotAmount = Multiply(Material, -380, 160, Hot, 0, Core, 0);
	UMaterialExpressionMultiply* HotColour = Multiply(Material, -240, 160, Whiter, 0, HotAmount, 0);
	UMaterialExpressionAdd* Lit = Node<UMaterialExpressionAdd>(Material, -100, 40);
	Lit->A.Connect(0, Vertex);
	Lit->B.Connect(0, HotColour);
	UMaterialExpressionMultiply* Bright = Multiply(Material, 40, 40, Lit, 0, Glow, 0);
	UMaterialExpressionScalarParameter* Version = Node<UMaterialExpressionScalarParameter>(Material, 40, 240);
	Version->ParameterName = VersionParameter;
	Version->DefaultValue = static_cast<float>(LifeStamp(1));
	UMaterialExpressionSaturate* One = Node<UMaterialExpressionSaturate>(Material, 180, 240);
	One->Input.Connect(0, Version);
	UMaterialExpressionMultiply* Stamped = Multiply(Material, 320, 40, Bright, 0, One, 0);
	UMaterialExpressionEyeAdaptationInverse* Steady = Node<UMaterialExpressionEyeAdaptationInverse>(Material, 460, 40);
	Steady->LightValueInput.Connect(0, Stamped);
	Outputs->EmissiveColor.Connect(0, Steady);

	// mask = shape x Solid x fade (the code draws a fade as a size, so the fade is mostly 1).
	UMaterialExpressionMultiply* Cover = Multiply(Material, -380, 560, Shape, 0, Solid, 0);
	UMaterialExpressionMultiply* Mask = Multiply(Material, 40, 600, Cover, 0, Vertex, 4);
	Outputs->OpacityMask.Connect(0, Mask);
	Material->PostEditChange();
}
#endif

namespace
{
#if WITH_EDITOR
	UMaterial* GLifeInMemory[3] = { nullptr, nullptr, nullptr };
#endif
}

UMaterialInterface* BSEffectsMaterial::ResolveLife(int32 Look, FString& OutHow)
{
	Look = FMath::Clamp(Look, 1, 2);
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	UMaterialInterface* Asset = nullptr;
	const FString PackageName = Settings->LifeMaterial.GetLongPackageName();
	if (!PackageName.IsEmpty() && FPackageName::DoesPackageExist(PackageName))
	{
		Asset = Cast<UMaterialInterface>(Settings->LifeMaterial.TryLoad());
	}
	int32 AssetStamp = 0;
	if (Asset)
	{
		float Value = 0.f;
		if (Asset->GetScalarParameterValue(FHashedMaterialParameterInfo(VersionParameter), Value))
		{
			AssetStamp = FMath::RoundToInt(Value);
		}
		if (AssetStamp == LifeStamp(Look))
		{
			OutHow = FString::Printf(TEXT("the asset %s (look %d, graph %d)"), *PackageName, Look, AssetStamp);
			return Asset;
		}
	}
#if WITH_EDITOR
	UMaterial*& Made = GLifeInMemory[Look];
	if (!Made)
	{
		Made = NewObject<UMaterial>(GetTransientPackage(), *FString::Printf(TEXT("M_BSEffectsLife_InMemory_%d"), Look), RF_Transient);
		Made->AddToRoot();
		BuildLifeGraph(Made, Look);
	}
	OutHow = Asset ? FString::Printf(TEXT("look %d built in memory (the asset %s is graph %d, the code writes %d: run Tools/Effects/ue_build_effects.py)"), Look, *PackageName, AssetStamp, LifeStamp(Look))
		: FString::Printf(TEXT("look %d built in memory (no asset %s yet: Tools/Effects/ue_build_effects.py makes it, a packaged build needs it)"), Look, *PackageName);
	return Made;
#else
	if (Asset)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s is graph %d and the code wants %d (look %d): run Tools/Effects/ue_build_effects.py and package again"), *PackageName, AssetStamp, LifeStamp(Look), Look);
		OutHow = FString::Printf(TEXT("the asset %s of ANOTHER GRAPH (%d, the code wants %d)"), *PackageName, AssetStamp, LifeStamp(Look));
		return Asset;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("Effects: no material %s in this build: small life is drawn on the effects' own sheet, where TSR averages small moving pieces away. Run Tools/Effects/ue_build_effects.py and package again."), *PackageName);
	OutHow = TEXT("NONE (small life on the effects' own sheet)");
	return nullptr;
#endif
}

bool BSEffectsMaterial::IsCompiling(const UMaterialInterface* Material)
{
#if WITH_EDITOR
	return Material && Material->IsCompiling();
#else
	return false;
#endif
}

UMaterialInterface* BSEffectsMaterial::Resolve(FString& OutHow)
{
	const UBSEffectsSettings* Settings = UBSEffectsSettings::Get();
	UMaterialInterface* Asset = nullptr;
	const FString PackageName = Settings->Material.GetLongPackageName();
	if (!PackageName.IsEmpty() && FPackageName::DoesPackageExist(PackageName))
	{
		Asset = Cast<UMaterialInterface>(Settings->Material.TryLoad());
	}
	int32 AssetGraph = 0;
	if (Asset)
	{
		float Value = 0.f;
		if (Asset->GetScalarParameterValue(FHashedMaterialParameterInfo(VersionParameter), Value))
		{
			AssetGraph = FMath::RoundToInt(Value);
		}
		if (AssetGraph == GraphVersion)
		{
			OutHow = FString::Printf(TEXT("the asset %s (graph %d)"), *PackageName, AssetGraph);
			return Asset;
		}
	}
#if WITH_EDITOR
	if (!GBuiltInMemory)
	{
		GBuiltInMemory = NewObject<UMaterial>(GetTransientPackage(), TEXT("M_BSEffects_InMemory"), RF_Transient);
		GBuiltInMemory->AddToRoot();
		BuildGraph(GBuiltInMemory);
	}
	OutHow = Asset
		? FString::Printf(TEXT("built in memory (the asset %s is graph %d, the code writes graph %d: run Tools/Effects/ue_build_effects.py)"), *PackageName, AssetGraph, GraphVersion)
		: FString::Printf(TEXT("built in memory (no asset %s yet: Tools/Effects/ue_build_effects.py makes it, a packaged build needs it)"), *PackageName);
	return GBuiltInMemory;
#else
	if (Asset)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s is graph %d and the code writes graph %d: run Tools/Effects/ue_build_effects.py and package again"), *PackageName, AssetGraph, GraphVersion);
		OutHow = FString::Printf(TEXT("the asset %s of an OLDER GRAPH (%d, the code writes %d)"), *PackageName, AssetGraph, GraphVersion);
		return Asset;
	}
	UE_LOG(LogBrokenSky, Error, TEXT("Effects: no material %s in this build: run Tools/Effects/ue_build_effects.py and package again. A plain engine material stands in."), *PackageName);
	OutHow = TEXT("A PLAIN STAND-IN (the material is not in this build)");
	return Cast<UMaterialInterface>(Settings->FallbackMaterial.TryLoad());
#endif
}

FString UBSEffectsBuildLibrary::BuildEffectsMaterial(const FString& PackagePath)
{
#if WITH_EDITOR
	if (!FPackageName::IsValidLongPackageName(PackagePath))
	{
		return FString::Printf(TEXT("refused: '%s' is not a package path like /Game/BrokenSky/VFX/M_BSEffects"), *PackagePath);
	}
	const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePath);
	UMaterial* Material = LoadObject<UMaterial>(nullptr, *(PackagePath + TEXT(".") + AssetName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const bool bNew = Material == nullptr;
	UPackage* Package = bNew ? CreatePackage(*PackagePath) : Material->GetOutermost();
	if (bNew)
	{
		Material = NewObject<UMaterial>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	}
	BSEffectsMaterial::BuildGraph(Material);
	FAssetCompilingManager::Get().FinishAllCompilation();
	FString Errors;
	if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
	{
		Errors = FString::Join(Resource->GetCompileErrors(), TEXT(" / "));
	}
	Package->MarkPackageDirty();
	const FString FileName = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, Material, *FileName, Args);
	return FString::Printf(TEXT("%s %s | graph %d | nodes %d | saved %s | errors: %s"), bNew ? TEXT("built") : TEXT("rebuilt"), *PackagePath,
		BSEffectsMaterial::GraphVersion, Material->GetExpressionCollection().Expressions.Num(), bSaved ? TEXT("yes") : TEXT("NO"),
		Errors.IsEmpty() ? TEXT("none") : *Errors);
#else
	return TEXT("editor only");
#endif
}

int32 UBSEffectsBuildLibrary::GetEffectsGraphVersion()
{
	return BSEffectsMaterial::GraphVersion;
}

FString UBSEffectsBuildLibrary::BuildEffectsLifeMaterial(const FString& PackagePath)
{
#if WITH_EDITOR
	if (!FPackageName::IsValidLongPackageName(PackagePath))
	{
		return FString::Printf(TEXT("refused: '%s' is not a package path like /Game/BrokenSky/VFX/M_BSEffectsLife"), *PackagePath);
	}
	const int32 Look = FMath::Clamp(UBSEffectsSettings::Get()->LifeLook, 1, 2);
	const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePath);
	UMaterial* Material = LoadObject<UMaterial>(nullptr, *(PackagePath + TEXT(".") + AssetName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const bool bNew = Material == nullptr;
	UPackage* Package = bNew ? CreatePackage(*PackagePath) : Material->GetOutermost();
	if (bNew)
	{
		Material = NewObject<UMaterial>(Package, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
	}
	BSEffectsMaterial::BuildLifeGraph(Material, Look);
	FAssetCompilingManager::Get().FinishAllCompilation();
	FString Errors;
	if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
	{
		Errors = FString::Join(Resource->GetCompileErrors(), TEXT(" / "));
	}
	Package->MarkPackageDirty();
	const FString FileName = FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	const bool bSaved = UPackage::SavePackage(Package, Material, *FileName, Args);
	return FString::Printf(TEXT("%s %s | look %d graph %d | nodes %d | saved %s | errors: %s"), bNew ? TEXT("built") : TEXT("rebuilt"), *PackagePath, Look,
		BSEffectsMaterial::LifeStamp(Look), Material->GetExpressionCollection().Expressions.Num(), bSaved ? TEXT("yes") : TEXT("NO"), Errors.IsEmpty() ? TEXT("none") : *Errors);
#else
	return TEXT("editor only");
#endif
}
