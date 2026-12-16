#include "BSGroundLine.h"
#include "BrokenSky.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"

static TAutoConsoleVariable<int32> CVarGroundOnWorker(TEXT("bs.GroundOnWorker"), 1,
	TEXT("On a client joined to a server, the ground under other machines' bodies is asked for: 1 on the thread that makes their pose; 0 on the game thread, as before 14 Dec 2026 (for a measure); 2 both ways, compared (BSGroundCost says what differed)."));

TAtomic<int64> FBSGroundLine::WorkerTraces(0);
TAtomic<int64> FBSGroundLine::WorkerCycles(0);
TAtomic<int64> FBSGroundLine::WorkerBodies(0);
TAtomic<int64> FBSGroundLine::WorkerFar(0);

namespace
{
	FCriticalSection GroundTallyLock;
	TMap<uint32, FBSGroundLine::FTally> GroundTally;
}

int32 FBSGroundLine::OnWorker()
{
	return CVarGroundOnWorker.GetValueOnGameThread();
}

namespace
{
	/** A spring without swing: Value goes to Target and is four fifths of the way there after Seconds. */
	void BSGroundFollow(float& Value, float& Speed, float Target, float Seconds, float Dt)
	{
		if (Seconds <= KINDA_SMALL_NUMBER)
		{
			Value = Target;
			Speed = 0.f;
			return;
		}
		const float W = 3.f / Seconds;
		const float E = FMath::Exp(-W * Dt);
		const float X = Value - Target;
		const float T = (Speed + W * X) * Dt;
		Speed = (Speed - W * T) * E;
		Value = Target + (X + T) * E;
	}
}

void FBSGroundLine::AskBodyLine(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, const FVector& Right, float Scale, int32& Traces)
{
	const UWorld* World = Frame.World;
	const FVector Origin = Frame.ToWorld.GetLocation();
	const FVector& Forward = Frame.Forward;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSGroundLine), false);
	Params.AddIgnoredActor(Frame.BodyId);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);

	// The simple collision: what the capsule walks on. A flight of stairs with a ramp for its collision is one slope here.
	auto Height = [&](const FVector& At, double Slack, double& OutZ)
	{
		// a told flight of stairs: the line through its treads' middles (its collision ramp need not lie on them)
		double Tread = 0.0;
		double Line = 0.0;
		if (Frame.Stairs && Frame.Stairs->StairAt(At, Origin.Z, Slack + Settings.TraceDownCm, Tread, Line))
		{
			OutZ = Line - Origin.Z;
			return true;
		}
		FHitResult Hit;
		++Traces;
		if (World->LineTraceSingleByObjectType(Hit, At + FVector(0.0, 0.0, Slack + Settings.TraceUpCm), At - FVector(0.0, 0.0, Slack + Settings.TraceDownCm), Solid, Params)
			&& !Hit.bStartPenetrating && Hit.ImpactNormal.Z > 0.5)
		{
			OutZ = Hit.ImpactPoint.Z - Origin.Z;
			return true;
		}
		return false;
	};

	const int32 Count = FMath::Max(Spec.Samples, 2);
	double SumX = 0.0;
	double SumZ = 0.0;
	double SumXX = 0.0;
	double SumXZ = 0.0;
	int32 Found = 0;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double X = Spec.SpanCm * Scale * (static_cast<double>(Index) / (Count - 1) - 0.5);
		double Z = 0.0;
		if (Height(Origin + Forward * X, FMath::Abs(X) * 1.2, Z))
		{
			SumX += X;
			SumZ += Z;
			SumXX += X * X;
			SumXZ += X * Z;
			++Found;
		}
	}
	const double Spread = Found * SumXX - SumX * SumX;
	if (Found >= 2 && Spread > 1.0)
	{
		RawA = static_cast<float>((Found * SumXZ - SumX * SumZ) / Spread);
		RawC = static_cast<float>((SumZ - RawA * SumX) / Found) + Spec.SoleBiasCm;
	}
	else if (Found == 1)
	{
		RawC = static_cast<float>(SumZ - RawA * SumX) + Spec.SoleBiasCm;
	}
	const double Side = Spec.HalfWidthCm * Scale;
	double Left = 0.0;
	double Rightward = 0.0;
	if (Side > 1.0 && Height(Origin - Right * Side, Side * 1.2, Left) && Height(Origin + Right * Side, Side * 1.2, Rightward))
	{
		RawB = static_cast<float>((Rightward - Left) / (2.0 * Side));
	}
	else
	{
		RawB = 0.f;
	}
}

