// A test's measure of what the player sees of the demon's fight on this machine (demon-001-fix-1, the corrections of
// 7 Dec 2026): how long he kneels once the arena is seen, whether he stands until he is ready, when the stomp's ring of
// fire shows against his right foot's contact, whether the thrown sword lies still, and how far his feet slide over
// the floor. BSDemonMeasure turns it on; BSDemonExpect reads it (Tools/Tests/demon_fix.txt).

#include "BSDemonSubsystem.h"
#include "BSDemonSettings.h"
#include "BSActionAnimator.h"
#include "BSCombatBrain.h"
#include "BSCombatComponent.h"
#include "BSCombatSettings.h"
#include "BSEffectsSubsystem.h"
#include "BSHeroPawn.h"
#include "BSLoadingSubsystem.h"
#include "BrokenSky.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequenceBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "EngineUtils.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "ReferenceSkeleton.h"

namespace
{
	const FName MeasureHead(TEXT("Head"));
	const FName MeasureRightToe(TEXT("RightToeBase"));
	const FName MeasureLeftToe(TEXT("LeftToeBase"));
	const FName MeasureRightFoot(TEXT("RightFoot"));
	const FName MeasureGuard(TEXT("SwordGuard"));
	const FName MeasureTip(TEXT("SwordTip"));
	const FName MeasureSword(TEXT("Weapon_R"));
	const FName MeasureStomp(TEXT("ab_demon_stomp"));

	/** bs.Demon.MeasureTrace 1: while the measure runs, a line a frame of his feet in a walk and of the thrown sword
	 *  (Saved/Logs; for whoever must find where a slide or a shake comes from). */
	TAutoConsoleVariable<int32> CVarMeasureTrace(TEXT("bs.Demon.MeasureTrace"), 0, TEXT("1: the demon's measure writes a line a frame of his feet in a walk and of the thrown sword"));
	const TCHAR* MeasureAwakening = TEXT("Awakening");

	/** The clip that plays on his whole body now (a one-shot), its name and what is left of it; false: none plays. */
	bool MeasureClip(const UAnimInstance* Anim, FString& OutName, float& OutLeft, float& OutAt)
	{
		const UAnimMontage* Montage = Anim ? Anim->GetCurrentActiveMontage() : nullptr;
		const UAnimSequenceBase* Clip = Montage ? Montage->GetFirstAnimReference() : nullptr;
		if (!Clip)
		{
			return false;
		}
		OutName = Clip->GetName();
		OutAt = Anim->Montage_GetPosition(Montage);
		OutLeft = FMath::Max(Montage->GetPlayLength() - OutAt, 0.f);
		return true;
	}
}

void UBSDemonSubsystem::SetMeasuring(bool bOn)
{
	bMeasuring = bOn;
	Measure = FMeasure();
	Work = FMeasureWork();
	Work.LastPhase = Phase;
	Work.CracksSeen = Cracks.Num();
	Work.BlowsSeen = Blows.Num();
	Work.bLoadingWasUp = UBSLoadingSubsystem::IsShowing(this);
	UE_LOG(LogBrokenSky, Display, TEXT("Demon: the measure is %s"), bOn ? TEXT("on, from nothing") : TEXT("off"));
}

