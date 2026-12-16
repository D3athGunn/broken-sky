#include "BSCameraBoom.h"
#include "BSCameraSettings.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/BodySetup.h"

bool UBSCameraBoom::Pulls(const FHitResult& Hit, const UPrimitiveComponent* Floor, const FVector& Root, const UBSCameraSettings& Settings, FName& OutName)
{
	const UPrimitiveComponent* Component = Hit.GetComponent();
	const UStaticMeshComponent* MeshComponent = Cast<UStaticMeshComponent>(Component);
	const UStaticMesh* Mesh = MeshComponent ? MeshComponent->GetStaticMesh() : nullptr;
	OutName = Mesh ? Mesh->GetFName() : (Component ? Component->GetFName() : NAME_None);
	// The ground and everything that is no static mesh; and what he stands on, whatever its size.
	if (!Mesh || Component == Floor)
	{
		return true;
	}
	if (Settings.ProbePullMeshes.Num() > 0 || Settings.ProbeIgnoreMeshes.Num() > 0)
	{
		// Only in a frame in which the probe met a static mesh, and only while a list has a name in it.
		const FString Name = OutName.ToString();
		for (const FString& Part : Settings.ProbePullMeshes)
		{
			if (!Part.IsEmpty() && Name.Contains(Part))
			{
				return true;
			}
		}
		for (const FString& Part : Settings.ProbeIgnoreMeshes)
		{
			if (!Part.IsEmpty() && Name.Contains(Part))
			{
				return false;
			}
		}
	}
	// A mesh that collides by its own triangles (the paving, the terrain's pieces) is ground: it pulls.
	const UBodySetup* Body = Mesh->GetBodySetup();
	if (!Body || Body->AggGeom.GetElementCount() == 0)
	{
		return true;
	}
	// The thing as it stands: the component's place, or the one instance's (foliage: Item is the instance).
	FTransform Place = MeshComponent->GetComponentTransform();
	if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(MeshComponent))
	{
		FTransform Instance;
		if (Hit.Item != INDEX_NONE && Instanced->GetInstanceTransform(Hit.Item, Instance, true))
		{
			Place = Instance;
		}
	}
	// Which of its hulls the probe met: the one whose box holds the point of contact, or lies nearest to it (a wash
	// line is two poles, a stall a counter, four posts and a roof: each is judged by itself). In the mesh's own space.
	const FVector Point = Place.InverseTransformPosition(Hit.ImpactPoint);
	FBox Hull(ForceInit);
	double Nearest = TNumericLimits<double>::Max();
	const auto Offer = [&Hull, &Nearest, &Point](const FBox& Box)
	{
		const double Distance = Box.ComputeSquaredDistanceToPoint(Point);
		if (Box.IsValid && Distance < Nearest)
		{
			Nearest = Distance;
			Hull = Box;
		}
	};
	const FKAggregateGeom& Geometry = Body->AggGeom;
	for (const FKBoxElem& Element : Geometry.BoxElems)
	{
		Offer(Element.CalcAABB(FTransform::Identity, 1.f));
	}
	for (const FKConvexElem& Element : Geometry.ConvexElems)
	{
		Offer(Element.CalcAABB(FTransform::Identity, FVector::OneVector));
	}
	for (const FKSphylElem& Element : Geometry.SphylElems)
	{
		Offer(Element.CalcAABB(FTransform::Identity, 1.f));
	}
	for (const FKSphereElem& Element : Geometry.SphereElems)
	{
		Offer(Element.CalcAABB(FTransform::Identity, 1.f));
	}
	if (!Hull.IsValid)
	{
		return true;
	}
	const FVector Size = Hull.GetSize() * Place.GetScale3D().GetAbs();
	const double Shortest = Size.GetMin();
	const double Longest = Size.GetMax();
	const double Middle = Size.X + Size.Y + Size.Z - Shortest - Longest;
	const FVector Centre = Hull.GetCenter();
	const double Top = Place.TransformPosition(FVector(Centre.X, Centre.Y, Hull.Max.Z)).Z;
	// A pole or a beam: thin in two directions. A thin low panel: thin across, and no taller than a tall fence.
	// A low thing: its top is not above his head (the arm's root), so it hides nothing of him from a camera behind it.
	const bool bPole = Middle < Settings.ProbePoleWidth;
	const bool bPanel = FMath::Min(Size.X, Size.Y) < Settings.ProbePanelThickness && Size.Z <= Settings.ProbePanelHeight;
	const bool bLow = Top <= Root.Z + Settings.ProbeLowAboveHead;
	return !(bPole || bPanel || bLow);
}

FVector UBSCameraBoom::BlendLocations(const FVector& DesiredArmLocation, const FVector& TraceHitLocation, bool bHitSomething, float DeltaTime)
{
	const UBSCameraSettings* Settings = UBSCameraSettings::Get();
	// The arm's root as the engine has just swept from it (set right before its sweep).
	const FVector Origin = PreviousArmOrigin;
	const FVector Arm = DesiredArmLocation - Origin;
	const float Length = static_cast<float>(Arm.Size());
	float Wanted = 0.f;
	bPassedNow = false;
	const UWorld* World = GetWorld();
	if (bHitSomething && World && Length > KINDA_SMALL_NUMBER)
	{
		// The engine's own answer: in front of the first thing on the Camera channel.
		Wanted = static_cast<float>(FVector::Dist(DesiredArmLocation, TraceHitLocation));
		if (Settings->bProbeBySize)
		{
			const ACharacter* Character = Cast<ACharacter>(GetOwner());
			const UPrimitiveComponent* Floor = (Character && Character->GetCharacterMovement())
				? Character->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent() : nullptr;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BSCameraBoom), false, GetOwner());
			FHitResult Hit;
			for (int32 Pass = 0; Pass <= Settings->ProbePasses; ++Pass)
			{
				if (!World->SweepSingleByChannel(Hit, Origin, DesiredArmLocation, FQuat::Identity, ProbeChannel, FCollisionShape::MakeSphere(ProbeSize), Params))
				{
					Wanted = 0.f;
					break;
				}
				Wanted = static_cast<float>(FVector::Dist(DesiredArmLocation, Hit.Location));
				FName Name;
				const bool bPulls = Pulls(Hit, Floor, Origin, *Settings, Name);
				if (bPulls || Pass == Settings->ProbePasses || !Hit.GetComponent())
				{
					LastPuller = Name;
					break;
				}
				// Through it, and on. The whole component is left out of this look's later sweeps: a mesh's other
				// hulls with it, and with foliage every instance of that mesh in its cluster.
				LastPassed = Name;
				bPassedNow = true;
				Params.AddIgnoredComponent(Hit.GetComponent());
			}
		}
	}
	// In at once, out at a speed.
	if (Wanted >= Pull || Settings->ProbeOutSpeed <= 0.f)
	{
		Pull = Wanted;
	}
	else
	{
		Pull = FMath::Max(Wanted, Pull - Settings->ProbeOutSpeed * DeltaTime);
	}
	Pull = FMath::Clamp(Pull, 0.f, Length);
	return (Pull > 0.f && Length > KINDA_SMALL_NUMBER) ? DesiredArmLocation - Arm * (Pull / Length) : DesiredArmLocation;
}
