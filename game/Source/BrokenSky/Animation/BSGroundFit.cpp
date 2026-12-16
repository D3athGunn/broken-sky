#include "BSGroundFit.h"
#include "BrokenSky.h"
#include "BonePose.h"
#include "BoneContainer.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

int32 FBSGroundLibrary::Mode = 1;
bool FBSGroundLibrary::bLog = false;
bool FBSGroundLibrary::bWatch = false;

bool FBSGroundLibrary::FloorAsItWas()
{
	static const bool bBefore = FParse::Param(FCommandLine::Get(), TEXT("BSAIBefore"));
	return bBefore;
}
TAtomic<int64> FBSGroundLibrary::TraceCount(0);
TAtomic<int64> FBSGroundLibrary::TraceCycles(0);
TAtomic<int64> FBSGroundLibrary::TraceBodies(0);
TAtomic<int64> FBSGroundLibrary::SolveCount(0);
TAtomic<int64> FBSGroundLibrary::SolveCycles(0);
TAtomic<int64> FBSGroundLibrary::FarCount(0);
TArray<TWeakObjectPtr<AActor>> FBSGroundLibrary::SimpleOnlyActors;
TArray<float> FBSGroundLibrary::OthersAsked;
uint64 FBSGroundLibrary::OthersFrame = 0;
float FBSGroundLibrary::OthersReachCm = 1.e9f;

bool FBSGroundLibrary::OthersTurn(float DistanceCm, bool bHasFeet, int32 Most)
{
	if (GFrameCounter != OthersFrame)
	{
		// a new frame: the reach is the distance of the last body the budget had room for a frame ago
		OthersReachCm = 1.e9f;
		if (Most > 0 && OthersAsked.Num() > Most)
		{
			OthersAsked.Sort();
			OthersReachCm = OthersAsked[Most - 1];
		}
		OthersAsked.Reset();
		OthersFrame = GFrameCounter;
	}
	const float Counted = bHasFeet ? DistanceCm * 0.9f : DistanceCm;
	OthersAsked.Add(Counted);
	return Most <= 0 || Counted <= OthersReachCm;
}

FBSGroundLibrary& FBSGroundLibrary::Get()
{
	static FBSGroundLibrary Library;
	if (!Library.bLoaded)
	{
		Library.Load();
	}
	return Library;
}

namespace
{
	bool BSGroundNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, float& Value)
	{
		double Read = 0.0;
		if (Object->TryGetNumberField(Field, Read))
		{
			Value = static_cast<float>(Read);
			return true;
		}
		return false;
	}

	/** A switch: true or false in the file, a number from a test's BSGroundSet (0 is false). */
	bool BSGroundSwitch(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool& Value)
	{
		double Read = 0.0;
		if (Object->TryGetBoolField(Field, Value))
		{
			return true;
		}
		if (Object->TryGetNumberField(Field, Read))
		{
			Value = Read != 0.0;
			return true;
		}
		return false;
	}

	/** The settings' fields that the object has; how many it had. */
	int32 BSGroundReadSettings(const TSharedPtr<FJsonObject>& Common, FBSGroundSettings& Settings)
	{
		int32 Read = 0;
		Read += BSGroundNumber(Common, TEXT("others_within_cm"), Settings.OthersWithinCm);
		Read += BSGroundNumber(Common, TEXT("others_far_within_cm"), Settings.OthersFarWithinCm);
		Read += BSGroundNumber(Common, TEXT("fade_seconds"), Settings.FadeSeconds);
		Read += BSGroundNumber(Common, TEXT("pitch_seconds"), Settings.PitchSeconds);
		Read += BSGroundNumber(Common, TEXT("roll_seconds"), Settings.RollSeconds);
		Read += BSGroundNumber(Common, TEXT("height_seconds"), Settings.HeightSeconds);
		Read += BSGroundNumber(Common, TEXT("foot_up_seconds"), Settings.FootUpSeconds);
		Read += BSGroundNumber(Common, TEXT("foot_down_seconds"), Settings.FootDownSeconds);
		Read += BSGroundNumber(Common, TEXT("drop_seconds"), Settings.DropSeconds);
		Read += BSGroundNumber(Common, TEXT("rise_seconds"), Settings.RiseSeconds);
		Read += BSGroundNumber(Common, TEXT("align_seconds"), Settings.AlignSeconds);
		Read += BSGroundNumber(Common, TEXT("foot_look_seconds"), Settings.FootLookSeconds);
		Read += BSGroundNumber(Common, TEXT("foot_look_max_cm"), Settings.FootLookMaxCm);
		Read += BSGroundNumber(Common, TEXT("lean_seconds"), Settings.LeanSeconds);
		Read += BSGroundNumber(Common, TEXT("land_hz"), Settings.LandHz);
		Read += BSGroundNumber(Common, TEXT("land_damping"), Settings.LandDamping);
		Read += BSGroundNumber(Common, TEXT("trace_up_cm"), Settings.TraceUpCm);
		Read += BSGroundNumber(Common, TEXT("trace_down_cm"), Settings.TraceDownCm);
		Read += BSGroundNumber(Common, TEXT("reset_speed_cm_s"), Settings.ResetSpeed);
		Read += BSGroundNumber(Common, TEXT("max_step_seconds"), Settings.MaxStepSeconds);
		Read += BSGroundNumber(Common, TEXT("rest_tolerance_cm"), Settings.RestToleranceCm);
		Read += BSGroundSwitch(Common, TEXT("feet_complex"), Settings.bFeetComplex);
		Read += BSGroundSwitch(Common, TEXT("place_feet"), Settings.bPlaceFeet);
		Read += BSGroundNumber(Common, TEXT("place_max_cm"), Settings.PlaceMaxCm);
		Read += BSGroundNumber(Common, TEXT("place_speed_cm_s"), Settings.PlaceSpeed);
		Read += BSGroundNumber(Common, TEXT("place_margin_cm"), Settings.PlaceMarginCm);
		Read += BSGroundNumber(Common, TEXT("place_seconds"), Settings.PlaceSeconds);
		Read += BSGroundNumber(Common, TEXT("place_go_seconds"), Settings.PlaceGoSeconds);
		Read += BSGroundSwitch(Common, TEXT("stride_to_tread"), Settings.bStrideToTread);
		Read += BSGroundNumber(Common, TEXT("stride_min_share"), Settings.StrideMinShare);
		Read += BSGroundNumber(Common, TEXT("stride_max_share"), Settings.StrideMaxShare);
		Read += BSGroundNumber(Common, TEXT("stride_seconds"), Settings.StrideSeconds);
		Read += BSGroundNumber(Common, TEXT("body_pitch_scale"), Settings.BodyPitchScale);
		Read += BSGroundNumber(Common, TEXT("rider_upright_scale"), Settings.RiderUprightScale);
		Read += BSGroundNumber(Common, TEXT("neck_level_scale"), Settings.NeckLevelScale);
		Read += BSGroundNumber(Common, TEXT("lean_scale"), Settings.LeanScale);
		Read += BSGroundNumber(Common, TEXT("land_scale"), Settings.LandScale);
		Read += BSGroundNumber(Common, TEXT("land_free_scale"), Settings.LandFreeScale);
		Read += BSGroundNumber(Common, TEXT("nose_scale"), Settings.NoseScale);
		Read += BSGroundNumber(Common, TEXT("comb7"), Settings.Comb7);
		Read += BSGroundNumber(Common, TEXT("nose_back_seconds"), Settings.NoseBackSeconds);
		Read += BSGroundNumber(Common, TEXT("nose_forth_seconds"), Settings.NoseForthSeconds);
		double Most = 0.0;
		if (Common->TryGetNumberField(TEXT("others_most"), Most))
		{
			Settings.OthersMost = FMath::Max(static_cast<int32>(Most), 0);
			++Read;
		}
		double Every = 0.0;
		if (Common->TryGetNumberField(TEXT("others_every_frames"), Every))
		{
			Settings.OthersEveryFrames = FMath::Max(static_cast<int32>(Every), 1);
			++Read;
		}
		return Read;
	}

	void BSGroundName(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, FName& Value)
	{
		FString Read;
		if (Object->TryGetStringField(Field, Read))
		{
			Value = Read.IsEmpty() ? NAME_None : FName(*Read);
		}
	}

	void BSGroundNames(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, TArray<FName>& Names)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Object->TryGetArrayField(Field, List))
		{
			Names.Reset();
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				Names.Add(FName(*Value->AsString()));
			}
		}
	}

	/** A leg's fields, laid over what the leg has already (a set's leg, then a profile's change to it). */
	void BSGroundLeg(const TSharedPtr<FJsonObject>& Object, FBSGroundLegSpec& Leg)
	{
		BSGroundName(Object, TEXT("name"), Leg.Name);
		BSGroundName(Object, TEXT("upper"), Leg.Upper);
		BSGroundName(Object, TEXT("lower"), Leg.Lower);
		BSGroundName(Object, TEXT("end"), Leg.End);
		BSGroundName(Object, TEXT("contact"), Leg.Contact);
		BSGroundName(Object, TEXT("align"), Leg.Align);
		BSGroundNumber(Object, TEXT("heel_cm"), Leg.HeelCm);
		BSGroundNumber(Object, TEXT("ball_cm"), Leg.BallCm);
		BSGroundNumber(Object, TEXT("sole_cm"), Leg.SoleCm);
		BSGroundNumber(Object, TEXT("bend"), Leg.Bend);
	}

	void BSGroundLegs(const TArray<TSharedPtr<FJsonValue>>& List, TArray<FBSGroundLegSpec>& Legs)
	{
		for (const TSharedPtr<FJsonValue>& Value : List)
		{
			const TSharedPtr<FJsonObject> One = Value->AsObject();
			if (One.IsValid())
			{
				FBSGroundLegSpec Leg;
				BSGroundLeg(One, Leg);
				if (Leg.Contact.IsNone())
				{
					Leg.Contact = Leg.End;
				}
				Legs.Add(Leg);
			}
		}
	}
}

