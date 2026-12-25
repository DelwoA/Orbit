#include "OrbitVehicle.h"

#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "OrbitParts.h"
#include "OrbitWorld.h"
#include "PBDRigidsSolver.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Physics/Experimental/PhysicsThreadLibrary.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

using namespace orbit::vehicle;
namespace Axes = OrbitVehicleAxes;

namespace
{
/** A part of a model, from vehicles.json, which unreal/Scripts/content/vehicles.py writes. */
struct FNode
{
	FString Name;
	int32 On;
	FVector At;
	FQuat Turn;
};

const TMap<FString, TArray<FNode>>& Models()
{
	static const TMap<FString, TArray<FNode>> All = []
	{
		TMap<FString, TArray<FNode>> Out;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(OrbitMap::Folder(), TEXT("vehicles.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
		{
			UE_LOG(LogOrbit, Error, TEXT("vehicles.json cannot be read"));
			return Out;
		}
		for (const auto& Vehicle : Root->Values)
		{
			TArray<FNode>& List = Out.Add(FString(Vehicle.Key));
			for (const TSharedPtr<FJsonValue>& V : Vehicle.Value->AsArray())
			{
				const TSharedPtr<FJsonObject> O = V->AsObject();
				const TArray<TSharedPtr<FJsonValue>>& T = O->GetArrayField(TEXT("at"));
				const TArray<TSharedPtr<FJsonValue>>& Q = O->GetArrayField(TEXT("turn"));
				if (T.Num() != 3 || Q.Num() != 4) { continue; }
				const auto Get = [](const TArray<TSharedPtr<FJsonValue>>& From, int32 N) { return float(From[N]->AsNumber()); };
				List.Add({O->GetStringField(TEXT("name")), int32(O->GetNumberField(TEXT("on"))), OrbitMap::ToUnreal({Get(T, 0), Get(T, 1), Get(T, 2)}),
					Axes::Turn(orbit::vehicle::Quat{Get(Q, 0), Get(Q, 1), Get(Q, 2), Get(Q, 3)})});
			}
		}
		return Out;
	}();
	return All;
}
}

// ---- The solid body --------------------------------------------------------------------------------------------------------------------

UOrbitVehicleBody::UOrbitVehicleBody(const FObjectInitializer& Init) : Super(Init)
{
	PrimaryComponentTick.bCanEverTick = false;
	SetMobility(EComponentMobility::Movable);
	SetCollisionProfileName(UCollisionProfile::Vehicle_ProfileName);
	SetNotifyRigidBodyCollision(true);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	BodyInstance.LinearDamping = 0;                              // the air is part of OrbitCore's push
	BodyInstance.AngularDamping = 0;
	BodyInstance.bUseCCD = true;
	bHiddenInGame = true;
	bAutoActivate = true;                                        // the physics stops the game when a body that is not active asks for pushes
}

void UOrbitVehicleBody::Take(const VehicleModel& InModel, const VehicleShape& Shape)
{
	Model = &InModel;
	Setup = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
	Setup->CollisionTraceFlag = CTF_UseSimpleAsComplex;
	const FVector Size(Shape.size.x * 100, Shape.size.z * 100, Shape.size.y * 100);
	const auto Box = [&](float Low, float High, float Wide, float Long, float Back)
	{
		FKBoxElem& B = Setup->AggGeom.BoxElems.Emplace_GetRef(Size.X * Wide, Size.Y * Long, Size.Z * (High - Low));
		B.Center = FVector(0, Size.Y * Back, Size.Z * (High + Low) / 2);
		Around += B.CalcAABB(FTransform::Identity, 1);
	};
	const float Clear = FMath::Clamp(Shape.wheels[0].radius * 0.75f / Shape.size.y, 0.1f, 0.3f);
	if (InModel.twoWheels)
	{
		Box(0.30f, 0.75f, 0.35f, 0.62f, 0);
	}
	else if (Shape.size.y > 1.75f)
	{
		Box(Clear, 1, 0.96f, 0.98f, 0);                          // vans, buses, lorries, three-wheelers: one block
	}
	else
	{
		Box(Clear, 0.62f, 0.98f, 0.98f, 0);
		Box(0.60f, 1, 0.80f, 0.48f, 0.05f);
	}
	UPhysicalMaterial* Tin = NewObject<UPhysicalMaterial>(this, NAME_None, RF_Transient);
	Tin->Friction = 0.35f;
	Tin->Restitution = 0.12f;
	Setup->PhysMaterial = Tin;
	Setup->CreatePhysicsMeshes();
}

void UOrbitVehicleBody::OnCreatePhysicsState()
{
	// The weight and how it is spread come from the model of the vehicle and not from the boxes.
	if (Model)
	{
		BodyInstance.OnRecalculatedMassProperties().RemoveAll(this);
		BodyInstance.OnRecalculatedMassProperties().AddWeakLambda(this, [this](FBodyInstance* B)
		{
			FPhysicsCommand::ExecuteWrite(B->GetPhysicsActor(), [this](const FPhysicsActorHandle& Actor)
			{
				if (!FPhysicsInterface::IsRigidBody(Actor)) { return; }
				FPhysicsInterface::SetMass_AssumesLocked(Actor, Model->mass);
				FPhysicsInterface::SetMassSpaceInertiaTensor_AssumesLocked(Actor, FVector(Model->inertia.x, Model->inertia.z, Model->inertia.y) * 1e4);
				FPhysicsInterface::SetComLocalPose_AssumesLocked(Actor, FTransform(OrbitMap::ToUnreal(Model->centre)));
			});
		});
	}
	Super::OnCreatePhysicsState();
	// One that begins inside a wall or a hedge is moved out at this speed, in cm/s. Without a limit it is shot into the air.
	BodyInstance.SetMaxDepenetrationVelocity(150);
}

FBoxSphereBounds UOrbitVehicleBody::CalcBounds(const FTransform& ToWorld) const
{
	return FBoxSphereBounds(Around.IsValid ? Around : FBox(FVector(-100), FVector(100))).TransformBy(ToWorld);
}

void UOrbitVehicleBody::AsyncPhysicsTickComponent(float DeltaTime, float SimTime)
{
	Super::AsyncPhysicsTickComponent(DeltaTime, SimTime);
	if (AOrbitVehicle* V = Cast<AOrbitVehicle>(GetOwner())) { V->Drive(DeltaTime); }
}

// ---- The vehicle -----------------------------------------------------------------------------------------------------------------------

AOrbitVehicle::AOrbitVehicle()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Body = CreateDefaultSubobject<UOrbitVehicleBody>(TEXT("Body"));
	RootComponent = Body;
}

AOrbitVehicle* AOrbitVehicle::Make(UWorld* World, orbit::vehicle::Kind Kind, const FVector& Ground, float NoseYaw, const FLinearColor& Colour, EOrbitVehicleMode Mode)
{
	const FTransform Place(Axes::FromNoseYaw(NoseYaw), Ground);
	AOrbitVehicle* V = World->SpawnActorDeferred<AOrbitVehicle>(StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!V) { return nullptr; }
	V->Build(Kind, Colour);
	V->FinishSpawning(Place);
	V->SetMode(Mode);
	return V;
}

void AOrbitVehicle::Build(orbit::vehicle::Kind NewKind, const FLinearColor& Colour)
{
	Kind = NewKind;
	State = ready(Model());
	Paint = Colour;
	Body->Take(Model(), Shape());
	if (Body->IsRegistered()) { Body->RecreatePhysicsState(); }              // it was registered before it had a shape, so it was not solid
	Body->OnComponentHit.AddDynamic(this, &AOrbitVehicle::OnHit);
	const char* Name = Shape().name;
	const TArray<FNode>* Nodes = Models().Find(Name);
	if (!Nodes) { UE_LOG(LogOrbit, Warning, TEXT("There is no model of %s"), ANSI_TO_TCHAR(Name)); return; }
	const float Dirt = FMath::FRandRange(0.05f, Kind == orbit::vehicle::Kind::Lorry || Kind == orbit::vehicle::Kind::Bus ? 0.9f : 0.6f);
	const float Plate = float(FMath::RandRange(0, 31));
	for (const FNode& N : *Nodes)
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
		C->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Vehicles/%s/%s.%s"), ANSI_TO_TCHAR(Name), *N.Name, *N.Name)));
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetupAttachment(Shown.IsValidIndex(N.On) ? Shown[N.On].Get() : static_cast<USceneComponent*>(Body.Get()));
		C->SetRelativeLocationAndRotation(N.At, N.Turn);
		const FVector Shift = Shown.IsValidIndex(N.On) ? (*Nodes)[N.On].At + N.At : N.At;
		const float Numbers[] = {Colour.R, Colour.G, Colour.B, Dirt, 0, 0, 0, 0, 0, Plate, float(Shift.X), float(Shift.Y), float(Shift.Z)};
		for (int32 K = 0; K < UE_ARRAY_COUNT(Numbers); ++K) { C->SetDefaultCustomPrimitiveDataFloat(K, Numbers[K]); }

		FPart& P = Parts.AddDefaulted_GetRef();
		P.At = N.At;
		P.Turn = N.Turn;
		P.On = N.On;
		const auto Nearest = [this, &N]
		{
			int32 Best = 0;
			for (int32 W = 1; W < Shape().wheelCount; ++W)
			{
				if (FVector::DistSquared(OrbitMap::ToUnreal(Shape().wheels[W].at), N.At) < FVector::DistSquared(OrbitMap::ToUnreal(Shape().wheels[Best].at), N.At)) { Best = W; }
			}
			return Best;
		};
		float SeenTo = 0;                                        // metres; 0 for always
		if (N.Name.StartsWith(TEXT("wheel_"))) { P.Move = FPart::EMove::Wheel; P.Wheel = Nearest(); }
		else if (N.Name.StartsWith(TEXT("hub_"))) { P.Move = FPart::EMove::Hub; P.Wheel = Nearest(); SeenTo = 40; }
		else if (N.Name == TEXT("steering")) { P.Move = FPart::EMove::Steering; SeenTo = Model().twoWheels ? 0 : 40; }
		else if (N.Name == TEXT("door_fr")) { P.Move = FPart::EMove::DriverDoor; }
		else if (N.Name == TEXT("needle_speed")) { P.Move = FPart::EMove::SpeedNeedle; SeenTo = 15; }
		else if (N.Name == TEXT("needle_engine")) { P.Move = FPart::EMove::EngineNeedle; SeenTo = 15; }
		else if (N.Name == TEXT("dials")) { SeenTo = 15; }
		else if (N.Name.StartsWith(TEXT("plate_"))) { SeenTo = 120; }
		if (SeenTo > 0) { C->SetCullDistance(SeenTo * 100); C->SetCastShadow(false); }
		C->RegisterComponent();
		Shown.Add(C);
		P.Shown = C;
	}
	PlaceParts();
}

