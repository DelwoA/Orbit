#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"

#include "OrbitPlayer.generated.h"

class AOrbitVehicle;
struct FInputActionValue;

/** The person you play, on foot, and the camera that follows. */
UCLASS()
class ORBIT_API AOrbitPlayer : public ACharacter
{
	GENERATED_BODY()

public:
	explicit AOrbitPlayer(const FObjectInitializer& Init);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void PossessedBy(AController* NewController) override;

	AOrbitVehicle* GetRiding() const { return Riding; }

	// Centimetres per second, as in the Godot game.
	static constexpr float Walk = 145, Jog = 320, Sprint = 670;

private:
	void OnMove(const FInputActionValue& Value);
	void OnLook(const FInputActionValue& Value);
	void OnTurn(const FInputActionValue& Value);
	void OnZoom(const FInputActionValue& Value);
	void OnView();
	void OnWeather();
	void OnTime();
	void OnUse();
	void OnFlip();
	void PlaceCamera(float DeltaSeconds);

	class AOrbitVehicle* VehicleInReach() const;
	void GetIn(AOrbitVehicle* Vehicle);
	void GetOut();
	void Drive(float DeltaSeconds);
	void PlaceCarCamera(float DeltaSeconds);

	UPROPERTY() TObjectPtr<class UCameraComponent> Camera;

	FVector2D Stick = FVector2D::ZeroVector;
	float Zoom = 300;                            // how far the camera stays behind, in centimetres
	float Share = 1;                             // how much of that it has, with walls in the way
	float Near = 0;                              // seconds since something was in the way
	FVector Head = FVector::ZeroVector;          // where the camera looks from, a little behind the real place
	uint8 Shot = 0;                              // 0 behind, 1 far behind, 2 through the eyes
	bool bRun = false, bStroll = false, bBrakeByHand = false;

	UPROPERTY() TObjectPtr<AOrbitVehicle> Riding;
	float SinceLook = 10;                        // seconds since the player looked round: then the camera swings back behind the vehicle
	FVector CarEye = FVector::ZeroVector;        // where the camera is behind a vehicle
};
