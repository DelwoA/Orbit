#include "OrbitBody.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitBodyRig.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
constexpr float ClipFps = 30;                    // as pipeline/movements.py has it
const FVector Up = FVector::UpVector, Ahead = FVector::RightVector, Side = FVector::ForwardVector;            // of the mesh: it faces +y, and +x is its left

float Part(float V) { return V - FMath::FloorToFloat(V); }
float Smooth(float From, float To, float V) { return FMath::SmoothStep(From, To, V); }
}

// ---- The movements ---------------------------------------------------------------------------------------------------------------------

FVector2f FOrbitClip::TravelAt(float Time) const
{
	if (Travel.IsEmpty()) { return FVector2f::ZeroVector; }
	const float F = FMath::Clamp(Time * ClipFps, 0.0f, float(Travel.Num() - 1));
	const int32 N = FMath::Min(int32(F), Travel.Num() - 1);
	return FMath::Lerp(Travel[N], Travel[FMath::Min(N + 1, Travel.Num() - 1)], F - float(N));
}

FVector FOrbitClip::HipsAt(float Time) const
{
	if (Hips.IsEmpty()) { return FVector(0, 0, 92); }
	const float F = FMath::Clamp(Time * ClipFps, 0.0f, float(Hips.Num() - 1));
	const int32 N = FMath::Min(int32(F), Hips.Num() - 1);
	return FVector(FMath::Lerp(Hips[N], Hips[FMath::Min(N + 1, Hips.Num() - 1)], F - float(N)));
}

UOrbitBody* UOrbitBody::Wear(USkeletalMeshComponent& Mesh, const TCHAR* Name)
{
	USkeletalMesh* Model = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Player/Bodies/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Model)
	{
		UE_LOG(LogOrbit, Warning, TEXT("There is no /Game/Player/Bodies/%s: run Scripts/python.sh player.py look"), Name);
		Model = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
	}
	if (!Model) { UE_LOG(LogOrbit, Error, TEXT("Nobody has a body: /Game/Characters/Mannequins is missing too")); return nullptr; }
	Mesh.SetSkeletalMesh(Model);
	Mesh.SetAnimInstanceClass(StaticClass());
	return Cast<UOrbitBody>(Mesh.GetAnimInstance());
}

const UOrbitClips* UOrbitClips::Get(const UObject* World)
{
	UGameInstance* Game = World && World->GetWorld() ? World->GetWorld()->GetGameInstance() : nullptr;
	if (!Game) { return nullptr; }
	static const TCHAR* const Name = TEXT("OrbitClips");
	if (UOrbitClips* Found = FindObject<UOrbitClips>(Game, Name)) { return Found; }
	UOrbitClips* Made = NewObject<UOrbitClips>(Game, Name);
	Game->RegisterReferencedObject(Made);
	Made->Load();
	return Made;
}

void UOrbitClips::Load()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(OrbitMap::Folder(), TEXT("player.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogOrbit, Error, TEXT("player.json cannot be read, so nobody can move. Make it with Scripts/python.sh player.py"));
		return;
	}
	const auto Pair = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Key, float& A, float& B)
	{
		const TArray<TSharedPtr<FJsonValue>>* List;
		if (O->TryGetArrayField(Key, List) && List->Num() == 2) { A = float((*List)[0]->AsNumber()); B = float((*List)[1]->AsNumber()); }
	};
	for (const auto& Entry : Root->GetObjectField(TEXT("clips"))->Values)
	{
		const TSharedPtr<FJsonObject> O = Entry.Value->AsObject();
		FOrbitClip C;
		C.Name = FName(FString(Entry.Key));
		C.Asset = LoadObject<UAnimSequenceBase>(nullptr, *O->GetStringField(TEXT("asset")));
		if (!C.Asset) { UE_LOG(LogOrbit, Warning, TEXT("There is no movement %s"), *C.Name.ToString()); continue; }
		Assets.Add(C.Asset);
		C.Seconds = FMath::Max(C.Asset->GetPlayLength(), 0.01f);
		O->TryGetBoolField(TEXT("loop"), C.bLoop);
		O->TryGetNumberField(TEXT("speed"), C.Speed);
		O->TryGetNumberField(TEXT("way"), C.Way);
		O->TryGetNumberField(TEXT("cycles"), C.Cycles);
		C.Cycles = FMath::Max(C.Cycles, 1);
		Pair(O, TEXT("left"), C.LeftAt, C.LeftFor);
		Pair(O, TEXT("right"), C.RightAt, C.RightFor);
		// The file counts in parts of the whole clip. LeftAt stays so; the rest is in double steps from the moment the left foot comes down.
		C.RightAt = Part((C.RightAt - C.LeftAt) * float(C.Cycles));
		C.LeftFor *= float(C.Cycles);
		C.RightFor *= float(C.Cycles);
		O->TryGetNumberField(TEXT("lands"), C.Lands);
		O->TryGetNumberField(TEXT("reach"), C.Reach);
		FString Bone;
		if (O->TryGetStringField(TEXT("bone"), Bone)) { C.Bone = FName(Bone); }
		const TArray<TSharedPtr<FJsonValue>>* Way;
		if (O->TryGetArrayField(TEXT("travel"), Way))
		{
			for (const TSharedPtr<FJsonValue>& V : *Way) { const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray(); C.Travel.Emplace(float(P[0]->AsNumber()), float(P[1]->AsNumber())); }
		}
		const TArray<TSharedPtr<FJsonValue>>* Path;
		if (O->TryGetArrayField(TEXT("hips"), Path))
		{
			for (const TSharedPtr<FJsonValue>& V : *Path) { const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray(); C.Hips.Emplace(float(P[0]->AsNumber()), float(P[1]->AsNumber()), float(P[2]->AsNumber())); }
		}
		Clips.Add(C.Name, C);
	}
	const TSharedPtr<FJsonObject>* Vehicles;
	if (Root->TryGetObjectField(TEXT("vehicles"), Vehicles))
	{
		for (const auto& Entry : (*Vehicles)->Values)
		{
			FOrbitSeat& Seat = Seats.Add(FName(FString(Entry.Key)));
			const auto Read = [&](const TCHAR* Key, FVector& Into)
			{
				const TArray<TSharedPtr<FJsonValue>>* P;
				if (!Entry.Value->AsObject()->TryGetArrayField(Key, P) || P->Num() != 3) { return false; }
				Into = OrbitMap::ToUnreal({float((*P)[0]->AsNumber()), float((*P)[1]->AsNumber()), float((*P)[2]->AsNumber())});
				return true;
			};
			Seat.bDoor = Read(TEXT("handle"), Seat.Handle) && Read(TEXT("hinge"), Seat.Hinge);
			Seat.bBars = Read(TEXT("bars_left"), Seat.Bars[0]) && Read(TEXT("bars_left_in"), Seat.BarsIn[0]) && Read(TEXT("bars_right"), Seat.Bars[1]) && Read(TEXT("bars_right_in"), Seat.BarsIn[1]);
			Seat.bPegs = Read(TEXT("pegs"), Seat.Pegs);
		}
	}
	UE_LOG(LogOrbit, Display, TEXT("%d movements"), Clips.Num());
}