void FBSGroundLine::AskFeet(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, TConstArrayView<FBSGroundLegState> Legs, const FVector& Right, float Scale, const FBSGroundInput& Last, bool bFresh, int32& Traces)
{
	const UWorld* World = Frame.World;
	const FTransform& ComponentToWorld = Frame.ToWorld;
	const FVector& Forward = Frame.Forward;
	const float DeltaSeconds = Frame.Seconds;
	const FVector Origin = ComponentToWorld.GetLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BSGroundFeet), Settings.bFeetComplex);
	Params.AddIgnoredActor(Frame.BodyId);
	for (const uint32 Rig : Frame.RigIds)
	{
		Params.AddIgnoredActor(Rig);
	}
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	// the body's turn as the worker last had it: a foot goes a share of the way with it (FBSGroundProfile::LegLeanShare)
	const FQuat Turn = FBSGroundSolver::BodyTurn(ComponentToWorld.InverseTransformVectorNoScale(Forward), ComponentToWorld.InverseTransformVectorNoScale(Right),
		Last.BodyA * Last.Weight, (Last.BodyB + Last.LeanB) * Last.Weight);
	const bool bLook = !bFresh && bPoseXfKnown && DeltaSeconds > 1.e-4f;
	Hits.SetNum(Spec.Legs.Num() * 2);
	for (int32 Index = 0; Index < Spec.Legs.Num(); ++Index)
	{
		Hits[Index * 2] = FBSGroundHit();
		Hits[Index * 2 + 1] = FBSGroundHit();
		if (!Legs.IsValidIndex(Index) || !Legs[Index].bKnown)
		{
			continue;
		}
		// Where the foot will be this frame, in the world: where it was a frame ago, and on as it was going there. (In the
		// world, not in the mesh's space: a foot that stands is still in the world however long the frame is.)
		const FBSGroundLegState& State = Legs[Index];
		const FVector Shifted = State.ClipContact + FBSGroundSolver::LegShift(Spec, State.ClipContact, Turn, Last.FeetWeight);
		FVector Foot = ComponentToWorld.TransformPosition(Shifted);
		FVector Travel = FVector::ZeroVector;
		if (bLook && State.Seconds > 1.e-4f)
		{
			const FVector Was = PoseXf[0].TransformPosition(Shifted);
			const FVector Before = PoseXf[1].TransformPosition(State.PrevClipContact + FBSGroundSolver::LegShift(Spec, State.PrevClipContact, Turn, Last.FeetWeight));
			Travel = ((Was - Before) * FMath::Clamp(DeltaSeconds / State.Seconds, 0.f, 4.f)).GetClampedToMaxSize(80.0);
			Foot = Was + Travel;
		}
		// a foot that swings looks ahead along its way over the ground, so it is up before it reaches a riser; a foot
		// that comes down to stand looks under itself
		FVector Look = FVector::ZeroVector;
		if (bLook)
		{
			const float Lifted = FMath::SmoothStep(State.SoleCm + 2.5f, State.SoleCm + 9.f, static_cast<float>(State.ClipContact.Z));
			const FVector Speed = Travel / DeltaSeconds;
			Look = Speed.GetSafeNormal2D() * (Lifted * FMath::Min(static_cast<float>(Speed.Size2D()) * Settings.FootLookSeconds, Settings.FootLookMaxCm * Scale));
		}
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const FVector At = Foot + Forward * ((Side == 0 ? Spec.Legs[Index].HeelCm : Spec.Legs[Index].BallCm) * Scale) + (Side == 1 ? Look : FVector::ZeroVector);
			const double Along = (At.X - Origin.X) * Forward.X + (At.Y - Origin.Y) * Forward.Y;
			const double Across = (At.X - Origin.X) * Right.X + (At.Y - Origin.Y) * Right.Y;
			const double Line = Origin.Z + Told.PlaneC + Told.PlaneA * Along + Told.PlaneB * Across;
			// a told flight of stairs: the tread under the point (no trace finds it)
			double Tread = 0.0;
			double StairLine = 0.0;
			if (Frame.Stairs && Frame.Stairs->StairAt(At, Line, Settings.TraceDownCm, Tread, StairLine))
			{
				FBSGroundHit& Out = Hits[Index * 2 + Side];
				Out.bHit = true;
				Out.Point = FVector(At.X, At.Y, Tread);
				Out.Normal = FVector::UpVector;
				continue;
			}
			FHitResult Hit;
			++Traces;
			if (World->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Line + Settings.TraceUpCm), FVector(At.X, At.Y, Line - Settings.TraceDownCm), Solid, Params) && !Hit.bStartPenetrating)
			{
				FBSGroundHit& Out = Hits[Index * 2 + Side];
				Out.bHit = true;
				Out.Point = Hit.ImpactPoint;
				Out.Normal = Hit.ImpactNormal;
			}
		}
	}
}