void AOrbitVehicle::Renew(const FVector& Ground, float NoseYaw, const FLinearColor& Colour)
{
	State = ready(Model());
	Controls = {};
	bLights = bDriven = false;
	Blinks = 0;
	DoorOpen = 0;
	Paint = Colour;
	SetMode(EOrbitVehicleMode::Guided);
	SetActorLocationAndRotation(Ground, Axes::FromNoseYaw(NoseYaw), false, nullptr, ETeleportType::ResetPhysics);
	for (UStaticMeshComponent* C : Shown) { C->SetCustomPrimitiveDataVector3(0, FVector(Colour.R, Colour.G, Colour.B)); }
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	SetActorTickEnabled(true);
}

void AOrbitVehicle::Rest()
{
	SetMode(EOrbitVehicleMode::Guided);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetActorTickEnabled(false);
}

void AOrbitVehicle::Travel(const FVector& Ground, float NoseYaw)
{
	SetActorLocationAndRotation(Ground + FVector(0, 0, 40), OrbitVehicleAxes::FromNoseYaw(NoseYaw), false, nullptr, ETeleportType::ResetPhysics);
	const orbit::vehicle::Damage Dents = State.damage;
	SetMode(EOrbitVehicleMode::Free);
	State.damage = Dents;
}

void AOrbitVehicle::SetMode(EOrbitVehicleMode NewMode, const FVector& Speed)
{
	Mode = NewMode;
	const bool bFree = Mode == EOrbitVehicleMode::Free;
	Body->SetSimulatePhysics(bFree);
	Body->SetEnableGravity(bFree);
	Body->SetStepping(bFree);
	if (bFree)
	{
		State = ready(Model(), float(Speed | Nose()) * 0.01f);
		Body->SetPhysicsLinearVelocity(Speed);
		Body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	}
}

