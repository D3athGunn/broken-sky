#include "BSEffectsSubsystem.h"

#include "BSCombatComponent.h"
#include "Gear/BSGearSettings.h"
#include "BSHeroPawn.h"
#include "BSItemSubsystem.h"
#include "BSItemTypes.h"
#include "BSTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
	// Match the principal light of the item's existing overlay or emitter, in sRGB. The skill owns the
	// travelling edge for the duration of a use, while the point keeps a little of the item's own colour.
	FLinearColor CarriedLight(FName Item, int32 Tier)
	{
		if (Tier == 5)
		{
			return FLinearColor(FColor(255, 77, 24));
		}
		const FString Name = Item.ToString();
		if (Name.Contains(TEXT("frostbloom")) || Name.Contains(TEXT("shardglass")) || Name.Contains(TEXT("shattered_sky")) || Name.Contains(TEXT("spiralwind")))
		{
			return FLinearColor(FColor(108, 203, 255));
		}
		if (Name.Contains(TEXT("tide")) || Name.Contains(TEXT("livebough")) || Name.Contains(TEXT("hummingbird")) || Name.Contains(TEXT("serpent")))
		{
			return FLinearColor(FColor(58, 247, 186));
		}
		if (Name.Contains(TEXT("nightrose")) || Name.Contains(TEXT("eclipse")) || Name.Contains(TEXT("duskpinion")) || Name.Contains(TEXT("starsickle")))
		{
			return FLinearColor(FColor(209, 98, 255));
		}
		if (Name.Contains(TEXT("emberwing")) || Name.Contains(TEXT("wyrmblood")) || Name.Contains(TEXT("bonecoral")))
		{
			return FLinearColor(FColor(255, 108, 64));
		}
		return FLinearColor(FColor(255, 186, 75));
	}
}