void UBSDemonSubsystem::TickMeasure(float DeltaTime)
{
	const UBSDemonSettings* Settings = UBSDemonSettings::Get();
	UWorld* World = GetWorld();
	ACharacter* Body = DemonBody.Get();
	USkeletalMeshComponent* Mesh = Body ? Body->GetMesh() : nullptr;
	if (!World || !Mesh)
	{
		Work.LastPhase = Phase;
		Work.bRootKnown = false;
		return;
	}
	const double Now = World->GetTimeSeconds();
	const UAnimInstance* Anim = Mesh->GetAnimInstance();
	const FVector Root = Body->GetActorLocation();
	// (His clips' own heights and lengths are his mesh's units: half as big again in the world since 8 Dec 2026.)
	const float Scale = FMath::Max(static_cast<float>(Mesh->GetComponentScale().Z), 0.01f);
	const float Stepped = Work.bRootKnown ? static_cast<float>(FVector::Dist2D(Root, Work.RootLast)) : 0.f;
	FString ClipName;
	float ClipLeft = 0.f;
	float ClipAt = -1.f;
	const bool bClip = MeasureClip(Anim, ClipName, ClipLeft, ClipAt);
	const bool bAwakening = bClip && ClipName.Contains(MeasureAwakening);

	// ---- The start on the arena.
	if (Phase != Work.LastPhase)
	{
		if (Phase == EBSDemonPhase::Rising)
		{
			Measure.RiseAt = Now;
			Work.HeldAt = Root;
			Work.bHeldKnown = true;
			Work.bAwakeningSeen = false;
			Measure.HeldMoveCm = 0.f;
			Measure.ClipLeftAtStep = -1.f;
			Measure.FirstStepAt = -1.0;
		}
		else if (Phase == EBSDemonPhase::Fighting)
		{
			Measure.FightAt = Now;
		}
		else if (Phase == EBSDemonPhase::Kneeling)
		{
			Measure.LiftAt = Measure.SeenAt = Measure.FirstMoveAt = -1.0;
			Work.bKneelKnown = false;
			Work.bHeldKnown = false;
		}
	}
	const bool bLoading = UBSLoadingSubsystem::IsShowing(this);
	if (Phase == EBSDemonPhase::Kneeling || Phase == EBSDemonPhase::Rising)
	{
		if (Measure.LiftAt < 0.0 && !UBSLoadingSubsystem::IsCovering(this))
		{
			Measure.LiftAt = Now;
		}
		// (Seen: the screen gone, and his body on this machine in the Awakening's pose with the fight's effects loaded,
		// for the second frame running. A joined client gets his body a moment after its own hero's arrival; before that
		// there is no kneel to see, and the first pose of a body just come counted as his first move: 0.400 s, the
		// longest frame the world's time counts.)
		Work.PosedFrames = (!bLoading && bAwakening && bFightLookTried) ? Work.PosedFrames + 1 : 0;
		if (Measure.SeenAt < 0.0 && Work.PosedFrames >= 2)
		{
			Measure.SeenAt = Now;
			Work.KneelHead = Mesh->GetSocketLocation(MeasureHead);
			Work.bKneelKnown = true;
		}
		if (Work.bKneelKnown && Measure.FirstMoveAt < 0.0 && FVector::Dist(Mesh->GetSocketLocation(MeasureHead), Work.KneelHead) > 6.0 * Scale)
		{
			Measure.FirstMoveAt = Now;
		}
	}
	Work.bLoadingWasUp = bLoading;

	// ---- Held until he is ready: from his rise to the end of his Awakening clip his body stays where he knelt.
	if (Work.bHeldKnown && (Phase == EBSDemonPhase::Rising || Phase == EBSDemonPhase::Fighting))
	{
		const float Away = static_cast<float>(FVector::Dist2D(Root, Work.HeldAt));
		Work.bAwakeningSeen |= bAwakening;
		if (bAwakening || Phase == EBSDemonPhase::Rising)
		{
			Measure.HeldMoveCm = FMath::Max(Measure.HeldMoveCm, Away);
		}
		if (Measure.FirstStepAt < 0.0 && Away > 2.f)
		{
			Measure.FirstStepAt = Now;
			Measure.ClipLeftAtStep = bAwakening ? ClipLeft : -1.f;
		}
	}

	// ---- The stomp.
	const IBSCombatBrain* Brain = Cast<IBSCombatBrain>(Body);
	const FName Ability = Brain && Phase == EBSDemonPhase::Fighting ? Brain->GetAbilityId() : FName();
	const EBSRushPhase AbilityPhase = Brain ? Brain->GetAbilityPhase() : EBSRushPhase::None;
	const float ToeUp = static_cast<float>(Mesh->GetSocketLocation(MeasureRightToe).Z - Mesh->GetComponentLocation().Z);
	if (Ability == MeasureStomp && !Work.bInStomp)
	{
		Work.bInStomp = true;
		Work.ToeRest = ToeUp;
		Work.ToeTop = ToeUp;
		Work.Toe.Reset();
		Work.ToeAtRingUp = -1.f;
		Work.CracksSeen = Cracks.Num();
		Work.BlowsSeen = Blows.Num();
		Work.RingsBefore = StompRingsMade;
		Work.CracksBefore = StompCracksMade;
		Work.ShakesBefore = StompShakesMade;
		Measure.StompRings = Measure.StompCracks = Measure.StompShakes = Measure.StompHits = 0;
		Measure.TellAt = Now;
		Measure.TellFrameSeconds = DeltaTime;
		Measure.ContactFrameSeconds = 0.f;
		Measure.ContactAt = Measure.RingAt = Measure.BlowAt = Measure.CrackAt = Measure.FreeAt = -1.0;
		Measure.ContactFrame = Measure.RingFrame = Measure.BlowFrame = Measure.CrackFrame = 0;
		Measure.RingOffCm = Measure.ToeAtRingCm = -1.f;
		// (A ring that is still fading from his last stomp is not this one's.)
		if (const UBSEffectsSubsystem* Effects = UBSEffectsSubsystem::Get(this))
		{
			FVector Place;
			for (const EBSFxMoment Moment : {EBSFxMoment::Swing, EBSFxMoment::Release})
			{
				int32 Serial = 0;
				if (Effects->FindShown(MeasureStomp, Moment, Brain->GetCombat(), Place, Serial))
				{
					Work.RingSerial = FMath::Max(Work.RingSerial, Serial);
				}
			}
		}
	}
	if (Work.bInStomp)
	{
		Work.ToeTop = FMath::Max(Work.ToeTop, ToeUp);
		FMeasureWork::FToe Sample;
		Sample.At = Now;
		Sample.Frame = GFrameCounter;
		Sample.Up = ToeUp;
		Sample.Clip = bClip && ClipName.Contains(TEXT("Stomp")) ? ClipAt : -1.f;
		Sample.Delta = DeltaTime;
		Work.Toe.Add(Sample);
		if (Measure.RingAt < 0.0)
		{
			if (const UBSEffectsSubsystem* Effects = UBSEffectsSubsystem::Get(this))
			{
				for (const EBSFxMoment Moment : {EBSFxMoment::Swing, EBSFxMoment::Release})
				{
					FVector Place;
					int32 Serial = 0;
					if (Effects->FindShown(MeasureStomp, Moment, Brain ? Brain->GetCombat() : nullptr, Place, Serial) && Serial > Work.RingSerial)
					{
						Work.RingSerial = Serial;
						Measure.RingAt = Now;
						Measure.RingFrame = GFrameCounter;
						Work.ToeAtRingUp = ToeUp;
						Measure.RingOffCm = static_cast<float>(FVector::Dist2D(Place, Mesh->GetSocketLocation(MeasureRightFoot)));
						break;
					}
				}
			}
		}
		if (Measure.CrackAt < 0.0 && Cracks.Num() > Work.CracksSeen)
		{
			Measure.CrackAt = Now;
			Measure.CrackFrame = GFrameCounter;
		}
		for (int32 Index = Work.BlowsSeen; Index < Blows.Num() && Measure.BlowAt < 0.0; ++Index)
		{
			if (Blows[Index].Skill == MeasureStomp)
			{
				Measure.BlowAt = Blows[Index].At;
				Measure.BlowFrame = Blows[Index].Frame;
			}
		}
		if (Ability != MeasureStomp || AbilityPhase == EBSRushPhase::None)
		{
			Work.bInStomp = false;
			Measure.FreeAt = Now;
			++Measure.Stomps;
			// What this stomp made on this machine, counted: one ring, one set of cracks, one shake, one blow a hero in it.
			Measure.StompRings = StompRingsMade - Work.RingsBefore;
			Measure.StompCracks = StompCracksMade - Work.CracksBefore;
			Measure.StompShakes = StompShakesMade - Work.ShakesBefore;
			for (int32 Index = Work.BlowsSeen; Index < Blows.Num(); ++Index)
			{
				Measure.StompHits += Blows[Index].Skill == MeasureStomp ? 1 : 0;
			}
			// The contact: his foot was up (30 cm and more), and this is the first frame after its highest on which his toe
			// is within 1 cm of the floor it then stands on (the lowest it comes to; his foot lands a step from where it
			// stood, and the stomp's clip sets it a little differently from his stance).
			int32 Top = 0;
			for (int32 Index = 1; Index < Work.Toe.Num(); ++Index)
			{
				Top = Work.Toe[Index].Up > Work.Toe[Top].Up ? Index : Top;
			}
			float Landed = Work.Toe.IsValidIndex(Top) ? Work.Toe[Top].Up : 0.f;
			for (int32 Index = Top; Index < Work.Toe.Num(); ++Index)
			{
				Landed = FMath::Min(Landed, Work.Toe[Index].Up);
			}
			if (Work.Toe.IsValidIndex(Top) && Work.Toe[Top].Up > Landed + 30.f * Scale)
			{
				// Where this machine plays his Stomp clip, the contact is the first frame the clip comes to its own contact
				// (the clip: 2.767 s, his toe 0.5 cm over the height it stands at): the first frame it is there, or would
				// be there going on as it went the frame before (the blow holds both bodies for a moment, hit_stop_ms, from
				// the very frame it lands in, so the clip itself is a few milliseconds short of its contact in that frame).
				// His toe's own track cannot say it as well: later in the clip it dips lower than where it landed.
				int32 Contact = INDEX_NONE;
				for (int32 Index = FMath::Max(Top, 2); Index < Work.Toe.Num() && Contact == INDEX_NONE; ++Index)
				{
					const FMeasureWork::FToe& Before = Work.Toe[Index - 2];
					const FMeasureWork::FToe& Last = Work.Toe[Index - 1];
					const FMeasureWork::FToe& This = Work.Toe[Index];
					const bool bGoing = Before.Clip >= 0.f && Last.Clip > Before.Clip && Last.At > Before.At;
					const double Rate = bGoing ? (Last.Clip - Before.Clip) / (Last.At - Before.At) : 0.0;
					const double Unheld = FMath::Max<double>(This.Clip, Last.Clip + Rate * (This.At - Last.At));
					Contact = This.Clip >= 0.f && Unheld >= Settings->StompContactAtSeconds ? Index : INDEX_NONE;
				}
				for (int32 Index = Top; Index < Work.Toe.Num() && Contact == INDEX_NONE; ++Index)
				{
					Contact = Work.Toe[Index].Up <= Landed + 1.f ? Index : INDEX_NONE;   // (no clip here: by his toe)
				}
				if (Contact != INDEX_NONE)
				{
					Measure.ContactAt = Work.Toe[Contact].At;
					Measure.ContactFrame = Work.Toe[Contact].Frame;
					Measure.ContactFrameSeconds = Work.Toe[Contact].Delta;
				}
				Measure.ToeAtRingCm = Work.ToeAtRingUp >= 0.f ? Work.ToeAtRingUp - Settings->ToeRestCm * Scale : -1.f;
			}
			UE_LOG(LogBrokenSky, Display, TEXT("Demon: measured a stomp: %s"), *DescribeMeasure());
			if (CVarMeasureTrace.GetValueOnGameThread() != 0)
			{
				// (His toe from 0.25 s before the blow to 0.35 s after it, with his Stomp clip's own time.)
				const double Blow = Measure.BlowAt >= 0.0 ? Measure.BlowAt : Measure.RingAt;
				for (const FMeasureWork::FToe& Each : Work.Toe)
				{
					if (Blow >= 0.0 && Each.At >= Blow - 0.25 && Each.At <= Blow + 0.35)
					{
						UE_LOG(LogBrokenSky, Log, TEXT("Demon: trace stomp t=%.3f frame=%llu clip=%.3f toe=%.2f%s%s"), Each.At - Measure.TellAt, Each.Frame, Each.Clip, Each.Up,
							Each.Frame == Measure.BlowFrame ? TEXT(" BLOW") : TEXT(""), Each.Frame == Measure.RingFrame ? TEXT(" RING") : TEXT(""));
					}
				}
			}
		}
	}

	// ---- The thrown sword, from the moment it lies until it has faded.
	const bool bDead = Phase == EBSDemonPhase::Dying || Phase == EBSDemonPhase::Gone;
	const float DeathSeconds = Phase == EBSDemonPhase::Gone ? Settings->PortalAtSeconds + GetPhaseSeconds() : GetPhaseSeconds();
	if (!bDead)
	{
		if (Measure.bSwordLies && !Measure.bSwordDone)
		{
			Measure.bSwordDone = true;
		}
		if (Phase == EBSDemonPhase::Kneeling)
		{
			Measure.bSwordLies = Measure.bSwordDone = false;
		}
	}
	else if (!Measure.bSwordDone && DeathSeconds >= Settings->SwordLiesAtSeconds)
	{
		// The sword a player sees is skinned to its bone, Weapon_R; the two marks on its blade (the guard, the point) are
		// bones of their own on it, which the blade's fire is laid along. Both are measured: the blade as it is drawn (the
		// marks' places of the skeleton's reference pose, carried by the bone) and the marks themselves. They are the
		// same while the marks stand on the bone as the skeleton has them; in a clip whose import turned the bone under
		// its marks (Tools/Demon/ue_sword_keys.py) the marks lay nearly still while the drawn blade shook.
		const FVector Guard = Mesh->GetSocketLocation(MeasureGuard);
		const FVector Tip = Mesh->GetSocketLocation(MeasureTip);
		const FTransform Bone = Mesh->GetSocketTransform(MeasureSword, RTS_World);
		FVector Drawn[2] = {Guard, Tip};
		if (const USkeletalMesh* Asset = Mesh->GetSkeletalMeshAsset())
		{
			const FReferenceSkeleton& Skeleton = Asset->GetRefSkeleton();
			const int32 Sword = Skeleton.FindBoneIndex(MeasureSword);
			const FName Marks[2] = {MeasureGuard, MeasureTip};
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const int32 Mark = Skeleton.FindBoneIndex(Marks[Index]);
				if (Mark != INDEX_NONE && Sword != INDEX_NONE && Skeleton.GetParentIndex(Mark) == Sword)
				{
					Drawn[Index] = (Skeleton.GetRefBonePose()[Mark] * Bone).GetLocation();
				}
			}
		}
		const FVector InBody = Mesh->GetSocketTransform(MeasureGuard, RTS_Component).GetLocation();
		const FTransform Frame = Mesh->GetComponentTransform();
		if (!Measure.bSwordLies)
		{
			Measure.bSwordLies = true;
			Measure.SwordMoveCm = Measure.SwordStepCm = Measure.SwordPathCm = Measure.SwordInBodyCm = Measure.BodyFrameCm = 0.f;
			Measure.SwordDrawnCm = Measure.SwordMarksCm = 0.f;
			Work.GuardAt = Work.GuardLast = Guard;
			Work.TipAt = Work.TipLast = Tip;
			Work.DrawnGuardAt = Work.DrawnGuardLast = Drawn[0];
			Work.DrawnTipAt = Work.DrawnTipLast = Drawn[1];
			Work.GuardInBody = InBody;
			Work.BodyFrame = Frame;
		}
		const float Step = static_cast<float>(FMath::Max(
			FMath::Max(FVector::Dist(Guard, Work.GuardLast), FVector::Dist(Tip, Work.TipLast)),
			FMath::Max(FVector::Dist(Drawn[0], Work.DrawnGuardLast), FVector::Dist(Drawn[1], Work.DrawnTipLast))));
		Measure.SwordStepCm = FMath::Max(Measure.SwordStepCm, Step);
		Measure.SwordPathCm += Step;
		Measure.SwordMarksCm = FMath::Max3(Measure.SwordMarksCm, static_cast<float>(FVector::Dist(Guard, Work.GuardAt)), static_cast<float>(FVector::Dist(Tip, Work.TipAt)));
		Measure.SwordDrawnCm = FMath::Max3(Measure.SwordDrawnCm, static_cast<float>(FVector::Dist(Drawn[0], Work.DrawnGuardAt)), static_cast<float>(FVector::Dist(Drawn[1], Work.DrawnTipAt)));
		Measure.SwordMoveCm = FMath::Max(Measure.SwordMarksCm, Measure.SwordDrawnCm);
		Measure.SwordInBodyCm = FMath::Max(Measure.SwordInBodyCm, static_cast<float>(FVector::Dist(InBody, Work.GuardInBody)));
		// (His body's frame: how far a point 3 m to its side, where the sword lies, is carried by it.)
		const FVector Arm(0.0, 300.0 * Scale, 0.0);
		Measure.BodyFrameCm = FMath::Max(Measure.BodyFrameCm, static_cast<float>(FVector::Dist(Frame.TransformPosition(Arm), Work.BodyFrame.TransformPosition(Arm))));
		if (CVarMeasureTrace.GetValueOnGameThread() != 0)
		{
			UE_LOG(LogBrokenSky, Log, TEXT("Demon: trace sword t=%.3f drawn guard=%.2f,%.2f,%.2f tip=%.2f,%.2f,%.2f marks guard=%.2f,%.2f,%.2f tip=%.2f,%.2f,%.2f step=%.2f"), DeathSeconds,
				Drawn[0].X, Drawn[0].Y, Drawn[0].Z, Drawn[1].X, Drawn[1].Y, Drawn[1].Z, Guard.X, Guard.Y, Guard.Z, Tip.X, Tip.Y, Tip.Z, Step);
		}
		Work.DrawnGuardLast = Drawn[0];
		Work.DrawnTipLast = Drawn[1];
		Work.GuardLast = Guard;
		Work.TipLast = Tip;
		if (SwordDissolve >= 1.f)
		{
			Measure.bSwordDone = true;
			UE_LOG(LogBrokenSky, Display, TEXT("Demon: measured the sword: %s"), *DescribeMeasure());
		}
	}

	// ---- His feet in the fight.
	if (Phase == EBSDemonPhase::Fighting || Phase == EBSDemonPhase::Rising)
	{
		// (His walk's own start and stop are clips too, and carry him: they are not counted.)
		if (bClip && !ClipName.Contains(TEXT("Walk")))
		{
			Measure.InClipCm += Stepped;
		}
		const float Speed = DeltaTime > UE_KINDA_SMALL_NUMBER ? Stepped / DeltaTime : 0.f;
		const FVector Toes[2] = {Mesh->GetSocketLocation(MeasureLeftToe), Mesh->GetSocketLocation(MeasureRightToe)};
		const IBSActionAnimator* Legs = Cast<IBSActionAnimator>(Mesh->GetAnimInstance());
		// Where his look puts his body under his capsule: his kind's look row, as ABSCreature::ApplyLook places it (a
		// place read off the body itself would take a body drawn wrong all the time for right: demon-001-fix-1's judge).
		if (!Work.bMeshRestKnown && !Work.bMeshRestMissing)
		{
			for (const FBSCreatureLook& Row : UBSCombatSettings::Get()->CreatureLooks)
			{
				if (Row.Id == GetData().Creature)
				{
					Work.bMeshRestKnown = true;
					Work.MeshRestZ = Row.MeshLocation.Z - Row.CapsuleHalfHeight;
					Work.MeshRestYaw = static_cast<float>(Row.MeshRotation.Yaw);
					break;
				}
			}
			if (!Work.bMeshRestKnown)
			{
				// (Once: with no row the drawn body cannot be measured, and the check of it fails.)
				Work.bMeshRestMissing = true;
				Measure.DrawnOffCm = Measure.DrawnOffDeg = 9999.f;
				UE_LOG(LogBrokenSky, Display, TEXT("Demon: his kind has no look row: where his body is drawn cannot be measured"));
			}
		}
		if (!Work.bWalking && Speed > 5.f && Phase == EBSDemonPhase::Fighting)
		{
			Work.bWalking = true;
			Work.WalkCm = Work.SlideCm = Work.OffCm = Work.OffDeg = Work.HeldOffCm = 0.f;
			Work.PlantedFrames = 0;
			Work.LetGoAtStart = Legs ? Legs->GetFeetLetGoCount() : 0;
			Work.StillFor = 0.f;
			Work.StillFrames = 0;
			Work.bToeDown[0] = Work.bToeDown[1] = false;
		}
		if (Work.bWalking)
		{
			Work.WalkCm += Stepped;
			Work.HeldOffCm = FMath::Max(Work.HeldOffCm, Legs ? Legs->GetFeetHeldOffCm() : 0.f);
			if (Work.bMeshRestKnown)
			{
				Work.OffCm = FMath::Max(Work.OffCm, FMath::Abs(static_cast<float>(Mesh->GetRelativeLocation().Z) - Work.MeshRestZ));
				Work.OffDeg = FMath::Max(Work.OffDeg, FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<float>(Mesh->GetRelativeRotation().Yaw), Work.MeshRestYaw)));
			}
			for (int32 Foot = 0; Foot < 2; ++Foot)
			{
				const bool bDown = Toes[Foot].Z - Mesh->GetComponentLocation().Z <= (Settings->ToeRestCm + 1.5f) * Scale;
				if (bDown && Work.bToeDown[Foot])
				{
					Work.SlideCm += static_cast<float>(FVector::Dist2D(Toes[Foot], Work.ToeLast[Foot]));
					++Work.PlantedFrames;
				}
				Work.bToeDown[Foot] = bDown;
				Work.ToeLast[Foot] = Toes[Foot];
			}
			if (CVarMeasureTrace.GetValueOnGameThread() != 0)
			{
				const float Yaw = static_cast<float>(Body->GetActorRotation().Yaw);
				UE_LOG(LogBrokenSky, Log, TEXT("Demon: trace walk t=%.3f root=%.1f,%.1f yaw=%.1f L=%.1f,%.1f,%.1f R=%.1f,%.1f,%.1f clip=%s slide=%.1f held=%.1f letgo=%d"), Now, Root.X, Root.Y, Yaw,
					Toes[0].X, Toes[0].Y, Toes[0].Z - Mesh->GetComponentLocation().Z, Toes[1].X, Toes[1].Y, Toes[1].Z - Mesh->GetComponentLocation().Z, bClip ? *ClipName : TEXT("-"), Work.SlideCm,
					Legs ? Legs->GetFeetHeldOffCm() : 0.f, Legs ? Legs->GetFeetLetGoCount() : 0);
			}
			// (Still for 0.3 s and for three frames at least: the legs' numbers are read one pose late, and one long frame
			// can pass 0.3 s.)
			Work.StillFor = Speed < 1.f ? Work.StillFor + DeltaTime : 0.f;
			Work.StillFrames = Speed < 1.f ? Work.StillFrames + 1 : 0;
			if ((Work.StillFor > 0.3f && Work.StillFrames >= 3) || Phase != EBSDemonPhase::Fighting)
			{
				Work.bWalking = false;
				// (A shuffle of a few centimetres, a turn on the spot, is no walk.)
				if (Work.WalkCm > 30.f)
				{
					// (A walk of a stride or more on which no foot ever stood on the floor is not a walk without sliding:
					// its feet were never read, and it counts as slid all the way.)
					if (Work.PlantedFrames == 0 && Work.WalkCm >= 150.f)
					{
						UE_LOG(LogBrokenSky, Display, TEXT("Demon: a walk of %.0f cm with no foot down on the floor in any frame: counted as slid all the way"), Work.WalkCm);
						Work.SlideCm = Work.WalkCm;
					}
					++Measure.Walks;
					Measure.WalkCm = Work.WalkCm;
					Measure.SlideCm = Work.SlideCm;
					Measure.WorstSlideCm = FMath::Max(Measure.WorstSlideCm, Work.SlideCm);
					Measure.DrawnOffCm = FMath::Max(Measure.DrawnOffCm, Work.OffCm);
					Measure.DrawnOffDeg = FMath::Max(Measure.DrawnOffDeg, Work.OffDeg);
					const int32 LetGo = (Legs ? Legs->GetFeetLetGoCount() : 0) - Work.LetGoAtStart;
					Measure.FeetHeldOffCm = FMath::Max(Measure.FeetHeldOffCm, Work.HeldOffCm);
					Measure.FeetLetGo += FMath::Max(LetGo, 0);
					UE_LOG(LogBrokenSky, Display, TEXT("Demon: measured a walk of %.0f cm: his feet slid %.1f cm over the floor while they stood on it (a standing foot held %.1f cm at most from its clip's place, let go %d times); his body was drawn %.1f cm at most off its height under his capsule and %.1f degrees off its turn"),
						Work.WalkCm, Work.SlideCm, Work.HeldOffCm, LetGo, Work.OffCm, Work.OffDeg);
				}
			}
		}
	}
	else
	{
		Work.bWalking = false;
	}
	Work.RootLast = Root;
	Work.bRootKnown = true;
	Work.LastPhase = Phase;
}