void AOrbitVehicle::Guide(const FTransform& Place, float Speed, float Steer)
{
	if (Mode != EOrbitVehicleMode::Guided) { return; }
	SetActorTransform(Place, false, nullptr, ETeleportType::None);
	State.speed = Speed;
	State.steer = Steer;
}

Contact AOrbitVehicle::Touch(orbit::Vec3 From, orbit::Vec3 Direction, float Reach) const
{
	Contact Out;
	const FVector Start = OrbitMap::ToUnreal(From);
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitWheel), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + OrbitMap::DirToUnreal(Direction) * Reach * 100, ECC_Vehicle, Params)) { return Out; }
	Out.hit = true;
	Out.at = OrbitMap::FromUnreal(Hit.ImpactPoint);
	Out.normal = {float(Hit.ImpactNormal.X), float(Hit.ImpactNormal.Z), float(Hit.ImpactNormal.Y)};
	if (const UPrimitiveComponent* C = Hit.GetComponent(); C && C->IsSimulatingPhysics())
	{
		// As the physics has it in this step: this runs on its thread.
		if (FBodyInstanceAsyncPhysicsTickHandle On = C->GetBodyInstanceAsyncPhysicsTickHandle(Hit.BoneName))
		{
			const FVector Middle = On->GetX() + FQuat(On->GetR()).RotateVector(FVector(On->CenterOfMass()));
			Out.speed = OrbitMap::FromUnreal(FVector(On->GetV()) + (FVector(On->GetW()) ^ (Hit.ImpactPoint - Middle)));
		}
	}
	if (const AOrbitWorld* World = AOrbitWorld::Get(GetWorld()))
	{
		const FOrbitGroundFacts G = World->GroundFacts(Hit.ImpactPoint.X, Hit.ImpactPoint.Y);
		Out.surface = G.Surface;
		Out.wet = G.Wet;
		Out.water = FMath::Max(0.0f, G.WaterLevel - Out.at.y);
	}
	return Out;
}

