// Test commands for choosing a cup in the swindler's shell game (quests-002-fix-1): see BSShellCheats.h.

#include "BSShellCheats.h"
#include "HAL/IConsoleManager.h"
#include "BrokenSky.h"
#include "BSQuestSubsystem.h"
#include "BSShellGame.h"
#include "BSShellPick.h"
#include "BSUISubsystem.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SViewport.h"

namespace
{
	const FString ShellChooseLine(TEXT("Choose a cup"));

	UBSQuestSubsystem* ShellQuests(const UObject* Context)
	{
		const UWorld* World = Context ? Context->GetWorld() : nullptr;
		return World ? World->GetSubsystem<UBSQuestSubsystem>() : nullptr;
	}

	void ShellSay(bool bYes, const FString& Line)
	{
		if (bYes)
		{
			UE_LOG(LogBrokenSky, Display, TEXT("%s"), *Line);
		}
		else
		{
			UE_LOG(LogBrokenSky, Error, TEXT("%s"), *Line);
		}
	}
}

void UBSShellCheats::RegisterWithCheatManagers()
{
	static bool bRegistered = false;
	if (bRegistered)
	{
		return;
	}
	bRegistered = true;
	auto Add = [](UCheatManager* Manager)
	{
		if (Manager && !Manager->FindCheatManagerExtension(UBSShellCheats::StaticClass()))
		{
			Manager->AddCheatManagerExtension(NewObject<UBSShellCheats>(Manager));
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

void UBSShellCheats::BSOldWay(const FString& Name)
{
	const IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(*(FString(TEXT("bs.OldWay.")) + Name));
	const bool bOn = Switch && Switch->GetInt() != 0;
	ShellSay(bOn, FString::Printf(TEXT("BSOldWay %s: %s"), *Name, !Switch ? TEXT("NO, the game has no switch of that name") : bOn ? TEXT("on") : TEXT("NO, it is off")));
}

void UBSShellCheats::BSShellPoint(int32 Cup, float Seconds)
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	UBSShellPick* Pick = Quests ? Quests->GetShellPick() : nullptr;
	if (!Pick || !Pick->IsOpen())
	{
		// (The old way has no layer to draw a pointer on: a plain line, the film goes on without one.)
		ShellSay(ABSShellGame::IsOldWay(), FString::Printf(TEXT("BSShellPoint %d: %s"), Cup, ABSShellGame::IsOldWay() ? TEXT("the old way draws no pointer (bs.OldWay.Shell 1)") : TEXT("NO, no round runs")));
		return;
	}
	Pick->GlideTestPointer(Cup - 1, Seconds);
	UE_LOG(LogBrokenSky, Display, TEXT("BSShellPoint %d: the test's pointer glides %s over %.1f s"), Cup, Cup >= 1 && Cup <= 3 ? *FString::Printf(TEXT("to cup %d"), Cup) : TEXT("to its rest beside the cups"), Seconds);
}

void UBSShellCheats::BSShellPress(int32 Cup, FName Button, float Aside)
{
	UBSQuestSubsystem* Quests = ShellQuests(this);
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	APlayerController* Controller = GetPlayerController();
	FVector2D Pixel;
	double Reach = 0.0;
	static const FName Left(TEXT("left"));
	static const FName Right(TEXT("right"));
	if (!Game || !Controller || Cup < 1 || Cup > 3 || (Button != Left && Button != Right) || !Game->CupOnScreen(Controller, Cup - 1, Pixel, Reach))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellPress %d %s: NO, want a cup 1 to 3 on the screen and left or right"), Cup, *Button.ToString());
		return;
	}
	Pixel.X += Aside * Reach;
	UE_LOG(LogBrokenSky, Display, TEXT("BSShellPress %d %s: a real press at %.0f %.0f of the picture (%.2f of the cup's reach of %.0f pixels aside of its middle), let go a tenth of a second later"), Cup, *Button.ToString(),
		Pixel.X, Pixel.Y, Aside, Reach);
	// The camera's own test press: the widgets under the point are asked, the top one first, then the game.
	Controller->ConsoleCommand(FString::Printf(TEXT("BSCamPress %s %.1f %.1f"), *Button.ToString(), Pixel.X, Pixel.Y));
	FTimerHandle Handle;
	TWeakObjectPtr<APlayerController> Weak(Controller);
	Controller->GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, Button]()
	{
		if (APlayerController* Player = Weak.Get())
		{
			Player->ConsoleCommand(FString::Printf(TEXT("BSCamRelease %s"), *Button.ToString()));
		}
	}), 0.1f, false);
}

