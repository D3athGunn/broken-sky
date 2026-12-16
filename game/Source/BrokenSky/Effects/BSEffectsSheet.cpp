#include "BSEffectsSheet.h"
#include "BrokenSky.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"
#include "RHIShaderPlatform.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"

// ------------------------------------------------------------------------------------------------ the texture

namespace
{
	/** The four masks are linear; the texture is read as a colour texture (sRGB), so red, green and blue are stored encoded. */
	uint8 EncodeMask(float Linear)
	{
		Linear = FMath::Clamp(Linear, 0.f, 1.f);
		const float Encoded = Linear <= 0.0031308f ? Linear * 12.92f : 1.055f * FMath::Pow(Linear, 1.f / 2.4f) - 0.055f;
		return static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Encoded * 255.f), 0, 255));
	}

	void WriteMip(FTexture2DMipMap& Mip, const TArray<FVector4f>& Linear, int32 Size)
	{
		Mip.SizeX = Size;
		Mip.SizeY = Size;
		Mip.BulkData.Lock(LOCK_READ_WRITE);
		uint8* Out = static_cast<uint8*>(Mip.BulkData.Realloc(static_cast<int64>(Size) * Size * 4));
		for (int32 Index = 0; Index < Size * Size; ++Index)
		{
			const FVector4f& Pixel = Linear[Index];
			// BGRA: the shape in red, the core in green, the dissolve map in blue, the halo in alpha (alpha is never encoded).
			Out[Index * 4 + 0] = EncodeMask(Pixel.Z);
			Out[Index * 4 + 1] = EncodeMask(Pixel.Y);
			Out[Index * 4 + 2] = EncodeMask(Pixel.X);
			Out[Index * 4 + 3] = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Pixel.W * 255.f), 0, 255));
		}
		Mip.BulkData.Unlock();
	}

	/** The sheet's texture from its decoded picture: every level down to 8 px (by averaging, in linear), or the full size only. */
	UTexture2D* MakeSheetTexture(FImage& Image, int32 Size, bool bAllLevels, const TCHAR* Name)
	{
		const TArrayView64<FColor> Pixels = Image.AsBGRA8();
		TArray<FVector4f> Level;
		Level.SetNumUninitialized(Size * Size);
		for (int32 Index = 0; Index < Size * Size; ++Index)
		{
			const FColor& Pixel = Pixels[Index];
			Level[Index] = FVector4f(Pixel.R / 255.f, Pixel.G / 255.f, Pixel.B / 255.f, Pixel.A / 255.f);
		}
		UTexture2D* Made = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, Name);
		if (!Made || !Made->GetPlatformData())
		{
			return nullptr;
		}
		FTexturePlatformData* PlatformData = Made->GetPlatformData();
		WriteMip(PlatformData->Mips[0], Level, Size);
		int32 MipSize = Size;
		// Down to 8 px: a 256 px shape is then two pixels, and nothing is drawn that small.
		while (bAllLevels && MipSize > 8)
		{
			const int32 Half = MipSize / 2;
			TArray<FVector4f> Next;
			Next.SetNumUninitialized(Half * Half);
			for (int32 Y = 0; Y < Half; ++Y)
			{
				for (int32 X = 0; X < Half; ++X)
				{
					const int32 At = (Y * 2) * MipSize + X * 2;
					Next[Y * Half + X] = (Level[At] + Level[At + 1] + Level[At + MipSize] + Level[At + MipSize + 1]) * 0.25f;
				}
			}
			FTexture2DMipMap* Mip = new FTexture2DMipMap(Half, Half, 1);
			PlatformData->Mips.Add(Mip);
			WriteMip(*Mip, Next, Half);
			Level = MoveTemp(Next);
			MipSize = Half;
		}
		Made->SRGB = true;
		Made->Filter = bAllLevels ? TF_Trilinear : TF_Bilinear;
		Made->AddressX = TA_Clamp;
		Made->AddressY = TA_Clamp;
		Made->NeverStream = true;
		Made->LODGroup = TEXTUREGROUP_Effects;
		Made->UpdateResource();
		return Made;
	}
}

