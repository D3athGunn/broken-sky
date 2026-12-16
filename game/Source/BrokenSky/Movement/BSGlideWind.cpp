#include "BSGlideWind.h"
#include "PrimitiveSceneProxy.h"
#include "SceneManagement.h"
#include "SceneView.h"

namespace
{
	// Open sail axes, in centimetres. +Y is forward (glider_rules.py, with Y
	// reversed on import). The two spars end 25 cm above the 20 cm hoop.
	class FGlideWindProxy final : public FPrimitiveSceneProxy
	{
	public:
		FGlideWindProxy(const UBSGlideWind* Wind, float InStrength)
			: FPrimitiveSceneProxy(Wind), Strength(InStrength) {}

		virtual SIZE_T GetTypeHash() const override
		{
			static uint8 Type;
			return reinterpret_cast<SIZE_T>(&Type);
		}

		virtual uint32 GetMemoryFootprint() const override { return sizeof(*this) + GetAllocatedSize(); }

		virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
		{
			FPrimitiveViewRelevance Relevance;
			Relevance.bDrawRelevance = IsShown(View);
			Relevance.bDynamicRelevance = true;
			Relevance.bNormalTranslucency = true;
			Relevance.bRenderInMainPass = true;
			return Relevance;
		}

		virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family,
			uint32 VisibilityMap, FMeshElementCollector& Collector) const override
		{
			const FMatrix& Wing = GetLocalToWorld();
			const float Time = static_cast<float>(Family.Time.GetWorldTimeSeconds());
			for (int32 Index = 0; Index < Views.Num(); ++Index)
			{
				if (!(VisibilityMap & (1u << Index)))
				{
					continue;
				}
				const FVector Eye = Views[Index]->ViewMatrices.GetViewOrigin() - Wing.GetOrigin();
				const float Fade = 1.f - FMath::SmoothStep(1600.f, 3200.f, static_cast<float>(Eye.Size()));
				const float Air = Strength * Fade;
				if (Air <= 0.01f)
				{
					continue;
				}
				FPrimitiveDrawInterface* Draw = Collector.GetPDI(Index);
				auto Stroke = [&](const FVector& From, const FVector& To, float Opacity, float Width)
				{
					Draw->DrawTranslucentLine(Wing.TransformPosition(From), Wing.TransformPosition(To),
						FLinearColor(0.73f, 0.90f, 1.f, Opacity * Air), SDPG_World, Width, 0.f, true);
				};
				for (const float Side : { -1.f, 1.f })
				{
					// Thin trailing curls, tapering away from the moving tips.
					FVector Last(318.f * Side, -78.f, 45.f);
					for (int32 Step = 1; Step <= 12; ++Step)
					{
						const float T = Step / 12.f;
						const float Wave = T * FMath::Sin(8.f * T - Time * 5.f + Side);
						const FVector Next(Side * (318.f + 16.f * T + 5.f * Wave),
							-78.f - T * (120.f + Strength * 180.f), 45.f - 26.f * T + 8.f * Wave);
						Stroke(Last, Next, 0.82f * (1.f - T * T), 2.2f - T);
						Last = Next;
					}
					// Three staggered wisps on either side. Stay outside the central opening.
					for (int32 Lane = 0; Lane < 3; ++Lane)
					{
						const float Phase = FMath::Frac(Time * (1.35f + Lane * 0.19f) + Lane * 0.39f + (Side > 0.f ? 0.27f : 0.f));
						const float X = Side * (114.f + 131.f * Lane + 13.f * FMath::Sin(2.f * Time + Lane));
						const float Y = 255.f - Phase * 615.f;
						const float Z = (Lane == 1 ? 96.f : -34.f) + Phase * 18.f;
						const float Length = 55.f + Strength * 100.f;
						const float Alpha = 0.50f * FMath::Sin(UE_PI * Phase);
						const FVector Mid(X, Y, Z);
						Stroke(Mid, Mid + FVector(0, Length * 0.45f, 0), Alpha * 0.45f, 1.f);
						Stroke(Mid, Mid - FVector(0, Length * 0.55f, 0), Alpha, 1.45f);
					}
				}
			}
		}

		float Strength;
	};
}

UBSGlideWind::UBSGlideWind()
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
	SetCullDistance(3400.f);
	SetVisibility(false);
}

void UBSGlideWind::SetStrength(float InStrength)
{
	const bool bShowWind = InStrength > 0.01f;
	if (bShowWind != IsVisible() || !FMath::IsNearlyEqual(InStrength, Strength, 0.01f))
	{
		Strength = InStrength;
		SetVisibility(bShowWind);
		MarkRenderDynamicDataDirty();
	}
}

FPrimitiveSceneProxy* UBSGlideWind::CreateSceneProxy()
{
	return new FGlideWindProxy(this, Strength);
}

FBoxSphereBounds UBSGlideWind::CalcBounds(const FTransform& LocalToWorld) const
{
	return FBoxSphereBounds(FBox(FVector(-405, -462, -50), FVector(405, 340, 130))).TransformBy(LocalToWorld);
}

void UBSGlideWind::SendRenderDynamicData_Concurrent()
{
	Super::SendRenderDynamicData_Concurrent();
	if (FGlideWindProxy* Proxy = static_cast<FGlideWindProxy*>(GetSceneProxy()))
	{
		ENQUEUE_RENDER_COMMAND(GlideWindStrength)([Proxy, Value = Strength](FRHICommandListImmediate&)
		{
			Proxy->Strength = Value;
		});
	}
}