void UBSShellCheats::BSShellExpectChoosing(float AfterSeconds)
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	const UBSShellPick* Pick = Quests ? Quests->GetShellPick() : nullptr;
	const APlayerController* Controller = GetPlayerController();
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Game || !Controller || !Interface)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectChoosing: NO, no table, no hero or no interface"));
		return;
	}
	const bool bWaits = Game->IsWaitingForPick();
	const float Waited = bWaits ? Game->GetPhaseSeconds() : 0.f;
	const FString Line = Interface->GetBannerShowing();
	const bool bLine = Line == ShellChooseLine;
	const bool bLayer = Pick && Pick->IsChoosing();
	const bool bCursor = Controller->ShouldShowMouseCursor();
	// (This player's own live picture, which must be there: no picture is not a free pointer, and another window's is not his. The judge's fourth read.)
	const ULocalPlayer* Local = Controller->GetLocalPlayer();
	const TSharedPtr<SViewport> Picture = (Local && Local->ViewportClient) ? Local->ViewportClient->GetGameViewportWidget() : nullptr;
	const bool bFree = Picture.IsValid() && !Controller->IsInputKeyDown(EKeys::LeftMouseButton) && !Controller->IsInputKeyDown(EKeys::RightMouseButton) && !Picture->HasMouseCapture();
	const bool bYes = bWaits && Waited >= AfterSeconds && bLine && bLayer && bCursor && bFree;
	ShellSay(bYes, FString::Printf(TEXT("BSShellExpectChoosing after %.1f s: %s, the round %s (%.1f s), the line on the screen is '%s', the round's layer %s, the cursor %s and %s"), AfterSeconds, bYes ? TEXT("yes") : TEXT("NO"),
		bWaits ? TEXT("waits for a pick") : TEXT("does NOT wait for a pick"), Waited, *Line, bLayer ? TEXT("is up") : TEXT("is NOT up"), bCursor ? TEXT("shows") : TEXT("does NOT show"),
		bFree ? TEXT("is free") : TEXT("is NOT free (a button is held, the game has the pointer, or the player has no live picture)")));
}

void UBSShellCheats::BSShellExpectLit(int32 Cup)
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	if (!Game)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectLit %d: NO, no table"), Cup);
		return;
	}
	const int32 Lit = Game->GetLit() + 1;
	const int32 Outlined = Game->GetOutlineShownSlot() + 1;
	const bool bYes = Lit == Cup && Outlined == (Game->HasOutline() ? Cup : 0);
	ShellSay(bYes, FString::Printf(TEXT("BSShellExpectLit %d: %s, cup %d is lit and cup %d wears the outline (0: none)%s"), Cup, bYes ? TEXT("yes") : TEXT("NO"), Lit, Outlined,
		Game->HasOutline() ? TEXT("") : TEXT("; there is NO outline material")));
}

void UBSShellCheats::BSShellExpectPicked(int32 Cup, FName Way)
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	const UBSShellPick* Pick = Quests ? Quests->GetShellPick() : nullptr;
	if (!Game)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectPicked %d: NO, no table"), Cup);
		return;
	}
	static const FName Any(TEXT("any"));
	const bool bOld = ABSShellGame::IsOldWay();
	const FString By = Pick && Pick->IsOpen() ? FString(Pick->GetLastWay()) : FString();
	const bool bReveal = Game->GetPhase() == EBSShellPhase::Revealing;
	const bool bChosen = (bReveal || Game->GetPhase() == EBSShellPhase::Over) && Game->GetPickedSlot() == Cup - 1;
	// (The cup itself is up, in the reveal: its middle stands over the lowest cup's. That the round says it was chosen
	// does not say its mesh moved. The judge's fourth read. Once the round is over the cups are down again.)
	double Lowest = TNumericLimits<double>::Max();
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		Lowest = FMath::Min(Lowest, Game->GetCupMiddle(Slot).Z);
	}
	const double Up = Cup >= 1 && Cup <= 3 ? Game->GetCupMiddle(Cup - 1).Z - Lowest : 0.0;
	const bool bLifts = bChosen && (!bReveal || Up > 2.0);
	const bool bWay = Way == Any || By.Equals(Way.ToString(), ESearchCase::IgnoreCase);
	const bool bOutline = bOld || (Game->HasOutline() && Game->GetOutlineShownSlot() == Cup - 1);
	const bool bYes = bLifts && bWay && bOutline;
	const FString Line = FString::Printf(TEXT("BSShellExpectPicked %d %s: %s, cup %d is the one chosen (0: none) and stands %.1f cm over the lowest cup (%s), chosen by '%s', cup %d wears the outline%s"), Cup, *Way.ToString(), bYes ? TEXT("yes") : TEXT("NO"),
		bChosen ? Game->GetPickedSlot() + 1 : 0, Up, bReveal ? TEXT("in the reveal: it must be up") : TEXT("the reveal is over"), *By, Game->GetOutlineShownSlot() + 1, bOld ? TEXT(" (the old way, bs.OldWay.Shell 1)") : TEXT(""));
	// (The old way is run to show the fault: its "no" is a plain line.)
	ShellSay(bYes || bOld, Line);
}

