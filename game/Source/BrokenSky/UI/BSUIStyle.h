#pragma once

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"
#include "Styling/SlateBrush.h"
#include "UObject/GCObject.h"
#include "UObject/SoftObjectPath.h"

class UTexture2D;
struct FCompositeFont;

/** Where a piece's picture came from. */
enum class EBSUIPieceSource : uint8
{
	NotLoaded,
	/** The imported texture asset under /Game/BrokenSky/UI. */
	Asset,
	/** The kit's PNG file, read at run time (a game on the editor's binaries before the import). */
	File,
	/** Neither: drawn as a plain tinted box. */
	Missing
};

/** One piece of the kit: a plate, a ring, an icon. */
struct FBSUIPiece
{
	FName Id;
	FName Group;
	/** Relative to the kit folder: png/plate_hud.png. */
	FString File;
	FSoftObjectPath Asset;
	/** The size it is drawn at, design pixels (painted pieces: the file's size; the layout says how big they are drawn). */
	FVector2f Size = FVector2f(16.f, 16.f);
	/** Nine-slice margins as fractions of the piece: left, top, right, bottom. */
	FMargin SliceUV;
	bool bSlice = false;
	bool bTint = false;
	bool bMips = false;
	EBSUIPieceSource Source = EBSUIPieceSource::NotLoaded;
	FSlateBrush Brush;
};

/** One type style of the kit: font, size, line height, capitals, tracking, outline. */
struct FBSUITypeStyle
{
	FSlateFontInfo Font;
	/** The same font with its outline in the shadow's colour, drawn under the text. */
	FSlateFontInfo ShadowFont;
	float SizePx = 16.f;
	float LinePx = 20.f;
	bool bUpper = false;
	/** 0 none, 1 outline (1 px, shadow 0 2 at 70 percent), 2 heavy outline (2 px, shadow 0 3 at 80 percent). */
	int32 Shadow = 0;
	FVector2f ShadowOffset = FVector2f::ZeroVector;
	float ShadowAlpha = 0.f;
};

/** One group of the layout sheet: where it is anchored and the rectangles inside it. */
struct FBSUIGroup
{
	bool bValid = false;
	/** A point of the screen and the same point of the group, 0 to 1. */
	FVector2f Anchor = FVector2f::ZeroVector;
	FVector2f Offset = FVector2f::ZeroVector;
	FVector2f Size = FVector2f::ZeroVector;
	/** The rectangles inside the group, in design pixels from the group's top left. */
	TMap<FName, FBox2f> Parts;
	FName RepeatPart;
	int32 RepeatCount = 1;
	FVector2f RepeatPitch = FVector2f::ZeroVector;

	/** The part's rectangle; an empty box at the origin if the sheet has no such part. */
	FBox2f Part(FName Name) const;
};

/**
 * The kit as the game uses it: colours, type styles and the layout sheet read from Content/BrokenSky/Data
 * (ui_tokens.json, ui_layout.json, ui_kit.json), pieces as Slate brushes and the two font families.
 *
 * A piece is loaded when it is first drawn: the imported asset if there is one, else the kit's PNG file
 * (not in a packaged build), else a plain tinted box, said once in the log. A font face likewise: the imported
 * font face asset, else the TTF file under SourceArt/UI/Fonts, else the engine's own font. Nothing here can fail
 * in a way that stops the game.
 */
class FBSUIStyle : public FGCObject
{
public:
	FBSUIStyle();
	virtual ~FBSUIStyle() override;

	/** Read the three files and make the fonts. bPretendMissing draws as if no texture and no font were there. */
	void Load(bool bPretendMissing);
	/** Register the two treatments without loading textures until a face is seen. */
	void LoadPortraits(const FString& Data);
	/** Use the same identity in both treatments. Keep the caller's fallback for unknown identities. */
	FName Portrait(FName Identity, FName Fallback);
	/** Cache the twelve choices when the page first warms them. */
	FName HeroPortrait(FName RaceId, bool bFemale);

	/** A colour token (cloak.800, thread.400, who.npc) as a linear colour; magenta for an unknown token, said once. */
	FLinearColor Color(FName Token, float Alpha = 1.f) const;

	/** An opacity token (plate.chat); Default for an unknown one. */
	float Opacity(FName Token, float Default = 1.f) const;

	const FBSUITypeStyle& Type(FName Name) const;

	const FBSUIGroup& Group(FName Name) const;

	/** The action bar with this many places, the small bar beside it moved up to it; 0: as the sheet has it (the old combat). */
	void ShapeActionBar(int32 Places);

	/** The piece, loaded; never null (an unknown id gives a plain box and says so once). */
	FBSUIPiece& Piece(FName Id);

	/** True if the kit's manifest has this piece. */
	bool HasPiece(FName Id) const { return Pieces.Contains(Id); }