void FBSGroundLine::TakeFloor(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, const FVector& Right)
{
	// The far fit: the floor the capsule found under itself, no trace of ours. A floor that no longer lies under the
	// body is not taken (the fit fades out on the line it had), and the height is held to what a trace of the near fit
	// could have found.
	if (!Frame.bFloor || Frame.FloorNormal.Z <= 0.5)
	{
		return;
	}
	const FVector Origin = Frame.ToWorld.GetLocation();
	const FVector& Normal = Frame.FloorNormal;
	const FVector& Forward = Frame.Forward;
	RawA = static_cast<float>(-(Normal.X * Forward.X + Normal.Y * Forward.Y) / Normal.Z);
	RawB = static_cast<float>(-(Normal.X * Right.X + Normal.Y * Right.Y) / Normal.Z);
	const double Under = Frame.FloorPoint.Z - (Normal.X * (Origin.X - Frame.FloorPoint.X) + Normal.Y * (Origin.Y - Frame.FloorPoint.Y)) / Normal.Z;
	RawC = static_cast<float>(Under - Origin.Z) + Spec.SoleBiasCm;
	if (Frame.bFloorHeld)
	{
		RawC = FMath::Clamp(RawC, -Settings.TraceDownCm, Settings.TraceUpCm);
	}
}

void FBSGroundLine::Forget()
{
	bPlaneKnown = false;
	Hits.Reset();
}

void FBSGroundLine::LetGo(float Seconds)
{
	bPlaneKnown = false;
	bPoseXfKnown = false;
	Told.ClimbShare = FMath::FInterpTo(Told.ClimbShare, 1.f, Seconds, 4.f);
	Told.StrideShare = 1.f;
}

