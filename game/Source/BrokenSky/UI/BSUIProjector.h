#pragma once

#include "CoreMinimal.h"

class APlayerController;

/**
 * Where points of the world are in the picture, for many points of one frame (piece TT, 14 Dec 2026).
 *
 * APlayerController::ProjectWorldLocationToScreen works out the camera's whole view again for every point it is asked
 * about. The name plates, the bubbles, the hero's own box and the numbers over heads ask some fifty times a frame, all
 * of the same camera: here the view is worked out once and every point goes through it. The answers are the same
 * numbers ("bs.UICheck 1" asks the engine too and compares). Make one where it is used; never keep it for a later frame.
 */
class FBSUIProjector
{
public:
	explicit FBSUIProjector(const APlayerController* InController);

	/** In pixels of the game's picture, as ProjectWorldLocationToScreen(World, OutPixel, false): false when the point is behind the camera. */
	bool ToScreen(const FVector& World, FVector2D& OutPixel) const;

private:
	const APlayerController* Controller = nullptr;
	FMatrix ViewProjection = FMatrix::Identity;
	FIntRect ViewRect;
	bool bReady = false;
};
