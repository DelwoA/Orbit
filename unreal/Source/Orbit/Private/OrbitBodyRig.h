#pragma once

#include "BonePose.h"
#include "CoreMinimal.h"

/** The bones that the game turns by itself, by their names on Epic's skeleton. */
enum class EOrbitBone : uint8
{
	Root, Pelvis, Spine1, Spine3, Spine4, Spine5, Neck1, Neck2, Head,
	ClavicleL, UpperArmL, LowerArmL, HandL, ClavicleR, UpperArmR, LowerArmR, HandR,
	ThighL, CalfL, FootL, BallL, ThighR, CalfR, FootR, BallR,
	ForeTwist1L, ForeTwist2L, ForeTwist1R, ForeTwist2R, Count
};

/** A pose with the places of all bones in the space of the mesh, kept up to date while single bones are moved. */
class FOrbitRig
{
public:
	explicit FOrbitRig(FCompactPose& InPose);

	FCompactPoseBoneIndex Find(EOrbitBone Bone) const { return Known[int32(Bone)]; }
	bool Has(EOrbitBone Bone) const { return Find(Bone).IsValid(); }
	const FTransform& Mesh(EOrbitBone Bone) const { return Has(Bone) ? Places[Find(Bone).GetInt()] : FTransform::Identity; }
	FVector At(EOrbitBone Bone) const { return Mesh(Bone).GetLocation(); }
	FVector At(FCompactPoseBoneIndex Bone) const { return Places[Bone.GetInt()].GetLocation(); }

	/** Puts a bone somewhere else, with all that hang on it. */
	void Set(EOrbitBone Bone, const FTransform& InMesh) { if (Has(Bone)) { Set(Find(Bone), InMesh); } }
	/** Turns a bone about its own joint, by a turn in the space of the mesh. */
	void Turn(EOrbitBone Bone, const FQuat& By);
	/** Bends the two bones above `End` so that it gets to this place. The knee or elbow keeps pointing where it does. `EndTurn` is where the end faces after it. */
	void Reach(EOrbitBone Upper, EOrbitBone Joint, EOrbitBone End, const FVector& To, const FQuat& EndTurn, const FVector& Straight);

private:
	void Set(FCompactPoseBoneIndex Bone, const FTransform& InMesh);
	FCompactPose& Pose;
	TArray<FTransform, TInlineAllocator<128>> Places;
	FCompactPoseBoneIndex Known[int32(EOrbitBone::Count)];
};

/** Goes over from one movement to another without a blend of both: the difference at the start dies away, with the speed it had. */
class FOrbitInertia
{
public:
	/** `Now` is the first pose of the new movement; what was shown last comes from Remember. */
	void Begin(const FCompactPose& Now, float Seconds);
	/** Adds what is left of the difference. */
	void Apply(FCompactPose& Pose, float DeltaSeconds);
	/** Call it with every pose that is shown. */
	void Remember(const FCompactPose& Pose, float DeltaSeconds);
	/** What was shown last came from somewhere else, and stood still. */
	void Remember(TArray<FTransform>&& Pose) { Last = MoveTemp(Pose); Before = Last; LastDelta = 0.02f; }

private:
	/** A number that goes to 0 in `Ends` seconds from a value and a speed: a quintic, after D. Bollo, GDC 2018. */
	struct FFade
	{
		float Ends = 0, A = 0, B = 0, C = 0, Pull = 0, Speed = 0, Start = 0;
		void Set(float From, float InSpeed, float Seconds);
		float At(float T) const;
	};
	struct FJoint { FVector Axis = FVector::UpVector, Way = FVector::UpVector; FFade Turn, Shift; };
	TArray<FJoint> Bones;
	TArray<FTransform> Last, Before;
	float LastDelta = 0.02f, Clock = 0, Whole = 0;
};
