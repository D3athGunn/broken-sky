// quests-002 (6 Dec 2026, the treasure map): the window of a thing of the bag that shows pictures. The treasure map
// shows two: the world's map with a cross where the treasure lies, and a hand-drawn sketch of the place with an arrow.
// Using the thing opens it (ABSPlayerController::HandleItemUsed); Close and Escape put it away.

#include "SBSHud.h"
#include "BSText.h"
#include "BSItemSubsystem.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "Engine/Texture2D.h"

namespace
{
	bool PictureInBox(const FBox2f& Rect, const FVector2f& Point)
	{
		return Point.X >= Rect.Min.X && Point.X < Rect.Max.X && Point.Y >= Rect.Min.Y && Point.Y < Rect.Max.Y;
	}

	/** Room round the pictures: the frame's header above them, the button and a line below. */
	const float PictureTop = 72.f;
	const float PictureSide = 24.f;
	const float PictureGap = 20.f;
	const float FootRoom = 76.f;
}

bool SBSPictureWindow::IsSolidAt(const FBSUIGroup& Group, const FVector2f& Local) const
{
	return PictureInBox(Shown, Local);
}

void SBSPictureWindow::PaintPart(FBSUIPaint& Paint, const FBSUIModel& Model, const FBSUIGroup& Group, const FVector2f& Pointer) const
{
	const UBSUISubsystem* Subsystem = Owner.Get();
	const UBSItemSubsystem* Items = Subsystem ? UBSItemSubsystem::Get(Subsystem) : nullptr;
	const FBSItemSpec* Spec = Items ? Items->FindItem(Model.PicturesItem) : nullptr;
	if (!Spec || Spec->Pictures.Num() == 0)
	{
		Shown = FBox2f(FVector2f::ZeroVector, FVector2f::ZeroVector);
		return;
	}
	const float Opening = static_cast<float>(Model.Now - Model.PicturesChanged) / 0.16f;
	Paint.Alpha *= FMath::Clamp(Opening, 0.f, 1.f);

	// The pictures side by side, square, as large as the group's width lets them be.
	const int32 Count = FMath::Min(Spec->Pictures.Num(), 3);
	const float Side = FMath::Min((Group.Size.X - 2.f * PictureSide - PictureGap * (Count - 1)) / Count, Group.Size.Y - PictureTop - FootRoom);
	const float Width = 2.f * PictureSide + Side * Count + PictureGap * (Count - 1);
	const float Height = PictureTop + Side + FootRoom;
	const FVector2f Corner((Group.Size.X - Width) * 0.5f, (Group.Size.Y - Height) * 0.5f);
	Shown = FBox2f(Corner, Corner + FVector2f(Width, Height));
	BSUIPaintWindowFrame(Paint, Shown, Spec->Name, Pointer);

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FSoftObjectPath& Path = Spec->Pictures[Index];
		FSlateBrush* Brush = Brushes.Find(Path);
		if (!Brush)
		{
			Brush = &Brushes.Add(Path);
			if (UTexture2D* Texture = Cast<UTexture2D>(Path.TryLoad()))
			{
				Textures.Emplace(Texture);
				Brush->SetResourceObject(Texture);
				Brush->ImageSize = FVector2D(Texture->GetSizeX(), Texture->GetSizeY());
			}
			else
			{
				UE_LOG(LogBrokenSky, Warning, TEXT("Interface: %s's picture %s cannot be loaded"), *Spec->Id.ToString(), *Path.ToString());
			}
		}
		const FVector2f Min = Corner + FVector2f(PictureSide + Index * (Side + PictureGap), PictureTop);
		const FBox2f Rect(Min, Min + FVector2f(Side, Side));
		// A dark mount round each, as a picture pinned on the window's cloth.
		Paint.Fill(Rect.ExpandBy(3.f), Paint.Style.Color(TEXT("cloak.900")));
		if (Brush->GetResourceObject())
		{
			Paint.Picture(*Brush, Rect);
		}
		else
		{
			Paint.Fill(Rect, Paint.Style.Color(TEXT("stone.400")));
		}
	}

	// What it is for, under the pictures, and the button that puts it away.
	const float Bottom = Corner.Y + Height;
	Paint.Text(BSLOC("The cross marks the place. The big map shows the area."), Paint.Style.Type(TEXT("small")),
		FBox2f(FVector2f(Corner.X + PictureSide, Bottom - FootRoom + 8.f), FVector2f(Corner.X + Width - PictureSide, Bottom - FootRoom + 28.f)),
		Paint.Style.Color(TEXT("ivory.dim")), EBSUIAlign::Centre);
	CloseButton = FBox2f(FVector2f(Corner.X + Width * 0.5f - 90.f, Bottom - 50.f), FVector2f(Corner.X + Width * 0.5f + 90.f, Bottom - 12.f));
	BSUIPaintButton(Paint, CloseButton, BSLOC("Close"), Pointer, true, false);
}

void SBSPictureWindow::OnClicked(const FBSUIGroup& Group, const FVector2f& Local, const FPointerEvent& MouseEvent)
{
	UBSUISubsystem* Subsystem = Owner.Get();
	if (!Subsystem)
	{
		return;
	}
	if (PictureInBox(CloseButton, Local) || PictureInBox(BSUIWindowCloseButton(Shown), Local))
	{
		Subsystem->PlaySound(TEXT("click"));
		Subsystem->ClosePictures();
	}
}