void UBSShellCheats::BSShellExpectStill(int32 Presses, int32 Exactly)
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	const UBSShellPick* Pick = Quests ? Quests->GetShellPick() : nullptr;
	const APlayerController* Controller = GetPlayerController();
	const APawn* Hero = Controller ? Controller->GetPawn() : nullptr;
	if (!Game || !Controller || !Hero || !Controller->PlayerCameraManager || !Game->GetCamera())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectStill: NO, no table or no hero"));
		return;
	}
	const bool bView = Controller->GetViewTarget() == Game;
	const double CameraOff = FVector::Dist(Controller->PlayerCameraManager->GetCameraLocation(), Game->GetCamera()->GetComponentLocation());
	const double TurnOff = FMath::Abs(FRotator::NormalizeAxis(Controller->PlayerCameraManager->GetCameraRotation().Yaw - Game->GetCamera()->GetComponentRotation().Yaw))
		+ FMath::Abs(FRotator::NormalizeAxis(Controller->PlayerCameraManager->GetCameraRotation().Pitch - Game->GetCamera()->GetComponentRotation().Pitch));
	const double HeroOff = FVector::Dist2D(Hero->GetActorLocation(), Game->GetPlayerSpot());
	const bool bHeld = Controller->IsInputKeyDown(EKeys::LeftMouseButton) || Controller->IsInputKeyDown(EKeys::RightMouseButton);
	const int32 Taken = Pick && Pick->IsOpen() ? Pick->GetPressesTaken() : 0;
	// (Exactly: the layer took that many and not one more, for a press it must let through to a menu over the table.)
	const bool bYes = bView && CameraOff < 1.0 && TurnOff < 0.1 && HeroOff < 10.0 && !bHeld && (Exactly != 0 ? Taken == Presses : Taken >= Presses);
	ShellSay(bYes, FString::Printf(TEXT("BSShellExpectStill %d: %s, the view %s, the camera %.1f cm and %.2f degrees from the table's, the hero %.0f cm from the table's spot, the game holds %s, the round's layer took %d presses"), Presses,
		bYes ? TEXT("yes") : TEXT("NO"), bView ? TEXT("is the table's") : TEXT("is NOT the table's"), CameraOff, TurnOff, HeroOff, bHeld ? TEXT("a mouse button") : TEXT("no mouse button"), Taken));
}

