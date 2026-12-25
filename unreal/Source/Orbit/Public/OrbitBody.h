#pragma once

#include "Animation/AnimInstance.h"
#include "CoreMinimal.h"

#include "OrbitBody.generated.h"

class UAnimSequenceBase;
class USkeletalMeshComponent;

/** A recorded movement, and what player.json says about it. */
struct FOrbitClip
{
	FName Name;
	UAnimSequenceBase* Asset = nullptr;          // UOrbitClips keeps it alive
	float Seconds = 1;
	bool bLoop = false;
	// Walking and running: how fast and which way (degrees, 90 is right) it goes, how many double steps it has, and when each foot stands, in parts of a double step.
	float Speed = 0, Way = 0;
	int32 Cycles = 1;
	float LeftAt = 0, LeftFor = 0, RightAt = 0.5f, RightFor = 0;
	TArray<FVector2f> Travel;                    // for each frame, 30 a second: the way ahead and to the right that was taken out of it, centimetres
	float Lands = 0, Reach = 0;                  // blows: seconds until it lands, and how far ahead of the body that is
	FName Bone;                                  // and what hits

	TArray<FVector3f> Hips;                      // for each frame: ahead, to the right, up, centimetres. Only of movements for seats.

	FVector2f TravelAt(float Time) const;
	/** In the space of an actor that looks along x, from the ground between its feet. */
	FVector HipsAt(float Time) const;
};

/** What hands and feet look for in a vehicle, in its space: centimetres in Unreal's axes, the nose at -y. */
struct FOrbitSeat
{
	bool bDoor = false, bBars = false, bPegs = false;
	FVector Handle = FVector::ZeroVector, Hinge = FVector::ZeroVector;         // of the driver's door
	/** Of the left and the right grip of a handlebar: the middle, and a point nearer the middle of the vehicle. */
	FVector Bars[2] = {FVector::ZeroVector, FVector::ZeroVector}, BarsIn[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector Pegs = FVector::ZeroVector;                                        // the one on the right
};

/** Every movement of player.json, loaded once and shared by all bodies. */
UCLASS(Transient)
class ORBIT_API UOrbitClips : public UObject
{
	GENERATED_BODY()

public:
	static const UOrbitClips* Get(const UObject* World);
	/** Null when there is none of this name: the content has not been made. */
	const FOrbitClip* Find(FName Name) const { return Clips.Find(Name); }
	const FOrbitSeat& Seat(FName Vehicle) const { static const FOrbitSeat None; const FOrbitSeat* Found = Seats.Find(Vehicle); return Found ? *Found : None; }

private:
	void Load();
	UPROPERTY() TArray<TObjectPtr<UAnimSequenceBase>> Assets;
	TMap<FName, FOrbitClip> Clips;
	TMap<FName, FOrbitSeat> Seats;
};

enum class EOrbitLimb : uint8 { LeftHand, RightHand, LeftFoot, RightFoot, Count };

/** A place in the world that a hand or a foot has to be at. */
struct FOrbitReach
{
	bool bOn = false;
	FVector At = FVector::ZeroVector;            // of the wrist or the ankle
	bool bTurn = false;                          // also turn the hand or the foot
	FQuat Turn = FQuat::Identity;                // of the bone, in the world
	float Quick = 8;                             // how fast it goes there and comes back, per second
	float Palm = 0;                              // `At` is for the palm, this far beyond the wrist
	FVector Along = FVector::ZeroVector;         // `At` is a bar that the hand is closed round: which way the thumb is along it, in the world
	void Go(const FVector& To, float HowQuick = 8) { bOn = true; bTurn = false; At = To; Quick = HowQuick; Palm = 0; Along = FVector::ZeroVector; }
	void Hold(const FVector& What, float HowQuick = 8) { Go(What, HowQuick); Palm = 8.5f; }
	void Grasp(const FVector& Bar, const FVector& ToThumb, float HowQuick = 8) { Go(Bar, HowQuick); Along = ToThumb; }
	void Free(float HowQuick = 6) { bOn = false; Quick = HowQuick; }
};

/** What the owner of a body wants to see. The owner fills it in each frame; the body does the rest. */
struct FOrbitBodyAsk
{
	/** The movement. None: it stands, walks and runs as Velocity says. */
	const FOrbitClip* Clip = nullptr;
	uint32 Turn = 0;                             // another number starts the same movement again; Play() sees to it
	float Pace = 1;
	float From = 0;                              // seconds into the movement where it begins
	float Time = -1;                             // not below 0: the owner says where in the movement it is, in seconds
	float Blend = 0.2f;                          // seconds to go over from what it did before

