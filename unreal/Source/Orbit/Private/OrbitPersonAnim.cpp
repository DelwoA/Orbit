#include "OrbitPersonAnim.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "OrbitBodyRig.h"
#include "OrbitPersonClips.h"
#include "TwoBoneIK.h"

using orbit::Act;

namespace
{
const FVector Up = FVector::UpVector, Ahead = FVector::RightVector, Side = FVector::ForwardVector;            // of the mesh: it faces +y, and +x is its left
constexpr float ClipHips = 89.5f;                // how high the hips of the clips stand

enum EBone : int32
{
	Root, Pelvis, Spine, Spine1, Spine2, Neck, Head, REye, LEye, MJaw, REyeBlinkTop, LEyeBlinkTop,
	L_Clavicle, L_UpperArm, L_Forearm, L_Hand, R_Clavicle, R_UpperArm, R_Forearm, R_Hand, L_Thigh, L_Calf, L_Foot, L_Toe0, R_Thigh, R_Calf, R_Foot, R_Toe0, BoneCount
};
const TCHAR* const BoneNames[] = {TEXT("root"), TEXT("Pelvis"), TEXT("Spine"), TEXT("Spine1"), TEXT("Spine2"), TEXT("Neck"), TEXT("Head"), TEXT("REye"), TEXT("LEye"), TEXT("MJaw"), TEXT("REyeBlinkTop"),
	TEXT("LEyeBlinkTop"), TEXT("L_Clavicle"), TEXT("L_UpperArm"), TEXT("L_Forearm"), TEXT("L_Hand"), TEXT("R_Clavicle"), TEXT("R_UpperArm"), TEXT("R_Forearm"), TEXT("R_Hand"), TEXT("L_Thigh"), TEXT("L_Calf"),
	TEXT("L_Foot"), TEXT("L_Toe0"), TEXT("R_Thigh"), TEXT("R_Calf"), TEXT("R_Foot"), TEXT("R_Toe0")};
static_assert(UE_ARRAY_COUNT(BoneNames) == BoneCount);

float Part(float V) { return V - FMath::FloorToFloat(V); }
float Smooth(float From, float To, float V) { return FMath::SmoothStep(From, To, V); }
/** The same number from 0 to 1 for the same seed. */
float Dice(uint32 Seed, uint32 Which) { return float(HashCombineFast(GetTypeHash(Seed), Which * 2654435761u) & 0xffff) / 65535.0f; }
}