int32 FBSGroundLibrary::Load()
{
	bLoaded = true;
	++Generation;
	Profiles.Reset();
	Settings = FBSGroundSettings();

	const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/ground.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogBrokenSky, Error, TEXT("Ground fit: %s is missing or is not JSON: bodies stand as their clips have them, level on every slope"), *File);
		return 0;
	}

	const TSharedPtr<FJsonObject>* Common = nullptr;
	if (Root->TryGetObjectField(TEXT("settings"), Common))
	{
		BSGroundReadSettings(*Common, Settings);
		int32 StartMode = Mode;
		if ((*Common)->TryGetNumberField(TEXT("mode"), StartMode) && Generation == 1)
		{
			Mode = StartMode;
		}
	}

	TMap<FString, TArray<FBSGroundLegSpec>> Sets;
	const TSharedPtr<FJsonObject>* LegSets = nullptr;
	if (Root->TryGetObjectField(TEXT("leg_sets"), LegSets))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*LegSets)->Values)
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Entry.Value->TryGetArray(List))
			{
				BSGroundLegs(*List, Sets.FindOrAdd(Entry.Key));
			}
		}
	}

	const TSharedPtr<FJsonObject>* Listed = nullptr;
	if (Root->TryGetObjectField(TEXT("profiles"), Listed))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Listed)->Values)
		{
			const TSharedPtr<FJsonObject> Object = Entry.Value->AsObject();
			if (!Object.IsValid())
			{
				continue;
			}
			TSharedPtr<FBSGroundProfile, ESPMode::ThreadSafe> Profile = MakeShared<FBSGroundProfile, ESPMode::ThreadSafe>();
			Profile->Name = FName(*Entry.Key);
			BSGroundNames(Object, TEXT("meshes"), Profile->Meshes);
			BSGroundNames(Object, TEXT("skeletons"), Profile->Skeletons);
			BSGroundName(Object, TEXT("body"), Profile->Body);
			BSGroundNumber(Object, TEXT("pivot_cm"), Profile->PivotCm);
			BSGroundNumber(Object, TEXT("span_cm"), Profile->SpanCm);
			BSGroundNumber(Object, TEXT("half_width_cm"), Profile->HalfWidthCm);
			Object->TryGetNumberField(TEXT("samples"), Profile->Samples);
			Profile->Samples = FMath::Clamp(Profile->Samples, 2, 9);
			BSGroundNumber(Object, TEXT("pitch_share"), Profile->PitchShare);
			BSGroundNumber(Object, TEXT("roll_share"), Profile->RollShare);
			BSGroundNumber(Object, TEXT("pitch_soft_deg"), Profile->PitchSoftDeg);
			BSGroundNumber(Object, TEXT("pitch_soft_share"), Profile->PitchSoftShare);
			BSGroundNumber(Object, TEXT("pitch_soft_down_deg"), Profile->PitchSoftDownDeg);
			BSGroundNumber(Object, TEXT("pitch_soft_down_share"), Profile->PitchSoftDownShare);
			BSGroundNumber(Object, TEXT("pitch_limit_deg"), Profile->PitchLimitDeg);
			BSGroundNumber(Object, TEXT("roll_limit_deg"), Profile->RollLimitDeg);
			BSGroundNumber(Object, TEXT("foot_up_cm"), Profile->FootUpCm);
			BSGroundNumber(Object, TEXT("foot_down_cm"), Profile->FootDownCm);
			BSGroundNumber(Object, TEXT("max_drop_cm"), Profile->MaxDropCm);
			BSGroundNumber(Object, TEXT("stretch_share"), Profile->StretchShare);
			BSGroundNumber(Object, TEXT("align_share"), Profile->AlignShare);
			BSGroundNumber(Object, TEXT("align_limit_deg"), Profile->AlignLimitDeg);
			BSGroundNumber(Object, TEXT("sole_bias_cm"), Profile->SoleBiasCm);
			BSGroundNumber(Object, TEXT("leg_lean_share"), Profile->LegLeanShare);
			Object->TryGetBoolField(TEXT("far_pitch"), Profile->bFarPitch);
			Object->TryGetBoolField(TEXT("stride_to_tread"), Profile->bStrideToTread);
			BSGroundNumber(Object, TEXT("lean_max_deg"), Profile->LeanMaxDeg);
			BSGroundNumber(Object, TEXT("lean_full_rate_deg_s"), Profile->LeanFullRate);
			BSGroundNumber(Object, TEXT("lean_from_speed_cm_s"), Profile->LeanFromSpeed);
			BSGroundNumber(Object, TEXT("lean_full_speed_cm_s"), Profile->LeanFullSpeed);
			BSGroundNumber(Object, TEXT("land_cm_per_100"), Profile->LandCmPer100);
			BSGroundNumber(Object, TEXT("land_free_speed_cm_s"), Profile->LandFreeSpeed);
			BSGroundNumber(Object, TEXT("land_max_cm"), Profile->LandMaxCm);
			BSGroundNumber(Object, TEXT("nose_back_max_cm"), Profile->NoseBackMaxCm);
			BSGroundNumber(Object, TEXT("nose_from_cm"), Profile->NoseFromCm);
			BSGroundNumber(Object, TEXT("nose_skin_cm"), Profile->NoseSkinCm);

			FString SetName;
			const TArray<TSharedPtr<FJsonValue>>* Own = nullptr;
			if (Object->TryGetStringField(TEXT("legs"), SetName))
			{
				if (const TArray<FBSGroundLegSpec>* Set = Sets.Find(SetName))
				{
					Profile->Legs = *Set;
				}
				else
				{
					UE_LOG(LogBrokenSky, Error, TEXT("Ground fit: profile '%s' names the leg set '%s', which is not in leg_sets"), *Entry.Key, *SetName);
				}
			}
			else if (Object->TryGetArrayField(TEXT("legs"), Own))
			{
				BSGroundLegs(*Own, Profile->Legs);
			}
			// a profile's own numbers for its legs: a key is a leg's name or the beginning of it ("fore" is both fore legs)
			const TSharedPtr<FJsonObject>* Changes = nullptr;
			if (Object->TryGetObjectField(TEXT("legs_change"), Changes))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>> Change : (*Changes)->Values)
				{
					const TSharedPtr<FJsonObject> Fields = Change.Value->AsObject();
					for (FBSGroundLegSpec& Leg : Profile->Legs)
					{
						if (Fields.IsValid() && Leg.Name.ToString().StartsWith(Change.Key))
						{
							const FName Kept = Leg.Name;
							BSGroundLeg(Fields, Leg);
							Leg.Name = Kept;
						}
					}
				}
			}
			if (Profile->Legs.Num() > FBSGroundSolver::MaxLegs)
			{
				UE_LOG(LogBrokenSky, Error, TEXT("Ground fit: profile '%s' has %d legs (%d at most): the rest are left out"), *Entry.Key, Profile->Legs.Num(), FBSGroundSolver::MaxLegs);
				Profile->Legs.SetNum(FBSGroundSolver::MaxLegs);
			}
			const TSharedPtr<FJsonObject>* Rider = nullptr;
			if (Object->TryGetObjectField(TEXT("rider"), Rider))
			{
				BSGroundNames(*Rider, TEXT("bones"), Profile->RiderBones);
				BSGroundNumber(*Rider, TEXT("upright_share"), Profile->RiderUprightShare);
			}
			const TSharedPtr<FJsonObject>* Neck = nullptr;
			if (Object->TryGetObjectField(TEXT("neck"), Neck))
			{
				BSGroundNames(*Neck, TEXT("bones"), Profile->NeckBones);
				BSGroundNumber(*Neck, TEXT("level_share"), Profile->NeckLevelShare);
			}
			Profiles.Add(Profile);
		}
	}
	// The flights of stairs no trace can read (optional: without the file every stair is what its collision says).
	Stairs.Reset();
	const FString StairFile = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/ground_stairs.json"));
	FString StairText;
	TSharedPtr<FJsonObject> StairRoot;
	const TArray<TSharedPtr<FJsonValue>>* Flights = nullptr;
	if (FFileHelper::LoadFileToString(StairText, *StairFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(StairText), StairRoot) && StairRoot.IsValid()
		&& StairRoot->TryGetArrayField(TEXT("stairs"), Flights))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Flights)
		{
			const TSharedPtr<FJsonObject> One = Value->AsObject();
			const TArray<TSharedPtr<FJsonValue>>* Head = nullptr;
			if (!One.IsValid() || !One->TryGetArrayField(TEXT("head_cm"), Head) || Head->Num() < 3)
			{
				continue;
			}
			FBSGroundStair Stair;
			BSGroundName(One, TEXT("name"), Stair.Name);
			Stair.Head = FVector((*Head)[0]->AsNumber(), (*Head)[1]->AsNumber(), (*Head)[2]->AsNumber());
			float Yaw = 0.f;
			float Width = 400.f;
			BSGroundNumber(One, TEXT("down_yaw_deg"), Yaw);
			BSGroundNumber(One, TEXT("width_cm"), Width);
			BSGroundNumber(One, TEXT("rise_cm"), Stair.RiseCm);
			BSGroundNumber(One, TEXT("going_cm"), Stair.GoingCm);
			BSGroundNumber(One, TEXT("nose_out_cm"), Stair.NoseOutCm);
			One->TryGetNumberField(TEXT("steps"), Stair.Steps);
			Stair.Down = FVector2D(FMath::Cos(FMath::DegreesToRadians(Yaw)), FMath::Sin(FMath::DegreesToRadians(Yaw)));
			Stair.HalfWidthCm = Width * 0.5f;
			if (Stair.Steps > 0 && Stair.RiseCm > 0.f && Stair.GoingCm > 1.f)
			{
				Stairs.Add(Stair);
			}
		}
	}
	LoadedStairs = Stairs.Num();
	UE_LOG(LogBrokenSky, Display, TEXT("Ground fit: %d profiles from %s (mode %d), %d flights of stairs told"), Profiles.Num(), *File, Mode, LoadedStairs);
	return Profiles.Num();
}

