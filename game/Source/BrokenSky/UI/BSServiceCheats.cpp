#include "BSServiceCheats.h"
#include "BSUIStyle.h"
#include "BSUISubsystem.h"
#include "BrokenSky.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

namespace
{
	/** A value as a test writes it: spaces as underscores. */
	/** Words as a test line writes them: spaces as underscores, and the lines of a tooltip joined by "/" (a test line
	 *  cannot hold "|": the console splits a command there, so an expectation was cut at its first line). */
	FString ServiceWords(const FString& Text)
	{
		return Text.IsEmpty() ? FString(TEXT("none")) : Text.Replace(TEXT(" "), TEXT("_")).Replace(TEXT("|"), TEXT("/"));
	}

	/** The first mark of the minimap and the map that carries this name (spaces as underscores), or null. */
	const FBSUIMapMark* ServiceMarkOf(const UBSUISubsystem* Subsystem, const FString& Name)
	{
		for (const FBSUIMapMark& Mark : Subsystem->GetModel().Marks)
		{
			if (Mark.Name.Replace(TEXT(" "), TEXT("_")).Equals(Name, ESearchCase::IgnoreCase) && Mark.Kind != 1)
			{
				return &Mark;
			}
		}
		return nullptr;
	}

	/** The tooltip's lines of a mark under its title, as the map writes them (SBSHudWindows.cpp). */
	FString ServiceTipOf(const FBSUIMapMark& Mark)
	{
		return Mark.More.IsEmpty() ? Mark.Line : Mark.Line + TEXT("|") + Mark.More;
	}
}

void UBSServiceCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSServiceCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSServiceCheats>(Manager));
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

UBSUISubsystem* UBSServiceCheats::GetSubsystem() const
{
	UBSUISubsystem* Subsystem = UBSUISubsystem::Get(this);
	if (!Subsystem || !Subsystem->HasHud())
	{
		UE_LOG(LogBrokenSky, Warning, TEXT("BSService: there is no HUD on this level yet"));
		return nullptr;
	}
	return Subsystem;
}

void UBSServiceCheats::BSServiceList()
{
	if (const UBSUISubsystem* Subsystem = GetSubsystem())
	{
		Subsystem->WriteServiceList();
	}
}