// ---- The body --------------------------------------------------------------------------------------------------------------------------

namespace
{
constexpr int32 Ways = 8;
const TCHAR* const WayNames[Ways] = {TEXT("f"), TEXT("fr"), TEXT("r"), TEXT("br"), TEXT("b"), TEXT("bl"), TEXT("l"), TEXT("fl")};       // clockwise, 45 degrees apart

/** What the thread that works out the pose keeps from frame to frame. */
struct FOrbitBodyProxy : public FAnimInstanceProxy
{
	explicit FOrbitBodyProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void Initialize(UAnimInstance* Instance) override
	{
		FAnimInstanceProxy::Initialize(Instance);
		const UOrbitClips* Clips = UOrbitClips::Get(Instance);
		if (!Clips) { return; }
		Stand = Clips->Find(TEXT("idle"));
		Stroll = Clips->Find(TEXT("stroll"));
		Walk = Clips->Find(TEXT("walk"));
		Limp = Clips->Find(TEXT("limp"));
		Sprint = Clips->Find(TEXT("sprint"));
		Fist = Clips->Find(TEXT("hand_fist"));
		Grip = Clips->Find(TEXT("hand_grip"));
		for (int32 N = 0; N < Ways; ++N)
		{
			Jogs[N] = Clips->Find(FName(FString(TEXT("jog_")) + WayNames[N]));
			Runs[N] = Clips->Find(FName(FString(TEXT("run_")) + WayNames[N]));
		}
	}

	virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
	{
		FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
		UOrbitBody* Body = CastChecked<UOrbitBody>(Instance);
		Ask = Body->Ask;
		Place = Instance->GetSkelMeshComponent()->GetComponentTransform();
		for (int32 N = 0; N < 2; ++N) { Floors[N] = Body->Floors[N]; }
		if (!Body->ReelPush.IsZero())
		{
			const FVector Way = Place.InverseTransformVectorNoScale(Body->ReelPush);
			ReelSpeed += (Up ^ Way) * (Body->bReelHigh ? 9 : 6);
			Body->ReelPush = FVector::ZeroVector;
		}
		if (Body->ShownBlend > 0)
		{
			Shown = MoveTemp(Body->Shown);
			ShownBlend = Body->ShownBlend;
			Body->ShownBlend = 0;
		}
	}

	virtual void Update(float DeltaSeconds) override
	{
		Delta += DeltaSeconds;
		bCut |= Turn != Ask.Turn;
		if (Turn != Ask.Turn) { Time = Ask.From; }
		else { Time += DeltaSeconds * Ask.Pace; }
		Turn = Ask.Turn;
		if (Ask.Time >= 0) { Time = Ask.Time; }
		Told.bEnded = false;
		if (Ask.Clip)
		{
			const float Whole = Ask.Clip->Seconds;
			if (Ask.Clip->bLoop) { Time = FMath::Fmod(Time, Whole); if (Time < 0) { Time += Whole; } }
			else { Told.bEnded = Time >= Whole - 1e-3f; Time = FMath::Clamp(Time, 0.0f, Whole); }
		}
		Told.Time = Time;
		Idle += DeltaSeconds;
	}