struct FOrbitPersonProxy : public FAnimInstanceProxy
{
	explicit FOrbitPersonProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void Initialize(UAnimInstance* Instance) override
	{
		FAnimInstanceProxy::Initialize(Instance);
		Clips = UOrbitPersonClips::Get(Instance);
	}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		UOrbitPersonAnim* Body = CastChecked<UOrbitPersonAnim>(Instance);
		Ask = Body->Ask;
		Place = Instance->GetSkelMeshComponent()->GetComponentTransform();
		if (Body->bRestart) { bRestart = true; Body->bRestart = false; }
		if (Body->ShownBlend > 0)
		{
			Shown = MoveTemp(Body->Shown);
			ShownBlend = Body->ShownBlend;
			Body->ShownBlend = 0;
		}
	}

	virtual void Update(float DeltaSeconds) override { Delta += DeltaSeconds; Clock += DeltaSeconds; }

	virtual bool Evaluate(FPoseContext& Output) override
	{
		FCompactPose& Pose = Output.Pose;
		const float Dt = Delta;
		Delta = 0;
		if (!Clips) { Pose.ResetToRefPose(); return true; }
		if (Rest.Num() != Pose.GetNumBones()) { Learn(Pose); }

		const FOrbitPersonClip* Was = Base;
		if (!Ask.Seat.IsNone()) { Base = Clips->Find(Ask.Seat); Still(Pose, 0); }
		else if (Ask.Act == Act::Walk || Ask.Act == Act::Run) { Base = nullptr; Gait(Pose); }
		else { Do(Pose); }
		OwnBones(Pose);
		Arms(Pose, Dt);

		if (bRestart) { Inertia = FOrbitInertia(); bRestart = false; }
		else if (ShownBlend > 0)
		{
			TArray<FTransform> From;
			From.SetNum(Pose.GetNumBones());
			for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
			{
				const int32 M = Pose.GetBoneContainer().MakeMeshPoseIndex(B).GetInt();
				From[B.GetInt()] = Shown.IsValidIndex(M) ? Shown[M] : Pose[B];
			}
			Inertia.Remember(MoveTemp(From));
			Inertia.Begin(Pose, ShownBlend);
		}
		else if (Was != Base) { Inertia.Begin(Pose, Ask.Act == Act::Strike || Ask.Act == Act::Reel ? 0.10f : 0.32f); }
		ShownBlend = 0;
		Inertia.Apply(Pose, Dt);
		Inertia.Remember(Pose, Dt);

		if (Ask.bNear && Ask.Act != Act::Lie)
		{
			Places.SetNumUninitialized(Pose.GetNumBones());
			for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
			{
				const FCompactPoseBoneIndex Above = Pose.GetBoneContainer().GetParentBoneIndex(B);
				Places[B.GetInt()] = Above.IsValid() ? Pose[B] * Places[Above.GetInt()] : Pose[B];
			}
			Legs(Pose);
			Look(Pose, Dt);
			Face(Pose);
		}
		return true;
	}

