#include "BSUIProjector.h"
#include "BSUICost.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "SceneView.h"

FBSUIProjector::FBSUIProjector(const APlayerController* InController)
	: Controller(InController)
{
	const ULocalPlayer* Player = InController ? InController->GetLocalPlayer() : nullptr;
	FSceneViewProjectionData Data;
	if (Player && Player->ViewportClient && Player->GetProjectionData(Player->ViewportClient->Viewport, Data))
	{
		ViewProjection = Data.ComputeViewProjectionMatrix();
		ViewRect = Data.GetConstrainedViewRect();
		bReady = true;
	}
}

bool FBSUIProjector::ToScreen(const FVector& World, FVector2D& OutPixel) const
{
	const bool bSeen = bReady && FSceneView::ProjectWorldToScreen(World, ViewRect, ViewProjection, OutPixel)
		&& Controller->PostProcessWorldToScreen(World, OutPixel, false);
	if (FBSUICost::IsChecked() && Controller)
	{
		static const FName What(TEXT("points in the picture"));
		FVector2D Asked;
		const bool bAsked = Controller->ProjectWorldLocationToScreen(World, Asked, false);
		FBSUICost::Compare(What, bAsked != bSeen ? 1000.0 : bSeen ? FMath::Abs(Asked.X - OutPixel.X) + FMath::Abs(Asked.Y - OutPixel.Y) : 0.0);
	}
	return bSeen;
}
