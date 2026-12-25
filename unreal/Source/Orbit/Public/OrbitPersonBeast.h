#pragma once

#include "Animation/AnimInstance.h"
#include "CoreMinimal.h"
#include "OrbitCore/Crowd.h"

#include "OrbitPersonBeast.generated.h"

/** What a dog or a cow does in this frame. */
struct FOrbitBeastAsk
{
	bool bCow = false;
	orbit::Act Act = orbit::Act::Stand;
	float ActTime = 0;
	uint32 Seed = 0;
	float Phase = 0;                             // of a whole stride, left hind foot down at 0
	float Swing = 0;                             // how far the legs swing, radians; 0 stands
	bool bTrots = false;                         // legs move in pairs
	bool bLook = false;
	FVector LookAt = FVector::ZeroVector;
};

/** Moves an animal on four legs. There are no recordings of them, so every joint is turned by a rule. */
UCLASS(Transient, NotBlueprintable)
class ORBIT_API UOrbitPersonBeast : public UAnimInstance
{
	GENERATED_BODY()

public:
	FOrbitBeastAsk Ask;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