private:
	/** The resting pose of this body, and where its bones are. Levels of detail further away have fewer of them. */
	void Learn(const FCompactPose& Pose)
	{
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		FCompactPose Rested;
		Rested.SetBoneContainer(&Bones);
		Rested.ResetToRefPose();
		Rest.SetNum(Pose.GetNumBones());
		for (const FCompactPoseBoneIndex B : Rested.ForEachBoneIndex()) { Rest[B.GetInt()] = Rested[B]; }
		static const TArray<FName> Names = [] { TArray<FName> Out; for (const TCHAR* Name : BoneNames) { Out.Add(Name); } return Out; }();
		for (int32 N = 0; N < BoneCount; ++N)
		{
			const int32 Index = Bones.GetPoseBoneIndexForBoneName(Names[N]);
			Known[N] = Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
		}
		for (int32 A = 0; A < 2; ++A)
		{
			ArmBones[A].Reset();
			const FCompactPoseBoneIndex Top = Known[A == 0 ? L_UpperArm : R_UpperArm];
			for (const FCompactPoseBoneIndex B : Rested.ForEachBoneIndex())
			{
				FCompactPoseBoneIndex Above = B;
				while (Above.IsValid() && Above != Top) { Above = Bones.GetParentBoneIndex(Above); }
				if (Above.IsValid() && Top.IsValid()) { ArmBones[A].Add(B); }
			}
		}
		HipsHigh = Known[Pelvis].IsValid() ? float((Rested[Known[Pelvis]] * Rested[FCompactPoseBoneIndex(0)]).GetLocation().Z) : ClipHips;
		Inertia = FOrbitInertia();
	}

	void Sample(const FOrbitPersonClip& Clip, float At, FCompactPose& Pose) const
	{
		FBlendedCurve Curve;
		Curve.InitFrom(Pose.GetBoneContainer());
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData Data(Pose, Curve, Attributes);
		Clip.Asset->GetAnimationPose(Data, FAnimExtractContext(double(FMath::Clamp(At, 0.0f, Clip.Seconds)), false, {}, Clip.bLoop));
	}

	static void Mix(FCompactPose& Into, const FCompactPose& Other, float Share)
	{
		for (const FCompactPoseBoneIndex B : Into.ForEachBoneIndex())
		{
			FTransform& T = Into[B];
			T.SetLocation(FMath::Lerp(T.GetLocation(), Other[B].GetLocation(), double(Share)));
			T.SetRotation(FQuat::FastLerp(T.GetRotation(), Other[B].GetRotation(), double(Share)).GetNormalized());
		}
	}

	void Still(FCompactPose& Pose, float At) const
	{
		if (Base) { Sample(*Base, At, Pose); } else { Pose.ResetToRefPose(); }
	}

	const FOrbitPersonClip* Standing() const
	{
		if (Ask.bWoman) { return Clips->Find(TEXT("f_idle_neutral_01")); }
		const float D = Dice(Ask.Seed, 1);
		return Clips->Find(D < 0.4f ? TEXT("m_idle_neutral_01") : D < 0.8f ? TEXT("m_idle_neutral_04") : TEXT("m_idle_look_around_01"));
	}

	/** Everybody is somewhere else in the same movement. */
	float Turn(const FOrbitPersonClip& Clip) const { return FMath::Fmod(Clock * (0.92f + 0.16f * Dice(Ask.Seed, 2)) + Dice(Ask.Seed, 3) * Clip.Seconds, Clip.Seconds); }

	void Do(FCompactPose& Pose)
	{
		const bool W = Ask.bWoman, bOther = Dice(Ask.Seed, 4) < 0.5f;
		FName Name;
		float At = -1;                                             // goes round by itself
		switch (Ask.Act)
		{
		case Act::Talk: Name = W ? TEXT("f_gestic_talk_neutral_01") : TEXT("m_gestic_talk_neutral_01"); break;
		case Act::Listen: case Act::Buy: Name = W ? TEXT("f_idle_neutral_01") : TEXT("m_gestic_listen_neutral_01"); break;
		case Act::Phone: Name = W ? TEXT("f_cell_phone_textmessage") : bOther ? TEXT("m_cell_phone_talk_01") : TEXT("m_cell_phone_textmessage"); break;
		case Act::Sit: Name = W ? TEXT("f_sit_chair_idle_neutral_01") : TEXT("m_sit_chair_idle_neutral_01"); break;
		case Act::Nervous: Name = W ? TEXT("f_idle_nervous_01") : TEXT("m_idle_nervous_01"); break;
		case Act::Cower: Name = TEXT("cower"); break;
		case Act::Argue: Name = W ? TEXT("f_gestic_talk_angry_01") : bOther ? TEXT("m_gestic_talk_angry_01") : TEXT("m_gestic_talk_angry_02"); break;
		case Act::HandsUp: Name = TEXT("hands_up"); break;
		case Act::Guard: Name = TEXT("guard"); break;
		case Act::Strike: Name = (uint32(Clock * 3) + Ask.Seed) % 2 && Base != Clips->Find(TEXT("jab")) ? TEXT("cross") : TEXT("jab"); break;
		case Act::Reel: Name = bOther ? TEXT("hit_chest") : TEXT("hit_head"); break;
		case Act::Lie: Name = Ask.bFaceDown ? TEXT("get_up_front") : TEXT("get_up_back"); At = 0; break;
		case Act::Rise: Name = Ask.bFaceDown ? TEXT("get_up_front") : TEXT("get_up_back"); break;
		default: break;
		}
		// The one that is under way stays: which hand strikes is chosen once.
		if (Ask.Act == Act::Strike && Base && (Base->Name == TEXT("jab") || Base->Name == TEXT("cross")) && Ask.ActTime > 0.05f) { Name = Base->Name; }
		Base = Name.IsNone() ? Standing() : Clips->Find(Name);
		if (!Base) { Pose.ResetToRefPose(); return; }
		if (Ask.Act == Act::Rise) { At = Ask.ActTime * Base->Seconds / orbit::RiseSeconds; }
		else if (!Base->bLoop && At < 0) { At = Ask.ActTime; }
		Sample(*Base, At < 0 ? Turn(*Base) : At, Pose);
		if (Ask.Act == Act::Guard && FMath::Abs(Ask.Ahead) + FMath::Abs(Ask.Left) > 15)
		{
			// Circling: the legs take small steps under the fists.
			FCompactPose Steps;
			Steps.SetBoneContainer(&Pose.GetBoneContainer());
			Walking(Steps, 60);
			for (const EBone B : {L_Thigh, L_Calf, L_Foot, R_Thigh, R_Calf, R_Foot})
			{
				if (Known[B].IsValid()) { Pose[Known[B]].SetRotation(FQuat::Slerp(Pose[Known[B]].GetRotation(), Steps[Known[B]].GetRotation(), 0.6)); }
			}
		}
	}

	/** Both neighbours of this speed at the same moment of the step. */
	void Walking(FCompactPose& Pose, float Speed)
	{
		const TArray<const FOrbitPersonClip*>& List = Clips->Gaits(Ask.bWoman);
		StrideOf = 0;
		if (List.IsEmpty()) { Pose.ResetToRefPose(); return; }
		int32 N = 0;
		while (N + 1 < List.Num() && List[N + 1]->Speed < Speed) { ++N; }
		const FOrbitPersonClip &A = *List[N], &B = *List[FMath::Min(N + 1, List.Num() - 1)];
		const float Share = &A == &B ? 0 : FMath::Clamp((Speed - A.Speed) / (B.Speed - A.Speed), 0.0f, 1.0f);
		const float At = Ask.Ahead < -5 ? 1 - Ask.Phase : Ask.Phase;
		Sample(A, At * A.Seconds, Pose);
		StrideOf = FMath::Lerp(A.Speed * A.Seconds, B.Speed * B.Seconds, Share);
		if (Share < 0.02f) { return; }
		FCompactPose Other;
		Other.SetBoneContainer(&Pose.GetBoneContainer());
		Sample(B, At * B.Seconds, Other);
		Mix(Pose, Other, Share);
	}

	void Gait(FCompactPose& Pose)
	{
		const float Speed = FMath::Sqrt(Ask.Ahead * Ask.Ahead + Ask.Left * Ask.Left);
		Walking(Pose, Speed);
		const float Moving = Smooth(8, 45, Speed);
		if (Moving < 0.99f)
		{
			if (const FOrbitPersonClip* S = Standing())
			{
				FCompactPose Other;
				Other.SetBoneContainer(&Pose.GetBoneContainer());
				Sample(*S, Turn(*S), Other);
				Mix(Pose, Other, 1 - Moving);
			}
		}
		// Sideways the legs point where they go, and the chest stays.
		const float Off = FMath::Clamp(FMath::Atan2(Ask.Left, FMath::Max(FMath::Abs(Ask.Ahead), 20.0f)), -0.9f, 0.9f) * Moving * (Ask.Ahead < -5 ? -1.0f : 1.0f);
		if (FMath::Abs(Off) > 0.03f && Known[Pelvis].IsValid() && Known[Spine1].IsValid())
		{
			const FQuat By(Up, -Off);
			FTransform& Hips = Pose[Known[Pelvis]];
			const FQuat Above = Pose[FCompactPoseBoneIndex(0)].GetRotation();
			Hips.SetRotation(Above.Inverse() * By * Above * Hips.GetRotation());
			FTransform T = Pose[Known[Spine1]];
			const FQuat Holds = Above * Hips.GetRotation() * (Known[Spine].IsValid() ? Pose[Known[Spine]].GetRotation() : FQuat::Identity);
			T.SetRotation(Holds.Inverse() * FQuat(Up, Off) * Holds * T.GetRotation());
			Pose[Known[Spine1]] = T;
		}
	}

	/** The clips are those of one man. Everybody else keeps the lengths of their own bones. */
	void OwnBones(FCompactPose& Pose) const
	{
		for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
		{
			if (B != Known[Pelvis]) { Pose[B].SetLocation(Rest[B.GetInt()].GetLocation()); }
		}
		Pose[FCompactPoseBoneIndex(0)] = Rest[0];
		if (!Known[Pelvis].IsValid()) { return; }
		if (Ask.Seat.IsNone()) { Pose[Known[Pelvis]].ScaleTranslation(HipsHigh / ClipHips); }
		else { Pose[Known[Pelvis]].SetLocation(Rest[0].InverseTransformPosition(Ask.Hips)); }
	}

	/** What is carried decides about one arm, whatever the rest of the body does. */
	void Arms(FCompactPose& Pose, float Dt)
	{
		const bool bFree = Ask.Seat.IsNone() && (Ask.Act < Act::Cower || Ask.Act == Act::Sleep);
		const auto Over = [&](float& Share, bool bOn, int32 Arm, const TCHAR* Name, float Most)
		{
			Share = FMath::FInterpConstantTo(Share, bOn && bFree ? Most : 0.0f, Dt, 3.0f);
			const FOrbitPersonClip* C = Share > 0.01f ? Clips->Find(Name) : nullptr;
			if (!C) { return; }
			FCompactPose Other;
			Other.SetBoneContainer(&Pose.GetBoneContainer());
			Sample(*C, 0, Other);
			for (const FCompactPoseBoneIndex B : ArmBones[Arm]) { Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), Other[B].GetRotation(), double(Smooth(0, 1, Share)))); }
		};
		Over(Umbrella, Ask.bUmbrella, 1, TEXT("arm_umbrella"), 1);
		Over(Bag, Ask.bBag && Ask.Act != Act::Talk && Ask.Act != Act::Argue, 0, TEXT("arm_bag"), 0.8f);
		Over(Basket, Ask.bBasket, 0, TEXT("arm_basket"), 1);
	}

	FVector At(EBone B) const { return Known[B].IsValid() ? Places[Known[B].GetInt()].GetLocation() : FVector::ZeroVector; }

	/** Puts a bone somewhere else, with all that hang on it. */
	void Set(FCompactPose& Pose, EBone Which, const FTransform& To)
	{
		if (!Known[Which].IsValid()) { return; }
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		const FCompactPoseBoneIndex B = Known[Which], Above = Bones.GetParentBoneIndex(B);
		Pose[B] = Above.IsValid() ? To.GetRelativeTransform(Places[Above.GetInt()]) : To;
		Pose[B].NormalizeRotation();
		Places[B.GetInt()] = To;
		TBitArray<TInlineAllocator<4>> Moved(false, Places.Num());
		Moved[B.GetInt()] = true;
		for (int32 N = B.GetInt() + 1; N < Places.Num(); ++N)
		{
			const FCompactPoseBoneIndex P = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(N));
			if (!P.IsValid() || !Moved[P.GetInt()]) { continue; }
			Moved[N] = true;
			Places[N] = Pose[FCompactPoseBoneIndex(N)] * Places[P.GetInt()];
		}
	}

	void Rotate(FCompactPose& Pose, EBone Which, const FQuat& By)
	{
		if (!Known[Which].IsValid()) { return; }
		FTransform T = Places[Known[Which].GetInt()];
		T.SetRotation((By * T.GetRotation()).GetNormalized());
		Set(Pose, Which, T);
	}

	/** Steps as long as the rules say, and feet on a slope. */
	void Legs(FCompactPose& Pose)
	{
		const bool bWalks = Ask.Act == Act::Walk || Ask.Act == Act::Run;
		const bool bSlope = FMath::Abs(Ask.SlopeAhead) + FMath::Abs(Ask.SlopeLeft) > 0.015f;
		if (!Ask.Seat.IsNone() || Ask.Act == Act::Rise || Ask.Act == Act::Sit || !Known[L_Foot].IsValid() || (!bWalks && !bSlope)) { return; }
		const float Ratio = bWalks && StrideOf > 1 && Ask.Stride > 1 ? FMath::Clamp(Ask.Stride / StrideOf, 0.6f, 1.25f) : 1;
		const FVector Way = FVector(Ask.Left, Ask.Ahead, 0).GetSafeNormal();
		const FVector Middle = At(Pelvis);
		constexpr EBone Leg[2][3] = {{L_Thigh, L_Calf, L_Foot}, {R_Thigh, R_Calf, R_Foot}};
		FVector To[2];
		float Low = 0;
		for (int32 N = 0; N < 2; ++N)
		{
			const FVector Now = At(Leg[N][2]);
			To[N] = Now + Way * (((Now - Middle) | Way) * (Ratio - 1));
			const float Rise = FMath::Clamp(float(To[N].Y) * Ask.SlopeAhead + float(To[N].X) * Ask.SlopeLeft, -30.0f, 30.0f);
			To[N].Z += Rise;
			Low = FMath::Min(Low, Rise);
		}
		FTransform Hips = Places[Known[Pelvis].GetInt()];
		Hips.AddToTranslation(Up * Low);
		Set(Pose, Pelvis, Hips);
		const FQuat Slope = FQuat::FindBetweenNormals(Up, FVector(-Ask.SlopeLeft, -Ask.SlopeAhead, 1).GetSafeNormal());
		for (int32 N = 0; N < 2; ++N)
		{
			FTransform A = Places[Known[Leg[N][0]].GetInt()], B = Places[Known[Leg[N][1]].GetInt()], C = Places[Known[Leg[N][2]].GetInt()];
			const FQuat End = Slope * C.GetRotation();
			const FVector Pole = B.GetLocation() + Ahead * 60;
			AnimationCore::SolveTwoBoneIK(A, B, C, Pole, To[N], false, 1.0, 1.0);
			C.SetRotation(End);
			Set(Pose, Leg[N][0], A);
			Set(Pose, Leg[N][1], B);
			Set(Pose, Leg[N][2], C);
		}
	}

	/** Head and eyes on whom they look at. */
	void Look(FCompactPose& Pose, float Dt)
	{
		FVector2f Goal = FVector2f::ZeroVector;
		if (Ask.bLook && Known[Head].IsValid())
		{
			const FVector To = Place.InverseTransformPosition(Ask.LookAt) - At(Head) - Up * 8;
			const float Yaw = FMath::Atan2(-float(To.X), float(To.Y));
			if (FMath::Abs(Yaw) < 2.1f) { Goal = FVector2f(FMath::Clamp(Yaw, -1.15f, 1.15f), FMath::Clamp(FMath::Atan2(float(To.Z), float(To.Size2D())), -0.5f, 0.45f)); }
		}
		// The eyes are there first, the head follows.
		EyesAt += (Goal - EyesAt) * (1 - FMath::Exp(-Dt * 16));
		HeadAt += (Goal * 0.85f - HeadAt) * (1 - FMath::Exp(-Dt * 4.5f));
		if (HeadAt.SizeSquared() > 1e-4f)
		{
			for (const TPair<EBone, float>& B : {TPair<EBone, float>{Spine2, 0.15f}, {Neck, 0.35f}, {Head, 0.50f}})
			{
				Rotate(Pose, B.Key, FQuat(Up, HeadAt.X * B.Value) * FQuat(Side, HeadAt.Y * B.Value));
			}
		}
		// Eyes jump a little even when they rest on something.
		const float Step = FMath::FloorToFloat(Clock * 1.3f + Dice(Ask.Seed, 5));
		const FVector2f Jump((Dice(Ask.Seed + uint32(Step), 6) - 0.5f) * 0.10f, (Dice(Ask.Seed + uint32(Step), 7) - 0.5f) * 0.05f);
		const FVector2f Eye = (EyesAt - HeadAt).ClampAxes(-0.42f, 0.42f) + Jump;
		for (const EBone B : {LEye, REye}) { Rotate(Pose, B, FQuat(Up, Eye.X) * FQuat(Side, Eye.Y)); }
	}

	void Face(FCompactPose& Pose)
	{
		const float Every = 3.1f + 2.2f * Dice(Ask.Seed, 8);
		const float In = FMath::Fmod(Clock + Dice(Ask.Seed, 9) * Every, Every);
		const float Shut = Ask.Act == Act::Lie ? 1 : In < 0.16f ? FMath::Sin(In / 0.16f * UE_PI) : 0;
		const FQuat Turned = Known[Head].IsValid() && Known[Head].GetInt() < Places.Num() ? Places[Known[Head].GetInt()].GetRotation() : FQuat::Identity;
		// Down along the face: the bone of the head points up along its x.
		if (Shut > 0.02f)
		{
			for (const EBone B : {LEyeBlinkTop, REyeBlinkTop})
			{
				if (!Known[B].IsValid()) { continue; }
				FTransform T = Places[Known[B].GetInt()];
				T.AddToTranslation(Turned.RotateVector(FVector(-0.95 * Shut, 0, 0)));
				Set(Pose, B, T);
			}
		}
		const bool bSpeaks = Ask.Act == Act::Talk || Ask.Act == Act::Argue || (Ask.Act == Act::Phone && !Ask.bWoman && Dice(Ask.Seed, 4) < 0.5f);
		if (bSpeaks && Known[MJaw].IsValid() && Known[LEye].IsValid() && Known[REye].IsValid())
		{
			const float Says = FMath::Max(0.0f, FMath::PerlinNoise1D(Clock * 1.1f + Dice(Ask.Seed, 10) * 50) + 0.35f) * (0.5f + 0.5f * FMath::Sin(Clock * 23 + 3 * FMath::Sin(Clock * 7.3f)));
			Rotate(Pose, MJaw, FQuat((At(LEye) - At(REye)).GetSafeNormal(), -0.16f * FMath::Min(Says, 1.0f)));
		}
	}

	const UOrbitPersonClips* Clips = nullptr;
	const FOrbitPersonClip* Base = nullptr;                        // null while they walk
	FOrbitPersonAsk Ask;
	FTransform Place;
	FCompactPoseBoneIndex Known[BoneCount] = {};
	TArray<FCompactPoseBoneIndex> ArmBones[2];
	TArray<FTransform> Rest, Places, Shown;
	FOrbitInertia Inertia;
	float Delta = 0, Clock = 0, ShownBlend = 0, HipsHigh = ClipHips, StrideOf = 0;
	float Umbrella = 0, Bag = 0, Basket = 0;
	FVector2f EyesAt = FVector2f::ZeroVector, HeadAt = FVector2f::ZeroVector;
	bool bRestart = true;
};

