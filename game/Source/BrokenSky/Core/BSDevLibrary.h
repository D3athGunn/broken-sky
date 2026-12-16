#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BSDevLibrary.generated.h"

class USkeleton;
class USkeletalMesh;

/**
 * Small tools for the editor's Python that the engine does not offer to scripts.
 *
 *   skeleton = unreal.load_asset('/Game/BrokenSky/Characters/Hero/SKEL_Hero')
 *   unreal.BSDevLibrary.set_translation_retargeting(skeleton, 'root', 'Hips')
 *   unreal.BSDevLibrary.describe_translation_retargeting(skeleton)
 */
UCLASS()
class BROKENSKY_API UBSDevLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Sets a skeleton up for meshes of other proportions on shared clips: every bone takes its translation from the
	 * mesh's own reference pose (Skeleton), AnimationBone takes it from the clip (Animation), ScaledBone from the clip
	 * scaled by the mesh's proportions (Animation Scaled). Returns the number of bones. The asset is marked dirty:
	 * save it afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Dev")
	static int32 SetTranslationRetargeting(USkeleton* Skeleton, FName AnimationBone, FName ScaledBone);

	/** How many bones are on each mode, and the names of those that are not on Skeleton. */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Dev")
	static FString DescribeTranslationRetargeting(const USkeleton* Skeleton);

	/**
	 * Closes the editor's content drawer (and any other status bar drawer). After an import the editor opens it
	 * over the level view, and a picture of the game's view then shows the drawer instead of the game's lower
	 * half. True when a drawer was open. Does nothing outside the editor.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Dev")
	static bool DismissEditorDrawers();

	/**
	 * Adds a socket to a skeleton, or moves the one of that name: on Bone, at Location (centimetres) and Rotation in
	 * the bone's space. Every mesh on the skeleton then has it. Returns what it did and where the socket now is in
	 * the skeleton's reference pose, in the body's own space, as
	 * "made|moved <socket> on <bone> | at X Y Z | up X Y Z | front X Y Z" (up is the socket's Z axis, front its X);
	 * empty if the skeleton has no such bone. The asset is marked dirty: save it afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Dev")
	static FString SetSkeletonSocket(USkeleton* Skeleton, FName SocketName, FName Bone, FVector Location, FRotator Rotation);

	/**
	 * The same for one mesh only: a socket of the mesh's own, which wins over the skeleton's socket of that name on
	 * this body (gear lies nearer on a slim back than on a cloak). Makes it or moves it. Returns
	 * "made|moved <socket> on <bone> of <mesh>"; empty if the mesh has no such bone. The mesh is marked dirty: save
	 * it afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Dev")
	static FString SetMeshSocket(USkeletalMesh* Mesh, FName SocketName, FName Bone, FVector Location, FRotator Rotation);

	/**
	 * Cooks the paint layers' physical materials into the collision of every Landscape piece of the editor's level
	 * again. Setting a layer info's Physical Material from Python does not do it (the Landscape went on answering
	 * a trace with no material at all), and the sound of a step is chosen by what the trace under a boot answers.
	 * Returns the number of Landscape pieces told; 0 outside the editor. Save the level afterwards.
	 */
	UFUNCTION(BlueprintCallable, Category = "Broken Sky|Dev")
	static int32 RecookLandscapePhysicalMaterials();
};