int32 FBSGroundLine::Step(const FBSGroundFrame& Frame, const FBSGroundProfile& Spec, const FBSGroundSettings& Settings, TConstArrayView<FBSGroundLegState> Legs, FBSGroundInput& Input)
{
	const bool bGameThread = IsInGameThread();
	const FTransform& ComponentToWorld = Frame.ToWorld;
	const FVector Origin = ComponentToWorld.GetLocation();
	const FVector& Forward = Frame.Forward;
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	const float Scale = FMath::Max(static_cast<float>(ComponentToWorld.GetScale3D().Z), 0.01f);
	const float Yaw = Frame.Yaw;
	const float DeltaSeconds = Frame.Seconds;
	const bool bFeet = Frame.bFeet;

	const bool bReset = !bPlaneKnown || Frame.bWasOff || FVector::DistSquared(Origin, LastOrigin) > FMath::Square(Settings.ResetSpeed * FMath::Max(DeltaSeconds, 0.005f));
	// A body that stands is asked for once: the ground under it does not change.
	// (its feet too: a body that stood before its legs were found would keep empty answers for good)
	bool bFeetKnown = !bFeet;
	for (const FBSGroundLegState& Leg : Legs)
	{
		bFeetKnown = bFeetKnown || Leg.bKnown;
	}
	// ... and whose feet stand too: after a stop the clips still carry the feet to where they will stand for a fifth of a
	// second, and on real steps a foot then stood on the answer of the frame the capsule stopped in (the comb, 22 Nov:
	// 10 cm inside a step's edge for as long as the hero stood there).
	// GROUND7 (the reviewer, 22 Nov): told by how far a foot is from where the ground was asked for, over the ground. By
	// what it moved in one frame (0.3 cm), a foot that slid 0.2 cm a frame crossed a step's edge unasked, and a foot
	// that only bobbed up and down in an idle clip was asked for every frame.
	bool bFeetMove = false;
	int32 LegAt = 0;
	for (const FBSGroundLegState& Leg : Legs)
	{
		const bool bByPlace = Settings.Comb7 > 0.f && AskedContacts.IsValidIndex(LegAt);
		bFeetMove = bFeetMove || (bFeet && Leg.bKnown && (bByPlace
			? FVector::DistSquared2D(Leg.ClipContact, AskedContacts[LegAt]) > FMath::Square(0.5)
			: FVector::DistSquared(Leg.ClipContact, Leg.PrevClipContact) > FMath::Square(0.3)));
		++LegAt;
	}
	const bool bStill = !bReset && !bFeetMove && bFeetAsked == (bFeet && bFeetKnown) && FVector::DistSquared(Origin, AskedOrigin) < 0.25 && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, AskedYaw)) < 0.2f;
	bool bAsk = !bStill;
	int32 Traces = 0;
	if (bAsk && !bReset)
	{
		bAsk = Frame.bTurn;
	}
	if (bAsk)
	{
		const uint64 Started = FPlatformTime::Cycles64();
		if (bFeet)
		{
			AskBodyLine(Frame, Spec, Settings, Right, Scale, Traces);
			(bGameThread ? FBSGroundLibrary::TraceBodies : WorkerBodies).IncrementExchange();
		}
		else
		{
			TakeFloor(Frame, Spec, Settings, Right);
			(bGameThread ? FBSGroundLibrary::FarCount : WorkerFar).IncrementExchange();
		}
		if (bReset)
		{
			Told.PlaneA = RawA;
			Told.PlaneB = RawB;
			Told.PlaneC = RawC;
			SpeedA = SpeedB = 0.f;
			WorldC = LastGround = Origin.Z + RawC;
			RateC = 0.f;
			bPlaneKnown = true;
		}
		if (bFeet)
		{
			AskFeet(Frame, Spec, Settings, Legs, Right, Scale, Input, bReset, Traces);
		}
		else
		{
			Hits.Reset();
		}
		bFeetAsked = bFeet && bFeetKnown;
		AskedOrigin = Origin;
		AskedYaw = Yaw;
		AskedContacts.Reset();
		for (const FBSGroundLegState& Leg : Legs)
		{
			AskedContacts.Add(Leg.ClipContact);
		}
		(bGameThread ? FBSGroundLibrary::TraceCount : WorkerTraces).AddExchange(Traces);
		(bGameThread ? FBSGroundLibrary::TraceCycles : WorkerCycles).AddExchange(static_cast<int64>(FPlatformTime::Cycles64() - Started));
	}
	if (!bReset && bPlaneKnown)
	{
		BSGroundFollow(Told.PlaneA, SpeedA, RawA, Settings.PitchSeconds, DeltaSeconds);
		BSGroundFollow(Told.PlaneB, SpeedB, RawB, Settings.RollSeconds, DeltaSeconds);
		// the height: eased in the world against the ground's own speed (see WorldC)
		const double Ground = Origin.Z + RawC;
		if (DeltaSeconds > 1.e-4f)
		{
			const float GroundRate = static_cast<float>((Ground - LastGround) / DeltaSeconds);
			float Off = static_cast<float>(WorldC - LastGround);
			float OffRate = RateC - GroundRate;
			BSGroundFollow(Off, OffRate, 0.f, Settings.HeightSeconds, DeltaSeconds);
			WorldC = Ground + Off;
			RateC = GroundRate + OffRate;
			LastGround = Ground;
		}
		Told.PlaneC = static_cast<float>(WorldC - Origin.Z);
	}
	if (!bPlaneKnown)
	{
		// a far body whose floor gave no face yet: level, at the capsule's own height
		Input.Weight = 0.f;
		return Traces;
	}
	// the mesh's place in the world with the last pose and the one before it (a foot's way through the world)
	PoseXf[1] = (bReset || !bPoseXfKnown) ? ComponentToWorld : PoseXf[0];
	PoseXf[0] = ComponentToWorld;
	bPoseXfKnown = true;
	LastOrigin = Origin;
	Told.Forward = Forward;
	Told.Right = Right;

	Input.bReset = Input.bReset || bReset;
	Input.Origin = Origin;
	Input.Forward = Forward;
	Input.Right = Right;
	Input.PlaneA = Told.PlaneA;
	Input.PlaneB = Told.PlaneB;
	Input.PlaneC = Told.PlaneC;
	const float RollLimit = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Spec.RollLimitDeg, 0.f, 60.f)));
	Input.BodyA = FMath::Tan(FMath::DegreesToRadians(Spec.BodyPitchFor(FMath::RadiansToDegrees(FMath::Atan(Told.PlaneA))))) * Settings.BodyPitchScale;
	Input.BodyB = FMath::Clamp(Told.PlaneB, -RollLimit, RollLimit) * Spec.RollShare;
	Told.BodyB = Input.BodyB * Input.Weight;

	// ---- The lean into a turn: by the turn's rate and the speed over the ground, eased; the right side goes down in a
	// turn to the right, so the body's line rises to the left.
	const float TurnRate = (bLeanYawKnown && DeltaSeconds > 1.e-4f) ? FMath::FindDeltaAngleDegrees(LeanYaw, Yaw) / DeltaSeconds : 0.f;
	LeanYaw = Yaw;
	bLeanYawKnown = true;
	float LeanWanted = 0.f;
	if (Spec.LeanMaxDeg > 0.f && !bReset)
	{
		const float Speed = static_cast<float>(Frame.Velocity.Size2D()) / Scale;
		LeanWanted = Settings.LeanScale * Spec.LeanMaxDeg * FMath::Clamp(TurnRate / FMath::Max(Spec.LeanFullRate, 1.f), -1.f, 1.f)
			* FMath::SmoothStep(Spec.LeanFromSpeed, FMath::Max(Spec.LeanFullSpeed, Spec.LeanFromSpeed + 1.f), Speed);
	}
	if (bReset)
	{
		Told.LeanDeg = 0.f;
		LeanRate = 0.f;
	}
	else
	{
		BSGroundFollow(Told.LeanDeg, LeanRate, LeanWanted, Settings.LeanSeconds, DeltaSeconds);
	}
	Input.LeanB = -FMath::Tan(FMath::DegreesToRadians(Told.LeanDeg));

	// ---- Slower on a climb: the ground's line under the body, along the way the body goes.
	float ShareWanted = 1.f;
	if (Frame.bSlowerOnClimb && Frame.bWanted)
	{
		const FVector Going = Frame.Velocity.GetSafeNormal2D(1.0, Forward);
		const float Rise = Told.PlaneA * static_cast<float>(Going.X * Forward.X + Going.Y * Forward.Y) + Told.PlaneB * static_cast<float>(Going.X * Right.X + Going.Y * Right.Y);
		const float SlopeDeg = FMath::RadiansToDegrees(FMath::Atan(Rise));
		ShareWanted = 1.f - Frame.ClimbLoss * FMath::SmoothStep(Frame.ClimbFreeDeg, FMath::Max(Frame.ClimbFullDeg, Frame.ClimbFreeDeg + 1.f), SlopeDeg);
	}
	Told.ClimbShare = bReset ? ShareWanted : FMath::FInterpTo(Told.ClimbShare, ShareWanted, DeltaSeconds, 3.f / FMath::Max(Frame.ClimbEaseSeconds, 0.01f));
	Input.Hits = Hits;

	// ---- A told flight of stairs near the body: the worker reads its treads under the feet where they are this frame.
	const FBSGroundStair* Flight = (bFeet && Frame.Stairs) ? Frame.Stairs->StairNear(Origin, 300.0) : nullptr;
	Input.bStair = Flight != nullptr;
	if (Flight)
	{
		Input.Stair = *Flight;
	}
	// The step as long as a tread (or two, or three) while the body stands on the flight and goes up or down it.
	float StrideWanted = 1.f;
	const FVector Going = Frame.Velocity.GetSafeNormal2D(1.0, Forward);
	if (Flight && Frame.bWanted && Spec.bStrideToTread && Settings.bStrideToTread && Frame.StrideCm > 1.f)
	{
		double Tread = 0.0;
		double StairLine = 0.0;
		const double Along = FMath::Abs(Going.X * Flight->Down.X + Going.Y * Flight->Down.Y);
		if (Along > 0.5 && Flight->TreadAt(Origin, Origin.Z + Told.PlaneC, Settings.TraceDownCm, Tread, StairLine))
		{
			const float Tread1 = Flight->GoingCm / static_cast<float>(Along);
			const float ClipStep = Frame.StrideCm * 0.5f;
			StrideWanted = FMath::Clamp(FMath::Max(FMath::RoundToFloat(ClipStep / Tread1), 1.f) * Tread1 / ClipStep, Settings.StrideMinShare, Settings.StrideMaxShare);
		}
	}
	// a body that stands keeps the step it came with (its feet stay where they are while it turns on the spot)
	const bool bGoes = Frame.Velocity.SizeSquared2D() > FMath::Square(20.0);
	if (bReset)
	{
		Told.StrideShare = StrideWanted;
	}
	else if (bGoes || !Flight)
	{
		Told.StrideShare = FMath::FInterpTo(Told.StrideShare, StrideWanted, DeltaSeconds, 3.f / FMath::Max(Settings.StrideSeconds, 0.01f));
	}
	if (FMath::Abs(Told.StrideShare - 1.f) < 0.002f && StrideWanted == 1.f)
	{
		Told.StrideShare = 1.f;
	}
	Input.StrideShare = Told.StrideShare;
	if (bGoes || bReset)
	{
		Input.StrideWay = Going;
	}
	return Traces;
}

