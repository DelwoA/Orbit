#include "OrbitBodyRig.h"

#include "BoneContainer.h"
#include "TwoBoneIK.h"

namespace
{
const TCHAR* const BoneNames[] = {
	TEXT("root"), TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head"),
	TEXT("clavicle_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"),
	TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r"),
	TEXT("lowerarm_twist_01_l"), TEXT("lowerarm_twist_02_l"), TEXT("lowerarm_twist_01_r"), TEXT("lowerarm_twist_02_r")};
static_assert(UE_ARRAY_COUNT(BoneNames) == int32(EOrbitBone::Count));
}

FOrbitRig::FOrbitRig(FCompactPose& InPose) : Pose(InPose)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	Places.SetNumUninitialized(Pose.GetNumBones());
	for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
	{
		const FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(B);
		Places[B.GetInt()] = Up.IsValid() ? Pose[B] * Places[Up.GetInt()] : Pose[B];
	}
	for (int32 N = 0; N < int32(EOrbitBone::Count); ++N)
	{
		static const TArray<FName> Names = [] { TArray<FName> Out; for (const TCHAR* Name : BoneNames) { Out.Add(Name); } return Out; }();
		const int32 Index = Bones.GetPoseBoneIndexForBoneName(Names[N]);
		Known[N] = Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
	}
}

void FOrbitRig::Set(FCompactPoseBoneIndex Bone, const FTransform& InMesh)
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Bone);
	Pose[Bone] = Up.IsValid() ? InMesh.GetRelativeTransform(Places[Up.GetInt()]) : InMesh;
	Pose[Bone].NormalizeRotation();
	Places[Bone.GetInt()] = InMesh;
	TBitArray<TInlineAllocator<8>> Moved(false, Places.Num());
	Moved[Bone.GetInt()] = true;
	for (int32 N = Bone.GetInt() + 1; N < Places.Num(); ++N)
	{
		const FCompactPoseBoneIndex P = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(N));
		if (!P.IsValid() || !Moved[P.GetInt()]) { continue; }
		Moved[N] = true;
		Places[N] = Pose[FCompactPoseBoneIndex(N)] * Places[P.GetInt()];
	}
}

void FOrbitRig::Turn(EOrbitBone Bone, const FQuat& By)
{
	if (!Has(Bone)) { return; }
	FTransform T = Mesh(Bone);
	T.SetRotation((By * T.GetRotation()).GetNormalized());
	Set(Bone, T);
}

void FOrbitRig::Reach(EOrbitBone Upper, EOrbitBone Joint, EOrbitBone End, const FVector& To, const FQuat& EndTurn, const FVector& Straight)
{
	if (!Has(Upper) || !Has(Joint) || !Has(End)) { return; }
	FTransform A = Mesh(Upper), B = Mesh(Joint), C = Mesh(End);
	const FVector Along = (C.GetLocation() - A.GetLocation()).GetSafeNormal();
	FVector Out = B.GetLocation() - A.GetLocation();
	Out -= Along * (Out | Along);
	// A straight limb does not say which way it bends.
	const FVector Pole = B.GetLocation() + (Out.SizeSquared() > 1 ? Out.GetSafeNormal() : Straight) * 60;
	AnimationCore::SolveTwoBoneIK(A, B, C, Pole, To, false, 1.0, 1.0);
	C.SetRotation(EndTurn);
	Set(Upper, A);
	Set(Joint, B);
	Set(End, C);
}

// ---- Going over from one movement to another --------------------------------------------------------------------------------------------

