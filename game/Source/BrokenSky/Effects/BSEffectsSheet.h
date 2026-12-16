#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UTexture2D;
class UWorld;

/** A shape's place on the effects' one texture, as UV: Min is its top left, Max its bottom right. */
struct FBSFxCell
{
	FVector2f Min = FVector2f(0.f, 0.f);
	FVector2f Max = FVector2f(1.f, 1.f);
};

/** How a quad is drawn: what the one material reads from the vertices. */
struct FBSFxStyle
{
	/** The colour the shape takes. */
	FLinearColor Tint = FLinearColor::White;
	/** 0 to 1: the whole quad's fade. */
	float Alpha = 1.f;
	/** Brightness: 1 is a white surface in the open; above it the quad glows and blooms a little. */
	float Glow = 1.f;
	/** 0 to 1: how much of the shape's core goes towards white. */
	float Core = 0.5f;
	/** 0 to 1: how much the shape covers what is behind it (0: pure light, added). */
	float Solid = 0.f;
	/** 0 to 1: how dark the halo round the shape is (what makes a pale shape read on pale stone). */
	float Shade = 0.f;
	/** 0 to 1: how far the shape is eaten away along its dissolve map. */
	float Erode = 0.f;
};

/**
 * The effects' one texture: sixteen shapes on a sheet, read at start from Content/BrokenSky/Data/effects_atlas.json
 * (a PNG as text, written by Tools/Effects/make_atlas.py) and made into a texture in memory, with its mips.
 * There is no texture asset: a change of the sheet travels with the data.
 */
class FBSEffectsAtlas
{
public:
	/** Read the JSON and make the texture. False, with the reason logged, if the file is missing or broken. */
	bool Load(UObject* Outer);

	UTexture2D* GetTexture() const { return Texture.Get(); }

	/** A shape by its name ("disc", "ring", "spark", ...). The whole sheet, and false, for a name that is not there. */
	bool FindCell(FName Name, FBSFxCell& OutCell) const;

	int32 NumCells() const { return Cells.Num(); }

	/** For a test: the sheet as a PNG file, as the game holds it (the red channel shows the shapes). */
	bool WritePng(const FString& Path) const;

	/** For a test: the same sheet as a texture with its full size only, no smaller levels (is a small shape lost in them?). */
	UTexture2D* MakeOneLevelTexture() const;

private:
	TWeakObjectPtr<UTexture2D> Texture;
	TMap<FName, FBSFxCell> Cells;
	TArray<uint8> PngBytes;
	int32 SheetSize = 0;
};

/**
 * Every effect of a frame in one mesh and one draw: a sheet of quads rebuilt each frame from what the live
 * effects ask for (sprites that face the camera, quads along an axis, quads on the ground, strips), drawn with
 * the one material. A quad costs four vertices and nothing else: no component, no material instance, no light.
 */
class FBSEffectsSheet
{
public:
	/** Make the actor and its mesh in this world. */
	void Init(UWorld* World, UMaterialInterface* Material, UTexture2D* Atlas, int32 MaxQuads);
	void Shutdown();
	bool IsReady() const;

	/** Before the effects add their quads: where the camera is. */
	void BeginFrame(const FVector& CameraLocation, const FRotator& CameraRotation);

	/** After they did: the quads go to the card. */
	void EndFrame();

	/** The corners in order: top left, top right, bottom right, bottom left of the shape. */
	void AddQuad(const FVector Corners[4], const FBSFxCell& Cell, const FBSFxStyle& Style);

	/** A quad with its own UV and fade at each corner (a strip's piece). UV is inside the cell: 0 to 1 both ways. */
	void AddQuadFree(const FVector Corners[4], const FVector2f CellUV[4], const float CornerAlpha[4], const FBSFxCell& Cell, const FBSFxStyle& Style);

	/** A sprite that faces the camera, turned by Roll (radians). */
	void AddBillboard(const FVector& Centre, float HalfWidth, float HalfHeight, float Roll, const FBSFxCell& Cell, const FBSFxStyle& Style);

	/** A quad from Tail to Head that turns about that line to face the camera; the shape's left edge is at Tail. */
	void AddAxisQuad(const FVector& Tail, const FVector& Head, float HalfWidth, const FBSFxCell& Cell, const FBSFxStyle& Style);

	/** A quad lying on a surface with this normal, turned by Yaw (radians) about it. */
	void AddSurfaceQuad(const FVector& Centre, const FVector& Normal, float HalfSize, float Yaw, const FBSFxCell& Cell, const FBSFxStyle& Style);

	const FVector& GetCameraLocation() const { return CameraLocation; }
	const FVector& GetCameraRight() const { return CameraRight; }
	const FVector& GetCameraUp() const { return CameraUp; }
	const FVector& GetCameraForward() const { return CameraForward; }

	int32 GetQuadsThisFrame() const { return NumQuads; }
	int32 GetQuadsRefused() const { return QuadsRefused; }
	int32 GetCapacity() const { return Capacity; }
	int32 GetPeakQuads() const { return PeakQuads; }
	void ResetCounters() { QuadsRefused = 0; PeakQuads = 0; }

	/** For a test: the corners of a quad the sheet holds now (the last frame's, until the next adds over it). */
	bool GetQuadCorners(int32 Quad, FVector OutCorners[4]) const;

	void SetVisible(bool bVisible);
	/** For a test: what the draw is given (visible, registered, its proxy, quads, bounds, the material, its blend and passes, its shaders). */
	FString Describe() const;
	UMaterialInstanceDynamic* GetMaterial() const { return Material.Get(); }
	void SetMaterial(UMaterialInterface* NewMaterial, UTexture2D* Atlas);
	/** For a test: the sheet drawn from another texture of the same shapes. */
	void SetAtlasTexture(UTexture2D* Atlas);

private:
	void Grow(int32 NewCapacity);

	TWeakObjectPtr<AActor> Actor;
	TWeakObjectPtr<UProceduralMeshComponent> Mesh;
	TWeakObjectPtr<UMaterialInstanceDynamic> Material;

	TArray<FVector> Positions;
	TArray<FVector2D> UV0;
	TArray<FVector2D> UV1;
	TArray<FVector2D> UV2;
	TArray<FVector2D> UV3;
	TArray<FColor> Colours;

	FVector CameraLocation = FVector::ZeroVector;
	FVector CameraRight = FVector::RightVector;
	FVector CameraUp = FVector::UpVector;
	FVector CameraForward = FVector::ForwardVector;

	int32 Capacity = 0;
	int32 MaxCapacity = 1536;
	int32 NumQuads = 0;
	int32 LastNumQuads = 0;
	int32 QuadsRefused = 0;
	int32 PeakQuads = 0;
	bool bVisible = true;
};