	virtual bool Evaluate(FPoseContext& Output) override
	{
		FCompactPose& Pose = Output.Pose;
		const float Dt = Delta;
		Delta = 0;
		if (!Stand || (!Ask.Clip && !Jogs[0])) { Pose.ResetToRefPose(); return true; }
		if (Rest.IsEmpty() || RestBones != Pose.GetNumBones()) { TakeRest(Pose); }

		Stride = 1;
		Moving = 0;
		if (Ask.Clip) { Sample(*Ask.Clip, Time, Pose); }
		else { Ground(Pose, Dt); }

		if (ShownBlend > 0)
		{
			TArray<FTransform> Was;
			Was.SetNum(Pose.GetNumBones());
			for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
			{
				const int32 M = Pose.GetBoneContainer().MakeMeshPoseIndex(B).GetInt();
				Was[B.GetInt()] = Shown.IsValidIndex(M) ? Shown[M] : Pose[B];
			}
			Inertia.Remember(MoveTemp(Was));
			Inertia.Begin(Pose, ShownBlend);
			ShownBlend = 0;
			for (FFoot& F : Feet) { F = FFoot(); }
		}
		else if (bCut) { Inertia.Begin(Pose, Ask.Blend); }
		bCut = false;
		Inertia.Apply(Pose, Dt);
		Inertia.Remember(Pose, Dt);

		Hands(Pose, Dt);
		FOrbitRig Rig(Pose);
		Torso(Rig, Dt);
		StandOn(Rig, Dt);
		Limbs(Rig, Dt);
		Forearms(Rig, Pose);
		return true;
	}

	virtual void PostEvaluate(UAnimInstance* Instance) override
	{
		FAnimInstanceProxy::PostEvaluate(Instance);
		UOrbitBody* Body = CastChecked<UOrbitBody>(Instance);
		Body->Told = Told;
		Told.bSteps[0] = Told.bSteps[1] = false;
	}

private:
	void TakeRest(const FCompactPose& Pose)
	{
		RestBones = Pose.GetNumBones();
		FCompactPose Still;
		Still.SetBoneContainer(&Pose.GetBoneContainer());
		Still.ResetToRefPose();
		Rest.SetNum(RestBones);
		for (const FCompactPoseBoneIndex B : Still.ForEachBoneIndex()) { Rest[B.GetInt()] = Still[B]; }
		const FOrbitRig Rig(Still);
		BallHigh = float(Rig.At(EOrbitBone::BallL).Z);
		// Which way the fingers and the knuckles go, as the bone of the hand sees it.
		const FBoneContainer& Bones = Pose.GetBoneContainer();
		for (int32 N = 0; N < 2; ++N)
		{
			const FTransform& Hand = Rig.Mesh(N == 0 ? EOrbitBone::HandL : EOrbitBone::HandR);
			const auto Knuckle = [&](const TCHAR* Finger)
			{
				const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(FString(Finger) + (N == 0 ? TEXT("_01_l") : TEXT("_01_r"))));
				const FCompactPoseBoneIndex Bone = Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
				return Bone.IsValid() ? Hand.InverseTransformPosition(Rig.At(Bone)) : FVector::ZeroVector;
			};
			const FVector Middle = Knuckle(TEXT("middle")), Across = Knuckle(TEXT("index")) - Knuckle(TEXT("pinky"));
			Palms[N].bKnown = Middle.SizeSquared() > 1 && Across.SizeSquared() > 1;
			if (!Palms[N].bKnown) { continue; }
			Palms[N].Long = float(Middle.Size());
			Palms[N].Turn = FRotationMatrix::MakeFromXY(Middle, Across).ToQuat();
		}
	}

	void Sample(const FOrbitClip& Clip, float At, FCompactPose& Pose) const
	{
		FBlendedCurve Curve;
		Curve.InitFrom(Pose.GetBoneContainer());
		UE::Anim::FStackAttributeContainer Attributes;
		FAnimationPoseData Data(Pose, Curve, Attributes);
		Clip.Asset->GetAnimationPose(Data, FAnimExtractContext(double(At), false, {}, Clip.bLoop));
		Pose[FCompactPoseBoneIndex(0)] = Rest[0];                  // the game moves the body, not the root bone
	}

	/** Moves `Into` towards `Other`. */
	static void Mix(FCompactPose& Into, const FCompactPose& Other, float Share)
	{
		for (const FCompactPoseBoneIndex B : Into.ForEachBoneIndex())
		{
			FTransform& T = Into[B];
			T.SetLocation(FMath::Lerp(T.GetLocation(), Other[B].GetLocation(), double(Share)));
			T.SetRotation(FQuat::FastLerp(T.GetRotation(), Other[B].GetRotation(), double(Share)).GetNormalized());
		}
	}

