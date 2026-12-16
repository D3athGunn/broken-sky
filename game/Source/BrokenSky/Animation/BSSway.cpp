#include "BSSway.h"
#include "BrokenSky.h"
#include "BonePose.h"
#include "BoneContainer.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

int32 FBSSwayLibrary::Mode = 1;
bool FBSSwayLibrary::bLog = false;
TAtomic<int64> FBSSwayLibrary::SolveCount(0);
TAtomic<int64> FBSSwayLibrary::SolveCycles(0);
TAtomic<int64> FBSSwayLibrary::ChainCount(0);

FBSSwayLibrary& FBSSwayLibrary::Get()
{
	static FBSSwayLibrary Library;
	if (!Library.bLoaded)
	{
		Library.Load();
	}
	return Library;
}

namespace
{
	/** A number, or a pair [first bone, last bone]; one number serves both. */
	void ReadPair(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, float& First, float& Last)
	{
		const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
		double One = 0.0;
		if (Object->TryGetArrayField(Field, Pair) && Pair->Num() >= 1)
		{
			First = static_cast<float>((*Pair)[0]->AsNumber());
			Last = static_cast<float>((*Pair)[Pair->Num() - 1]->AsNumber());
		}
		else if (Object->TryGetNumberField(Field, One))
		{
			First = Last = static_cast<float>(One);
		}
	}

	void ReadNumber(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, float& Value)
	{
		double Read = 0.0;
		if (Object->TryGetNumberField(Field, Read))
		{
			Value = static_cast<float>(Read);
		}
	}

	void ReadNames(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, TArray<FName>& Names)
	{
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Object->TryGetArrayField(Field, List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				Names.Add(FName(*Value->AsString()));
			}
		}
	}

	bool ReadCapsule(const TSharedPtr<FJsonObject>& Object, FBSSwayCapsuleSpec& Capsule)
	{
		Capsule.Name = FName(*Object->GetStringField(TEXT("name")));
		Capsule.From = FName(*Object->GetStringField(TEXT("from")));
		Capsule.To = FName(*Object->GetStringField(TEXT("to")));
		ReadNumber(Object, TEXT("radius_cm"), Capsule.RadiusCm);
		ReadNumber(Object, TEXT("drop_cm"), Capsule.DropCm);
		ReadNames(Object, TEXT("only"), Capsule.Only);
		Object->TryGetBoolField(TEXT("over"), Capsule.bOver);
		Object->TryGetBoolField(TEXT("to_tip"), Capsule.bToTip);
		Object->TryGetBoolField(TEXT("afoot"), Capsule.bAfoot);
		Object->TryGetBoolField(TEXT("riding"), Capsule.bRiding);
		return !Capsule.From.IsNone() && !Capsule.To.IsNone();
	}
}

int32 FBSSwayLibrary::Load()
{
	bLoaded = true;
	const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/sway.json"));
	FString Text;
	Root.Reset();
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		++Generation;
		Profiles.Reset();
		Settings = FBSSwaySettings();
		Root.Reset();
		UE_LOG(LogBrokenSky, Error, TEXT("Sway: %s is missing or is not JSON: cloaks, hair and tails move only as their clips move them"), *File);
		BodiesRoot.Reset();
		return 0;
	}
	// Bodies with a fit of their own (armour-001): the file may be missing; a broken one is said and left out.
	const FString BodiesFile = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("BrokenSky/Data/sway_bodies.json"));
	FString BodiesText;
	BodiesRoot.Reset();
	if (FFileHelper::LoadFileToString(BodiesText, *BodiesFile)
		&& (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BodiesText), BodiesRoot) || !BodiesRoot.IsValid()))
	{
		BodiesRoot.Reset();
		UE_LOG(LogBrokenSky, Error, TEXT("Sway: %s is not JSON: the bodies named in it sway by their skeleton's profile"), *BodiesFile);
	}
	const int32 Count = Parse();
	UE_LOG(LogBrokenSky, Display, TEXT("Sway: %d profiles from %s (mode %d)"), Count, *File, Mode);
	return Count;
}

int32 FBSSwayLibrary::SetChainNumber(const FString& Profile, const FString& Chain, const FString& Field, float First, float Last)
{
	const TSharedPtr<FJsonObject>* Listed = nullptr;
	const TSharedPtr<FJsonObject>* Body = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Chains = nullptr;
	if (!Root.IsValid() || !Root->TryGetObjectField(TEXT("profiles"), Listed) || !(*Listed)->TryGetObjectField(Profile, Body) || !(*Body)->TryGetArrayField(TEXT("chains"), Chains))
	{
		return 0;
	}
	const bool bBegins = Chain.EndsWith(TEXT("*"));
	const FString Wanted = bBegins ? Chain.LeftChop(1) : Chain;
	FString Group;
	FString Key = Field;
	Field.Split(TEXT("."), &Group, &Key);
	int32 Changed = 0;
	for (const TSharedPtr<FJsonValue>& Value : *Chains)
	{
		TSharedPtr<FJsonObject> One = Value->AsObject();
		const FString Name = One.IsValid() ? One->GetStringField(TEXT("name")) : FString();
		if (!One.IsValid() || !(bBegins ? Name.StartsWith(Wanted) : Name == Wanted))
		{
			continue;
		}
		if (!Group.IsEmpty())
		{
			const TSharedPtr<FJsonObject>* Inner = nullptr;
			if (!One->TryGetObjectField(Group, Inner))
			{
				One->SetObjectField(Group, MakeShared<FJsonObject>());
				One->TryGetObjectField(Group, Inner);
			}
			One = *Inner;
		}
		if (First == Last)
		{
			One->SetNumberField(Key, First);
		}
		else
		{
			TArray<TSharedPtr<FJsonValue>> Pair;
			Pair.Add(MakeShared<FJsonValueNumber>(First));
			Pair.Add(MakeShared<FJsonValueNumber>(Last));
			One->SetArrayField(Key, Pair);
		}
		++Changed;
	}
	if (Changed > 0)
	{
		Parse();
	}
	return Changed;
}