FString UBSDemonSubsystem::DescribeMeasure() const
{
	const FMeasure& M = Measure;
	auto Ms = [](double From, double To) { return From >= 0.0 && To >= 0.0 ? FString::Printf(TEXT("%+.0f ms"), (To - From) * 1000.0) : FString(TEXT("not seen")); };
	auto Seconds = [](double From, double To) { return From >= 0.0 && To >= 0.0 ? FString::Printf(TEXT("%.2f s"), To - From) : FString(TEXT("not seen")); };
	return FString::Printf(TEXT("kneel: %s from the screen gone to his first move (%s from its lift), rise to fight %s | held: his body went %.1f cm before his Awakening clip ended, his first step %s after the fight began with %.2f s of the clip left")
		TEXT(" | stomp %d: contact %s after the wind-up began, the ring %s from the contact (frame %+lld; his toe %.1f cm up; %.0f cm from his foot), the blow %s (frame %+lld), the cracks %s (frame %+lld), free %s after the wind-up began; it made %d rings, %d sets of cracks, %d shakes and dealt %d blows")
		TEXT(" | sword: %s, moved %.2f cm at most from where it lay (the blade as drawn %.2f cm, its marks %.2f cm), %.2f cm in one frame at most, %.1f cm in all; inside his body's frame %.2f cm, his body's frame %.2f cm")
		TEXT(" | walks %d: the last %.0f cm with %.1f cm of slide, the worst slide %.1f cm (a standing foot held %.1f cm at most from its clip's place, let go %d times), his body drawn %.1f cm at most off its height under his capsule and %.1f degrees off its turn; %.1f cm gone while a clip played on him"),
		*Seconds(M.SeenAt, M.FirstMoveAt), *Seconds(M.LiftAt, M.FirstMoveAt), *Seconds(M.RiseAt, M.FightAt), M.HeldMoveCm, *Seconds(M.FightAt, M.FirstStepAt), M.ClipLeftAtStep,
		M.Stomps, *Seconds(M.TellAt, M.ContactAt), *Ms(M.ContactAt, M.RingAt), static_cast<int64>(M.RingFrame) - static_cast<int64>(M.ContactFrame), M.ToeAtRingCm, M.RingOffCm,
		*Ms(M.ContactAt, M.BlowAt), static_cast<int64>(M.BlowFrame) - static_cast<int64>(M.ContactFrame), *Ms(M.ContactAt, M.CrackAt), static_cast<int64>(M.CrackFrame) - static_cast<int64>(M.ContactFrame),
		*Seconds(M.TellAt, M.FreeAt), M.StompRings, M.StompCracks, M.StompShakes, M.StompHits,
		M.bSwordDone ? TEXT("lay until it faded") : M.bSwordLies ? TEXT("lies") : TEXT("not thrown"), M.SwordMoveCm, M.SwordDrawnCm, M.SwordMarksCm, M.SwordStepCm, M.SwordPathCm, M.SwordInBodyCm, M.BodyFrameCm,
		M.Walks, M.WalkCm, M.SlideCm, M.WorstSlideCm, M.FeetHeldOffCm, M.FeetLetGo, M.DrawnOffCm, M.DrawnOffDeg, M.InClipCm);
}