void UBSEffectsSubsystem::DrawCombatGear(UBSCombatComponent* Unit, FBSFxUnitWatch& Watch, double Now, FVector& OutHand)
{
	const IBSHeroPawn* Hero = Cast<IBSHeroPawn>(Unit->GetOwner());
	if (!Hero || !UBSGearSettings::WeaponEffectsOn())
	{
		return;
	}

	const bool bNear = Unit->IsPlayer() || FVector::DistSquared(Unit->GetUnitLocation(), CameraPlace) < FMath::Square(1450.);
	const float Hit = FMath::Clamp(1.f - static_cast<float>(Now - Watch.StrikeAt) / .26f, 0.f, 1.f);
	const float Block = FMath::Clamp(1.f - static_cast<float>(Now - Watch.BlockAt) / .36f, 0.f, 1.f);
	const bool bShieldMove = Watch.ActiveSkill == TEXT("sk_shield_rush") || Watch.ActiveSkill == TEXT("sk_stand_fast");
	const float UseSeconds = Watch.WindSeconds > 0.f ? .46f : bShieldMove ? 1.05f : .86f;
	const float Use = Watch.bWinding ? .35f + .65f * Unit->GetCastShare()
		: 1.f - FMath::SmoothStep(UseSeconds * .65f, UseSeconds, static_cast<float>(Now - Watch.ReleaseAt));
	const float Energy = Watch.ActiveSkill.IsNone() ? 0.f : FMath::Max(Use, Hit);
	if (!bNear && Energy <= 0.f && Block <= 0.f)
	{
		return;
	}
	FBSFxCell Point, Stroke, Rune, Glint;
	if (!Atlas.FindCell(TEXT("mote"), Point) || !Atlas.FindCell(TEXT("streak"), Stroke) ||
		!Atlas.FindCell(TEXT("rune_b"), Rune) || !Atlas.FindCell(TEXT("spark"), Glint))
	{
		return;
	}
	const float Time = static_cast<float>(FMath::Fmod(Now, 1000.));
	const float Pulse = .5f + .5f * FMath::Sin(Time * 3.7f);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const bool bMain = Index == 0;
		FBSHandLight& Light = bMain ? Watch.MainLight : Watch.OffLight;
		FBSCarriedPiece Carried;
		if (!Hero->GetCarriedPiece(bMain ? EBSGearSlot::MainHand : EBSGearSlot::OffHand, Carried)
			|| !Carried.bDrawn || !Carried.Mesh)
		{
			if (Light.Gear.bLooked)
			{
				Light = {};
			}
			continue;
		}
		const UStaticMeshComponent* Previous = Light.Gear.Piece.Get();
		if (!Previous || Previous->GetStaticMesh() != Carried.Mesh || Previous->GetAttachSocketName() != Carried.Socket
			|| Light.Item != Carried.ItemId || Light.Socket != Carried.Socket)
		{
			Light = {};
			Light.Item = Carried.ItemId;
			Light.Socket = Carried.Socket;
			const UBSItemSubsystem* Items = UBSItemSubsystem::Get(this);
			const FBSItemSpec* Spec = Items ? Items->FindItem(Light.Item) : nullptr;
			Light.Tier = Spec ? Spec->Tier : 0;
			const FBSWeaponLook* Look = UBSGearSettings::LookOf(Light.Item);
			Light.bShield = !bMain && Look && Look->bOffHand;
			Light.Tint = CarriedLight(Light.Item, Light.Tier);
		}
		FVector Tip;
		if (!ResolveGearPoint(Light.Gear, Unit, bMain, bMain ? EBSFxPoint::MainTip : EBSFxPoint::OffTip, Tip))
		{
			continue;
		}
		const UStaticMeshComponent* Piece = Light.Gear.Piece.Get();
		if (!Piece || !Piece->IsVisible())
		{
			continue;
		}
		const FTransform& World = Piece->GetComponentTransform();
		const FVector Grip = World.TransformPosition(Light.Gear.Grip);
		if (bMain)
		{
			OutHand = FMath::Lerp(Grip, Tip, .78);
		}
		const bool bRare = Light.Tier >= 3;
		const bool bBright = Light.Tier >= 4;
		const bool bHighest = Light.Tier >= 5;
		const float Idle = bHighest ? .85f : bBright ? .63f : bRare ? .43f : 0.f;
		const float Rest = Idle * (.7f + .3f * Pulse);
		const float Active = Light.bShield ? FMath::Max(Block, bShieldMove ? Energy : Energy * .5f) : Energy;
		const float Power = FMath::Max(Rest, Active);
		if (Power < .01f)
		{
			Light.Trace.Reset();
			Light.SampleTime = -100.;
			continue;
		}
		FBSFxStyle Style;
		const FLinearColor Skill = CombatColour(Watch.ActiveSkill);
		Style.Tint = Active <= .01f ? Light.Tint : !bRare ? Skill : FMath::Lerp(Light.Tint, Skill, FMath::Clamp(Active * .95f, .4f, .95f));
		Style.Glow = 2.3f + 1.7f * Power + 1.5f * Hit;
		Style.Core = .16f;
		Style.Solid = .22f;
		Style.Alpha = Power * .85f;
		if (Light.bShield)
		{
			// +X is the front on all nine shields. Follow their local Y/Z rim even through a raised guard.
			const FBox Bounds = Carried.Mesh->GetBoundingBox();
			const FVector Centre = Light.Gear.Face;
			const FVector Extent = Bounds.GetExtent();
			const auto Rim = [&World, Centre, Extent](float Angle)
			{
				return World.TransformPosition(Centre + FVector(.7, .91 * Extent.Y * FMath::Cos(Angle), .90 * Extent.Z * FMath::Sin(Angle)));
			};
			if (Block > 0.f)
			{
				Style.Tint = FMath::Lerp(Style.Tint, FLinearColor(FColor(150, 220, 255)), Block);
			}
			Style.Alpha = FMath::Min(1.f, Power * .75f + Block * .45f);
			const int32 Arcs = bNear ? 18 : 8;
			const float Width = 1.7f + Active * 1.8f + Block * 2.4f;
			for (int32 I = 0; I < Arcs; ++I)
			{
				const float Angle = I * UE_TWO_PI / Arcs;
				Sheet.AddAxisQuad(Rim(Angle - .22f * UE_TWO_PI / Arcs), Rim(Angle + 1.22f * UE_TWO_PI / Arcs), Width, Stroke, Style);
			}
			const float R = 7.f + 5.f * Active + 8.f * Block;
			Sheet.AddBillboard(Rim(Time * 2.7f), R, R, Time, Point, Style);
			if (bRare || Block > 0.f || (bShieldMove && Active > .1f))
			{
				const FVector Face = World.TransformPosition(Centre + FVector(1., 0., 0.));
				Style.Alpha *= FMath::Max(Active, Pulse);
				Sheet.AddBillboard(Face, R, R, .18f * Pulse, Block > 0.f ? Glint : Rune, Style);
			}
			continue;
		}

		const float Size = (bHighest ? 16.f : bBright ? 13.f : 10.f) + Hit * 11.f + Unit->GetExtraDrawShare() * 7.f;
		const FVector Edge = FMath::Lerp(Grip, Tip, .19);
		Sheet.AddAxisQuad(Edge, Tip, 3.4f + Power * 3.f, Stroke, Style);
		Sheet.AddBillboard(Tip, Size, Size, 0.f, Point, Style);
		if (bNear && bRare)
		{
			FBSFxStyle Stamp = Style;
			Stamp.Tint = Light.Tint;
			Stamp.Alpha = (.24f + .5f * Pulse) * (bHighest ? 1.f : .74f);
			const float R = bHighest ? 10.f : 7.f;
			Sheet.AddBillboard(FMath::Lerp(Edge, Tip, .62), R, R, Time * .44f, Rune, Stamp);
			if (bBright)
			{
				Sheet.AddBillboard(FMath::Lerp(Edge, Tip, .32), R * .65f, R * .65f, -Time * .44f, Rune, Stamp);
			}
		}

		// Short history in world space. Never join different pieces, a teleport, or two visits of the camera.
		const double Since = Now - Light.SampleTime;
		const double Distance = FVector::Distance(Tip, Light.LastTip);
		if (Since < 0. || Since > .13 || Distance > 180.)
		{
			Light.Trace.Reset();
		}
		const float Life = bHighest ? .195f : bBright ? .16f : .118f;
		while (!Light.Trace.IsEmpty() && (Now - Light.Trace[0].At > Life || Light.Trace.Num() >= 18))
		{
			Light.Trace.RemoveAt(0, 1, EAllowShrinking::No);
		}
		// Sample at most 80 times a second. Render the tail until it fades, even once the hand stops.
		if (Since >= .0125 || Since < 0.)
		{
			if (Since > 0. && Since < .13 && Distance > 175. * Since && Distance < 180.)
			{
				if (!Light.Trace.IsEmpty() && Light.Trace.Last().At < Light.SampleTime)
				{
					Light.Trace.Reset();
				}
				if (Light.Trace.IsEmpty())
				{
					Light.Trace.Add({Light.LastTip, Light.SampleTime});
				}
				Light.Trace.Add({Tip, Now});
			}
			Light.SampleTime = Now;
			Light.LastTip = Tip;
		}
		for (int32 I = 1; I < Light.Trace.Num(); ++I)
		{
			const FVector A = Light.Trace[I - 1].Point;
			const FVector B = Light.Trace[I].Point;
			const FVector Extend = (B - A) * .28;
			const float Left = 1.f - static_cast<float>(Now - Light.Trace[I].At) / Life;
			Style.Alpha = Left * Power * .95f;
			Style.Core = .28f * Left;
			Sheet.AddAxisQuad(A - Extend, B + Extend, (bBright ? 7.5f : 5.f) * Left, Stroke, Style);
		}
	}
}