	/** Standing, walking and running in any direction. All movements that are mixed have the left foot down at the same moment. */
	void Ground(FCompactPose& Pose, float Dt)
	{
		const FVector Local = Place.InverseTransformVectorNoScale(Ask.Velocity);
		const float Speed = float(Local.Size2D());
		const float Way = Speed > 5 ? FMath::RadiansToDegrees(FMath::Atan2(-float(Local.X), float(Local.Y))) : LastWay;             // 90 is to the right
		LastWay = Way;
		struct FUse { const FOrbitClip* Clip; float Weight; };
		TArray<FUse, TInlineAllocator<8>> Use;
		const auto Add = [&Use](const FOrbitClip* Clip, float Weight)
		{
			if (!Clip || Weight < 0.01f) { return; }
			for (FUse& U : Use) { if (U.Clip == Clip) { U.Weight += Weight; return; } }
			Use.Add({Clip, Weight});
		};
		const auto Around = [&](const FOrbitClip* const* Eight, float Weight)
		{
			const float Turned = Part(Way / 360) * Ways;
			const int32 A = int32(Turned) % Ways;
			const float Share = Smooth(0.15f, 0.85f, Turned - FMath::FloorToFloat(Turned));
			Add(Eight[A], Weight * (1 - Share));
			Add(Eight[(A + 1) % Ways], Weight * Share);
		};
		// Which movements lie around this speed. The slow ones exist only forwards, and the fast one leans too far to be shown alone.
		const float Forwards = 1 - Smooth(25, 60, FMath::Abs(Way));
		const float Run = Smooth(360, 540, Speed), Fast = Smooth(560, 680, Speed) * Forwards * (Sprint ? 0.4f : 0);
		const float Slow = (1 - Smooth(190, 285, Speed)) * Forwards;
		const float Easy = Stroll ? 1 - Smooth(78, 130, Speed) : 0, Hurt = Limp ? Ask.Limp : 0;
		Around(Jogs, (1 - Slow) * (1 - Run));
		Around(Runs, Run * (1 - Fast));
		Add(Sprint, Run * Fast);
		Add(Stroll, Slow * (1 - Hurt) * Easy);
		Add(Walk, Slow * (1 - Hurt) * (1 - Easy));
		Add(Limp, Slow * Hurt);

		float Sum = 0, Pace = 0, Cycle = 0;
		LeftFor = RightFor = RightAt = 0;
		for (const FUse& U : Use)
		{
			Sum += U.Weight;
			Pace += U.Weight * U.Clip->Speed;
			Cycle += U.Weight * U.Clip->Seconds / float(U.Clip->Cycles);
			LeftFor += U.Weight * U.Clip->LeftFor;
			RightFor += U.Weight * U.Clip->RightFor;
			RightAt += U.Weight * U.Clip->RightAt;
		}
		Moving = Smooth(12, 70, Speed);
		if (Sum < 0.01f || Pace < 1) { Sample(*Stand, FMath::Fmod(Idle, Stand->Seconds), Pose); Moving = 0; return; }
		Cycle /= Sum; Pace /= Sum; LeftFor /= Sum; RightFor /= Sum; RightAt /= Sum;
		// Slower than it was recorded: both shorter steps and a slower beat, and the other way round.
		const float Ratio = Speed / Pace;
		Stride = FMath::Clamp(FMath::Sqrt(Ratio), 0.55f, 1.25f);
		Phase += Dt * Ratio / Stride / Cycle;
		while (Phase >= 1) { Phase -= 1; ++Double; }

		FCompactPose Other;
		Other.SetBoneContainer(&Pose.GetBoneContainer());
		float Done = 0;
		for (const FUse& U : Use)
		{
			const float At = Part(U.Clip->LeftAt + (float(Double % U.Clip->Cycles) + Phase) / float(U.Clip->Cycles)) * U.Clip->Seconds;
			Done += U.Weight;
			if (Done == U.Weight) { Sample(*U.Clip, At, Pose); continue; }
			Sample(*U.Clip, At, Other);
			Mix(Pose, Other, U.Weight / Done);
		}
		if (Moving < 0.999f)
		{
			Sample(*Stand, FMath::Fmod(Idle, Stand->Seconds), Other);
			Mix(Pose, Other, 1 - Moving);
		}
	}

	void Hands(FCompactPose& Pose, float Dt)
	{
		FistNow = FMath::FInterpConstantTo(FistNow, Ask.Fists, Dt, 6.0f);
		GripNow = FMath::FInterpConstantTo(GripNow, Ask.Grip, Dt, 5.0f);
		const auto Close = [&](const FOrbitClip* Clip, float Share)
		{
			if (!Clip || Share < 0.01f) { return; }
			if (Fingers.IsEmpty() || FingersOf != Pose.GetNumBones())
			{
				FingersOf = Pose.GetNumBones();
				Fingers.Reset();
				const FReferenceSkeleton& Skeleton = Pose.GetBoneContainer().GetReferenceSkeleton();
				for (const FCompactPoseBoneIndex B : Pose.ForEachBoneIndex())
				{
					const FString Name = Skeleton.GetBoneName(Pose.GetBoneContainer().MakeMeshPoseIndex(B).GetInt()).ToString();
					for (const TCHAR* F : {TEXT("thumb_"), TEXT("index_"), TEXT("middle_"), TEXT("ring_"), TEXT("pinky_")}) { if (Name.StartsWith(F)) { Fingers.Add(B); } }
				}
			}
			FCompactPose Closed;
			Closed.SetBoneContainer(&Pose.GetBoneContainer());
			Sample(*Clip, 0, Closed);
			for (const FCompactPoseBoneIndex B : Fingers) { Pose[B].SetRotation(FQuat::Slerp(Pose[B].GetRotation(), Closed[B].GetRotation(), Share)); }
		};
		Close(Fist, FistNow);
		Close(Grip, GripNow * (1 - FistNow));
	}