void AOrbitVehicle::Drive(float DeltaTime)
{
	FBodyInstanceAsyncPhysicsTickHandle Handle = Body->GetBodyInstanceAsyncPhysicsTickHandle();
	if (Mode != EOrbitVehicleMode::Free || !Handle) { return; }
	const FQuat Turn = Handle->GetR();
	orbit::vehicle::Body B;
	B.at = OrbitMap::FromUnreal(Handle->GetX() + Turn.RotateVector(Handle->CenterOfMass()));
	B.turn = Axes::Turn(Turn);
	B.speed = OrbitMap::FromUnreal(Handle->GetV());
	B.spin = Axes::Spin(Handle->GetW());
	Push P;
	step(Model(), State, B, Controls, [this](orbit::Vec3 From, orbit::Vec3 Direction, float Reach) { return Touch(From, Direction, Reach); }, DeltaTime, P);
	Controls.shift = 0;                                          // a change of gear counts for one step
	Handle->AddForce(OrbitMap::ToUnreal(P.force));
	Handle->AddTorque(Axes::Spin(P.turning) * 1e4);
}

void AOrbitVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Mode == EOrbitVehicleMode::Guided)
	{
		for (int32 N = 0; N < Shape().wheelCount; ++N)
		{
			WheelState& W = State.wheels[N];
			W.turned = FMath::Fmod(W.turned + State.speed / FMath::Max(Shape().wheels[N].radius, 0.1f) * DeltaSeconds, UE_TWO_PI);
			W.steer = Model().wheels[N].axle == 0 ? ackermann(State.steer, Model().wheelbase, Model().wheels[N].at.x) : 0;
		}
	}
	PlaceParts();
	ShowLamps();
}

