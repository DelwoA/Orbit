#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "OrbitCore/VehicleTable.h"
#include "OrbitMap.h"

#include "OrbitVehicle.generated.h"

class UBodySetup;
class UStaticMeshComponent;

/** The solid part of a vehicle: a few boxes that Unreal's physics moves. The wheels are not solid, they are springs that OrbitCore works out. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API UOrbitVehicleBody : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UOrbitVehicleBody(const FObjectInitializer& Init);
	void Take(const orbit::vehicle::VehicleModel& Model, const orbit::vehicle::VehicleShape& Shape);

	virtual UBodySetup* GetBodySetup() override { return Setup; }
	virtual FBoxSphereBounds CalcBounds(const FTransform& ToWorld) const override;
	virtual void AsyncPhysicsTickComponent(float DeltaTime, float SimTime) override;
	void SetStepping(bool bOn) { SetAsyncPhysicsTickEnabled(bOn); }

protected:
	virtual void OnCreatePhysicsState() override;

private:
	UPROPERTY(Transient) TObjectPtr<UBodySetup> Setup;
	const orbit::vehicle::VehicleModel* Model = nullptr;
	FBox Around{ForceInit};
};

/** The axes of a vehicle in OrbitCore are x right, y up, nose at -z. In Unreal's axes that is x right, nose at -y, z up. */
namespace OrbitVehicleAxes
{
	inline FQuat Turn(const orbit::vehicle::Quat& Q) { return FQuat(-Q.x, -Q.z, -Q.y, Q.w); }
	inline orbit::vehicle::Quat Turn(const FQuat& Q) { return {float(-Q.X), float(-Q.Z), float(-Q.Y), float(Q.W)}; }
	/** Spins and turning pushes: mirrored axes turn the other way round. */
	inline FVector Spin(const orbit::Vec3& S) { return FVector(-S.x, -S.z, -S.y); }
	inline orbit::Vec3 Spin(const FVector& S) { return {float(-S.X), float(-S.Z), float(-S.Y)}; }
	/** Compass angle of the nose, as Unreal's yaw in degrees, for an actor that is turned by `Rotation`. */
	inline float NoseYaw(const FRotator& Rotation) { return float(Rotation.Yaw) - 90; }
	inline FRotator FromNoseYaw(float Yaw) { return FRotator(0, Yaw + 90, 0); }
}

UENUM()
enum class EOrbitVehicleMode : uint8
{
	Guided,                                      // the traffic says where it is
	Free                                         // physics moves it: somebody drives it, or it was hit or left behind
};

/** One vehicle, driven by the player, by the traffic or by nobody. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitVehicle : public AActor
{
	GENERATED_BODY()

public:
	AOrbitVehicle();

	/** Places a vehicle with its wheels on the ground. `NoseYaw` is in degrees, 0 to the east and 90 to the south. */
	static AOrbitVehicle* Make(UWorld* World, orbit::vehicle::Kind Kind, const FVector& Ground, float NoseYaw, const FLinearColor& Colour, EOrbitVehicleMode Mode);

	/** Puts a hidden vehicle back on the road as if it were new, in another colour. */
	void Renew(const FVector& Ground, float NoseYaw, const FLinearColor& Colour);
	/** Hides it until Renew. */
	void Rest();

	/** Somewhere else in the town: it stands there with the engine on, dry, and with the dents it had. */
	void Travel(const FVector& Ground, float NoseYaw);

	void SetMode(EOrbitVehicleMode NewMode, const FVector& Speed = FVector::ZeroVector);
	EOrbitVehicleMode GetMode() const { return Mode; }

	/** For the traffic: where it is now, how fast it goes and how far the front wheels are turned (radians, right is positive). */
	void Guide(const FTransform& Place, float Speed, float Steer);

	virtual void Tick(float DeltaSeconds) override;
	/** One fixed step of the physics while the vehicle is free. */
	void Drive(float DeltaTime);

	const orbit::vehicle::VehicleModel& Model() const { return orbit::vehicle::model(Kind); }
	const orbit::vehicle::VehicleShape& Shape() const { return orbit::vehicle::shape(Kind); }
	FVector Nose() const { return -GetActorRightVector(); }
	FVector Right() const { return GetActorForwardVector(); }
	float SpeedKmh() const { return State.speed * 3.6f; }
	const FLinearColor& GetPaint() const { return Paint; }

	orbit::vehicle::Controls Controls;           // what the driver does; read at each step of the physics
	orbit::vehicle::VehicleState State;
	orbit::vehicle::Kind Kind = orbit::vehicle::Kind::CorollaE80;
	bool bLights = false;
	bool bDriven = false;                        // the player sits in it
	/** -1 left, 1 right, 2 both. */
	int32 Blinks = 0;
	/** 0 shut, 1 wide open: the driver's door, on the right. */
	float DoorOpen = 0;

private:
	/** One moving or fixed part of the model. */
	struct FPart
	{
		TWeakObjectPtr<UStaticMeshComponent> Shown;
		FVector At;
		FQuat Turn;
		int32 On = -1;                           // the part it hangs on
		int32 Wheel = -1;                        // moves with this wheel
		enum class EMove : uint8 { Fixed, Wheel, Hub, Steering, DriverDoor, SpeedNeedle, EngineNeedle } Move = EMove::Fixed;
	};
	void ShowLamps();
	void Build(orbit::vehicle::Kind NewKind, const FLinearColor& Colour);
	orbit::vehicle::Contact Touch(orbit::Vec3 From, orbit::Vec3 Direction, float Reach) const;
	void PlaceParts();

	UFUNCTION() void OnHit(UPrimitiveComponent* Own, AActor* Other, UPrimitiveComponent* OtherComp, FVector Impulse, const FHitResult& Hit);

	UPROPERTY() TObjectPtr<UOrbitVehicleBody> Body;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Shown;
	TArray<FPart> Parts;
	float Lamps[5] = {-1, -1, -1, -1, -1};       // what the materials were told last
	FLinearColor Paint = FLinearColor::Gray;
	EOrbitVehicleMode Mode = EOrbitVehicleMode::Guided;
};