int32 FBSSwayLibrary::Parse()
{
	++Generation;
	Profiles.Reset();
	Settings = FBSSwaySettings();
	if (!Root.IsValid())
	{
		return 0;
	}

	const TSharedPtr<FJsonObject>* Common = nullptr;
	if (Root->TryGetObjectField(TEXT("settings"), Common))
	{
		ReadNumber(*Common, TEXT("max_step_seconds"), Settings.MaxStepSeconds);
		ReadNumber(*Common, TEXT("reset_speed_cm_s"), Settings.ResetSpeed);
		ReadNumber(*Common, TEXT("reset_after_seconds"), Settings.ResetAfterSeconds);
		ReadNumber(*Common, TEXT("fade_seconds"), Settings.FadeSeconds);
		ReadNumber(*Common, TEXT("others_within_cm"), Settings.OthersWithinCm);
		ReadNumber(*Common, TEXT("rest_cm"), Settings.RestCm);
		ReadNumber(*Common, TEXT("moving_speed_cm_s"), Settings.MovingSpeed);
		ReadNumber(*Common, TEXT("max_speed_cm_s"), Settings.MaxSpeed);
		ReadNumber(*Common, TEXT("ground_cm"), Settings.GroundCm);
		ReadNumber(*Common, TEXT("speed_seconds"), Settings.SpeedSeconds);
		(*Common)->TryGetBoolField(TEXT("others_collide"), Settings.bOthersCollide);
		int32 StartMode = Mode;
		if ((*Common)->TryGetNumberField(TEXT("mode"), StartMode) && Generation == 1)
		{
			Mode = StartMode;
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
			TSharedPtr<FBSSwayProfile, ESPMode::ThreadSafe> Profile = MakeShared<FBSSwayProfile, ESPMode::ThreadSafe>();
			Profile->Name = FName(*Entry.Key);
			ReadNames(Object, TEXT("meshes"), Profile->Meshes);
			ReadNames(Object, TEXT("skeletons"), Profile->Skeletons);

			const TArray<TSharedPtr<FJsonValue>>* Chains = nullptr;
			if (Object->TryGetArrayField(TEXT("chains"), Chains))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Chains)
				{
					const TSharedPtr<FJsonObject> One = Value->AsObject();
					if (!One.IsValid())
					{
						continue;
					}
					FBSSwayChainSpec Chain;
					Chain.Name = FName(*One->GetStringField(TEXT("name")));
					ReadNames(One, TEXT("bones"), Chain.Bones);
					ReadPair(One, TEXT("hz"), Chain.RootHz, Chain.TipHz);
					ReadPair(One, TEXT("damping"), Chain.RootDamping, Chain.TipDamping);
					ReadPair(One, TEXT("limit_deg"), Chain.RootLimitDeg, Chain.TipLimitDeg);
					ReadNumber(One, TEXT("travel"), Chain.Travel);
					ReadNumber(One, TEXT("hold"), Chain.Hold);
					ReadNumber(One, TEXT("tip_cm"), Chain.TipCm);
					ReadNumber(One, TEXT("radius_cm"), Chain.RadiusCm);
					ReadNumber(One, TEXT("rest_cm"), Chain.RestCm);
					One->TryGetBoolField(TEXT("collide"), Chain.bCollide);
					FString From;
					if (One->TryGetStringField(TEXT("collide_from"), From))
					{
						Chain.CollideFrom = FName(*From);
					}
					ReadPair(One, TEXT("weight"), Chain.RootWeight, Chain.TipWeight);
					const TSharedPtr<FJsonObject>* Stream = nullptr;
					if (One->TryGetObjectField(TEXT("stream"), Stream))
					{
						Chain.bStream = true;
						ReadNumber(*Stream, TEXT("from_cm_s"), Chain.StreamFrom);
						ReadNumber(*Stream, TEXT("full_cm_s"), Chain.StreamFull);
						ReadPair(*Stream, TEXT("under_deg"), Chain.StreamRootUnderDeg, Chain.StreamTipUnderDeg);
						ReadNumber(*Stream, TEXT("travel"), Chain.StreamTravel);
						ReadPair(*Stream, TEXT("wave_deg"), Chain.WaveRootDeg, Chain.WaveTipDeg);
						ReadNumber(*Stream, TEXT("wave_hz"), Chain.WaveHz);
						ReadNumber(*Stream, TEXT("wave_bones"), Chain.WaveBones);
						ReadNumber(*Stream, TEXT("phase"), Chain.WavePhase);
					}
					if (Chain.Bones.Num() < 1 || Chain.Bones.Num() > FBSSwaySolver::MaxBones || Profile->Chains.Num() >= 32)
					{
						UE_LOG(LogBrokenSky, Error, TEXT("Sway: chain '%s' of profile '%s' has %d bones (1 to %d, and 32 chains at most): left out"),
							*Chain.Name.ToString(), *Entry.Key, Chain.Bones.Num(), FBSSwaySolver::MaxBones);
						continue;
					}
					Profile->Chains.Add(MoveTemp(Chain));
				}
			}

			const TArray<TSharedPtr<FJsonValue>>* Capsules = nullptr;
			if (Object->TryGetArrayField(TEXT("capsules"), Capsules))
			{
				for (const TSharedPtr<FJsonValue>& Value : *Capsules)
				{
					FBSSwayCapsuleSpec Capsule;
					if (Value->AsObject().IsValid() && ReadCapsule(Value->AsObject(), Capsule))
					{
						Profile->Capsules.Add(Capsule);
					}
				}
			}
			const TSharedPtr<FJsonObject>* Back = nullptr;
			if (Object->TryGetObjectField(TEXT("rider_back"), Back))
			{
				Profile->bHasRiderBack = ReadCapsule(*Back, Profile->RiderBack);
			}
			Profiles.Add(Profile);
		}
	}

	// Bodies with a fit of their own (armour-001, the modular heroes): a body named by its mesh takes the profile it is
	// "like", chain for chain and number for number, with its own radii for the capsules named ("capsules"), capsules
	// of its own ("more_capsules"), the bone from which a chain's joints keep off the body ("collide_from") and how far
	// under level a streaming chain's root and tip stream at full speed ("stream_under_deg": the War Pig woman's cloak
	// at a gallop, armour-swap-001 F2, decision 42: its first span keeps off nothing, and streaming higher than the
	// profile's it lifts off her shoulder blades). The old bodies' capsules are as thick as
	// those bodies in their clothes; a slimmer body's cloak hangs nearer its back than such a capsule lets it rest.
	// Written by Tools/Heroes/sway_rows.py from what assets/heroes/scripts/bl_sway_fit.py measured.
	const TSharedPtr<FJsonObject>* Own = nullptr;
	if (BodiesRoot.IsValid() && BodiesRoot->TryGetObjectField(TEXT("bodies"), Own))
	{
		const int32 Listed0 = Profiles.Num();
		for (const TPair<FString, TSharedPtr<FJsonValue>> Entry : (*Own)->Values)
		{
			const TSharedPtr<FJsonObject> Object = Entry.Value->AsObject();
			FString Like;
			TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> Base;
			if (Object.IsValid() && Object->TryGetStringField(TEXT("like"), Like))
			{
				for (int32 Index = 0; Index < Listed0 && !Base.IsValid(); ++Index)
				{
					if (Profiles[Index]->Name == FName(*Like))
					{
						Base = Profiles[Index];
					}
				}
			}
			if (!Base.IsValid())
			{
				UE_LOG(LogBrokenSky, Error, TEXT("Sway: the body '%s' of sway_bodies.json is like no profile ('%s'): left out"), *Entry.Key, *Like);
				continue;
			}
			TSharedPtr<FBSSwayProfile, ESPMode::ThreadSafe> Profile = MakeShared<FBSSwayProfile, ESPMode::ThreadSafe>(*Base);
			Profile->Name = FName(*(Like + TEXT(":") + Entry.Key));
			Profile->Meshes.Reset();
			Profile->Meshes.Add(FName(*Entry.Key));
			Profile->Skeletons.Reset();
			const TSharedPtr<FJsonObject>* Radii = nullptr;
			if (Object->TryGetObjectField(TEXT("capsules"), Radii))
			{
				for (FBSSwayCapsuleSpec& Capsule : Profile->Capsules)
				{
					ReadNumber(*Radii, *Capsule.Name.ToString(), Capsule.RadiusCm);
				}
			}
			// Capsules the profile has not, this body's own (a War Pig's short tail under the cloak: armour-001; his
			// arms: armour-002).
			const TArray<TSharedPtr<FJsonValue>>* More = nullptr;
			if (Object->TryGetArrayField(TEXT("more_capsules"), More))
			{
				for (const TSharedPtr<FJsonValue>& Value : *More)
				{
					FBSSwayCapsuleSpec Capsule;
					if (Value->AsObject().IsValid() && ReadCapsule(Value->AsObject(), Capsule))
					{
						Profile->Capsules.Add(Capsule);
					}
				}
			}
			const TSharedPtr<FJsonObject>* From = nullptr;
			if (Object->TryGetObjectField(TEXT("collide_from"), From))
			{
				for (FBSSwayChainSpec& Chain : Profile->Chains)
				{
					FString Bone;
					if ((*From)->TryGetStringField(Chain.Name.ToString(), Bone))
					{
						Chain.CollideFrom = FName(*Bone);
					}
				}
			}
			const TSharedPtr<FJsonObject>* Under = nullptr;
			if (Object->TryGetObjectField(TEXT("stream_under_deg"), Under))
			{
				for (FBSSwayChainSpec& Chain : Profile->Chains)
				{
					if (Chain.bStream)
					{
						ReadPair(*Under, *Chain.Name.ToString(), Chain.StreamRootUnderDeg, Chain.StreamTipUnderDeg);
					}
				}
			}
			Profiles.Add(Profile);
		}
	}
	return Profiles.Num();
}

TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> FBSSwayLibrary::FindProfile(FName Mesh, FName Skeleton)
{
	for (const TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe>& Profile : Profiles)
	{
		if (!Mesh.IsNone() && Profile->Meshes.Contains(Mesh))
		{
			return Profile;
		}
	}
	for (const TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe>& Profile : Profiles)
	{
		if (!Skeleton.IsNone() && Profile->Skeletons.Contains(Skeleton))
		{
			return Profile;
		}
	}
	return nullptr;
}

TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> FBSSwayLibrary::FindProfileByName(FName Name)
{
	for (const TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe>& Profile : Profiles)
	{
		if (Profile->Name == Name)
		{
			return Profile;
		}
	}
	return nullptr;
}

// ---------------------------------------------------------------------------------------------------------------

void FBSSwaySolver::SetProfile(TSharedPtr<const FBSSwayProfile, ESPMode::ThreadSafe> InProfile)
{
	Profile = MoveTemp(InProfile);
	bRebind = true;
	Chains.Reset();
	Capsules.Reset();
	Stats.Reset();
	BoundChains = 0;
}

void FBSSwaySolver::Bind(const FBoneContainer& Bones)
{
	bRebind = false;
	BoundSerial = Bones.GetSerialNumber();
	BoundChains = 0;
	const int32 Count = Profile.IsValid() ? Profile->Chains.Num() : 0;
	if (Chains.Num() != Count)
	{
		Chains.SetNum(Count);
		Stats.SetNum(Count);
	}
	auto Find = [&Bones](FName Name)
	{
		const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
		return Mesh == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
	};
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FBSSwayChainSpec& Spec = Profile->Chains[Index];
		FChain& Chain = Chains[Index];
		Chain.Bones.Reset();
		Chain.bBound = true;
		for (const FName& Bone : Spec.Bones)
		{
			const FCompactPoseBoneIndex Found = Find(Bone);
			// every bone must be in this level of detail's pose, and hang on the one before it
			if (!Found.IsValid() || (Chain.Bones.Num() > 0 && Bones.GetParentBoneIndex(Found) != Chain.Bones.Last()))
			{
				Chain.bBound = false;
				break;
			}
			Chain.Bones.Add(Found);
		}
		Chain.bBound = Chain.bBound && Chain.Bones.Num() > 0 && Bones.GetParentBoneIndex(Chain.Bones[0]).IsValid();
		Chain.bHasState = false;
		Chain.CollideFrom = FMath::Max(Spec.Bones.IndexOfByKey(Spec.CollideFrom), 0);
		Stats[Index].Name = Spec.Name;
		if (Chain.bBound)
		{
			// The last bone has no child to say how long it is: it goes on as the bone before it came to it. In these
			// skeletons a child sits down its parent's own axis, so the same offset in the bone's own space is its tip.
			const FVector Step = Bones.GetRefPoseTransform(Chain.Bones.Last()).GetTranslation();
			const FVector Along = Step.GetSafeNormal(UE_SMALL_NUMBER, FVector(0.0, -1.0, 0.0));
			Chain.TipLocal = Along * (Spec.TipCm > 0.f ? static_cast<double>(Spec.TipCm) : FMath::Max(Step.Size(), 1.0));
			++BoundChains;
		}
	}
	Capsules.Reset();
	if (Profile.IsValid())
	{
		for (const FBSSwayCapsuleSpec& Spec : Profile->Capsules)
		{
			FCapsule Capsule;
			Capsule.From = Find(Spec.From);
			Capsule.To = Find(Spec.To);
			Capsule.Radius = Spec.RadiusCm;
			Capsule.bOver = Spec.bOver;
			Capsule.bAfoot = Spec.bAfoot;
			Capsule.bRiding = Spec.bRiding;
			if (Spec.Only.Num() > 0)
			{
				Capsule.Seen = 0;
				for (int32 Index = 0; Index < Count; ++Index)
				{
					Capsule.Seen |= Spec.Only.Contains(Profile->Chains[Index].Name) ? (1u << Index) : 0u;
				}
			}
			// an end on a bone of a chain is that chain's joint as it swings, and the chain does not keep off itself
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const int32 AtFrom = Chains[Index].bBound ? Profile->Chains[Index].Bones.IndexOfByKey(Spec.From) : INDEX_NONE;
				const int32 AtTo = Chains[Index].bBound ? Profile->Chains[Index].Bones.IndexOfByKey(Spec.To) : INDEX_NONE;
				if (AtFrom != INDEX_NONE)
				{
					Capsule.FromChain = Index;
					Capsule.FromJoint = AtFrom;
					Capsule.Seen &= ~(1u << Index);
				}
				if (AtTo != INDEX_NONE)
				{
					Capsule.ToChain = Index;
					Capsule.ToJoint = Spec.bToTip ? Profile->Chains[Index].Bones.Num() : AtTo;
					Capsule.Seen &= ~(1u << Index);
				}
			}
			if (Capsule.From.IsValid() && Capsule.To.IsValid() && Capsule.Seen != 0)
			{
				Capsules.Add(Capsule);
			}
		}
	}
	// a chain that carries a capsule is worked out before the others: they keep off it where it has swung to
	Order.Reset();
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const bool bCarries = Capsules.ContainsByPredicate([Index](const FCapsule& Capsule) { return Capsule.FromChain == Index || Capsule.ToChain == Index; });
			if (bCarries == (Pass == 0))
			{
				Order.Add(Index);
			}
		}
	}
}