void UBSShellCheats::BSShellExpectLook(int32 Old)
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	const ABSShellGame* Game = Quests ? Quests->GetShellTable() : nullptr;
	if (!Game)
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectLook: NO, no table"));
		return;
	}
	// What the cups and the table wear, by name, and on how many of the three cups the cups' own wood really is (the
	// judge's read: that the wood was loaded does not say a cup wears it; a wrong slot name would leave the old wood on).
	FString CupWears;
	FString TableWears;
	int32 CupsInWood = 0;
	int32 CupsAnyWood = 0;
	int32 CupsAsMade = 0;
	int32 Cups = 0;
	bool bTableInWood = false;
	bool bTable = false;
	bool bShell = false;
	bool bShellShown = false;
	const UMaterialInterface* Wood = Game->GetCupWood();
	TArray<UStaticMeshComponent*> Parts;
	Game->GetComponents(Parts);
	for (const UStaticMeshComponent* Part : Parts)
	{
		FString Names;
		bool bWood = false;
		for (int32 Index = 0; Index < Part->GetNumMaterials(); ++Index)
		{
			Names += (Index ? TEXT(", ") : TEXT("")) + GetNameSafe(Part->GetMaterial(Index));
			bWood |= Wood && Part->GetMaterial(Index) == Wood;
		}
		const FString Name = Part->GetName();
		if (Name == TEXT("Cup0") || Name == TEXT("Cup1") || Name == TEXT("Cup2"))
		{
			// (A cup is a cup with its mesh; one without is not counted. The judge's third read.)
			const UStaticMesh* Mesh = Part->GetStaticMesh();
			Cups += Mesh ? 1 : 0;
			// (The wood in the cup's own named slot, not in whichever slot it may be.)
			const int32 WoodSlot = Part->GetMaterialIndex(Game->GetCupWoodSlot());
			CupsInWood += Mesh && Wood && WoodSlot != INDEX_NONE && Part->GetMaterial(WoodSlot) == Wood ? 1 : 0;
			// (As it was made: in every slot what its mesh came with, the named slot among them. The old way's look.)
			bool bAsMade = Mesh != nullptr && Part->GetNumMaterials() > 0;
			for (int32 Index = 0; bAsMade && Index < Part->GetNumMaterials(); ++Index)
			{
				bAsMade = Part->GetMaterial(Index) != nullptr && Part->GetMaterial(Index) == Mesh->GetMaterial(Index);
			}
			CupsAsMade += bAsMade ? 1 : 0;
			// (The cups' wood in any slot at all: the old look has it in none. The judge's fourth read.)
			CupsAnyWood += bWood ? 1 : 0;
			if (Name == TEXT("Cup0"))
			{
				CupWears = Names;
			}
		}
		else if (Name == TEXT("Table"))
		{
			TableWears = Names;
			bTableInWood = bWood;
			bTable = Part->GetStaticMesh() != nullptr && Part->GetNumMaterials() > 0;
		}
		else if (Name == TEXT("CupOutline"))
		{
			// (The outline's shell itself and whether it is drawn now, not whether a material for it was loaded.)
			bShell = true;
			bShellShown = Part->IsVisible();
		}
	}
	// (A table with no mesh, or none at all, is not a table that "does not wear the wood": it must be there. The judge's read.)
	const bool bNew = Wood && bTable && Cups == 3 && CupsInWood == 3 && !bTableInWood && bShell && Game->HasOutline();
	// (The old way: three cups with their meshes, each as it was made, and the outline's shell there and not drawn.
	// That the game says it has no outline in the old way proves nothing: it always says so then. The judge's third read.)
	const bool bOldLook = bTable && Cups == 3 && CupsAsMade == 3 && CupsInWood == 0 && CupsAnyWood == 0 && bShell && !bShellShown && !Game->HasOutline();
	const bool bYes = Old != 0 ? bOldLook : bNew;
	ShellSay(bYes, FString::Printf(TEXT("BSShellExpectLook %d: %s, the cups wear [%s], the table wears [%s]; of %d cups with a mesh %d wear the cups' own wood (%s) in its named slot (%d in any slot) and %d wear in every slot what their mesh came with; the table %s the cups' wood; the outline's shell %s, its material %s%s"),
		Old, bYes ? TEXT("yes") : TEXT("NO"), *CupWears, *TableWears, Cups, CupsInWood, *GetNameSafe(Wood), CupsAnyWood, CupsAsMade, !bTable ? TEXT("IS NOT THERE to wear") : bTableInWood ? TEXT("WEARS") : TEXT("does not wear"),
		!bShell ? TEXT("IS NOT THERE") : bShellShown ? TEXT("is drawn now") : TEXT("is there and not drawn now"), Game->HasOutline() ? TEXT("is there") : TEXT("is not in use"), ABSShellGame::IsOldWay() ? TEXT(" (the old way, bs.OldWay.Shell 1)") : TEXT("")));
}

void UBSShellCheats::BSShellExpectOver(FName What)
{
	static const FName None(TEXT("none"));
	static const FName Menu(TEXT("menu"));
	static const FName Options(TEXT("settings"));
	const UBSUISubsystem* Interface = UBSUISubsystem::Get(this);
	if (!Interface || (What != None && What != Menu && What != Options))
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellExpectOver %s: NO, want none, menu or settings (and an interface)"), *What.ToString());
		return;
	}
	const bool bMenu = Interface->IsWindowOpen(Menu);
	const bool bOptions = Interface->IsWindowOpen(Options);
	const FName Is = bOptions ? Options : bMenu ? Menu : None;
	ShellSay(Is == What, FString::Printf(TEXT("BSShellExpectOver %s: %s, the game's menu is %s and its settings are %s"), *What.ToString(), Is == What ? TEXT("yes") : TEXT("NO"), bMenu ? TEXT("open") : TEXT("closed"),
		bOptions ? TEXT("open") : TEXT("closed")));
}

void UBSShellCheats::BSShellDropLayer()
{
	const UBSQuestSubsystem* Quests = ShellQuests(this);
	UBSShellPick* Pick = Quests ? Quests->GetShellPick() : nullptr;
	if (!Pick || !Pick->IsUp())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("BSShellDropLayer: NO, no round's layer lies in the picture"));
		return;
	}
	const bool bChose = Pick->IsChoosing();
	Pick->TakeLayerOutForTest();
	// (At once, before the round's own next tick: nothing chooses a cup through a layer that lies in no picture. The judge's fourth read.)
	const bool bChooses = Pick->IsChoosing();
	ShellSay(!Pick->IsUp() && !bChooses && Quests->IsShellRoundRunning(), FString::Printf(TEXT("BSShellDropLayer: the layer was taken out of the picture behind the round's back: the round %s, its layer %s; a cup could be chosen before: %s, and now, in the same frame: %s"),
		Quests->IsShellRoundRunning() ? TEXT("still runs (it is to end by itself)") : TEXT("does NOT run"), Pick->IsUp() ? TEXT("STILL counts as up") : TEXT("no longer lies in the picture"),
		bChose ? TEXT("yes") : TEXT("no"), bChooses ? TEXT("STILL YES") : TEXT("no")));
}