	void Torso(FOrbitRig& Rig, float Dt)
	{
		// The whole body leans from the feet.
		const FQuat Whole = FQuat(Ahead, -Ask.Lean.Y) * FQuat(Side, -Ask.Lean.X);
		FTransform Hips = Rig.Mesh(EOrbitBone::Pelvis);
		Hips.SetLocation(Whole.RotateVector(Hips.GetLocation()) + Ask.HipsShift);
		Hips.SetRotation(Whole * Hips.GetRotation());
		Rig.Set(EOrbitBone::Pelvis, Hips);

		// A blow: the upper body swings away and back.
		for (float Left = FMath::Min(Dt, 0.1f); Left > 0; Left -= 0.01f)
		{
			const float H = FMath::Min(Left, 0.01f);
			ReelSpeed += (ReelNow * -130 - ReelSpeed * 13) * H;
			ReelNow = (ReelNow + ReelSpeed * H).GetClampedToMaxSize(1);
		}
		const FQuat Bow = FQuat(Ahead, -Ask.Bow.Y) * FQuat(Side, -Ask.Bow.X);
		const auto Bend = [&](EOrbitBone Bone, float OfBow, float OfReel)
		{
			FQuat Q = FQuat::Slerp(FQuat::Identity, OfBow < 0 ? Bow.Inverse() : Bow, FMath::Abs(OfBow));
			if (const double Far = ReelNow.Size(); Far > 0.003) { Q = FQuat(ReelNow / Far, Far * OfReel) * Q; }
			if (!Q.IsIdentity(1e-5)) { Rig.Turn(Bone, Q); }
		};
		Bend(EOrbitBone::Spine1, 0.3f, 0.2f);
		Bend(EOrbitBone::Spine3, 0.4f, 0.25f);
		Bend(EOrbitBone::Spine5, 0.3f, 0.25f);
		Bend(EOrbitBone::Neck1, -0.35f, 0.3f);
		Bend(EOrbitBone::Head, -0.35f, 0.35f);

		// Breathing: the chest opens and the shoulders come up.
		Breathing = FMath::Fmod(Breathing + Dt * FMath::Lerp(0.25f, 0.8f, Ask.Breath), 1.0f);
		const float In = FMath::Sin(Breathing * UE_TWO_PI) * FMath::Lerp(0.010f, 0.055f, Ask.Breath);
		Rig.Turn(EOrbitBone::Spine4, FQuat(Side, In));
		Rig.Turn(EOrbitBone::Neck1, FQuat(Side, -In * 0.8f));
		Rig.Turn(EOrbitBone::ClavicleL, FQuat(Ahead, -In * 1.2f));
		Rig.Turn(EOrbitBone::ClavicleR, FQuat(Ahead, In * 1.2f));

		// The eyes on something.
		FVector2f Goal = FVector2f::ZeroVector;
		if (Ask.bLook)
		{
			const FVector To = Place.InverseTransformPosition(Ask.LookAt) - Rig.At(EOrbitBone::Head);
			const float Yaw = FMath::Atan2(-float(To.X), float(To.Y));
			if (FMath::Abs(Yaw) < 2) { Goal = FVector2f(FMath::Clamp(Yaw, -1.1f, 1.1f), FMath::Clamp(FMath::Atan2(float(To.Z), float(To.Size2D())), -0.6f, 0.5f)); }
		}
		Look += (Goal - Look) * (1 - FMath::Exp(-Dt * 6));
		if (Look.SizeSquared() > 1e-4f)
		{
			for (const TPair<EOrbitBone, float>& B : {TPair<EOrbitBone, float>{EOrbitBone::Spine5, 0.12f}, {EOrbitBone::Neck1, 0.33f}, {EOrbitBone::Head, 0.55f}})
			{
				Rig.Turn(B.Key, FQuat(Up, Look.X * B.Value) * FQuat(Side, Look.Y * B.Value));
			}
		}
	}

	struct FFoot
	{
		bool bDown = false;
		FVector2D Held = FVector2D::ZeroVector;                    // where the ball of the foot stands, world
		float HeldYaw = 0;                                         // degrees, world
		FVector2D Off = FVector2D::ZeroVector;                     // from where the movement has it to where it is shown
		float OffYaw = 0;
		float Step = -1;                                           // 0 to 1 while it steps to another place on the spot
		FVector2D From = FVector2D::ZeroVector;
		float FromYaw = 0;
		float Floor = 0;
		FVector Normal = FVector::UpVector;
		FVector Was = FVector::ZeroVector;                         // the ball in the last frame, world
	};