void FOrbitInertia::FFade::Set(float From, float InSpeed, float Seconds)
{
	*this = FFade();
	if (FMath::Abs(From) < 1e-5f || Seconds < 1e-3f) { return; }
	const float Sign = From < 0 ? -1.0f : 1.0f;
	const float X = From * Sign, V = FMath::Min(InSpeed * Sign, 0.0f);                             // a speed away from the goal would overshoot
	float T = Seconds;
	if (V < -1e-4f) { T = FMath::Min(T, -5 * X / V); }
	const float A0 = FMath::Max((-8 * V * T - 20 * X) / (T * T), 0.0f);
	const float T2 = T * T, T3 = T2 * T;
	Ends = T;
	A = -(A0 * T2 + 6 * V * T + 12 * X) / (2 * T3 * T2) * Sign;
	B = (3 * A0 * T2 + 16 * V * T + 30 * X) / (2 * T2 * T2) * Sign;
	C = -(3 * A0 * T2 + 12 * V * T + 20 * X) / (2 * T3) * Sign;
	Pull = A0 / 2 * Sign;
	Speed = V * Sign;
	Start = From;
}

float FOrbitInertia::FFade::At(float T) const
{
	return T >= Ends ? 0 : ((((A * T + B) * T + C) * T + Pull) * T + Speed) * T + Start;
}

void FOrbitInertia::Begin(const FCompactPose& Now, float Seconds)
{
	const int32 Count = Now.GetNumBones();
	Clock = 0;
	Whole = 0;
	if (Last.Num() != Count || Before.Num() != Count || Seconds < 0.01f) { return; }
	Whole = Seconds;
	Bones.SetNum(Count);
	for (const FCompactPoseBoneIndex I : Now.ForEachBoneIndex())
	{
		FJoint& B = Bones[I.GetInt()];
		const FTransform &Was = Last[I.GetInt()], &Earlier = Before[I.GetInt()];
		const FQuat Goal = Now[I].GetRotation().Inverse();
		FQuat Off = Was.GetRotation() * Goal, OffBefore = Earlier.GetRotation() * Goal;
		Off.EnforceShortestArcWith(FQuat::Identity);
		OffBefore.EnforceShortestArcWith(FQuat::Identity);
		FVector Axis;
		double Angle;
		Off.ToAxisAndAngle(Axis, Angle);
		if (Angle > UE_DOUBLE_PI) { Angle -= UE_DOUBLE_TWO_PI; }
		B.Axis = Axis;
		const float Past = float(2 * FMath::Atan2(FVector(OffBefore.X, OffBefore.Y, OffBefore.Z) | Axis, OffBefore.W));
		B.Turn.Set(float(Angle), FMath::Clamp((float(Angle) - FMath::UnwindRadians(Past)) / LastDelta, -20.0f, 20.0f), Seconds);
		const FVector Shift = Was.GetLocation() - Now[I].GetLocation();
		const double Far = Shift.Size();
		B.Way = Far > 1e-3 ? Shift / Far : FVector::UpVector;
		B.Shift.Set(float(Far), FMath::Clamp(float((Was.GetLocation() - Earlier.GetLocation()) | B.Way) / LastDelta, -500.0f, 500.0f), Seconds);
	}
}

void FOrbitInertia::Apply(FCompactPose& Pose, float DeltaSeconds)
{
	if (Whole <= 0 || Bones.Num() != Pose.GetNumBones()) { return; }
	Clock += DeltaSeconds;
	for (const FCompactPoseBoneIndex I : Pose.ForEachBoneIndex())
	{
		const FJoint& B = Bones[I.GetInt()];
		if (const float Angle = B.Turn.At(Clock); Angle != 0) { Pose[I].SetRotation((FQuat(B.Axis, Angle) * Pose[I].GetRotation()).GetNormalized()); }
		if (const float Far = B.Shift.At(Clock); Far != 0) { Pose[I].AddToTranslation(B.Way * Far); }
	}
	if (Clock >= Whole) { Whole = 0; }
}

void FOrbitInertia::Remember(const FCompactPose& Pose, float DeltaSeconds)
{
	if (DeltaSeconds < 1e-4f && Last.Num() == Pose.GetNumBones()) { return; }                       // the same moment once more
	Swap(Before, Last);
	Last.SetNum(Pose.GetNumBones());
	for (const FCompactPoseBoneIndex I : Pose.ForEachBoneIndex()) { Last[I.GetInt()] = Pose[I]; }
	if (Before.Num() != Last.Num()) { Before = Last; }
	LastDelta = FMath::Max(DeltaSeconds, 0.004f);
}