bool FBSEffectsAtlas::Load(UObject* Outer)
{
	Cells.Reset();
	PngBytes.Reset();
	Texture.Reset();
	const FString Path = FPaths::ProjectContentDir() / TEXT("BrokenSky/Data/effects_atlas.json");
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: no %s (python Tools/Effects/make_atlas.py writes it): nothing can be drawn"), *Path);
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s is not JSON"), *Path);
		return false;
	}
	const int32 Size = Root->GetIntegerField(TEXT("size"));
	const int32 CellSize = Root->GetIntegerField(TEXT("cell"));
	const TSharedPtr<FJsonObject>* CellsObject = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
	if (Size <= 0 || CellSize <= 0 || !Root->TryGetObjectField(TEXT("cells"), CellsObject) || !Root->TryGetArrayField(TEXT("png_base64"), Lines))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: %s lacks size, cell, cells or png_base64"), *Path);
		return false;
	}
	FString Encoded;
	Encoded.Reserve(Lines->Num() * 121);
	for (const TSharedPtr<FJsonValue>& Line : *Lines)
	{
		Encoded += Line->AsString();
	}
	if (!FBase64::Decode(Encoded, PngBytes) || PngBytes.Num() == 0)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: the picture in %s does not decode"), *Path);
		return false;
	}
	FImage Image;
	if (!FImageUtils::DecompressImage(PngBytes.GetData(), PngBytes.Num(), Image) || Image.SizeX != Size || Image.SizeY != Size)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: the picture in %s is not a %d px PNG"), *Path, Size);
		return false;
	}
	Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GetGammaSpace());

	// The masks as numbers, then every mip by averaging them (in linear, before they are encoded).
	UTexture2D* Made = MakeSheetTexture(Image, Size, true, TEXT("BSEffectsAtlas"));
	if (!Made)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Effects: the texture could not be made"));
		return false;
	}
	Texture = Made;
	SheetSize = Size;

	const float Step = static_cast<float>(CellSize) / static_cast<float>(Size);
	for (const TPair<FString, TSharedPtr<FJsonValue>> Pair : (*CellsObject)->Values)
	{
		const TArray<TSharedPtr<FJsonValue>>* Place = nullptr;
		if (Pair.Value.IsValid() && Pair.Value->TryGetArray(Place) && Place->Num() >= 2)
		{
			const float Column = static_cast<float>((*Place)[0]->AsNumber());
			const float Row = static_cast<float>((*Place)[1]->AsNumber());
			FBSFxCell Cell;
			Cell.Min = FVector2f(Column * Step, Row * Step);
			Cell.Max = FVector2f((Column + 1.f) * Step, (Row + 1.f) * Step);
			Cells.Add(FName(*Pair.Key), Cell);
		}
	}
	return Cells.Num() > 0;
}

bool FBSEffectsAtlas::FindCell(FName Name, FBSFxCell& OutCell) const
{
	if (const FBSFxCell* Found = Cells.Find(Name))
	{
		OutCell = *Found;
		return true;
	}
	OutCell = FBSFxCell();
	return false;
}

bool FBSEffectsAtlas::WritePng(const FString& Path) const
{
	return PngBytes.Num() > 0 && FFileHelper::SaveArrayToFile(PngBytes, *Path);
}

UTexture2D* FBSEffectsAtlas::MakeOneLevelTexture() const
{
	FImage Image;
	if (PngBytes.Num() == 0 || SheetSize <= 0 || !FImageUtils::DecompressImage(PngBytes.GetData(), PngBytes.Num(), Image) || Image.SizeX != SheetSize || Image.SizeY != SheetSize)
	{
		return nullptr;
	}
	Image.ChangeFormat(ERawImageFormat::BGRA8, Image.GetGammaSpace());
	return MakeSheetTexture(Image, SheetSize, false, TEXT("BSEffectsAtlasOneLevel"));
}

// ------------------------------------------------------------------------------------------------ the sheet of quads

void FBSEffectsSheet::Init(UWorld* World, UMaterialInterface* InMaterial, UTexture2D* Atlas, int32 MaxQuads)
{
	Shutdown();
	if (!World)
	{
		return;
	}
	MaxCapacity = FMath::Max(MaxQuads, 16);
	FActorSpawnParameters Params;
	Params.ObjectFlags = RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Made = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!Made)
	{
		return;
	}