void AOrbitVehicle::PlaceParts()
{
	for (FPart& P : Parts)
	{
		UStaticMeshComponent* C = P.Shown.Get();
		if (!C || P.Move == FPart::EMove::Fixed) { continue; }
		FVector At = P.At;
		FQuat Turn = P.Turn;
		// Clockwise for somebody who looks along the axis from its tip, which is up here, is a positive turn in Unreal's axes.
		const auto Needle = [&P](float Part) { return P.Turn * FQuat(FVector::UpVector, FMath::DegreesToRadians(-130 + 260 * FMath::Clamp(Part, 0.0f, 1.05f))); };
		switch (P.Move)
		{
		case FPart::EMove::Wheel:
		case FPart::EMove::Hub:
		{
			const WheelState& W = State.wheels[P.Wheel];
			C->SetVisibility(!State.damage.wheels[P.Wheel].lost);
			// Forwards is -y here, so a wheel that rolls forwards turns about x the way that takes its top to -y. Right is a turn from -y to x.
			At = OrbitMap::ToUnreal(Shape().wheels[P.Wheel].at + orbit::Vec3{0, W.travel, 0});
			Turn = FQuat(FVector::UpVector, W.steer) * (P.Move == FPart::EMove::Wheel ? FQuat(FVector::ForwardVector, W.turned) : FQuat::Identity) * P.Turn;
			break;
		}
		case FPart::EMove::Steering: Turn = P.Turn * FQuat(FVector::UpVector, Model().twoWheels ? State.steer : State.steeringWheel); break;
		case FPart::EMove::DriverDoor: Turn = P.Turn * FQuat(FVector::UpVector, FMath::DegreesToRadians(-65 * DoorOpen)); break;
		case FPart::EMove::SpeedNeedle: Turn = Needle(FMath::Abs(SpeedKmh()) / 180); break;
		case FPart::EMove::EngineNeedle: Turn = Needle(State.rpm() / 8000); break;
		default: break;
		}
		C->SetRelativeLocationAndRotation(At, Turn);
	}
}

void AOrbitVehicle::ShowLamps()
{
	const bool bBlink = FMath::Fmod(GetWorld()->GetTimeSeconds() + GetUniqueID() * 0.13f, 0.72f) < 0.38f;
	const float Now[] = {bLights ? 1.0f : 0.0f, Controls.brake > 0.05f ? 1.0f : 0.0f, bBlink && (Blinks < 0 || Blinks == 2) ? 1.0f : 0.0f, bBlink && Blinks > 0 ? 1.0f : 0.0f,
		State.gear < 0 ? 1.0f : 0.0f};
	for (int32 N = 0; N < UE_ARRAY_COUNT(Now); ++N)
	{
		if (Now[N] == Lamps[N]) { continue; }
		Lamps[N] = Now[N];
		for (UStaticMeshComponent* C : Shown) { C->SetCustomPrimitiveDataFloat(4 + N, Now[N]); }
	}
}

void AOrbitVehicle::OnHit(UPrimitiveComponent* Own, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit)
{
	const float Change = float(Impulse.Size()) * 0.01f / FMath::Max(Model().mass, 1.0f);              // metres per second
	if (Mode == EOrbitVehicleMode::Guided && Change > 0.7f) { SetMode(EOrbitVehicleMode::Free, Nose() * State.speed * 100); return; }
	if (Change < 1) { return; }
	knock(Model(), State, OrbitMap::FromUnreal(Impulse / Model().mass));
}