	FVector Velocity = FVector::ZeroVector;      // over the ground, centimetres per second, world
	FVector2f Lean = FVector2f::ZeroVector;      // radians: x ahead, y to the right; the whole body, from the feet
	FVector2f Bow = FVector2f::ZeroVector;       // the same for the upper body alone
	bool bFeet = true;                           // the feet stand on the ground: they stay where they are put down and follow slopes and steps
	float Breath = 0;                            // 0 calm, 1 heavy
	float Wide = 0;                              // 0 to 1: careful steps on slippery ground
	float Limp = 0;
	float Fists = 0, Grip = 0;                   // hands closed, or round something
	FVector HipsShift = FVector::ZeroVector;     // moves the hips and all above them, centimetres in the space of the mesh
	bool bLook = false;
	FVector LookAt = FVector::ZeroVector;        // the head turns to this place in the world
	FOrbitReach Limbs[int32(EOrbitLimb::Count)];

	void Play(const FOrbitClip* NewClip, float NewBlend = 0.2f, float NewPace = 1, float NewFrom = 0)
	{
		if (!NewClip) { Stand(NewBlend); return; }
		Clip = NewClip; ++Turn; Blend = NewBlend; Pace = NewPace; From = NewFrom; Time = -1;
	}
	/** Plays it unless it already goes on. */
	void Keep(const FOrbitClip* NewClip, float NewBlend = 0.25f, float NewPace = 1)
	{
		if (Clip != NewClip) { Play(NewClip, NewBlend, NewPace); }
		Pace = NewPace;
	}
	void Stand(float NewBlend = 0.25f) { if (Clip) { Clip = nullptr; ++Turn; Blend = NewBlend; } }
	FOrbitReach& Limb(EOrbitLimb L) { return Limbs[int32(L)]; }
	void FreeLimbs(float Quick = 6) { for (FOrbitReach& R : Limbs) { R.Free(Quick); } }
};

/** What the body did in the last frame. */
struct FOrbitBodyTell
{
	float Time = 0;                              // seconds into the movement
	bool bEnded = false;                         // a movement that does not go round is at its end
	bool bSteps[2] = {false, false};             // the left or right foot came down in this frame
	FVector Feet[2] = {FVector::ZeroVector, FVector::ZeroVector};      // the balls of the feet, world
};

/** Moves the bones: blends recorded movements, keeps feet on the ground and hands on what they hold. Works on Epic's skeleton. */
UCLASS(Transient, NotBlueprintable)
class ORBIT_API UOrbitBody : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Puts a body of /Game/Player/Bodies on the mesh and lets it move. Without the content it is Epic's mannequin; null when that is missing too. */
	static UOrbitBody* Wear(USkeletalMeshComponent& Mesh, const TCHAR* Name);

	FOrbitBodyAsk Ask;
	const FOrbitBodyTell& Tell() const { return Told; }

	/** The upper body gives way to a blow that goes in this direction (world), 0 to 1 strong. A high one turns the head further. */
	void Reel(const FVector& Way, float Strength, bool bHigh);
	/** Remembers the pose that the physics made, before the mesh is put back on its place. */
	void HoldPose();
	/** The next frame goes over from the pose of HoldPose. The mesh is where it will be from now on. */
	void BlendFromPhysics(float Seconds);

	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	// For the proxy, see OrbitBody.cpp.
	struct FFloor { float Height = 0; FVector Normal = FVector::UpVector; };
	FFloor Floors[2];
	FVector ReelPush = FVector::ZeroVector;
	bool bReelHigh = false;
	TArray<FTransform> Shown;                    // local transforms of the mesh's bones, when HoldPose was called
	FTransform HeldHips;                         // and the hips in the world
	float ShownBlend = 0;
	FOrbitBodyTell Told;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