// ---------------------------------------------------------------------------------------------- the wall's watch

void UBSDemonSubsystem::SetWallWatch(bool bOn)
{
	WallWatch = FWallWatch();
	WallWatch.bOn = bOn;
	WallWatch.NetAtStart = WallNetCount;
}

FString UBSDemonSubsystem::DescribeWallWatch(const FWallWatch& Was, int32 NetNow)
{
	const float Face = GetWallInnerCm();
	return FString::Printf(
		TEXT("%d frames: the hero's edge at most %.1f cm from the middle (the wall's face %.0f, %.1f cm short of it), his middle %.1f; his feet %.1f to %.1f cm over the floor; ")
		TEXT("%d frames pressed on the wall, the largest step back between them %.2f cm; %d frames outside the arena; the camera %.0f to %.0f cm from him; ")
		TEXT("other heroes' edges at most %.1f cm, the demon's %.1f cm; the net caught %d; the camera no nearer the demon's body than %.0f cm, inside him in %d of %d frames"),
		Was.Frames, Was.EdgeCm, Face, Face - Was.EdgeCm, Was.MiddleCm, Was.LowestCm, Was.HighestCm,
		Was.PressFrames, Was.BackStepCm, Was.OutFrames, Was.CameraNearCm, Was.CameraFarCm, Was.OthersEdgeCm, Was.DemonEdgeCm, NetNow - Was.NetAtStart,
		Was.CameraDemonCm, Was.CameraInDemonFrames, Was.CameraDemonFrames);
}

