#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "OrbitBodyDo.generated.h"

class AOrbitPlayer;
class AOrbitVehicle;

/** Plays the actions of the console command orbit.Do, see OrbitBodyDo.cpp. */
UCLASS(NotPlaceable, Transient)
class AOrbitBodyDo : public AActor
{
	GENERATED_BODY()

public:
	AOrbitBodyDo();
	void Take(FString Text);
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	AOrbitPlayer* Player();
	float Do(AOrbitPlayer& P, const TArray<FString>& Words);
	void Expect(const AOrbitPlayer& P, const TArray<FString>& Words);
	/** Writes what was found to the log and to checks.txt. */
	void Note(bool bRight, const FString& Text);
	void Watch(const AOrbitPlayer& P);
	void Box(AOrbitPlayer& P, const TArray<FString>& Words);
	FVector Ahead(const AOrbitPlayer& P, float Metres, float Right = 0) const;
	void Picture(const FString& Name);
	void End();

	struct FFilm { FString Name; int32 Left = 0, Next = 0; float Every = 0.1f, Until = 0; };
	TArray<FString> Lines;
	UPROPERTY() TArray<TObjectPtr<AActor>> Made;
	FFilm Film;
	FVector Mark = FVector::ZeroVector, ParkedAt = FVector::ZeroVector;
	TWeakObjectPtr<AOrbitVehicle> Parked;                    // the one that the traffic parked for "park"
	uint32 ParkedId = 0;
	TSharedPtr<class IInputProcessor> HandsOff;
	int32 Line = 0, Frames = 0, Inside = 0, Wrong = 0, Sought = 0;
	float Wait = 0, Waited = 0;
	bool bSettled = false, bQuit = false;
};