float FBSGroundProfile::BodyPitchFor(float GroundPitchDeg) const
{
	const float Limited = FMath::Clamp(GroundPitchDeg, -PitchLimitDeg, PitchLimitDeg);
	const float From = Limited < 0.f ? PitchSoftDownDeg : PitchSoftDeg;
	float Size = FMath::Abs(Limited);
	if (Size > From)
	{
		Size = From + (Size - From) * (Limited < 0.f ? PitchSoftDownShare : PitchSoftShare);
	}
	return (Limited < 0.f ? -Size : Size) * PitchShare;
}

bool FBSGroundStair::TreadAt(const FVector& At, double NearZ, double WithinCm, double& OutTread, double& OutLine, double* OutAlong, int32* OutStep) const
{
	const double X = At.X - Head.X;
	const double Y = At.Y - Head.Y;
	const double Along = X * Down.X + Y * Down.Y;
	const double Across = Y * Down.X - X * Down.Y;
	// the lowest step that counts (the floor at the foot may lie over the lowest ones)
	const int32 Last = OpenSteps >= 0 ? FMath::Min(OpenSteps, Steps) : Steps;
	if (FMath::Abs(Across) > HalfWidthCm || Along < NoseOutCm || Along > Last * GoingCm)
	{
		return false;
	}
	// tread k (k below the head) lies from riser k - 1 to its own nose, which stands out over riser k
	const double Down1 = (Along - NoseOutCm) / GoingCm;
	const double Step = FMath::Clamp(FMath::CeilToDouble(Down1), 0.0, static_cast<double>(Last));
	const double Tread = Head.Z - Step * RiseCm;
	if (FMath::Abs(Tread - NearZ) > WithinCm)
	{
		return false;
	}
	OutTread = Tread;
	OutLine = Head.Z - (Down1 + 0.5) * RiseCm;
	if (OutAlong)
	{
		*OutAlong = Along;
	}
	if (OutStep)
	{
		*OutStep = static_cast<int32>(Step);
	}
	return true;
}

bool FBSGroundStair::IsNear(const FVector& At, double PadCm) const
{
	const double X = At.X - Head.X;
	const double Y = At.Y - Head.Y;
	const double Along = X * Down.X + Y * Down.Y;
	const double Across = Y * Down.X - X * Down.Y;
	return FMath::Abs(Across) <= HalfWidthCm + PadCm && Along >= -PadCm && Along <= Steps * GoingCm + PadCm;
}

bool FBSGroundLibrary::StairAt(const FVector& At, double NearZ, double WithinCm, double& OutTread, double& OutLine) const
{
	for (const FBSGroundStair& Stair : Stairs)
	{
		if (Stair.TreadAt(At, NearZ, WithinCm, OutTread, OutLine))
		{
			return true;
		}
	}
	return false;
}

const FBSGroundStair* FBSGroundLibrary::StairNear(const FVector& At, double PadCm) const
{
	for (const FBSGroundStair& Stair : Stairs)
	{
		// the flight's own heights, with room over and under it for a body on it
		if (Stair.IsNear(At, PadCm) && At.Z > Stair.Head.Z - Stair.Steps * Stair.RiseCm - 400.0 && At.Z < Stair.Head.Z + 600.0)
		{
			return &Stair;
		}
	}
	return nullptr;
}