	const int32* FindItemCell(FName Icon) const { return ItemCells.Find(Icon); }

	/**
	 * True when the manifest's piece can be drawn now as its picture: a texture (the asset, or the kit's file) whose
	 * resource is made and, on the editor's binaries, not one the engine is still preparing, with its Slate handle.
	 * Game thread only.
	 */
	bool IsDrawable(FName Id);

	/** The first of these pieces that can be drawn now (IsDrawable); NAME_None when none can. */
	FName FirstDrawable(const TArray<FName>& Ids);

	/** True when the manifest has this piece and it has a picture (its asset, or the kit's file): it is not drawn as a
	 *  plain box. Loads it; an unknown id is not remembered. */
	bool HasPicture(FName Id);

	/** Every piece the style knows: the manifest's, and any unknown id something asked for (drawn as a plain box). */
	void GetPieceIds(TArray<FName>& Out) const;

	/** True while it draws as if no picture and no font were there (BSUIKit none, a test). */
	bool IsPretendingMissing() const { return bPretendMissing; }

	/** A font of a family (text or display) at a weight and a size in design pixels, with no outline. */
	FSlateFontInfo MakeFont(FName Family, int32 Weight, bool bItalic, float SizePx) const;

	/** Font, outline and shadow for a type style at another size (floating numbers that pop). */
	FBSUITypeStyle Scaled(const FBSUITypeStyle& Style, float Factor) const;

	/** A type style with an outline of so many pixels and its shadow: for a style of the kit that has none but is drawn straight on the world. */
	FBSUITypeStyle Outlined(const FBSUITypeStyle& Style, int32 OutlineSize = 1) const;

	/** A type style in another face of its family (bold for a name, italic for an emote). */
	FBSUITypeStyle Faced(const FBSUITypeStyle& Style, FName Family, int32 Weight, bool bItalic) const;

	/** How many pieces were loaded from assets, from files, and how many are drawn as boxes. */
	void CountPieces(int32& OutAssets, int32& OutFiles, int32& OutMissing, int32& OutNotLoaded) const;

	/** The ids of the pieces drawn as plain boxes, in one line. */
	FString DescribeMissing() const;

	/** "assets", "files", "the engine's font" or a mix: where the font faces came from. */
	FString DescribeFonts() const;

	/** A plain white picture, for everything drawn in a colour alone. */
	const FSlateBrush& GetWhiteBrush() const { return WhiteBrush; }

	bool IsLoaded() const { return bLoaded; }
	int32 NumPieces() const { return Pieces.Num(); }
	int32 NumGroups() const { return Groups.Num(); }
	int32 NumColors() const { return Colors.Num(); }
	const FString& GetKitDir() const { return KitDir; }

	// FGCObject
	virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
	virtual FString GetReferencerName() const override { return TEXT("FBSUIStyle"); }

private:
	void LoadTokens(const FString& Path);
	void LoadLayout(const FString& Path);
	void LoadKit(const FString& Path);
	void BuildFonts();
	void LoadPiece(FBSUIPiece& Piece);
	UTexture2D* LoadTextureFile(const FString& Path, bool bMips, FName Name);
	FLinearColor FallbackColor(const FBSUIPiece& Piece) const;

	struct FFontFace
	{
		FName Id;
		FName Family;
		int32 Weight = 400;
		bool bItalic = false;
		FString File;
		FSoftObjectPath Asset;
		/** 0 none, 1 asset, 2 file. */
		int32 Source = 0;
	};

	struct FTypeToken
	{
		FName Family;
		float Size = 16.f;
		float Line = 20.f;
		int32 Weight = 400;
		float Tracking = 0.f;
		bool bUpper = false;
		bool bItalic = false;
		int32 Shadow = 0;
	};

	bool bLoaded = false;
	bool bPretendMissing = false;
	FString KitDir;

	TMap<FName, FLinearColor> Colors;
	TMap<FName, float> Opacities;
	TMap<FName, FBSUITypeStyle> Types;
	TMap<FName, FBSUIGroup> Groups;
	/** The action bar and the small one as the sheet has them, and how many places the first has now. */
	FBSUIGroup SheetBar;
	FBSUIGroup SheetMountBar;
	int32 BarPlaces = 0;
	TMap<FName, FBSUIPiece> Pieces;
	TMap<FName, int32> ItemCells;
	TMap<FName, FName> HeroFaces[4]; // One by race for each sex and setting.
	TArray<FFontFace> Faces;
	TMap<FName, TSharedPtr<FCompositeFont>> Families;

	TArray<TObjectPtr<UTexture2D>> Textures;
	TArray<TObjectPtr<UObject>> FontAssets;

	FSlateBrush WhiteBrush;
	FBSUITypeStyle FallbackType;
	FBSUIGroup NoGroup;
	mutable TSet<FName> Complained;
	bool bSaidMissing = false;
};
