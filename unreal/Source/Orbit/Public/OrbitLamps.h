#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitLamps.generated.h"

class USpotLightComponent;

/** The lamps that really give light: street lamps and headlamps at night, and those of open shops at any hour. The nearest ones to the camera, from a fixed pool; the others only glow. */
UCLASS(NotPlaceable, Transient)
class ORBIT_API AOrbitLamps : public AActor
{
	GENERATED_BODY()

public:
	AOrbitLamps();
	virtual void Tick(float DeltaSeconds) override;

private:
	/** A lamp of the street, by its kind, or the ceiling of a shop. */
	struct FLamp
	{
		FVector At;
		int32 Kind;                              // orbit::StreetLight::Kind, or Room
		float Lumen, Reach;                      // cm
		FLinearColor Colour;
		double Far;                              // from the camera
	};
	static constexpr int32 Room = -1;
	static void Nearest(TArray<FLamp>& Found, int32 Count);
	void FindStreet(const FVector& Eye, int32 Count, TArray<FLamp>& Out) const;
	void FindRooms(const FVector& Eye, int32 Count, TArray<FLamp>& Out) const;
	void Choose(const TArray<FLamp>& Found);

	struct FSlot
	{
		FVector At = FVector::ZeroVector;        // the lamp it stands for
		int32 Kind = 0;
		float Lumen = 0;                         // when fully on
		float Share = 0;                         // fades in and out, so that no lamp jumps on
		bool bWanted = false;
	};
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Lights;
	TArray<FSlot> Slots;
	float Until = 0;                             // seconds to the next choice

	/** What the headlamps of one vehicle throw on the road. The one the player drives has a beam for each lamp, the others one for both. */
	struct FBeam
	{
		TWeakObjectPtr<class AOrbitVehicle> On;
		FVector At = FVector::ZeroVector;        // on the vehicle
		float Candela = 0, Share = 0;
		bool bWanted = false, bShadow = false;
	};
	void ChooseBeams(const FVector& Eye, float Dark);
	void ShowBeams(float DeltaSeconds);
	USpotLightComponent* NewLight();
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> BeamLights;
	TArray<FBeam> Beams;
};
