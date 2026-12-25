#pragma once

#include "CoreMinimal.h"
#include "OrbitCore/Crowd.h"
#include "OrbitCore/Vehicle.h"

class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;

/** How a thing hangs on its bone: turned with it; upright and only turned with the body, like a bag; or worn, made in the place where it sits on a resting body. */
enum class EOrbitPersonHang : uint8 { Turned, Upright, Worn };

/** Something still that hangs on a bone. */
struct FOrbitPersonThing
{
	const TCHAR* Mesh = nullptr;                 // in /Game/People/Things
	FName Bone;
	EOrbitPersonHang How = EOrbitPersonHang::Worn;
	FTransform At;                               // from the bone; for a thing that is worn along the axes of the resting body, else along those of the bone
	FLinearColor Colour = FLinearColor::Black;
	bool bOnlyNear = false;
};

/**
 * How one person looks: which body, and the numbers its materials read. This is the only place that knows the models, so a MetaHuman can take the
 * place of one of them: it needs a mesh with the bones of SK_People, or clips of its own and an AnimInstance that reads FOrbitPersonAsk.
 */
struct FOrbitPersonLook
{
	USkeletalMesh* Mesh = nullptr;
	bool bWoman = false;                         // which set of movements
	float Scale = 1;
	FVector4f Skin, Upper, Lower, Second, Face;  // see VECTORS in Scripts/content/people.py
	TArray<FOrbitPersonThing, TInlineAllocator<3>> Things;

	void Dress(USkeletalMeshComponent& Body) const;
};

namespace OrbitPersonLook
{
	/** Loads all of them in the background; true when that is done. Until then nobody is shown, because loading one body while playing takes a second. */
	bool Loaded();
	/** Every body of a person there is, once they are loaded. */
	TConstArrayView<USkeletalMesh*> Models();
	/** Everything they carry, and the birds. */
	TConstArrayView<UStaticMesh*> Things();
	/** The same person for the same numbers. */
	ORBIT_API FOrbitPersonLook Make(orbit::PersonKind Kind, orbit::Dress Dress, orbit::Carry Carry, uint32 Seed, float Size);
	/** Who sits in a vehicle with this TrafficCar::look; seat 0 drives. */
	ORBIT_API FOrbitPersonLook Rider(orbit::vehicle::Kind In, uint32 Seed, int32 Seat);
	ORBIT_API UStaticMesh* Thing(const TCHAR* Name);
	/** What goes on the head of somebody on a motorbike. */
	FOrbitPersonThing Helmet(uint32 Seed);
	/** In the hand of somebody with the act Phone, and an umbrella up or folded. */
	FOrbitPersonThing Phone();
	FOrbitPersonThing Umbrella(uint32 Seed, bool bOpen);
}
