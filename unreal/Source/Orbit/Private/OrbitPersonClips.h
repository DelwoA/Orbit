#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OrbitPersonClips.generated.h"

class UAnimSequenceBase;

/** A movement of the people on the street, and what people.json says about it. Made by pipeline/unreal/people_clips.py. */
struct FOrbitPersonClip
{
	FName Name;
	UAnimSequenceBase* Asset = nullptr;          // UOrbitPersonClips keeps it alive
	float Seconds = 1;
	bool bLoop = false;
	float Speed = 0;                             // walking and running, cm/s; the left foot comes down at the start and it holds one double step
	float Way = 0;                               // getting up: where the head lies from where they face, degrees, 90 is right
	TArray<FVector2f> Travel;                    // for each frame, 30 a second: the way ahead and to the right that was taken out of it, cm
	FVector2f TravelAt(float Time) const;
};

/** Loaded once and shared by everybody. */
UCLASS(Transient)
class UOrbitPersonClips : public UObject
{
	GENERATED_BODY()

public:
	static const UOrbitPersonClips* Get(const UObject* World);
	/** Null when there is none of this name: the content has not been made. */
	const FOrbitPersonClip* Find(FName Name) const { return Clips.Find(Name); }
	/** The ways to walk and run, slow ones first. */
	const TArray<const FOrbitPersonClip*>& Gaits(bool bWoman) const { return bWoman ? Women : Men; }

private:
	void Load();
	TMap<FName, FOrbitPersonClip> Clips;
	TArray<const FOrbitPersonClip*> Men, Women;
	UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequenceBase>> Assets;
};