bool FBSGroundLibrary::SetSetting(const FString& Key, float Value)
{
	const TSharedPtr<FJsonObject> One = MakeShared<FJsonObject>();
	One->SetNumberField(Key, Value);
	return BSGroundReadSettings(One, Settings) > 0;
}

TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe> FBSGroundLibrary::FindProfile(FName Mesh, FName Skeleton)
{
	for (const TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe>& Profile : Profiles)
	{
		if (!Mesh.IsNone() && Profile->Meshes.Contains(Mesh))
		{
			return Profile;
		}
	}
	for (const TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe>& Profile : Profiles)
	{
		if (!Skeleton.IsNone() && Profile->Skeletons.Contains(Skeleton))
		{
			return Profile;
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------

void FBSGroundSolver::SetProfile(TSharedPtr<const FBSGroundProfile, ESPMode::ThreadSafe> InProfile)
{
	Profile = MoveTemp(InProfile);
	bRebind = true;
	Bound.Reset();
	Legs.Reset();
	RiderBones.Reset();
	BoundLegs = 0;
	bBodyBound = false;
	bHasDrop = false;
	Drop = 0.f;
}

void FBSGroundSolver::Bind(const FBoneContainer& Bones)
{
	bRebind = false;
	BoundSerial = Bones.GetSerialNumber();
	BoundLegs = 0;
	bBodyBound = false;
	RiderBones.Reset();
	const int32 Count = Profile.IsValid() ? Profile->Legs.Num() : 0;
	if (Bound.Num() != Count)
	{
		Bound.SetNum(Count);
		Legs.SetNum(Count);
	}
	if (!Profile.IsValid())
	{
		return;
	}
	auto Find = [&Bones](FName Name)
	{
		const int32 Mesh = Name.IsNone() ? INDEX_NONE : Bones.GetPoseBoneIndexForBoneName(Name);
		return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
	};
	auto Under = [&Bones](FCompactPoseBoneIndex Bone, FCompactPoseBoneIndex Above)
	{
		for (FCompactPoseBoneIndex At = Bones.GetParentBoneIndex(Bone); At.IsValid(); At = Bones.GetParentBoneIndex(At))
		{
			if (At == Above)
			{
				return true;
			}
		}
		return false;
	};
	Body = Find(Profile->Body);
	bBodyBound = Body.IsValid();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FBSGroundLegSpec& Spec = Profile->Legs[Index];
		FLeg& Leg = Bound[Index];
		Leg = FLeg();
		Leg.Upper = Find(Spec.Upper);
		Leg.Lower = Find(Spec.Lower);
		Leg.End = Find(Spec.End);
		Leg.Contact = Find(Spec.Contact);
		Leg.Align = Find(Spec.Align);
		// the two bones hang on one another, the end on them; the contact and the turned bone are the end or just under it
		Leg.bBound = bBodyBound && Leg.Upper.IsValid() && Leg.Lower.IsValid() && Leg.End.IsValid() && Leg.Contact.IsValid()
			&& Bones.GetParentBoneIndex(Leg.Lower) == Leg.Upper && Bones.GetParentBoneIndex(Leg.End) == Leg.Lower
			&& Under(Leg.Upper, Body)
			&& (Leg.Contact == Leg.End || Bones.GetParentBoneIndex(Leg.Contact) == Leg.End);
		if (Leg.Align.IsValid() && Leg.Align != Leg.End && Bones.GetParentBoneIndex(Leg.Align) != Leg.End)
		{
			Leg.Align = FCompactPoseBoneIndex(INDEX_NONE);
		}
		Legs[Index] = FBSGroundLegState();
		BoundLegs += Leg.bBound ? 1 : 0;
	}
	// a rider's bones: each hangs on the one before it
	for (const FName& Name : Profile->RiderBones)
	{
		const FCompactPoseBoneIndex Bone = Find(Name);
		if (!Bone.IsValid() || !Bones.GetParentBoneIndex(Bone).IsValid() || (RiderBones.Num() > 0 && Bones.GetParentBoneIndex(Bone) != RiderBones.Last()))
		{
			RiderBones.Reset();
			break;
		}
		RiderBones.Add(Bone);
	}
	NeckBones.Reset();
	for (const FName& Name : Profile->NeckBones)
	{
		const FCompactPoseBoneIndex Bone = Find(Name);
		if (!Bone.IsValid() || !Bones.GetParentBoneIndex(Bone).IsValid() || (NeckBones.Num() > 0 && Bones.GetParentBoneIndex(Bone) != NeckBones.Last()))
		{
			NeckBones.Reset();
			break;
		}
		NeckBones.Add(Bone);
	}
}

namespace
{
	/** The pose's bones in the mesh's space, worked out when asked for and kept for the frame. */
	struct FBSGroundMeshSpace
	{
		explicit FBSGroundMeshSpace(const FCompactPose& InPose)
			: Pose(InPose)
		{
			Transforms.SetNumUninitialized(Pose.GetNumBones());
			Done.Init(false, Pose.GetNumBones());
		}

		const FTransform& Get(FCompactPoseBoneIndex Bone)
		{
			const int32 Index = Bone.GetInt();
			if (!Done[Index])
			{
				const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Bone);
				Transforms[Index] = Parent.IsValid() ? Pose[Bone] * Get(Parent) : Pose[Bone];
				Done[Index] = true;
			}
			return Transforms[Index];
		}

		const FCompactPose& Pose;
		TArray<FTransform, TInlineAllocator<100>> Transforms;
		TBitArray<TInlineAllocator<4>> Done;
	};

	float BSGroundEase(float Current, float Target, float Seconds, float Dt)
	{
		return Seconds <= KINDA_SMALL_NUMBER ? Target : Target + (Current - Target) * FMath::Exp(-Dt / Seconds);
	}

	/**
	 * Two bones to a place: the upper bone at Upper, the middle joint at Lower, the end joint at End, all in the mesh's
	 * space. The middle joint stays on the side of the leg where the clip has it (Fallback when the clip's leg is
	 * straight). The end joint goes to Target, or as near as the two bones reach; End is where it ended.
	 */
	void BSGroundTwoBone(FTransform& Upper, FTransform& Lower, FVector& End, const FVector& Target, const FVector& Fallback)
	{
		const FVector A = Upper.GetTranslation();
		const FVector B = Lower.GetTranslation();
		const FVector C = End;
		const double L1 = (B - A).Size();
		const double L2 = (C - B).Size();
		const FVector ToTarget = Target - A;
		const double Wanted = ToTarget.Size();
		if (L1 < UE_KINDA_SMALL_NUMBER || L2 < UE_KINDA_SMALL_NUMBER || Wanted < UE_KINDA_SMALL_NUMBER)
		{
			return;
		}
		const double Reach = FMath::Clamp(Wanted, FMath::Abs(L1 - L2) + 0.05, L1 + L2 - 0.02);
		const FVector Along = ToTarget / Wanted;
		FVector Pole = (B - A) - Along * FVector::DotProduct(B - A, Along);
		if (Pole.SizeSquared() < 0.25)
		{
			Pole = Fallback - Along * FVector::DotProduct(Fallback, Along);
		}
		if (!Pole.Normalize())
		{
			return;
		}
		const double X = (L1 * L1 - L2 * L2 + Reach * Reach) / (2.0 * Reach);
		const double Y = FMath::Sqrt(FMath::Max(L1 * L1 - X * X, 0.0));
		const FVector NewB = A + Along * X + Pole * Y;
		const FVector NewC = A + Along * Reach;
		const FQuat First = FQuat::FindBetweenVectors(B - A, NewB - A);
		const FQuat Second = FQuat::FindBetweenVectors(First.RotateVector(C - B), NewC - NewB);
		Upper.SetRotation((First * Upper.GetRotation()).GetNormalized());
		Lower.SetRotation((Second * First * Lower.GetRotation()).GetNormalized());
		Lower.SetTranslation(NewB);
		End = NewC;
	}
}

void BSTwoBoneReach(FTransform& Upper, FTransform& Lower, FVector& End, const FVector& Target, const FVector& Fallback)
{
	BSGroundTwoBone(Upper, Lower, End, Target, Fallback);
}

FQuat FBSGroundSolver::BodyTurn(const FVector& ForwardCS, const FVector& RightCS, double A, double B)
{
	return FQuat::FindBetweenNormals(FVector::UpVector, (FVector::UpVector - ForwardCS * A - RightCS * B).GetSafeNormal());
}

FVector FBSGroundSolver::LegShift(const FBSGroundProfile& Spec, const FVector& ContactCS, const FQuat& Turn, float FeetWeight)
{
	if (Spec.LegLeanShare <= 0.f || FeetWeight <= 0.f)
	{
		return FVector::ZeroVector;
	}
	// where the body's turn about its pivot would carry the foot, level; a share of that way
	const FVector Pivot = FVector::UpVector * (Spec.PivotCm * FeetWeight);
	FVector Shift = (Turn.RotateVector(ContactCS - Pivot) + Pivot - ContactCS) * (Spec.LegLeanShare * FeetWeight);
	Shift.Z = 0.0;
	return Shift;
}

void FBSGroundSolver::Evaluate(FCompactPose& Pose, const FTransform& ComponentToWorld, float DeltaSeconds, const FBSGroundInput& Input, const FBSGroundSettings& Settings)
{
	if (!Profile.IsValid())
	{
		return;
	}
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	if (bRebind || BoundSerial != Bones.GetSerialNumber())
	{
		Bind(Bones);
	}
	if (!bBodyBound)
	{
		return;
	}
	const uint64 Started = FPlatformTime::Cycles64();
	const FBSGroundProfile& Spec = *Profile;
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, Settings.MaxStepSeconds);

	// ---- A wall ahead: the whole body drawn back along its facing, before anything below reads the pose (the feet
	// and the ground asked for under them go with it; the rider sits on a socket of this pose).
	if (Input.BackCm > 0.01f)
	{
		const FCompactPoseBoneIndex RootBone(0);
		const double BackScale = FMath::Max(ComponentToWorld.GetScale3D().Z, 0.01);
		Pose[RootBone].AddToTranslation(ComponentToWorld.InverseTransformVectorNoScale(Input.BackWay) * (-Input.BackCm / BackScale));
	}
	const double Scale = FMath::Max(ComponentToWorld.GetScale3D().Z, 0.01);
	const FVector Up = FVector::UpVector;
	FBSGroundMeshSpace Space(Pose);

	// ---- A rider leans back towards upright by a share of his mount's pitch (his own feet are not fitted: he sits).
	if (RiderBones.Num() > 0 && Spec.RiderUprightShare > 0.f && Input.RiderNormal.Z < 0.99995)
	{
		const FQuat WorldTurn = FQuat::FindBetweenNormals(Input.RiderNormal.GetSafeNormal(), Up);
		FVector Axis = Up;
		double Angle = 0.0;
		WorldTurn.ToAxisAndAngle(Axis, Angle);
		const FQuat Step(ComponentToWorld.InverseTransformVectorNoScale(Axis).GetSafeNormal(), Angle * Spec.RiderUprightShare * Settings.RiderUprightScale / RiderBones.Num());
		FTransform Above = Space.Get(Pose.GetParentBoneIndex(RiderBones[0]));
		for (int32 Index = 0; Index < RiderBones.Num(); ++Index)
		{
			const FCompactPoseBoneIndex Bone = RiderBones[Index];
			const FTransform Was = Pose[Bone] * Above;
			const FTransform Now((Step * Was.GetRotation()).GetNormalized(), Was.GetTranslation(), Was.GetScale3D());
			Pose[Bone] = Now.GetRelativeTransform(Above);
			Pose[Bone].NormalizeRotation();
			Above = Now;
		}
	}

	// ---- Where the clip has the feet (the game thread asks for the ground under them next frame), and which stand.
	struct FWork
	{
		FTransform Upper;
		FTransform Lower;
		FTransform End;
		FVector Contact = FVector::ZeroVector;
		FVector Shift = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
		double Ground = 0.0;
		float Planted = 0.f;
	};
	FWork Work[MaxLegs];
	for (int32 Index = 0; Index < Bound.Num(); ++Index)
	{
		FLeg& Leg = Bound[Index];
		FBSGroundLegState& State = Legs[Index];
		if (!Leg.bBound)
		{
			State.bKnown = false;
			continue;
		}
		FWork& One = Work[Index];
		One.Upper = Space.Get(Leg.Upper);
		One.Lower = Space.Get(Leg.Lower);
		One.End = Space.Get(Leg.End);
		One.Contact = Space.Get(Leg.Contact).GetTranslation();
		State.PrevClipContact = State.bKnown ? State.ClipContact : One.Contact;
		State.ClipContact = One.Contact;
		State.Seconds = DeltaSeconds;
		State.bKnown = true;
		// The sole: the lowest the clips put the contact bone while the body walks (it creeps up half a centimetre a
		// second, so one odd pose does not hold it down for good); or the profile's own number.
		const float ClipZ = static_cast<float>(One.Contact.Z);
		if (Spec.Legs[Index].SoleCm > 0.f)
		{
			Leg.Sole = Spec.Legs[Index].SoleCm;
		}
		else if (Input.bOnGround)
		{
			Leg.Sole = FMath::Min(Leg.Sole + 0.5f * Dt, ClipZ);
		}
		State.SoleCm = Leg.Sole < 1.e8f ? Leg.Sole : ClipZ;
		State.bPlanted = ClipZ <= State.SoleCm + 2.5f;
		One.Planted = 1.f - FMath::SmoothStep(State.SoleCm + 2.5f, State.SoleCm + 9.f, ClipZ);
	}

	const float Weight = FMath::Clamp(Input.Weight, 0.f, 1.f);
	const int32 Mode = Input.Mode;
	if (Weight <= 0.f || Mode == 0)
	{
		for (FLeg& Leg : Bound)
		{
			Leg.bHasState = false;
			Leg.bBefore = false;
			Leg.bHeld = false;
			Leg.bTreadKnown = false;
			Leg.Place = FVector2D::ZeroVector;
		}
		bHasDrop = false;
		Drop = 0.f;
		DropCm = 0.f;
		LiftCm = 0.f;
		BodyPitchDeg = 0.f;
		BodyRollDeg = 0.f;
		return;
	}
	const float FeetWeight = (Mode == 2 || BoundLegs == 0) ? 0.f : FMath::Clamp(Input.FeetWeight, 0.f, 1.f);
	const bool bTurns = Mode != 3;

	// ---- The body: turned to the ground's face about its pivot, lifted to the ground's height under it.
	const FVector ForwardCS = ComponentToWorld.InverseTransformVectorNoScale(Input.Forward);
	const FVector RightCS = ComponentToWorld.InverseTransformVectorNoScale(Input.Right);
	const double BodyA = bTurns ? Input.BodyA * Weight : 0.0;
	const double BodyB = bTurns ? (Input.BodyB + Input.LeanB) * Weight : 0.0;
	const FQuat Turn = BodyTurn(ForwardCS, RightCS, BodyA, BodyB);
	// with feet the body turns about its back and the legs are brought to the ground; without, about the ground under it
	const FVector Pivot = Up * (Spec.PivotCm * FeetWeight);
	// a landing's weight sinks the body under the clip's; the feet keep their ground, so the legs give
	const double BodyLift = (Weight * Input.PlaneC - FeetWeight * Input.SinkCm) / Scale;
	LiftCm = static_cast<float>(BodyLift * Scale);
	const FTransform Unsunk(Turn, Pivot + Up * BodyLift - Turn.RotateVector(Pivot));

	// ---- Each foot: the ground under it, its place, and how far the body must sink for a standing leg to reach.
	double Need = -1.0e9;
	if (FeetWeight > 0.f)
	{
		for (int32 Index = 0; Index < Bound.Num(); ++Index)
		{
			FLeg& Leg = Bound[Index];
			if (!Leg.bBound)
			{
				continue;
			}
			FWork& One = Work[Index];
			FBSGroundLegState& State = Legs[Index];
			One.Shift = bTurns ? LegShift(Spec, One.Contact, Turn, FeetWeight) : FVector::ZeroVector;
			// a step as long as a tread: the foot's way along the body's going, scaled about the body
			if (Input.StrideShare != 1.f)
			{
				const FVector WayCS = ComponentToWorld.InverseTransformVectorNoScale(Input.StrideWay);
				One.Shift -= WayCS * ((1.0 - Input.StrideShare) * FeetWeight * FVector::DotProduct(One.Contact, WayCS));
			}
			// where the clip has the foot in the world now, and how it got there
			const FVector ClipWorld = ComponentToWorld.TransformPosition(One.Contact + One.Shift);
			const FVector Travel = (Leg.bBefore && !Input.bReset) ? ClipWorld - Leg.Before : FVector::ZeroVector;
			Leg.Before = ClipWorld;
			Leg.bBefore = true;
			const double HeelAt = Spec.Legs[Index].HeelCm * Scale;
			const double BallAt = Spec.Legs[Index].BallCm * Scale;

			// ---- On a told flight a foot that comes down is kept clear of the treads' edges, and once it stands (low, and
			// slow over the world) it keeps its place wholly on one tread until the clip lifts it.
			const bool bMayHold = Settings.bPlaceFeet && Input.bStair && !Input.bReset && Leg.bHasState;
			const double TravelSpeed = DeltaSeconds > 1.e-4f ? Travel.Size2D() / DeltaSeconds : 0.0;
			// The spot moved along the flight towards lying wholly on ONE tread: the tread under the foot's uphill end, which
			// is the tread the foot stands on already (its ground is the higher of the ground under heel and ball). Until 22
			// Nov it was the tread under the foot's middle: a foot that had come down on a tread with its ball was then held
			// on the tread below, and sank a whole riser five frames after it had landed (the trace of the comb, 22 Nov).
			// Moved place_max_cm at most: what is left hangs over the tread's nosing at the downhill end, as a heel does
			// on any stair; a toe is never left inside a riser.
			auto OnOneTread = [&](FVector& Spot)
			{
				const FVector Middle = Spot + Input.Forward * ((HeelAt + BallAt) * 0.5);
				const double Near = Input.Origin.Z + Input.PlaneC + Input.PlaneA * FVector::DotProduct(Middle - Input.Origin, Input.Forward) + Input.PlaneB * FVector::DotProduct(Middle - Input.Origin, Input.Right);
				const double Facing = Input.Forward.X * Input.Stair.Down.X + Input.Forward.Y * Input.Stair.Down.Y;
				const double Half = FMath::Abs(Facing) * (BallAt - HeelAt) * 0.5;
				// the foot's uphill end: half a foot towards the flight's head from its middle
				const FVector UphillEnd(Middle.X - Input.Stair.Down.X * Half, Middle.Y - Input.Stair.Down.Y * Half, Middle.Z);
				double Tread = 0.0;
				double StairLine = 0.0;
				double UphillDown = 0.0;
				int32 TreadNumber = 0;
				if (!Input.Stair.TreadAt(UphillEnd, Near, Settings.TraceDownCm, Tread, StairLine, &UphillDown, &TreadNumber) || TreadNumber < 1)
				{
					return false;
				}
				const double MiddleDown = UphillDown + Half;
				const double Top = Input.Stair.NoseOutCm + (TreadNumber - 1) * Input.Stair.GoingCm + Settings.PlaceMarginCm;
				const double Bottom = Input.Stair.NoseOutCm + TreadNumber * Input.Stair.GoingCm - Settings.PlaceMarginCm;
				// a foot longer than the tread's free part: its uphill end at the upper margin, the rest over the nosing
				// (centred until GROUND7, its uphill end then stood in the riser above by half of what does not fit)
				const double Fitted = (Bottom - Top <= 2.0 * Half) ? (Settings.Comb7 > 0.f ? Top + Half : (Top + Bottom) * 0.5) : FMath::Clamp(MiddleDown, Top + Half, Bottom - Half);
				const double MostMoved = Settings.PlaceMaxCm * Scale;
				const double Moved = FMath::Clamp(Fitted - MiddleDown, -MostMoved, MostMoved);
				Spot.X += Input.Stair.Down.X * Moved;
				Spot.Y += Input.Stair.Down.Y * Moved;
				return true;
			};
			if (!bMayHold || One.Planted < 0.2f)
			{
				Leg.bHeld = false;
			}
			// Going down a flight a foot is stopped over its tread as soon as it is low: it has a riser's height to come
			// down yet, and the clip, made on the level, leaves it no time for that.
			else if (!Leg.bHeld && One.Planted >= 0.5f
				&& (TravelSpeed <= Settings.PlaceSpeed || Travel.X * Input.Stair.Down.X + Travel.Y * Input.Stair.Down.Y > 0.5 * Travel.Size2D()))
			{
				FVector Spot(ClipWorld.X + Leg.Place.X, ClipWorld.Y + Leg.Place.Y, ClipWorld.Z);
				if (OnOneTread(Spot))
				{
					Leg.Hold = FVector2D(Spot.X, Spot.Y);
					Leg.bHeld = true;
				}
			}
			FVector2D PlaceWanted = FVector2D::ZeroVector;
			// the clip drags the held foot's place along this frame (a turn on the spot, a body pushed)
			bool bDragged = false;
			if (Leg.bHeld)
			{
				PlaceWanted = Leg.Hold - FVector2D(ClipWorld.X, ClipWorld.Y);
				const double Most = Settings.PlaceMaxCm * Scale;
				if (PlaceWanted.SizeSquared() > Most * Most)
				{
					bDragged = true;
					// the clip carries the foot away (a body pushed, a turn on the spot): the place goes with it
					PlaceWanted = PlaceWanted.GetSafeNormal() * Most;
					FVector Dragged(ClipWorld.X + PlaceWanted.X, ClipWorld.Y + PlaceWanted.Y, ClipWorld.Z);
					if (OnOneTread(Dragged))
					{
						// wholly on a tread still (dragged over an edge, it steps over it)
						PlaceWanted = FVector2D(Dragged.X - ClipWorld.X, Dragged.Y - ClipWorld.Y);
					}
					Leg.Hold = FVector2D(ClipWorld.X, ClipWorld.Y) + PlaceWanted;
				}
			}
			else if (bMayHold && One.Planted > 0.f)
			{
				// on its way down: clear of the edges of the tread under it, the more the lower it is
				FVector Spot = ClipWorld;
				if (OnOneTread(Spot))
				{
					PlaceWanted = FVector2D(Spot.X - ClipWorld.X, Spot.Y - ClipWorld.Y) * One.Planted;
				}
			}
			if (!Leg.bHasState || Input.bReset)
			{
				Leg.Place = FVector2D::ZeroVector;
			}
			else
			{
				const float PlaceSeconds = (Leg.bHeld || !PlaceWanted.IsZero()) ? Settings.PlaceSeconds : Settings.PlaceGoSeconds;
				Leg.Place = PlaceWanted + (Leg.Place - PlaceWanted) * (PlaceSeconds <= KINDA_SMALL_NUMBER ? 0.0 : FMath::Exp(-Dt / PlaceSeconds));
			}
			const FVector PlaceCS = ComponentToWorld.InverseTransformVector(FVector(Leg.Place.X, Leg.Place.Y, 0.0));
			One.Shift += FVector(PlaceCS.X, PlaceCS.Y, 0.0) * FeetWeight;
			State.bHeld = Leg.bHeld;
			State.PlaceCm = static_cast<float>(Leg.Place.Size());

			const FVector ContactWorld = ComponentToWorld.TransformPosition(One.Contact + One.Shift);
			const FVector2D Off(ContactWorld.X - Input.Origin.X, ContactWorld.Y - Input.Origin.Y);
			const double Along = Off.X * Input.Forward.X + Off.Y * Input.Forward.Y;
			const double Across = Off.X * Input.Right.X + Off.Y * Input.Right.Y;
			const double Line = Input.PlaneC + Input.PlaneA * Along + Input.PlaneB * Across;

			// A foot that swings looks ahead along its way over the ground, so it is up before it reaches a riser; the lower
			// the clip has it, the less (a foot that comes down to stand looks under itself). Measured 21 Nov: guessing how
			// far a foot coming down will still go, from the rate it slows, held hooves a step high (0.13 s to settle).
			FVector Look = FVector::ZeroVector;
			if (Input.bStair && !Leg.bHeld && DeltaSeconds > 1.e-4f)
			{
				Look = Travel.GetSafeNormal2D() * ((1.f - One.Planted) * FMath::Min(TravelSpeed * Settings.FootLookSeconds, static_cast<double>(Settings.FootLookMaxCm) * Scale));
			}
			Leg.Speed = TravelSpeed;

			double Ground = -1.0e9;
			FVector Face = Up;
			bool bTold = false;
			State.AskGapCm = 0.f;
			for (int32 Side = 0; Side < 2; ++Side)
			{
				// a told flight: the tread under the foot where the foot is now
				if (Input.bStair)
				{
					// a held foot stands at its place: its tread is the one there, not the one under the foot while it is
					// still being drawn to that place (it passed a nosing on the way and went up and down a riser: the comb)
					// GROUND7: a place that is dragged along is not where the foot stands: the foot follows it a few frames
					// behind, and its tread is the one under the foot itself. (The riding horse turned on the spot on
					// a flight, 22 Nov: its hooves go round a metre from the middle, their places dragged all the way,
					// and 5.7 percent of the planted hooves stood a whole riser in the stone or over it.)
					const bool bAtPlace = Leg.bHeld && !(bDragged && Settings.Comb7 > 0.f);
					const FVector Stands = bAtPlace ? FVector(Leg.Hold.X, Leg.Hold.Y, ContactWorld.Z) : ContactWorld;
					const FVector Over = Stands + Input.Forward * (Side == 0 ? HeelAt : BallAt) + (Side == 1 ? Look : FVector::ZeroVector);
					double Tread = 0.0;
					double StairLine = 0.0;
					if (Input.Stair.TreadAt(Over, Input.Origin.Z + Line, Settings.TraceDownCm, Tread, StairLine))
					{
						bTold = true;
						if (Tread > Ground)
						{
							Ground = Tread;
							Face = Up;
						}
						continue;
					}
				}
				const int32 At = Index * 2 + Side;
				if (!Input.Hits.IsValidIndex(At) || !Input.Hits[At].bHit)
				{
					continue;
				}
				const FBSGroundHit& Hit = Input.Hits[At];
				// the hit's own face carried to where the foot is now (the ground was asked for where the foot was going)
				double Z = Hit.Point.Z;
				const bool bFloor = Hit.Normal.Z > 0.7;
				if (bFloor)
				{
					const double Slide = -(Hit.Normal.X * (ContactWorld.X - Hit.Point.X) + Hit.Normal.Y * (ContactWorld.Y - Hit.Point.Y)) / Hit.Normal.Z;
					Z += FMath::Clamp(Slide, -25.0, 25.0);
				}
				if (Side == 0)
				{
					const FVector Asked = ContactWorld + Input.Forward * (Spec.Legs[Index].HeelCm * Scale);
					State.AskGapCm = static_cast<float>(FVector::Dist2D(Asked, Hit.Point));
				}
				if (Z > Ground)
				{
					Ground = Z;
					Face = bFloor ? Hit.Normal : Up;
				}
			}
			const bool bFound = Ground > -1.0e8;
			const float Raw = bFound ? FMath::Clamp(static_cast<float>(Ground + Spec.SoleBiasCm - (Input.Origin.Z + Line)), -Spec.FootDownCm, Spec.FootUpCm) : 0.f;
			State.WantedCm = Raw;
			State.bTold = bTold;
			if (!bTold)
			{
				Leg.bTreadKnown = false;
			}
			float Wanted = Raw;
			if (bTold && Leg.bHasState && !Input.bReset)
			{
				// The data's answer is never an odd one: taken as it is. A tread's height is eased in the world (a riser
				// passing), not against the body's line: over one tread the foot has no way to lag as it moves.
				const double LineZ = Input.Origin.Z + Line;
				if (!Leg.bTreadKnown)
				{
					Leg.TreadZ = LineZ + Leg.Off;
					Leg.bTreadKnown = true;
				}
				const double TreadWanted = Ground + Spec.SoleBiasCm;
				const float TreadSeconds = TreadWanted > Leg.TreadZ ? Settings.FootUpSeconds : Settings.FootDownSeconds;
				Leg.TreadZ = TreadWanted + (Leg.TreadZ - TreadWanted) * (TreadSeconds <= KINDA_SMALL_NUMBER ? 0.0 : FMath::Exp(-Dt / TreadSeconds));
				Leg.Off = FMath::Clamp(static_cast<float>(Leg.TreadZ - LineZ), -Spec.FootDownCm, Spec.FootUpCm);
				Leg.Recent[0] = Leg.Recent[1] = Raw;
				Leg.Normal = FMath::Lerp(Leg.Normal, Face, 1.f - FMath::Exp(-Dt / FMath::Max(Settings.AlignSeconds, 0.001f))).GetSafeNormal(UE_SMALL_NUMBER, Up);
			}
			else if (!Leg.bHasState || Input.bReset)
			{
				Leg.Off = Raw;
				Leg.bTreadKnown = false;
				Leg.Recent[0] = Leg.Recent[1] = Raw;
				Leg.Normal = Face;
				Leg.bHasState = true;
			}
			else
			{
				// the middle one of the last three: a single frame's odd answer does not throw the foot
				Wanted = FMath::Max(FMath::Min(Leg.Recent[0], Leg.Recent[1]), FMath::Min(FMath::Max(Leg.Recent[0], Leg.Recent[1]), Raw));
				Leg.Recent[0] = Leg.Recent[1];
				Leg.Recent[1] = Raw;
				Leg.Off = BSGroundEase(Leg.Off, Wanted, Wanted > Leg.Off ? Settings.FootUpSeconds : Settings.FootDownSeconds, Dt);
				Leg.Normal = FMath::Lerp(Leg.Normal, Face, 1.f - FMath::Exp(-Dt / FMath::Max(Settings.AlignSeconds, 0.001f))).GetSafeNormal(UE_SMALL_NUMBER, Up);
			}
			One.Ground = bFound ? Ground : Input.Origin.Z + Line;
			One.Target = One.End.GetTranslation() + One.Shift + Up * (Weight * (Line + Leg.Off) / Scale);

			const FVector Hip = (One.Upper * Unsunk).GetTranslation();
			const double Length = (One.Lower.GetTranslation() - One.Upper.GetTranslation()).Size() + (One.End.GetTranslation() - One.Lower.GetTranslation()).Size();
			const double Reach = FMath::Max(Length * Spec.StretchShare, (One.End.GetTranslation() - One.Upper.GetTranslation()).Size());
			const FVector Gap = Hip - One.Target;
			const double Flat = Gap.Size2D();
			// A leg whose foot lies farther out than it is long cannot be helped by a lower body: the drop asked for is the
			// one that would do at four fifths of its reach (the reviewer's read of 21 Nov: the whole gap was asked for).
			const double FlatHelped = FMath::Min(Flat, Reach * 0.8);
			const double Short = Gap.Z - FMath::Sqrt(Reach * Reach - FlatHelped * FlatHelped);
			// a foot in the air need not reach its ground: only a leg that stands pulls the body down
			Need = FMath::Max(Need, Short > 0.0 ? Short * One.Planted : Short);
		}
	}
	const float DropWanted = FeetWeight > 0.f ? FeetWeight * FMath::Clamp(static_cast<float>(Need), 0.f, Spec.MaxDropCm / static_cast<float>(Scale)) : 0.f;
	if (!bHasDrop || Input.bReset)
	{
		Drop = DropWanted;
		bHasDrop = true;
	}
	else
	{
		Drop = BSGroundEase(Drop, DropWanted, DropWanted > Drop ? Settings.DropSeconds : Settings.RiseSeconds, Dt);
	}
	DropCm = Drop * static_cast<float>(Scale);
	BodyPitchDeg = FMath::RadiansToDegrees(FMath::Atan(static_cast<float>(BodyA)));
	BodyRollDeg = FMath::RadiansToDegrees(FMath::Atan(static_cast<float>(BodyB)));

	const FTransform BodyMove(Turn, Pivot + Up * (BodyLift - Drop) - Turn.RotateVector(Pivot));
	const bool bBodyMoves = !BodyMove.Equals(FTransform::Identity, 1.e-4);
	if (bBodyMoves)
	{
		const FCompactPoseBoneIndex Parent = Pose.GetParentBoneIndex(Body);
		const FTransform Above = Parent.IsValid() ? Space.Get(Parent) : FTransform::Identity;
		Pose[Body] = (Space.Get(Body) * BodyMove).GetRelativeTransform(Above);
		Pose[Body].NormalizeRotation();
	}

	// ---- A mount's neck and head: back towards level by a share of the body's turn (the neck reaches on a climb).
	const float NeckShare = Spec.NeckLevelShare * Settings.NeckLevelScale;
	if (bBodyMoves && NeckBones.Num() > 0 && NeckShare > 0.f && !Turn.IsIdentity(1.e-5))
	{
		const FQuat Step = FQuat::Slerp(FQuat::Identity, Turn.Inverse(), NeckShare / NeckBones.Num()).GetNormalized();
		FTransform AboveNow = Space.Get(Pose.GetParentBoneIndex(NeckBones[0])) * BodyMove;
		for (int32 Index = 0; Index < NeckBones.Num(); ++Index)
		{
			const FCompactPoseBoneIndex Bone = NeckBones[Index];
			// the bone as the clip and the turned body have it, then turned a step more with everything above it
			const FTransform Was = Pose[Bone] * AboveNow;
			const FTransform Now((Step * Was.GetRotation()).GetNormalized(), Was.GetTranslation(), Was.GetScale3D());
			Pose[Bone] = Now.GetRelativeTransform(AboveNow);
			Pose[Bone].NormalizeRotation();
			AboveNow = Now;
		}
	}

	// ---- The legs: two bones to the foot's place, the end joint with the clip's own turn, the foot to the ground's face.
	if (FeetWeight > 0.f)
	{
		const double Limit = FMath::DegreesToRadians(Spec.AlignLimitDeg);
		for (int32 Index = 0; Index < Bound.Num(); ++Index)
		{
			const FLeg& Leg = Bound[Index];
			if (!Leg.bBound)
			{
				continue;
			}
			FWork& One = Work[Index];
			FBSGroundLegState& State = Legs[Index];
			FTransform Upper = One.Upper * BodyMove;
			FTransform Lower = One.Lower * BodyMove;
			const FTransform Carried = One.End * BodyMove;
			FVector End = Carried.GetTranslation();
			// between the far fit and the full one the foot goes from where the turned body carries it to its own ground
			const FVector Target = FMath::Lerp(End, One.Target, static_cast<double>(FeetWeight));
			const FQuat EndTurn = FQuat::Slerp(Carried.GetRotation(), One.End.GetRotation(), FeetWeight).GetNormalized();

			FQuat FaceTurn = FQuat::Identity;
			if (Leg.Align.IsValid() && Spec.AlignShare > 0.f)
			{
				FVector Axis = Up;
				double Angle = 0.0;
				FQuat::FindBetweenNormals(Up, ComponentToWorld.InverseTransformVectorNoScale(Leg.Normal).GetSafeNormal(UE_SMALL_NUMBER, Up)).ToAxisAndAngle(Axis, Angle);
				Angle = FMath::Min(Angle * Spec.AlignShare * Weight * FeetWeight, Limit);
				if (Angle > 0.002)
				{
					FaceTurn = FQuat(Axis, Angle);
				}
			}

			State.OffCm = Leg.Off;
			State.GroundZ = static_cast<float>(One.Ground);
			const bool bLegMoves = !Turn.IsIdentity(1.e-5) || !FaceTurn.IsIdentity(1.e-5) || FVector::DistSquared(End, Target) > 0.0004;
			if (!bLegMoves)
			{
				State.ShortCm = 0.f;
				State.ContactZ = static_cast<float>(ComponentToWorld.TransformPosition(One.Contact + (End - One.End.GetTranslation())).Z);
				continue;
			}
			const FVector Fallback = ForwardCS * Spec.Legs[Index].Bend;
			BSGroundTwoBone(Upper, Lower, End, Target, Fallback);
			State.ShortCm = static_cast<float>((Target - End).Size() * Scale);

			const FTransform UpperAbove = Space.Get(Pose.GetParentBoneIndex(Leg.Upper)) * BodyMove;
			Pose[Leg.Upper] = Upper.GetRelativeTransform(UpperAbove);
			Pose[Leg.Upper].NormalizeRotation();
			Pose[Leg.Lower] = Lower.GetRelativeTransform(Upper);
			Pose[Leg.Lower].NormalizeRotation();
			FTransform NewEnd(EndTurn, End, One.End.GetScale3D());
			if (Leg.Align == Leg.End)
			{
				NewEnd.SetRotation((FaceTurn * NewEnd.GetRotation()).GetNormalized());
			}
			Pose[Leg.End] = NewEnd.GetRelativeTransform(Lower);
			Pose[Leg.End].NormalizeRotation();
			if (Leg.Align.IsValid() && Leg.Align != Leg.End && !FaceTurn.IsIdentity(1.e-5))
			{
				const FTransform Was = Pose[Leg.Align] * NewEnd;
				const FTransform Now((FaceTurn * Was.GetRotation()).GetNormalized(), Was.GetTranslation(), Was.GetScale3D());
				Pose[Leg.Align] = Now.GetRelativeTransform(NewEnd);
				Pose[Leg.Align].NormalizeRotation();
			}
			// the contact bone went with the end joint, whose turn is the clip's own
			State.ContactZ = static_cast<float>(ComponentToWorld.TransformPosition(One.Contact + (End - One.End.GetTranslation())).Z);
		}
	}

	FBSGroundLibrary::SolveCount.IncrementExchange();
	FBSGroundLibrary::SolveCycles.AddExchange(static_cast<int64>(FPlatformTime::Cycles64() - Started));
}
