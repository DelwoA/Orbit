#include "OrbitPersonBeast.h"

#include "Animation/AnimInstanceProxy.h"
#include "Components/SkeletalMeshComponent.h"

using orbit::Act;

namespace
{
float Part(float V) { return V - FMath::FloorToFloat(V); }

struct FOrbitBeastProxy : public FAnimInstanceProxy
{
	explicit FOrbitBeastProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		Ask = CastChecked<UOrbitPersonBeast>(Instance)->Ask;
		Place = Instance->GetSkelMeshComponent()->GetComponentTransform();
	}

	virtual void Update(float DeltaSeconds) override { Delta += DeltaSeconds; Clock += DeltaSeconds; }

	/** Goes to a share in some time, for changes between standing, lying and grazing. */
	static void Go(float& Now, bool bOn, float Dt, float PerSecond) { Now = FMath::FInterpConstantTo(Now, bOn ? 1.0f : 0.0f, Dt, PerSecond); }

	virtual bool Evaluate(FPoseContext& Output) override
	{
		FCompactPose& Pose = Output.Pose;
		Pose.ResetToRefPose();
		const float Dt = bFirst ? 100 : Delta;
		Delta = 0;
		bFirst = false;
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		// Turns of joints: about the axis to the left of the animal, positive is forwards for what hangs down and upwards for what points ahead.
		TMap<FName, FQuat, TInlineSetAllocator<64>> Turns;
		const auto Nod = [&Turns](const TCHAR* Bone, float By) { FQuat& Q = Turns.FindOrAdd(Bone, FQuat::Identity); Q = FQuat(FVector::ForwardVector, By) * Q; };
		const auto Yaw = [&Turns](const TCHAR* Bone, float By) { FQuat& Q = Turns.FindOrAdd(Bone, FQuat::Identity); Q = FQuat(FVector::UpVector, By) * Q; };

		Go(Lies, Ask.Act == Act::Sleep, Dt, 0.9f);
		Go(Grazes, Ask.Act == Act::Graze, Dt, 0.5f);
		Swing += (Ask.Swing - Swing) * (1 - FMath::Exp(-Dt * 7));
		const float Own = float(Ask.Seed % 1000) * 0.0063f, T = Clock + Own * 10;

		// Legs. A foot stands for a bit more than half of the stride and goes back evenly; then it folds and comes forward.
		struct FLeg { const TCHAR *Upper, *Lower, *Foot, *Toe; float At; bool bHind; };
		const FLeg Legs[] = {{TEXT("L_Thigh"), TEXT("L_Calf"), TEXT("L_Foot"), TEXT("L_Toe0"), 0, true}, {TEXT("R_Thigh"), TEXT("R_Calf"), TEXT("R_Foot"), TEXT("R_Toe0"), 0.5f, true},
			{TEXT("L_UpperArm"), TEXT("L_Forearm"), TEXT("L_Hand"), TEXT("L_Finger0"), Ask.bTrots ? 0.5f : 0.25f, false}, {TEXT("R_UpperArm"), TEXT("R_Forearm"), TEXT("R_Hand"), TEXT("R_Finger0"), Ask.bTrots ? 0.0f : 0.75f, false}};
		constexpr float Stands = 0.60f;
		for (const FLeg& L : Legs)
		{
			const float P = Part(Ask.Phase - L.At);
			const bool bDown = P < Stands;
			const float U = bDown ? P / Stands : (P - Stands) / (1 - Stands);
			const float Way = bDown ? 1 - 2 * U : -1 + 2 * FMath::SmoothStep(0.0f, 1.0f, U);
			const float Fold = bDown ? 0 : FMath::Sin(U * UE_PI);
			const float S = Swing * Way, F = Swing * Fold;
			Nod(L.Upper, S * 0.95f + F * (L.bHind ? 0.35f : 0.25f));
			Nod(L.Lower, -F * (L.bHind ? 1.3f : 1.5f));
			Nod(L.Foot, F * (L.bHind ? 1.0f : -1.0f) - S * 0.15f);
			Nod(L.Toe, bDown ? 0 : -F * 0.6f);
			// Lying on the side the legs are half drawn up, each a little differently.
			const float Drawn = Lies * (0.25f + 0.25f * Part(Own + L.At * 1.7f));
			Nod(L.Upper, Drawn * (L.bHind ? 0.8f : 0.3f));
			Nod(L.Lower, -Drawn * 1.3f);
		}
		const float Bob = Swing * FMath::Sin(Ask.Phase * UE_TWO_PI * 2) * (Ask.bCow ? 1.6f : 1.2f);

		// Head: nods with the steps, looks about or at somebody, goes down to the grass, is thrown up in barking.
		Nod(TEXT("Neck1"), Swing * 0.12f * FMath::Sin(Ask.Phase * UE_TWO_PI * 2 + 0.8f));
		FVector2f Goal(0.35f * FMath::PerlinNoise1D(T * 0.23f) * (1 - Lies), 0.12f * FMath::PerlinNoise1D(T * 0.19f + 40));
		if (Ask.bLook)
		{
			const FVector To = Place.InverseTransformPosition(Ask.LookAt);
			const float A = FMath::Atan2(-float(To.X), float(To.Y));
			if (FMath::Abs(A) < 2.2f) { Goal = FVector2f(FMath::Clamp(A, -1.2f, 1.2f), FMath::Clamp(FMath::Atan2(float(To.Z) - (Ask.bCow ? 120 : 45), float(To.Size2D())), -0.4f, 0.6f)); }
		}
		Look += (Goal - Look) * (1 - FMath::Exp(-Dt * (Ask.bCow ? 1.8f : 5.0f)));
		const float Free = (1 - Lies) * (1 - Grazes);
		for (const TPair<const TCHAR*, float>& B : {TPair<const TCHAR*, float>{TEXT("Neck1"), 0.3f}, {TEXT("Neck2"), 0.3f}, {TEXT("Head"), 0.4f}}) { Nod(B.Key, Look.Y * B.Value * Free); Yaw(B.Key, Look.X * B.Value * Free); }
		const float Chews = Grazes * FMath::Sin(T * 5.5f), Pulls = Grazes * FMath::Max(0.0f, FMath::Sin(T * 1.1f)) * 0.10f;
		Nod(TEXT("Neck"), -Grazes * 0.62f + Pulls);
		Nod(TEXT("Neck1"), -Grazes * 0.45f);
		Nod(TEXT("Neck2"), -Grazes * 0.35f);
		Nod(TEXT("Head"), Grazes * 0.30f);
		Yaw(TEXT("Neck"), Grazes * 0.30f * FMath::Sin(T * 0.31f));
		float Mouth = Ask.bCow ? 0.05f * FMath::Max(0.0f, Chews) + 0.05f * FMath::Max(0.0f, FMath::Sin(T * 5.5f)) * (1 - Grazes) * float(Ask.Seed % 2) : 0.16f * (1 - Lies) * (0.6f + 0.4f * FMath::Sin(T * 17));
		if (Ask.Act == Act::Bark)
		{
			const float B = FMath::Max(0.0f, FMath::Sin(Ask.ActTime * UE_TWO_PI * 1.9f));
			Mouth = 0.55f * B;
			Nod(TEXT("Neck1"), 0.18f + 0.14f * B);
			Nod(TEXT("Head"), 0.12f * B);
			Nod(TEXT("Spine1"), 0.05f * B);
		}
		Nod(TEXT("Xtra_Mouth"), -Mouth);

		// Tail and ears.
		const float Wag = Ask.bCow ? 0.45f * FMath::Max(0.0f, FMath::Sin(T * 0.55f)) * FMath::Sin(T * 3.1f) : (Ask.Seed % 3 == 0 ? 0.55f : 0.12f) * FMath::Sin(T * (Ask.Seed % 3 == 0 ? 15.0f : 2.0f)) * (1 - Lies);
		const FQuat Across = Ask.bCow ? FQuat(FVector::RightVector, Wag) : FQuat(FVector::RightVector, Wag) * FQuat(FVector::ForwardVector, -0.35f * float(Ask.Seed % 5) * 0.4f);
		for (const TCHAR* B : {TEXT("Tail"), TEXT("Tail1"), TEXT("Tail2"), TEXT("Tail3")}) { FQuat& Q = Turns.FindOrAdd(B, FQuat::Identity); Q = FQuat::Slerp(FQuat::Identity, Across, 0.6) * Q; }
		const float Flick = FMath::Pow(FMath::Max(0.0f, FMath::Sin(T * 0.9f)), 24.0f) * FMath::Sin(T * 22) * 0.4f;
		for (const TCHAR* B : {TEXT("Ear_L"), TEXT("EarR"), TEXT("Ear_R")}) { Turns.Add(B, FQuat(FVector::ForwardVector, Flick)); }
		const float Breath = 1 + (Lies > 0.5f ? 0.030f : 0.014f) * FMath::Sin(T * (Ask.bCow ? 1.7f : 2.4f));

		// From the hips outwards: every joint turns in the axes of the resting animal, and carries what hangs on it.
		TArray<FTransform, TInlineAllocator<64>> Rested, Turned;
		TArray<FQuat, TInlineAllocator<64>> Carried;
		Rested.SetNum(Pose.GetNumBones());
		Turned.SetNum(Pose.GetNumBones());
		Carried.SetNum(Pose.GetNumBones());
		for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
		{
			const int32 N = B.GetInt();
			const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(B);
			Rested[N] = Above.IsValid() ? Pose[B] * Rested[Above.GetInt()] : Pose[B];
			const FQuat* By = Turns.Find(Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(B).GetInt()));
			Carried[N] = (Above.IsValid() ? Carried[Above.GetInt()] : FQuat::Identity) * (By ? *By : FQuat::Identity);
			const FVector Off = Above.IsValid() ? Rested[N].GetLocation() - Rested[Above.GetInt()].GetLocation() : Rested[N].GetLocation();
			const FVector At = Above.IsValid() ? Turned[Above.GetInt()].GetLocation() + Carried[Above.GetInt()].RotateVector(Off) : Off;
			Turned[N] = FTransform(Carried[N] * Rested[N].GetRotation(), At, Rested[N].GetScale3D());
		}
		// All of it at once: the bobbing, and lying down on one side.
		const float Down = FMath::SmoothStep(0.0f, 1.0f, Lies), Half = Ask.bCow ? 28.0f : 8.5f, Back = Ask.bCow ? 105.0f : 33.0f;
		const float Side = Ask.Seed % 2 ? 1.0f : -1.0f;
		const FQuat Roll(FVector::RightVector, Side * Down * 1.50f);
		const FTransform Whole(Roll, FVector(0, 0, Bob * 0.5f) + FVector(-Side * Back * 0.5f * Down, 0, Half * Down));
		for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
		{
			const int32 N = B.GetInt();
			const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(B);
			FTransform Now = Above.IsValid() ? Turned[N] * Whole : Turned[N];
			if (Above.IsValid()) { Turned[N] = Now; }
			Pose[B] = Above.IsValid() ? Now.GetRelativeTransform(Turned[Above.GetInt()]) : Now;
			Pose[B].NormalizeRotation();
		}
		const int32 Chest = Bones.GetPoseBoneIndexForBoneName(TEXT("Spine1"));
		if (Chest != INDEX_NONE) { const FCompactPoseBoneIndex B = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Chest)); if (B.IsValid()) { Pose[B].SetScale3D(FVector(1, Breath, Breath)); } }
		return true;
	}

private:
	FOrbitBeastAsk Ask;
	FTransform Place;
	float Delta = 0, Clock = 0, Lies = 0, Grazes = 0, Swing = 0;
	FVector2f Look = FVector2f::ZeroVector;
	bool bFirst = true;
};
}

FAnimInstanceProxy* UOrbitPersonBeast::CreateAnimInstanceProxy() { return new FOrbitBeastProxy(this); }