#if WITH_EDITOR
	Made->SetActorLabel(TEXT("BSEffectsSheet"));
#endif
	UProceduralMeshComponent* Component = NewObject<UProceduralMeshComponent>(Made, TEXT("Sheet"), RF_Transient);
	Component->bUseAsyncCooking = false;
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCastShadow(false);
	Component->bAffectDynamicIndirectLighting = false;
	Component->bAffectDistanceFieldLighting = false;
	Component->bReceivesDecals = false;
	Component->SetCanEverAffectNavigation(false);
	// Over water and other see-through things: effects are small and in front of what they are about.
	Component->TranslucencySortPriority = 20;
	Made->SetRootComponent(Component);
	Component->RegisterComponent();
	Actor = Made;
	Mesh = Component;
	Capacity = 0;
	NumQuads = 0;
	LastNumQuads = 0;
	Grow(FMath::Min(128, MaxCapacity));
	SetMaterial(InMaterial, Atlas);
}

void FBSEffectsSheet::Shutdown()
{
	if (AActor* Old = Actor.Get())
	{
		Old->Destroy();
	}
	Actor.Reset();
	Mesh.Reset();
	Material.Reset();
	Capacity = 0;
}

bool FBSEffectsSheet::IsReady() const
{
	return Mesh.IsValid() && Capacity > 0;
}

void FBSEffectsSheet::SetMaterial(UMaterialInterface* NewMaterial, UTexture2D* Atlas)
{
	UProceduralMeshComponent* Component = Mesh.Get();
	if (!Component || !NewMaterial)
	{
		return;
	}
	UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(NewMaterial, Component);
	if (Instance && Atlas)
	{
		Instance->SetTextureParameterValue(TEXT("Atlas"), Atlas);
	}
	Component->SetMaterial(0, Instance);
	Material = Instance;
}

void FBSEffectsSheet::SetAtlasTexture(UTexture2D* Atlas)
{
	if (UMaterialInstanceDynamic* Instance = Material.Get())
	{
		if (Atlas)
		{
			Instance->SetTextureParameterValue(TEXT("Atlas"), Atlas);
		}
	}
}

bool FBSEffectsSheet::GetQuadCorners(int32 Quad, FVector OutCorners[4]) const
{
	if (Quad < 0 || (Quad + 1) * 4 > Positions.Num())
	{
		return false;
	}
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		OutCorners[Corner] = Positions[Quad * 4 + Corner];
	}
	return true;
}

FString FBSEffectsSheet::Describe() const
{
	const UProceduralMeshComponent* Component = Mesh.Get();
	if (!Component)
	{
		return TEXT("NO MESH");
	}
	FString Text = FString::Printf(TEXT("visible %d (asked %d), registered %d, proxy %d, quads now %d last %d of %d, bounds %s r %.0f m"),
		Component->IsVisible() ? 1 : 0, bVisible ? 1 : 0, Component->IsRegistered() ? 1 : 0, Component->SceneProxy != nullptr ? 1 : 0, NumQuads,
		LastNumQuads, Capacity, *Component->Bounds.Origin.ToCompactString(), Component->Bounds.SphereRadius / 100.0);
	const UMaterialInterface* Used = Component->GetMaterial(0);
	if (!Used)
	{
		return Text + TEXT(", material NONE");
	}
	const UMaterial* Base = Used->GetMaterial();
	UTexture* Atlas = nullptr;
	Used->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("Atlas")), Atlas);
	Text += FString::Printf(TEXT(", material %s of %s, blend %d, two-sided %d, atlas %s"), *Used->GetName(), Base ? *Base->GetName() : TEXT("NONE"),
		static_cast<int32>(Used->GetBlendMode()), Used->IsTwoSided() ? 1 : 0, Atlas ? *Atlas->GetName() : TEXT("NONE"));
	if (Base)
	{
		Text += FString::Printf(TEXT(", depth and velocity %d, responsive %d, pass %d"), Base->bOutputTranslucentVelocity ? 1 : 0, Base->bEnableResponsiveAA ? 1 : 0,
			static_cast<int32>(Base->TranslucencyPass));
#if WITH_EDITOR
		if (const FMaterialResource* Resource = const_cast<UMaterial*>(Base)->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			const TArray<FString>& Errors = Resource->GetCompileErrors();
			Text += FString::Printf(TEXT(", compiled %d, shader map %d, errors: %s"), Resource->IsCompilationFinished() ? 1 : 0,
				Resource->GetGameThreadShaderMap() != nullptr ? 1 : 0, Errors.Num() > 0 ? *FString::Join(Errors, TEXT(" / ")) : TEXT("none"));
		}
		else
		{
			Text += TEXT(", NO RESOURCE for this platform");
		}
#endif
	}
	return Text;
}