void UBSServiceCheats::BSServiceExpect(const FString& What, const FString& Value)
{
	const UBSUISubsystem* Subsystem = GetSubsystem();
	if (!Subsystem)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceExpect %s %s: NO, there is no HUD"), *What, *Value);
		return;
	}
	FString Key;
	FString Name;
	if (!What.Split(TEXT("."), &Key, &Name) || Name.IsEmpty())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceExpect: '%s' names nobody (head.<Name>, glyph.<Name>, line.<Name>, mini.<Name>, tip.<Name>)"), *What);
		return;
	}
	FString Is;
	if (Key == TEXT("head") || Key == TEXT("glyph") || Key == TEXT("line"))
	{
		Is = TEXT("noplate");
		if (const FBSUIPlate* Plate = Subsystem->FindPlateByName(Name, false))
		{
			Is = Key == TEXT("head") ? (Plate->Info.Marker.IsNone() ? FString(TEXT("none")) : Plate->Info.Marker.ToString())
				: Key == TEXT("glyph") ? (Plate->ServiceGlyph.IsNone() ? FString(TEXT("none")) : Plate->ServiceGlyph.ToString())
				: ServiceWords(Plate->ServiceLine);
			UE_LOG(LogBrokenSky, Display, TEXT("BSServiceExpect: '%s' is %.0f cm away; over the head %s (%s), in the name line %s, under the title '%s'"), *Plate->Info.Name, Plate->Distance,
				Plate->Info.Marker.IsNone() ? TEXT("nothing") : *Plate->Info.Marker.ToString(), Plate->bServiceSign ? TEXT("a service's") : TEXT("a quest's"),
				Plate->ServiceGlyph.IsNone() ? TEXT("no glyph") : *Plate->ServiceGlyph.ToString(), *Plate->ServiceLine);
		}
	}
	else if (Key == TEXT("mini") || Key == TEXT("tip"))
	{
		const FBSUIMapMark* Mark = ServiceMarkOf(Subsystem, Name);
		Is = !Mark ? FString(TEXT("none")) : Key == TEXT("mini") ? Mark->Piece.ToString() : ServiceWords(ServiceTipOf(*Mark));
		if (Mark)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("BSServiceExpect: the mark of '%s': %s (%s), the tooltip: '%s'"), *Mark->Name, *Mark->Piece.ToString(),
				Mark->Kind == 2 ? *FString::Printf(TEXT("the service %s"), *Mark->Service.ToString()) : TEXT("a quest's"), *ServiceTipOf(*Mark));
		}
	}
	else if (Key == TEXT("shown"))
	{
		// The tooltip the HUD draws now (not the mark's own words): with marks close together, the one under the
		// pointer must be this person's.
		const FBSUITooltip* Tip = Subsystem->GetTooltip();
		if (!Tip)
		{
			Is = TEXT("none");
		}
		else if (!Tip->Title.Replace(TEXT(" "), TEXT("_")).Equals(Name, ESearchCase::IgnoreCase))
		{
			Is = TEXT("another's:") + ServiceWords(Tip->Title);
		}
		else
		{
			TArray<FString> Lines;
			for (const FBSUITooltipLine& Line : Tip->Lines)
			{
				if (!Line.Text.IsEmpty())
				{
					Lines.Add(Line.Text);
				}
			}
			Is = ServiceWords(FString::Join(Lines, TEXT("/")));
		}
		UE_LOG(LogBrokenSky, Display, TEXT("BSServiceExpect: the tooltip drawn now: %s"), Tip ? *FString::Printf(TEXT("'%s': %s"), *Tip->Title, *Is) : TEXT("none"));
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceExpect: '%s' is nothing this command knows (head, glyph, line, mini, tip, shown)"), *What);
		return;
	}
	if (Is.Equals(ServiceWords(Value), ESearchCase::CaseSensitive))
	{
		UE_LOG(LogBrokenSky, Display, TEXT("BSServiceExpect %s %s: yes"), *What, *Value);
	}
	else
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceExpect %s %s: NO, it is %s"), *What, *Value, *Is);
	}
}

void UBSServiceCheats::BSServiceMapHover(const FString& Name)
{
	UBSUISubsystem* Subsystem = GetSubsystem();
	APlayerController* Controller = GetPlayerController();
	const FBSUIMapMark* Mark = Subsystem ? ServiceMarkOf(Subsystem, Name.TrimStartAndEnd()) : nullptr;
	if (!Mark || !Controller)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSServiceMapHover: nobody called '%s' has a mark on the map"), *Name);
		return;
	}
	// Where the map draws the mark (SBSHudWindows.cpp): its picture as shown (zoomed; task hud-001), the part "map" of the
	// window win.map; as shares of the window.
	const FBSUIGroup& Window = Subsystem->GetStyle().Group(TEXT("win.map"));
	const FBox2f Picture = Window.Part(TEXT("map"));
	const FVector2f At = Picture.Min + Subsystem->WorldToMapView(Mark->World, false) * Picture.GetSize();
	const FVector2f Share(At.X / FMath::Max(Window.Size.X, 1.f), At.Y / FMath::Max(Window.Size.Y, 1.f));
	Controller->ConsoleCommand(FString::Printf(TEXT("BSUIHover map %.5f %.5f"), Share.X, Share.Y));
	UE_LOG(LogBrokenSky, Display, TEXT("BSServiceMapHover: the pointer on %s's mark (%s) at %.3f, %.3f of the map's window; its tooltip: '%s'"), *Mark->Name, *Mark->Piece.ToString(),
		Share.X, Share.Y, *ServiceTipOf(*Mark));
}