void FBSGroundLine::Compare(uint32 BodyId, const FBSGroundLine& One, const FBSGroundInput& OneInput, const FBSGroundLine& Other, const FBSGroundInput& OtherInput)
{
	double Most = 0.0;
	auto Apart = [&Most](double A, double B, double Times = 1.0)
	{
		Most = FMath::Max(Most, Times * FMath::Abs(A - B));
	};
	// what others read and the solver takes
	Apart(One.Told.PlaneA, Other.Told.PlaneA, 100.0);
	Apart(One.Told.PlaneB, Other.Told.PlaneB, 100.0);
	Apart(One.Told.PlaneC, Other.Told.PlaneC);
	Apart(One.Told.BodyB, Other.Told.BodyB, 100.0);
	Apart(One.Told.LeanDeg, Other.Told.LeanDeg);
	Apart(One.Told.ClimbShare, Other.Told.ClimbShare, 100.0);
	Apart(One.Told.StrideShare, Other.Told.StrideShare, 100.0);
	Apart(OneInput.BodyA, OtherInput.BodyA, 100.0);
	Apart(OneInput.BodyB, OtherInput.BodyB, 100.0);
	Apart(OneInput.LeanB, OtherInput.LeanB, 100.0);
	// what is kept for the next frame (the two begin each frame alike: a difference here would show only later)
	Apart(One.RawA, Other.RawA, 100.0);
	Apart(One.RawB, Other.RawB, 100.0);
	Apart(One.RawC, Other.RawC);
	Apart(One.SpeedA, Other.SpeedA, 100.0);
	Apart(One.SpeedB, Other.SpeedB, 100.0);
	Apart(One.WorldC, Other.WorldC);
	Apart(One.LastGround, Other.LastGround);
	Apart(One.RateC, Other.RateC);
	Apart(One.LeanRate, Other.LeanRate);
	if (OneInput.Hits.Num() != OtherInput.Hits.Num() || OneInput.bStair != OtherInput.bStair || OneInput.bReset != OtherInput.bReset || OneInput.Weight != OtherInput.Weight)
	{
		Most = 1000.0;
	}
	for (int32 Index = 0; Index < FMath::Min(OneInput.Hits.Num(), OtherInput.Hits.Num()); ++Index)
	{
		const FBSGroundHit& A = OneInput.Hits[Index];
		const FBSGroundHit& B = OtherInput.Hits[Index];
		Apart(A.bHit ? 1.0 : 0.0, B.bHit ? 1.0 : 0.0, 1000.0);
		Apart(FVector::Dist(A.Point, B.Point), 0.0);
		Apart(FVector::Dist(A.Normal, B.Normal), 0.0, 100.0);
	}
	// A rate that dies away ends under the smallest ordinary float, where two threads may round it differently (seen:
	// 1e-38 in 2 of 201 frames). Such a number moves nothing; everything above it counts.
	constexpr double NoNumber = 1.0e-30;
	FScopeLock Lock(&GroundTallyLock);
	FTally& Tally = GroundTally.FindOrAdd(BodyId);
	++Tally.Frames;
	Tally.Differed += Most > NoNumber ? 1 : 0;
	Tally.Most = FMath::Max(Tally.Most, Most);
}

void FBSGroundLine::CountOnStair(uint32 BodyId)
{
	FScopeLock Lock(&GroundTallyLock);
	++GroundTally.FindOrAdd(BodyId).OnStair;
}

TMap<uint32, FBSGroundLine::FTally> FBSGroundLine::TakeTally()
{
	FScopeLock Lock(&GroundTallyLock);
	return MoveTemp(GroundTally);
}