void FBSEffectsSheet::SetVisible(bool bNowVisible)
{
	bVisible = bNowVisible;
	if (UProceduralMeshComponent* Component = Mesh.Get())
	{
		Component->SetVisibility(bNowVisible);
	}
}

void FBSEffectsSheet::Grow(int32 NewCapacity)
{
	UProceduralMeshComponent* Component = Mesh.Get();
	if (!Component || NewCapacity <= Capacity)
	{
		return;
	}
	const int32 NumVertices = NewCapacity * 4;
	const int32 OldVertices = Positions.Num();
	Positions.SetNum(NumVertices);
	UV0.SetNum(NumVertices);
	UV1.SetNum(NumVertices);
	UV2.SetNum(NumVertices);
	UV3.SetNum(NumVertices);
	Colours.SetNum(NumVertices);
	for (int32 Index = OldVertices; Index < NumVertices; ++Index)
	{
		Positions[Index] = CameraLocation;
		UV0[Index] = UV1[Index] = UV2[Index] = UV3[Index] = FVector2D::ZeroVector;
		Colours[Index] = FColor(0, 0, 0, 0);
	}
	TArray<int32> Triangles;
	Triangles.Reserve(NewCapacity * 6);
	for (int32 Quad = 0; Quad < NewCapacity; ++Quad)
	{
		const int32 Base = Quad * 4;
		Triangles.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 });
	}
	UMaterialInterface* Kept = Component->GetMaterial(0);
	Component->CreateMeshSection(0, Positions, Triangles, TArray<FVector>(), UV0, UV1, UV2, UV3, Colours, TArray<FProcMeshTangent>(), false);
	if (Kept)
	{
		Component->SetMaterial(0, Kept);
	}
	Capacity = NewCapacity;
}

void FBSEffectsSheet::BeginFrame(const FVector& InCameraLocation, const FRotator& CameraRotation)
{
	CameraLocation = InCameraLocation;
	const FRotationMatrix Axes(CameraRotation);
	CameraForward = Axes.GetUnitAxis(EAxis::X);
	CameraRight = Axes.GetUnitAxis(EAxis::Y);
	CameraUp = Axes.GetUnitAxis(EAxis::Z);
	NumQuads = 0;
}

void FBSEffectsSheet::EndFrame()
{
	UProceduralMeshComponent* Component = Mesh.Get();
	if (!Component || Capacity <= 0)
	{
		return;
	}
	PeakQuads = FMath::Max(PeakQuads, NumQuads);
	if (NumQuads == 0 && LastNumQuads == 0)
	{
		return;
	}
	// What last frame drew and this one does not: folded onto a point where the camera is, drawing nothing.
	const FVector Fold = NumQuads > 0 ? Positions[0] : CameraLocation;
	for (int32 Index = NumQuads * 4; Index < LastNumQuads * 4 && Index < Positions.Num(); ++Index)
	{
		Positions[Index] = Fold;
		Colours[Index] = FColor(0, 0, 0, 0);
	}
	Component->UpdateMeshSection(0, Positions, TArray<FVector>(), UV0, UV1, UV2, UV3, Colours, TArray<FProcMeshTangent>());
	LastNumQuads = NumQuads;
}