namespace
{
	/** The pose's bones in the mesh's space, worked out when asked for and kept for the frame. */
	struct FBSSwayMeshSpace
	{
		explicit FBSSwayMeshSpace(const FCompactPose& InPose)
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

	/** A damped spring's exact step: a point at P with speed V, pulled to Target, Hz swings a second. */
	void SpringStep(FVector& P, FVector& V, const FVector& Target, float Hz, float Damping, float Dt)
	{
		const double W = 2.0 * UE_DOUBLE_PI * FMath::Max(Hz, 0.05f);
		const double Z = FMath::Clamp(static_cast<double>(Damping), 0.05, 0.98);
		const double A = W * FMath::Sqrt(1.0 - Z * Z);
		const double E = FMath::Exp(-Z * W * Dt);
		const double C = FMath::Cos(A * Dt);
		const double S = FMath::Sin(A * Dt);
		const FVector X = P - Target;
		const FVector X1 = (X * (C + Z * W / A * S) + V * (S / A)) * E;
		const FVector V1 = (V * (C - Z * W / A * S) - X * (W * W / A * S)) * E;
		P = Target + X1;
		V = V1;
	}

	struct FBSSwayHull
	{
		FVector A;
		FVector B;
		double Radius;
		/** Bit k: chain k keeps off it. Nothing: it is not there this frame (the mesh has no such part). */
		uint32 Seen;
		/** The parts that keep off it lie over it and never under (FBSSwayCapsuleSpec::bOver). */
		bool bOver;
	};
}

void FBSSwaySolver::Evaluate(FCompactPose& Pose, const FTransform& ComponentToWorld, float DeltaSeconds, const FBSSwayFrameInput& Input, const FBSSwaySettings& Settings)
{
	if (!Profile.IsValid() || Profile->Chains.Num() == 0)
	{
		return;
	}
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	if (bRebind || BoundSerial != Bones.GetSerialNumber())
	{
		Bind(Bones);
	}

	// In and out over FadeSeconds; out and at nothing, the body is the clips' alone and costs nothing here.
	const float Step = Settings.FadeSeconds > 0.f ? DeltaSeconds / Settings.FadeSeconds : 1.f;
	Weight = Input.WeightTarget > Weight ? FMath::Min(Weight + Step, Input.WeightTarget) : FMath::Max(Weight - Step, Input.WeightTarget);
	if (Weight <= 0.f || BoundChains == 0 || (Input.LiveChains & ((1ull << Chains.Num()) - 1ull)) == 0)
	{
		bHasPrev = false;
		for (FChain& Chain : Chains)
		{
			Chain.bHasState = false;
		}
		return;
	}

	const uint64 Started = FPlatformTime::Cycles64();
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, Settings.MaxStepSeconds);
	const FVector Location = ComponentToWorld.GetLocation();
	const FQuat Facing = ComponentToWorld.GetRotation();
	const double Scale = FMath::Max(static_cast<double>(ComponentToWorld.GetMaximumAxisScale()), 0.01);

