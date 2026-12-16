#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "BSGlideWind.generated.h"

/** A single, non-colliding draw on the open sail. No particles to shed when the hero teleports. */
UCLASS(Transient)
class UBSGlideWind final : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UBSGlideWind();
	void SetStrength(float InStrength);
	virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual void SendRenderDynamicData_Concurrent() override;

private:
	float Strength = 0.f;
};