void FBSEffectsSheet::AddQuadFree(const FVector Corners[4], const FVector2f CellUV[4], const float CornerAlpha[4], const FBSFxCell& Cell, const FBSFxStyle& Style)
{
	if (NumQuads >= Capacity)
	{
		if (Capacity >= MaxCapacity)
		{
			++QuadsRefused;
			return;
		}
		Grow(FMath::Min(Capacity * 2, MaxCapacity));
		if (NumQuads >= Capacity)
		{
			++QuadsRefused;
			return;
		}
	}
	const int32 Base = NumQuads * 4;
	const FVector2f Span = Cell.Max - Cell.Min;
	const uint8 R = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Style.Tint.R * 255.f), 0, 255));
	const uint8 G = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Style.Tint.G * 255.f), 0, 255));
	const uint8 B = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(Style.Tint.B * 255.f), 0, 255));
	const FVector2D Cut(Style.Erode, Style.Solid);
	const FVector2D Light(Style.Glow, Style.Core);
	const FVector2D Dark(Style.Shade, 0.f);
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		Positions[Base + Corner] = Corners[Corner];
		UV0[Base + Corner] = FVector2D(Cell.Min.X + Span.X * CellUV[Corner].X, Cell.Min.Y + Span.Y * CellUV[Corner].Y);
		UV1[Base + Corner] = Cut;
		UV2[Base + Corner] = Light;
		UV3[Base + Corner] = Dark;
		const float Alpha = FMath::Clamp(Style.Alpha * CornerAlpha[Corner], 0.f, 1.f);
		Colours[Base + Corner] = FColor(R, G, B, static_cast<uint8>(FMath::RoundToInt(Alpha * 255.f)));
	}
	++NumQuads;
}

void FBSEffectsSheet::AddQuad(const FVector Corners[4], const FBSFxCell& Cell, const FBSFxStyle& Style)
{
	static const FVector2f Whole[4] = { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f) };
	static const float Full[4] = { 1.f, 1.f, 1.f, 1.f };
	AddQuadFree(Corners, Whole, Full, Cell, Style);
}

void FBSEffectsSheet::AddBillboard(const FVector& Centre, float HalfWidth, float HalfHeight, float Roll, const FBSFxCell& Cell, const FBSFxStyle& Style)
{
	float Sin = 0.f;
	float Cos = 1.f;
	if (Roll != 0.f)
	{
		FMath::SinCos(&Sin, &Cos, Roll);
	}
	const FVector Right = (CameraRight * Cos + CameraUp * Sin) * HalfWidth;
	const FVector Up = (CameraUp * Cos - CameraRight * Sin) * HalfHeight;
	const FVector Corners[4] = { Centre - Right + Up, Centre + Right + Up, Centre + Right - Up, Centre - Right - Up };
	AddQuad(Corners, Cell, Style);
}

void FBSEffectsSheet::AddAxisQuad(const FVector& Tail, const FVector& Head, float HalfWidth, const FBSFxCell& Cell, const FBSFxStyle& Style)
{
	const FVector Along = Head - Tail;
	FVector Side = FVector::CrossProduct(Along, CameraLocation - (Tail + Head) * 0.5);
	if (!Side.Normalize())
	{
		Side = CameraUp;
	}
	Side *= HalfWidth;
	const FVector Corners[4] = { Tail + Side, Head + Side, Head - Side, Tail - Side };
	AddQuad(Corners, Cell, Style);
}

void FBSEffectsSheet::AddSurfaceQuad(const FVector& Centre, const FVector& Normal, float HalfSize, float Yaw, const FBSFxCell& Cell, const FBSFxStyle& Style)
{
	const FVector Up = Normal.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector AxisX = FVector::CrossProduct(FVector::RightVector, Up);
	if (!AxisX.Normalize())
	{
		AxisX = FVector::ForwardVector;
	}
	const FVector AxisY = FVector::CrossProduct(Up, AxisX);
	float Sin = 0.f;
	float Cos = 1.f;
	FMath::SinCos(&Sin, &Cos, Yaw);
	const FVector Right = (AxisX * Cos + AxisY * Sin) * HalfSize;
	const FVector Front = (AxisY * Cos - AxisX * Sin) * HalfSize;
	const FVector Corners[4] = { Centre - Right + Front, Centre + Right + Front, Centre + Right - Front, Centre - Right - Front };
	AddQuad(Corners, Cell, Style);
}