	// A body put somewhere else (a teleport, a seat taken, a level's start) does not throw its parts: they start at rest.
	bool bReset = Input.bReset || !bHasPrev || DeltaSeconds > Settings.ResetAfterSeconds;
	FVector Travel = FVector::ZeroVector;
	if (bHasPrev && DeltaSeconds > UE_SMALL_NUMBER)
	{
		Travel = Location - PrevLocation;
		const double Speed = Travel.Size() / DeltaSeconds;
		bReset = bReset || Speed > Settings.ResetSpeed;
		if (Speed > Settings.MovingSpeed * Scale)
		{
			LastMoving = SimTime + Dt;
		}
	}
	if (DeltaSeconds > UE_SMALL_NUMBER || !bHasPrev)
	{
		PrevLocation = Location;
	}
	const bool bHadPrev = bHasPrev;
	bHasPrev = true;
	SimTime += Dt;

	// The wind of the body's own travel over the ground, evened out: the stream reads it. A body put somewhere else
	// keeps the wind it had (a rider who is moved a step does not drop his cloak for a moment).
	if (!bHadPrev)
	{
		Wind = FVector::ZeroVector;
	}
	else if (!bReset && DeltaSeconds > UE_SMALL_NUMBER)
	{
		const FVector Now(Travel.X / DeltaSeconds, Travel.Y / DeltaSeconds, 0.0);
		Wind = FMath::Lerp(Wind, Now, 1.0 - FMath::Exp(-static_cast<double>(Dt) / FMath::Max(static_cast<double>(Settings.SpeedSeconds), 0.01)));
	}
	const double WindSpeed = Wind.Size() / Scale;
	const FVector Back = WindSpeed > 1.0 ? -Wind.GetSafeNormal() : FVector::ZeroVector;
	const FVector Aside = Back ^ FVector::UpVector;
	const FVector Down(0.0, 0.0, -1.0);
	if (bReset)
	{
		Travel = FVector::ZeroVector;
		LastMoving = SimTime;
	}

	FBSSwayMeshSpace Space(Pose);

	// The body's capsules in the world, from the clip's pose of this frame; one on a chain's bones goes to where the
	// chain has swung once the chain is worked out (below), and is there only if the mesh has that part.
	TArray<FBSSwayHull, TInlineAllocator<16>> Hulls;
	if (Input.bCollide)
	{
		auto Has = [this, &Input](int32 Chain) { return Chain == INDEX_NONE || (Chains[Chain].bBound && (Input.LiveChains & (1u << Chain))); };
		for (const FCapsule& Capsule : Capsules)
		{
			// (a capsule that is left out stays in the list with no chain seeing it: the hulls keep the capsules' order)
			const bool bThere = Has(Capsule.FromChain) && Has(Capsule.ToChain) && !(Capsule.bAfoot && Input.bRiding)
				&& !(Capsule.bRiding && !Input.bRiding);
			Hulls.Add({ ComponentToWorld.TransformPosition(Space.Get(Capsule.From).GetLocation()),
				ComponentToWorld.TransformPosition(Space.Get(Capsule.To).GetLocation()), Capsule.Radius * Scale,
				bThere ? Capsule.Seen : 0u, Capsule.bOver });
		}
		for (const FBSSwayWorldCapsule& Capsule : Input.ExtraCapsules)
		{
			Hulls.Add({ Capsule.A, Capsule.B, static_cast<double>(Capsule.Radius), 0xffffffffu, false });
		}
	}
	const bool bGround = Input.bCollide && Input.bHasGround && Settings.GroundCm >= 0.f;
	const double Floor = Input.GroundZ + Settings.GroundCm * Scale;

