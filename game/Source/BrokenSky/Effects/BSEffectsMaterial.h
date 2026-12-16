#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BSEffectsMaterial.generated.h"

class UMaterial;
class UMaterialInterface;

/**
 * The one material of the effects: unlit, premultiplied ("alpha composite"), two-sided, as bright on the screen
 * in shade as in sun. Its graph is written once, here in C++, and used twice: saved as the asset
 * /Game/BrokenSky/VFX/M_BSEffects by the editor (Tools/Effects/ue_build_effects.py calls BuildEffectsMaterial),
 * and built in memory by an uncooked game that finds no such asset or an older graph. So the game a lane runs
 * and the asset the editor saves cannot drift apart.
 *
 * What a vertex tells it: UV0 the shape's place on the sheet; colour the tint and the fade; UV1 erode and solid;
 * UV2 glow and core; UV3 shade. The sheet's channels: R shape, G core, B dissolve map, A halo.
 *
 *   emissive = (tint x shape + towards-white x core x Core) x Glow x fade      (then made exposure-free)
 *   opacity  = saturate(shape x Solid + halo x Shade) x fade                  (what is behind is dimmed by it)
 */
namespace BSEffectsMaterial
{
	/** Raise this with any change of the graph: an asset saved from an older graph is then not used by an uncooked game. */
	constexpr int32 GraphVersion = 1;

	/**
	 * The material to draw with: the asset when it is there and of this graph; else the graph built in memory
	 * (only where the editor's code is: an uncooked game); else the settings' plain stand-in. OutHow says which, for the log.
	 */
	UMaterialInterface* Resolve(FString& OutHow);

	/** True while the material's shaders are still being compiled (an uncooked game's first run): nothing is drawn till then. */
	bool IsCompiling(const UMaterialInterface* Material);

	/**
	 * Small life's own material (piece 7, 22 Nov). The effects' material writes no depth: where a piece a few pixels big moves
	 * over the ground, the engine's temporal anti-aliasing (TSR) keeps the ground it remembers and the piece is averaged
	 * away (seen: butterflies, birds in flight, petals, leaves gone with TSR on, there with it off or with the piece frozen).
	 * Small life is drawn on a sheet of its own with a material that writes depth, so TSR sees each piece as a surface:
	 *   look 1  masked: solid where the shape is, its colour x Glow (a firefly's bright dot blooms); fades are drawn by size
	 *   look 2  the effects' own graph, translucent, writing depth and velocity where it covers, with responsive AA
	 * (look 0: on the effects' sheet, as piece 6 drew it.) Saved as /Game/BrokenSky/VFX/M_BSEffectsLife of the settings' look.
	 */
	constexpr int32 LifeGraphVersion = 1;
	/** The number a life material's graph carries: 100 + 10 x its look + LifeGraphVersion. */
	constexpr int32 LifeStamp(int32 Look) { return 100 + 10 * Look + LifeGraphVersion; }
	UMaterialInterface* ResolveLife(int32 Look, FString& OutHow);

#if WITH_EDITOR
	/** Write the graph into Material (emptied first) and compile it; Stamp: the number it carries; with depth and velocity: small life's look 2. */
	void BuildGraph(UMaterial* Material, int32 Stamp = GraphVersion, bool bDepthAndVelocity = false);
	/** Small life's graph of a look (1 masked, 2 translucent with depth). */
	void BuildLifeGraph(UMaterial* Material, int32 Look);
#endif
}

/** For the editor's Python: unreal.BSEffectsBuildLibrary.build_effects_material('/Game/BrokenSky/VFX/M_BSEffects'). */
UCLASS()
class BROKENSKY_API UBSEffectsBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Makes (or makes again, in place) the effects' material as an asset at this package path, compiles and saves it.
	 * Returns one line: "built|rebuilt <path> | graph <n> | nodes <n> | saved yes|no | errors: <none or the compiler's lines>".
	 * Does nothing outside the editor.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Effects")
	static FString BuildEffectsMaterial(const FString& PackagePath);

	/** The graph number this code writes (BSEffectsMaterial::GraphVersion). */
	UFUNCTION(BlueprintPure, Category = "Broken Sky|Effects")
	static int32 GetEffectsGraphVersion();

	/**
	 * Makes (or makes again) small life's material, of the look the settings name (UBSEffectsSettings::LifeLook), as an
	 * asset at this package path (/Game/BrokenSky/VFX/M_BSEffectsLife), compiles and saves it. One line, as above.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Effects")
	static FString BuildEffectsLifeMaterial(const FString& PackagePath);
};