FAnimInstanceProxy* UOrbitPersonAnim::CreateAnimInstanceProxy() { return new FOrbitPersonProxy(this); }

void UOrbitPersonAnim::HoldPose()
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const USkeletalMesh* Model = Mesh->GetSkeletalMeshAsset();
	if (!Model) { return; }
	const TArray<FTransform>& Places = Mesh->GetComponentSpaceTransforms();
	const FReferenceSkeleton& Skeleton = Model->GetRefSkeleton();
	Shown.SetNum(Places.Num());
	for (int32 N = 0; N < Places.Num(); ++N)
	{
		const int32 Above = Skeleton.GetParentIndex(N);
		Shown[N] = Above == INDEX_NONE ? Skeleton.GetRefBonePose()[N] : Places[N].GetRelativeTransform(Places[Above]);
	}
	HeldHips = Mesh->GetSocketTransform(TEXT("Pelvis"));
}

void UOrbitPersonAnim::BlendFromPhysics(float Seconds)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const int32 Hips = Mesh->GetBoneIndex(TEXT("Pelvis"));
	if (!Shown.IsValidIndex(Hips)) { return; }
	Shown[Hips] = HeldHips.GetRelativeTransform(Shown[0] * Mesh->GetComponentTransform());
	Shown[Hips].SetScale3D(FVector::OneVector);
	ShownBlend = Seconds;
}