	/** Feet stay where they were put down, follow the ground, and step when the body turns on the spot. */
	void StandOn(FOrbitRig& Rig, float Dt)
	{
		OnFeet = FMath::FInterpConstantTo(OnFeet, Ask.bFeet ? 1.0f : 0.0f, Dt, Ask.bFeet ? 8.0f : 12.0f);
		constexpr EOrbitBone Legs[2][4] = {{EOrbitBone::ThighL, EOrbitBone::CalfL, EOrbitBone::FootL, EOrbitBone::BallL}, {EOrbitBone::ThighR, EOrbitBone::CalfR, EOrbitBone::FootR, EOrbitBone::BallR}};
		if (OnFeet <= 0)
		{
			for (int32 N = 0; N < 2; ++N) { Feet[N] = FFoot(); Told.Feet[N] = Place.TransformPosition(Rig.At(Legs[N][3])); }
			HipsNow = 0;
			return;
		}
		const FVector Local = Place.InverseTransformVectorNoScale(Ask.Velocity);
		const FVector Way = Local.GetSafeNormal2D();
		const FVector Middle = Rig.At(EOrbitBone::Pelvis);
		const float FootWide = Ask.Wide * 5;
		FVector Ankle[2], Ball[2];
		FQuat Turned[2];
		float High[2];
		bool bWants[2];
		for (int32 N = 0; N < 2; ++N)
		{
			FVector Shift = Way * ((Rig.At(Legs[N][2]) - Middle) | Way) * (Stride - 1) * Moving;
			Shift.X += (N == 0 ? FootWide : -FootWide);
			Ankle[N] = Place.TransformPosition(Rig.At(Legs[N][2]) + Shift);
			Ball[N] = Place.TransformPosition(Rig.At(Legs[N][3]) + Shift);
			Turned[N] = Place.GetRotation() * Rig.Mesh(Legs[N][2]).GetRotation();
			High[N] = float(Rig.At(Legs[N][3]).Z) - BallHigh;
			FFoot& F = Feet[N];
			if (Ask.Clip)
			{
				const float Speed = F.Was.IsZero() || Dt < 1e-4f ? 0 : float((Ball[N] - F.Was).Size2D()) / Dt;
				bWants[N] = F.bDown ? High[N] < 5 && Speed < 160 : High[N] < 3 && Speed < 50;
			}
			else if (Moving > 0.4f) { bWants[N] = N == 0 ? Phase < LeftFor : Part(Phase - RightAt) < RightFor; }
			else { bWants[N] = true; }
			F.Was = Ball[N];
		}

		const bool bSpot = !Ask.Clip ? Moving <= 0.4f : true;
		FVector Target[2];
		FQuat Final[2];
		for (int32 N = 0; N < 2; ++N)
		{
			FFoot& F = Feet[N];
			const FVector2D Wish(Ball[N]);
			const float Yaw = float((Ball[N] - Ankle[N]).Rotation().Yaw);
			if (bWants[N] && !F.bDown && F.Step < 0)
			{
				F.bDown = true;
				F.Held = Wish + F.Off;
				F.HeldYaw = Yaw + F.OffYaw;
				if (!Ask.Clip || F.Floor > -30) { Told.bSteps[N] = true; }
			}
			if (!bWants[N]) { F.bDown = false; F.Step = -1; }
			float Lift = 0;
			if (F.Step >= 0)
			{
				F.Step += Dt / 0.28f;
				const float U = Smooth(0, 1, F.Step);
				F.Held = FMath::Lerp(F.From, Wish, double(U));
				F.HeldYaw = F.FromYaw + FMath::FindDeltaAngleDegrees(F.FromYaw, Yaw) * U;
				Lift = FMath::Sin(FMath::Clamp(F.Step, 0.0f, 1.0f) * UE_PI) * 5.5f;
				if (F.Step >= 1) { F.Step = -1; Told.bSteps[N] = true; }
			}
			if (F.bDown)
			{
				F.Off = F.Held - Wish;
				F.OffYaw = FMath::FindDeltaAngleDegrees(Yaw, F.HeldYaw);
				if (bSpot && F.Step < 0 && Feet[1 - N].Step < 0 && (F.Off.SizeSquared() > 49 || FMath::Abs(F.OffYaw) > 28))
				{
					F.Step = 0;
					F.From = F.Held;
					F.FromYaw = F.HeldYaw;
				}
				// Never further than a leg can reach: then it slides along.
				const double Most = bSpot ? 34 : 26;
				if (F.Off.SizeSquared() > Most * Most) { F.Off = F.Off.GetSafeNormal() * Most; F.Held = Wish + F.Off; }
				if (FMath::Abs(F.OffYaw) > 55) { F.OffYaw = FMath::Clamp(F.OffYaw, -55.0f, 55.0f); F.HeldYaw = Yaw + F.OffYaw; }
			}
			else
			{
				F.Off *= FMath::Exp(-Dt * 13);
				F.OffYaw *= FMath::Exp(-Dt * 13);
			}
			F.Floor = FMath::FInterpTo(F.Floor, FMath::Clamp(Floors[N].Height, -45.0f, 45.0f), Dt, F.bDown ? 22.0f : 12.0f);
			F.Normal = FMath::VInterpTo(F.Normal, Floors[N].Normal, Dt, 12).GetSafeNormal();
			const float Flat = 1 - Smooth(2, 14, High[N] + Lift);
			const FQuat Slope = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Up, F.Normal), Flat);
			const FQuat More = Slope * FQuat(Up, FMath::DegreesToRadians(F.OffYaw));
			Final[N] = More * Turned[N];
			Target[N] = FVector(FVector2D(Ball[N]) + F.Off, Ball[N].Z + F.Floor + Lift) - More.RotateVector(Ball[N] - Ankle[N]);
			Told.Feet[N] = FVector(FVector2D(Ball[N]) + F.Off, Ball[N].Z + F.Floor);
		}

		// The hips go down so that the lower foot can reach the ground, and a little up on a slope.
		const float Low = FMath::Min(Feet[0].Floor, Feet[1].Floor);
		HipsNow = FMath::FInterpTo(HipsNow, FMath::Clamp(Low, -38.0f, 6.0f) - Ask.Wide * 4, Dt, 11);
		FTransform Hips = Rig.Mesh(EOrbitBone::Pelvis);
		Hips.AddToTranslation(Up * HipsNow * OnFeet);
		Rig.Set(EOrbitBone::Pelvis, Hips);
		for (int32 N = 0; N < 2; ++N)
		{
			const FVector To = FMath::Lerp(Rig.At(Legs[N][2]), Place.InverseTransformPosition(Target[N]), double(OnFeet));
			const FQuat End = FQuat::Slerp(Rig.Mesh(Legs[N][2]).GetRotation(), Place.GetRotation().Inverse() * Final[N], OnFeet);
			Rig.Reach(Legs[N][0], Legs[N][1], Legs[N][2], To, End, Ahead);
		}
	}

	struct FHold { float Share = 0; FVector At = FVector::ZeroVector; FQuat Turn = FQuat::Identity; bool bTurn = false; };

	void Limbs(FOrbitRig& Rig, float Dt)
	{
		constexpr EOrbitBone Chains[4][3] = {{EOrbitBone::UpperArmL, EOrbitBone::LowerArmL, EOrbitBone::HandL}, {EOrbitBone::UpperArmR, EOrbitBone::LowerArmR, EOrbitBone::HandR},
			{EOrbitBone::ThighL, EOrbitBone::CalfL, EOrbitBone::FootL}, {EOrbitBone::ThighR, EOrbitBone::CalfR, EOrbitBone::FootR}};
		for (int32 N = 0; N < 4; ++N)
		{
			const FOrbitReach& R = Ask.Limbs[N];
			FHold& H = Holds[N];
			H.Share = FMath::FInterpConstantTo(H.Share, R.bOn ? 1.0f : 0.0f, Dt, R.Quick);
			if (R.bOn)
			{
				H.At = Place.InverseTransformPosition(R.At);
				if (R.Palm > 0) { H.At += (Rig.At(Chains[N][0]) - H.At).GetSafeNormal() * R.Palm; }
				if (R.bTurn) { H.Turn = Place.GetRotation().Inverse() * R.Turn; }
				H.bTurn = R.bTurn;
				if (N < 2 && !R.Along.IsNearlyZero() && Palms[N].bKnown) { Grasp(H, Place.InverseTransformVectorNoScale(R.Along).GetSafeNormal(), Rig.At(Chains[N][0]), N); }
			}
			const float W = Smooth(0, 1, H.Share);
			if (W < 0.005f) { continue; }
			const FTransform Now = Rig.Mesh(Chains[N][2]);
			Rig.Reach(Chains[N][0], Chains[N][1], Chains[N][2], FMath::Lerp(Now.GetLocation(), H.At, double(W)),
				H.bTurn ? FQuat::Slerp(Now.GetRotation(), H.Turn, W) : Now.GetRotation(), N < 2 ? -Ahead - Up * 0.5 : Ahead);
		}
	}

	/** Closes a hand round a bar at H.At: the knuckles along it, the fingers away from the elbow, the bar in the palm. */
	void Grasp(FHold& H, const FVector& Along, const FVector& Shoulder, int32 N) const
	{
		constexpr double ElbowLow = 22, Thick = 3.4;               // centimetres: how far the elbow hangs under the shoulder; from the bones of the hand to the middle of the bar
		FVector Point = H.At - (Shoulder - Up * ElbowLow);
		Point = (Point - Along * (Point | Along)).GetSafeNormal();
		if (Point.IsNearlyZero()) { return; }
		const FMatrix Wish = FRotationMatrix::MakeFromXY(Point, Along);
		H.Turn = Wish.ToQuat() * Palms[N].Turn.Inverse();
		H.bTurn = true;
		const FVector Inside = Wish.GetUnitAxis(EAxis::Z) * (N == 0 ? -1 : 1);                      // where the palm looks
		H.At -= Point * (Palms[N].Long * 0.88) + Inside * Thick;
	}

	/** The forearm turns along with the hand little by little, so that the wrist is not wrung. */
	void Forearms(FOrbitRig& Rig, const FCompactPose& Pose) const
	{
		constexpr EOrbitBone Arms[2][4] = {{EOrbitBone::LowerArmL, EOrbitBone::HandL, EOrbitBone::ForeTwist1L, EOrbitBone::ForeTwist2L}, {EOrbitBone::LowerArmR, EOrbitBone::HandR, EOrbitBone::ForeTwist1R, EOrbitBone::ForeTwist2R}};
		for (const EOrbitBone* Arm : Arms)
		{
			if (!Rig.Has(Arm[0]) || !Rig.Has(Arm[1])) { continue; }
			const FTransform& Hand = Rest[Rig.Find(Arm[1]).GetInt()];
			FQuat Twist = Pose[Rig.Find(Arm[1])].GetRotation() * Hand.GetRotation().Inverse();
			Twist = FQuat(Twist.X, 0, 0, Twist.W);                 // the forearm runs along x
			if (Twist.SizeSquared() < 1e-6) { continue; }
			Twist.Normalize();
			Twist.EnforceShortestArcWith(FQuat::Identity);
			for (int32 K = 2; K < 4; ++K)
			{
				if (!Rig.Has(Arm[K])) { continue; }
				FTransform T = Rest[Rig.Find(Arm[K]).GetInt()];
				const double Along = FMath::Clamp(T.GetLocation().X / Hand.GetLocation().X, 0.0, 1.0);
				T.SetRotation(FQuat::Slerp(FQuat::Identity, Twist, Along) * T.GetRotation());
				Rig.Set(Arm[K], T * Rig.Mesh(Arm[0]));
			}
		}
	}


	const FOrbitClip *Stand = nullptr, *Stroll = nullptr, *Walk = nullptr, *Limp = nullptr, *Sprint = nullptr, *Fist = nullptr, *Grip = nullptr;
	const FOrbitClip *Jogs[Ways] = {}, *Runs[Ways] = {};
	FOrbitBodyAsk Ask;
	FOrbitBodyTell Told;
	FTransform Place;
	UOrbitBody::FFloor Floors[2];
	TArray<FTransform> Shown;
	float ShownBlend = 0;

	FOrbitInertia Inertia;
	TArray<FTransform> Rest;
	struct FPalm { bool bKnown = false; float Long = 9; FQuat Turn = FQuat::Identity; } Palms[2];                 // from the wrist to the knuckles; x along the fingers, y to the thumb
	TArray<FCompactPoseBoneIndex> Fingers;
	int32 RestBones = 0, FingersOf = 0;
	uint32 Turn = 0;
	bool bCut = false;
	float Delta = 0, Time = 0, Idle = 0;
	float Phase = 0, LeftFor = 0, RightFor = 0, RightAt = 0.5f, Stride = 1, Moving = 0, LastWay = 0;
	int32 Double = 0;
	float BallHigh = 2, OnFeet = 1, HipsNow = 0, Breathing = 0, FistNow = 0, GripNow = 0;
	FVector ReelNow = FVector::ZeroVector, ReelSpeed = FVector::ZeroVector;
	FVector2f Look = FVector2f::ZeroVector;
	FFoot Feet[2];
	FHold Holds[4];
};
}