	int32 Solved = 0;
	for (int32 Slot = 0; Slot < Order.Num(); ++Slot)
	{
		const int32 Index = Order[Slot];
		const uint32 Bit = 1u << Index;
		FChain& Chain = Chains[Index];
		FBSSwayChainStats& Stat = Stats[Index];
		const FBSSwayChainSpec& Spec = Profile->Chains[Index];
		if (!Chain.bBound || !(Input.LiveChains & (1u << Index)))
		{
			Chain.bHasState = false;
			Stat.bLive = false;
			continue;
		}
		const int32 Count = Chain.Bones.Num();

		// Where the clip has the chain's joints, in the world: X[0] is the root's joint, X[Count] the tip.
		FVector X[MaxBones + 1];
		FQuat Clip[MaxBones];
		for (int32 Bone = 0; Bone < Count; ++Bone)
		{
			const FTransform& InMesh = Space.Get(Chain.Bones[Bone]);
			Clip[Bone] = InMesh.GetRotation();
			X[Bone] = ComponentToWorld.TransformPosition(InMesh.GetLocation());
		}
		X[Count] = ComponentToWorld.TransformPosition(Space.Get(Chain.Bones[Count - 1]).TransformPosition(Chain.TipLocal));

		bool bStart = bReset || !Chain.bHasState;
		if (!bStart)
		{
			for (int32 Bone = 0; Bone < Count; ++Bone)
			{
				if (Chain.P[Bone].ContainsNaN() || Chain.V[Bone].ContainsNaN())
				{
					bStart = true;
				}
			}
		}
		// Where each bone rests. Without weight and below the stream's speed: where the clip points it, and all is as
		// the clip has it. Weight turns it towards straight down. At speed the stream takes it: a line behind the body
		// in the wind of its travel, so many degrees under level, with a wave running down the chain.
		const float Stream = Spec.bStream && WindSpeed > Spec.StreamFrom
			? static_cast<float>(FMath::SmoothStep(static_cast<double>(Spec.StreamFrom), static_cast<double>(FMath::Max(Spec.StreamFull, Spec.StreamFrom + 1.f)), WindSpeed)) : 0.f;
		FVector ClipWay[MaxBones];
		FVector RestWay[MaxBones];
		double Lengths[MaxBones];
		FVector Rest[MaxBones + 1];
		Rest[0] = X[0];
		for (int32 Bone = 0; Bone < Count; ++Bone)
		{
			const float Along = Count > 1 ? static_cast<float>(Bone) / static_cast<float>(Count - 1) : 1.f;
			const FVector Segment = X[Bone + 1] - X[Bone];
			Lengths[Bone] = Segment.Size();
			ClipWay[Bone] = Lengths[Bone] < 0.01 ? (Bone > 0 ? ClipWay[Bone - 1] : Down) : Segment / Lengths[Bone];
			FVector Way = ClipWay[Bone];
			const double Heavy = FMath::Clamp(static_cast<double>(FMath::Lerp(Spec.RootWeight, Spec.TipWeight, Along)), 0.0, 1.0);
			if (Heavy > 0.0)
			{
				Way = (Way * (1.0 - Heavy) + Down * Heavy).GetSafeNormal(UE_SMALL_NUMBER, ClipWay[Bone]);
			}
			if (Stream > 0.f)
			{
				const double Beat = 2.0 * UE_DOUBLE_PI * (Spec.WaveHz * SimTime - Bone / FMath::Max(static_cast<double>(Spec.WaveBones), 0.5) + Spec.WavePhase);
				const double Gust = 0.8 + 0.2 * FMath::Sin(2.0 * UE_DOUBLE_PI * (0.31 * SimTime + 3.0 * Spec.WavePhase));
				const double Swell = FMath::Lerp(Spec.WaveRootDeg, Spec.WaveTipDeg, Along) * Gust;
				const double Under = FMath::DegreesToRadians(FMath::Lerp(Spec.StreamRootUnderDeg, Spec.StreamTipUnderDeg, Along) + Swell * FMath::Sin(Beat));
				const double Sideways = FMath::DegreesToRadians(0.4 * Swell * FMath::Sin(0.55 * Beat + 1.9));
				const FVector Streaming = (Back * FMath::Cos(Under) + Down * FMath::Sin(Under) + Aside * FMath::Sin(Sideways)).GetSafeNormal(UE_SMALL_NUMBER, Way);
				Way = (Way * (1.0 - Stream) + Streaming * Stream).GetSafeNormal(UE_SMALL_NUMBER, Streaming);
			}
			RestWay[Bone] = Way;
			Rest[Bone + 1] = Rest[Bone] + Way * Lengths[Bone];
		}

		if (bStart)
		{
			for (int32 Bone = 0; Bone < Count; ++Bone)
			{
				Chain.P[Bone] = Rest[Bone + 1];
				Chain.V[Bone] = FVector::ZeroVector;
			}
			Chain.PrevAnchor = X[0];
			Chain.PrevTip = Rest[Count];
			Chain.bHasState = true;
			Chain.LastSwing = SimTime;
		}
		// The share of the body's travel the part does not feel: it is carried along. From here on the points' speeds
		// are speeds against that carrying, and so is every speed they are compared with. In the stream the wind
		// holds the part where it rests already, so the share it feels goes to the stream's own.
		FVector Carried = FVector::ZeroVector;
		if (!bStart && Dt > 0.f)
		{
			Carried = Travel * (1.0 - FMath::Clamp(static_cast<double>(FMath::Lerp(Spec.Travel, Spec.StreamTravel, Stream)), 0.0, 1.0));
			for (int32 Bone = 0; Bone < Count; ++Bone)
			{
				Chain.P[Bone] += Carried;
			}
		}

		FQuat Turned[MaxBones];
		FQuat AboveTurned = FQuat::Identity;
		FQuat AboveOff = FQuat::Identity;
		FVector Above = X[0];
		FVector AboveSpeed = Dt > 0.f ? (X[0] - Chain.PrevAnchor - Carried) / Dt : FVector::ZeroVector;
		float Deep = 0.f;
		bool bAtLimit = false;
		bool bHeldOff = false;
		const double Thick = Spec.RadiusCm * Scale;
		for (int32 Bone = 0; Bone < Count; ++Bone)
		{
			const float Along = Count > 1 ? static_cast<float>(Bone) / static_cast<float>(Count - 1) : 1.f;
			const double Length = Lengths[Bone];
			if (Length < 0.01)
			{
				Turned[Bone] = AboveTurned;
				Chain.P[Bone] = Above;
				Chain.V[Bone] = AboveSpeed;
				continue;
			}
			// Wanted: where the bone rests (the cone is about it, the spring pulls to it); the clip's own direction is
			// what the bone is turned from when it is written to the pose.
			const FVector Wanted = RestWay[Bone];
			FVector& P = Chain.P[Bone];
			FVector& V = Chain.V[Bone];
			if (Dt > 0.f && !bStart)
			{
				const FVector Hanging = Above + AboveOff.RotateVector(Wanted) * Length;
				const FVector Target = FMath::Lerp(Hanging, Rest[Bone + 1], FMath::Clamp(static_cast<double>(Spec.Hold), 0.0, 1.0));
				SpringStep(P, V, Target, FMath::Lerp(Spec.RootHz, Spec.TipHz, Along), FMath::Lerp(Spec.RootDamping, Spec.TipDamping, Along), Dt);
			}

			// the bone keeps its length
			FVector Direction = (P - Above).GetSafeNormal(UE_SMALL_NUMBER, Wanted);

			// it stays within its cone about the direction it rests in: stopped hard at the edge
			const double Limit = FMath::DegreesToRadians(static_cast<double>(FMath::Lerp(Spec.RootLimitDeg, Spec.TipLimitDeg, Along)));
			auto KeepWithin = [&](double Widest)
			{
				const double Angle = FMath::Acos(FMath::Clamp(Wanted | Direction, -1.0, 1.0));
				if (Angle > Widest)
				{
					const FVector Axis = (Wanted ^ Direction).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
					Direction = FQuat(Axis, Widest).RotateVector(Wanted);
					const FVector Outward = (Axis ^ Direction).GetSafeNormal();
					const double Leaving = (V - AboveSpeed) | Outward;
					if (Leaving > 0.0)
					{
						V -= Outward * Leaving;
					}
					bAtLimit = true;
				}
			};
			KeepWithin(Limit);

			// It keeps off the body, and the body wins over the cone: where the clip itself lays the part into a leg or
			// into the mount (a dismount swings the cloak through the horse), the bone may stand up to twice its limit
			// off the clip to stay out. Twice round, because the length pulls the joint back in.
			if (Spec.bCollide && Bone >= Chain.CollideFrom && (Hulls.Num() > 0 || bGround))
			{
				bool bPushedAtAll = false;
				for (int32 Pass = 0; Pass < 3; ++Pass)
				{
					bool bPushed = false;
					P = Above + Direction * Length;
					for (const FBSSwayHull& Hull : Hulls)
					{
						if (!(Hull.Seen & Bit))
						{
							continue;
						}
						const double Keep = Hull.Radius + Thick;
						FVector Nearest = FMath::ClosestPointOnSegment(P, Hull.A, Hull.B);
						FVector Off = P - Nearest;
						double Squared = Off.SizeSquared();
						if (Squared >= FMath::Square(Keep + Length))
						{
							continue;
						}
						// The joint first, as ever. If it is clear, the bone's whole length: the cloth between two
						// joints may not pass through a leg or a tail either. The joint is then moved by as much more
						// as the place that touches is nearer the joint above (which is where that one's bone put it).
						double Share = 1.0;
						if (Squared >= Keep * Keep)
						{
							FVector OnBone;
							FVector OnHull;
							FMath::SegmentDistToSegmentSafe(Above, P, Hull.A, Hull.B, OnBone, OnHull);
							Share = FVector::Dist(OnBone, Above) / Length;
							Off = OnBone - OnHull;
							Squared = Off.SizeSquared();
							if (Share < 0.3 || Squared >= Keep * Keep)
							{
								continue;
							}
							Nearest = OnHull;
						}
						const double Distance = FMath::Sqrt(Squared);
						FVector Out = Distance > 0.01 ? Off / Distance : -Wanted;
						FVector Move = Out * (Keep - Distance);
						if (Hull.bOver)
						{
							// a capsule the part lies over (a tail under a cape): found under it, it is put back over it
							const FVector Axis = (Hull.B - Hull.A).GetSafeNormal();
							const FVector Over = (FVector::UpVector - Axis * (FVector::UpVector | Axis)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
							const double Height = Off | Over;
							if (Height < 0.0)
							{
								Out = Distance > 0.01 ? (Off - Over * (2.0 * Height)) / Distance : Over;
								Move = Over * (-2.0 * Height) + Out * (Keep - Distance);
							}
						}
						P += Move / Share;
						const double Inward = V | Out;
						if (Inward < 0.0)
						{
							V -= Out * Inward;
						}
						bPushed = true;
					}
					if (bGround && P.Z < Floor)
					{
						// the ground the body stands on: the part lies on it
						P.Z = Floor;
						V.Z = FMath::Max(V.Z, 0.0);
						bPushed = true;
					}
					if (!bPushed)
					{
						break;
					}
					bPushedAtAll = true;
					bHeldOff = true;
					Direction = (P - Above).GetSafeNormal(UE_SMALL_NUMBER, Wanted);
				}
				if (bPushedAtAll)
				{
					KeepWithin(FMath::Min(Limit * 2.0, UE_DOUBLE_PI * 0.5));
				}
			}
			P = Above + Direction * Length;

			// along the bone it moves as the joint above it does
			V -= Direction * ((V - AboveSpeed) | Direction);
			const double Fast = V.Size();
			const double Fastest = Settings.MaxSpeed * Scale;
			if (Fast > Fastest)
			{
				V *= Fastest / Fast;
			}

			// how deep in the body the joint ended, the limits having had their say (asked for by tests only)
			for (int32 Hull_ = 0; Input.bWatched && Spec.bCollide && Bone >= Chain.CollideFrom && Hull_ < Hulls.Num(); ++Hull_)
			{
				const FBSSwayHull& Hull = Hulls[Hull_];
				if (Hull.Seen & Bit)
				{
					const double Inside = Hull.Radius - FVector::Dist(P, FMath::ClosestPointOnSegment(P, Hull.A, Hull.B));
					Deep = FMath::Max(Deep, static_cast<float>(Inside / Scale));
				}
			}

			AboveOff = FQuat::FindBetweenNormals(Wanted, Direction);
			AboveTurned = FQuat::FindBetweenNormals(ClipWay[Bone], Direction);
			Turned[Bone] = AboveTurned;
			Above = P;
			AboveSpeed = V;
		}

		// ---- what it did, for tests
		const FVector ClipLine = X[Count] - X[0];
		const FVector SwungLine = Chain.P[Count - 1] - X[0];
		const float Lag = static_cast<float>(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(ClipLine.GetSafeNormal() | SwungLine.GetSafeNormal(), -1.0, 1.0))));
		const float Offset = static_cast<float>(FVector::Dist(Chain.P[Count - 1], X[Count]) / Scale);
		const float Under = static_cast<float>(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-SwungLine.GetSafeNormal().Z, -1.0, 1.0))));
		if (Dt > 0.f)
		{
			// Against where it rests: the clip's place, or with weight or in the stream the place those give it.
			const float FromRest = static_cast<float>(FVector::Dist(Chain.P[Count - 1], Rest[Count]) / Scale);
			const FVector TipSpeed = (Rest[Count] - Chain.PrevTip - Carried) / Dt;
			const float Against = static_cast<float>((Chain.V[Count - 1] - TipSpeed).Size() / Scale);
			// The swing left in it: how far it is from its place of rest, with how far its speed against that place
			// would still carry it. Held off its place by the body (a cloak lying on the mount's back), the speed alone.
			const float Carry = Against / (2.f * UE_PI * FMath::Max(Spec.TipHz, 0.05f));
			Stat.SwingCm = bHeldOff ? Carry : FMath::Sqrt(FromRest * FromRest + Carry * Carry);
			Stat.bAtRest = Stat.SwingCm < (Spec.RestCm > 0.f ? Spec.RestCm : Settings.RestCm);
			if (!Stat.bAtRest)
			{
				Chain.LastSwing = SimTime;
			}
			Chain.PrevAnchor = X[0];
			Chain.PrevTip = Rest[Count];
			++Stat.Frames;
			Stat.FramesAtLimit += bAtLimit ? 1 : 0;
		}
		if (Input.bMarkStats || !Stat.bLive)
		{
			Stat.UnderMinDeg = Under;
			Stat.UnderMaxDeg = Under;
		}
		if (Input.bMarkStats)
		{
			Stat.LagMaxDeg = 0.f;
			Stat.OffsetMaxCm = 0.f;
			Stat.DeepMaxCm = 0.f;
			Stat.Frames = 0;
			Stat.FramesAtLimit = 0;
		}
		Stat.bLive = true;
		Stat.LagDeg = Lag;
		Stat.OffsetCm = Offset;
		Stat.DeepCm = Deep;
		Stat.UnderDeg = Under;
		Stat.UnderMinDeg = FMath::Min(Stat.UnderMinDeg, Under);
		Stat.UnderMaxDeg = FMath::Max(Stat.UnderMaxDeg, Under);
		Stat.Stream = Stream;
		Stat.Speed = static_cast<float>(WindSpeed);
		Stat.TipUpCm = Input.bHasGround ? static_cast<float>((Chain.P[Count - 1].Z - Input.GroundZ) / Scale) : 0.f;
		Stat.LagMaxDeg = FMath::Max(Stat.LagMaxDeg, Lag);
		Stat.OffsetMaxCm = FMath::Max(Stat.OffsetMaxCm, Offset);
		Stat.DeepMaxCm = FMath::Max(Stat.DeepMaxCm, Deep);

		// a capsule on this chain's bones goes to where the chain has swung: the chains after it keep off it there
		for (int32 Carried_ = 0; Carried_ < Capsules.Num() && Hulls.Num() >= Capsules.Num(); ++Carried_)
		{
			const FCapsule& Capsule = Capsules[Carried_];
			if (Capsule.FromChain == Index)
			{
				Hulls[Carried_].A = Capsule.FromJoint == 0 ? X[0] : Chain.P[FMath::Min(Capsule.FromJoint, Count) - 1];
			}
			if (Capsule.ToChain == Index)
			{
				Hulls[Carried_].B = Capsule.ToJoint == 0 ? X[0] : Chain.P[FMath::Min(Capsule.ToJoint, Count) - 1];
			}
		}
		Stat.StoodFor = static_cast<float>(SimTime - LastMoving);
		Stat.RestFor = static_cast<float>(SimTime - Chain.LastSwing);
		Stat.RestAfterStop = static_cast<float>(FMath::Max(Chain.LastSwing - LastMoving, 0.0));

		// ---- onto the pose: each bone turned from the clip's direction to the swung one, in the mesh's space
		FQuat AboveInMesh = Space.Get(Pose.GetParentBoneIndex(Chain.Bones[0])).GetRotation();
		for (int32 Bone = 0; Bone < Count; ++Bone)
		{
			const FQuat InMesh = (Facing.Inverse() * Turned[Bone] * Facing) * Clip[Bone];
			FQuat Local = AboveInMesh.Inverse() * InMesh;
			FTransform& Out = Pose[Chain.Bones[Bone]];
			if (Weight < 1.f)
			{
				Local = FQuat::Slerp(Out.GetRotation(), Local, Weight);
			}
			Local.Normalize();
			Out.SetRotation(Local);
			AboveInMesh = InMesh;
		}
		++Solved;
	}

	FBSSwayLibrary::SolveCount.IncrementExchange();
	FBSSwayLibrary::ChainCount.AddExchange(Solved);
	FBSSwayLibrary::SolveCycles.AddExchange(static_cast<int64>(FPlatformTime::Cycles64() - Started));
}
