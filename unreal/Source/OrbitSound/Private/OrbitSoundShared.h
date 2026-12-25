#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundAttenuation.h"

DECLARE_LOG_CATEGORY_EXTERN(LogOrbitSound, Log, All);

/** A source whose direction one hears. `Echo` is how much of it goes into the room, 0 to 1. */
FSoundAttenuationSettings SoundInSpace(float Echo);
/** Hertz: the air swallows what is higher over this many metres. */
float SoundAir(float Metres);
/** How far one hears something that is as loud as it was made within `Within` metres. */
float SoundFar(float Within);
/** 1 when a wall or a hill stands between the listener and a place, else 0. One trace. */
float SoundWall(const UWorld& World, const FVector& Ear, const FVector& At, const AActor* Own, const AActor* Player, const AActor* Riding);