void UBSDemonSubsystem::TickWallWatch()
{
	const UWorld* World = GetWorld();
	const FBSDemonData& D = GetData();
	if (!World || !D.IsValid())
	{
		return;
	}
	const UBSDemonSettings* Settings = UBSDemonSettings::Get();
	const APlayerController* Own = World->GetFirstPlayerController();
	const ACharacter* OwnBody = (Own && Own->IsLocalController()) ? IBSHeroPawn::CharacterOf(Own->GetPawn()) : nullptr;
	FWallWatch& W = WallWatch;
	++W.Frames;
	for (TActorIterator<ACharacter> It(World); It; ++It)
	{
		const ACharacter* Body = *It;
		const UCapsuleComponent* Capsule = Body ? Body->GetCapsuleComponent() : nullptr;
		if (!Capsule)
		{
			continue;
		}
		const FVector At = Body->GetActorLocation();
		const float Middle = static_cast<float>(FVector::Dist2D(At, D.Arena));
		const float Edge = Middle + Capsule->GetScaledCapsuleRadius();
		if (Body == DemonBody.Get())
		{
			W.DemonEdgeCm = FMath::Max(W.DemonEdgeCm, Edge);
			continue;
		}
		if (!IBSHeroPawn::CharacterOf(Body) || Middle > Settings->WallNetCm)
		{
			continue;
		}
		if (Body != OwnBody)
		{
			W.OthersEdgeCm = FMath::Max(W.OthersEdgeCm, Edge);
			continue;
		}
		const float Feet = static_cast<float>(At.Z - Capsule->GetScaledCapsuleHalfHeight() - D.Arena.Z);
		const bool bFirst = W.LastMiddleCm < 0.f;
		W.EdgeCm = FMath::Max(W.EdgeCm, Edge);
		W.MiddleCm = FMath::Max(W.MiddleCm, Middle);
		W.LowestCm = bFirst ? Feet : FMath::Min(W.LowestCm, Feet);
		W.HighestCm = bFirst ? Feet : FMath::Max(W.HighestCm, Feet);
		W.OutFrames += IsInArena(At - FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight())) ? 0 : 1;
		const bool bPressed = Edge >= Settings->WallInnerCm - 5.f;
		if (bPressed)
		{
			++W.PressFrames;
		}
		if (W.bLastPressed)
		{
			W.BackStepCm = FMath::Max(W.BackStepCm, W.LastMiddleCm - Middle);
		}
		if (Own->PlayerCameraManager)
		{
			const float Camera = static_cast<float>(FVector::Dist(Own->PlayerCameraManager->GetCameraLocation(), At));
			W.CameraNearCm = bFirst ? Camera : FMath::Min(W.CameraNearCm, Camera);
			W.CameraFarCm = bFirst ? Camera : FMath::Max(W.CameraFarCm, Camera);
		}
		W.LastMiddleCm = Middle;
		W.bLastPressed = bPressed;
	}
	// The camera against the demon's body: his footprint on the ground (as the fight measures him), from his feet to
	// his capsule's top. Bodies do not stop the camera in this game, so this says whether it came into him.
	const ACharacter* Him = DemonBody.Get();
	const UBSCombatComponent* HisCombat = Him ? Him->FindComponentByClass<UBSCombatComponent>() : nullptr;
	if (HisCombat && Him->GetCapsuleComponent() && OwnBody && Own->PlayerCameraManager)
	{
		const FVector Eye = Own->PlayerCameraManager->GetCameraLocation();
		const FBSFootprint Print = HisCombat->GetFootprint();
		const float Flat = static_cast<float>(FMath::PointDistToSegment(FVector(Eye.X, Eye.Y, 0.0), FVector(Print.Start.X, Print.Start.Y, 0.0), FVector(Print.End.X, Print.End.Y, 0.0))) - Print.Radius;
		const float Half = Him->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const float Over = static_cast<float>(FMath::Max(Eye.Z - (Him->GetActorLocation().Z + Half), (Him->GetActorLocation().Z - Half) - Eye.Z));
		const float Off = (Flat <= 0.f && Over <= 0.f) ? 0.f : FMath::Sqrt(FMath::Square(FMath::Max(Flat, 0.f)) + FMath::Square(FMath::Max(Over, 0.f)));
		W.CameraDemonCm = W.CameraDemonFrames == 0 ? Off : FMath::Min(W.CameraDemonCm, Off);
		++W.CameraDemonFrames;
		W.CameraInDemonFrames += Off <= 0.f ? 1 : 0;
	}
}