FAnimInstanceProxy* UOrbitBody::CreateAnimInstanceProxy()
{
	return new FOrbitBodyProxy(this);
}

void UOrbitBody::Reel(const FVector& Way, float Strength, bool bHigh)
{
	ReelPush += Way.GetSafeNormal() * Strength;
	bReelHigh = bHigh;
}

void UOrbitBody::HoldPose()
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const TArray<FTransform>& Places = Mesh->GetComponentSpaceTransforms();
	const USkeletalMesh* Model = Mesh->GetSkeletalMeshAsset();
	if (!Model) { return; }
	const FReferenceSkeleton& Skeleton = Model->GetRefSkeleton();
	Shown.SetNum(Places.Num());
	for (int32 N = 0; N < Places.Num(); ++N)
	{
		const int32 Above = Skeleton.GetParentIndex(N);
		Shown[N] = Above == INDEX_NONE ? Skeleton.GetRefBonePose()[N] : Places[N].GetRelativeTransform(Places[Above]);
	}
	HeldHips = Mesh->GetSocketTransform(TEXT("pelvis"));
}

void UOrbitBody::BlendFromPhysics(float Seconds)
{
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const int32 Hips = Mesh->GetBoneIndex(TEXT("pelvis"));
	if (!Shown.IsValidIndex(Hips)) { return; }
	Shown[Hips] = HeldHips.GetRelativeTransform(Shown[0] * Mesh->GetComponentTransform());
	ShownBlend = Seconds;
}

void UOrbitBody::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const UWorld* World = Mesh ? Mesh->GetWorld() : nullptr;
	if (!World || !Ask.bFeet) { return; }
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitFeet), false, Mesh->GetOwner());
	const double Base = Mesh->GetComponentLocation().Z;
	for (int32 N = 0; N < 2; ++N)
	{
		const FVector At = (Told.Feet[N].IsZero() ? Mesh->GetComponentLocation() : Told.Feet[N]) + Ask.Velocity * DeltaSeconds;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Base + 48), FVector(At.X, At.Y, Base - 50), ECC_Pawn, Params) && !Hit.bStartPenetrating)
		{
			Floors[N] = {float(Hit.ImpactPoint.Z - Base), Hit.ImpactNormal.Z > 0.5 ? Hit.ImpactNormal : FVector::UpVector};
		}
		else { Floors[N] = {0, FVector::UpVector}; }
	}
}
