// The animals of AOrbitPeople: dogs and cattle with bones, birds of a body and two wings, and cats that sit on walls.
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "OrbitPeople.h"
#include "OrbitPersonBeast.h"
#include "OrbitPersonLook.h"
#include "OrbitSquare.h"

using orbit::Act;
using orbit::CrowdPerson;
using orbit::PersonKind;

namespace
{
struct FCoat { FLinearColor Main, Second; float Patches, Socks, Chest, Muzzle; };

/** The dogs of Lankan streets: mostly tan, some black and tan, some spotted. */
const FCoat DogCoats[] = {{{0.33f, 0.17f, 0.065f}, {0.20f, 0.10f, 0.04f}, 0.25f, 0.8f, 1, 0.6f}, {{0.40f, 0.23f, 0.10f}, {0.40f, 0.23f, 0.10f}, 0, 0.3f, 0.6f, 1}, {{0.022f, 0.019f, 0.017f}, {0.022f, 0.019f, 0.017f}, 0, 1, 1, 0},
	{{0.60f, 0.56f, 0.48f}, {0.26f, 0.13f, 0.05f}, 0.52f, 0, 0, 0}, {{0.17f, 0.085f, 0.035f}, {0.05f, 0.03f, 0.02f}, 0.40f, 0.2f, 0.5f, 1}, {{0.62f, 0.58f, 0.50f}, {0.025f, 0.022f, 0.02f}, 0.48f, 0, 0, 0}};
const FCoat CowCoats[] = {{{0.24f, 0.10f, 0.040f}, {0.13f, 0.055f, 0.025f}, 0.35f, 0.2f, 0, 0.5f}, {{0.55f, 0.51f, 0.44f}, {0.40f, 0.36f, 0.30f}, 0.4f, 0, 0, 0.6f}, {{0.030f, 0.024f, 0.020f}, {0.55f, 0.52f, 0.46f}, 0.36f, 0.5f, 0, 0},
	{{0.34f, 0.18f, 0.08f}, {0.55f, 0.50f, 0.42f}, 0.42f, 0.8f, 0, 0}};

struct FBirdFacts { const TCHAR* Name; float Beat, Swing, Shoulder, High; };
const FBirdFacts& Bird(PersonKind Kind)
{
	// Beats of the wings in a second, how far they swing, and where they begin: beside and above the middle of the body.
	static const FBirdFacts Crow{TEXT("crow"), 4.2f, 0.75f, 4.2f, 2.5f}, Myna{TEXT("myna"), 8.5f, 0.85f, 2.8f, 1.6f}, Egret{TEXT("egret"), 3.0f, 0.62f, 4.0f, 2.5f};
	return Kind == PersonKind::Myna ? Myna : Kind == PersonKind::Egret ? Egret : Crow;
}
}

UStaticMeshComponent* AOrbitPeople::NewStill()
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	Own.Add(C);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetupAttachment(RootComponent);
	C->RegisterComponent();
	return C;
}

void AOrbitPeople::ShowBeast(const CrowdPerson& P, float DeltaSeconds)
{
	const bool bBird = orbit::isBird(P.kind);
	if (!Beasts.Contains(P.id) && !MayMake()) { return; }
	TUniquePtr<FBeast>& Found = Beasts.FindOrAdd(P.id);
	if (!Found)
	{
		const FMaking Making(*this);
		const int32 Pick = SpareBeasts.IndexOfByPredicate([&P](const TUniquePtr<FBeast>& B) { return B->Kind == P.kind; });
		if (Pick != INDEX_NONE) { Found = MoveTemp(SpareBeasts[Pick]); SpareBeasts.RemoveAt(Pick); }
		else
		{
			Found = MakeUnique<FBeast>();
			Found->Kind = P.kind;
			if (bBird)
			{
				for (TObjectPtr<UStaticMeshComponent>& C : Found->Parts) { C = NewStill(); }
				for (int32 N = 1; N < 3; ++N) { Found->Parts[N]->AttachToComponent(Found->Parts[0], FAttachmentTransformRules::KeepRelativeTransform); }
			}
			else if (USkeletalMesh* Model = LoadObject<USkeletalMesh>(nullptr, P.kind == PersonKind::Cow ? TEXT("/Game/People/Bodies/x_cow.x_cow") : TEXT("/Game/People/Bodies/x_dog.x_dog")))
			{
				USkeletalMeshComponent* M = NewObject<USkeletalMeshComponent>(this);
				Own.Add(M);
				M->SetupAttachment(RootComponent);
				M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				M->SetGenerateOverlapEvents(false);
				M->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
				M->SetSkeletalMesh(Model);
				M->SetAnimInstanceClass(UOrbitPersonBeast::StaticClass());
				M->RegisterComponent();
				M->AddTickPrerequisiteActor(this);
				Found->Mesh = M;
			}
		}
		FBeast& B = *Found;
		B.At = OrbitMap::ToUnreal(P.at);
		B.Yaw = FMath::RadiansToDegrees(P.heading) - 90;
		B.Look = P.look;
		B.FloorAt = -1;
		B.bFlies = false;
		if (B.Mesh)
		{
			const FCoat& C = P.kind == PersonKind::Cow ? CowCoats[P.look % UE_ARRAY_COUNT(CowCoats)] : DogCoats[P.look % UE_ARRAY_COUNT(DogCoats)];
			B.Mesh->SetCustomPrimitiveDataVector4(0, FVector4(C.Main.R, C.Main.G, C.Main.B, float(P.look % 97) * 0.13f));
			B.Mesh->SetCustomPrimitiveDataVector4(4, FVector4(C.Second.R, C.Second.G, C.Second.B, C.Patches));
			B.Mesh->SetCustomPrimitiveDataVector4(8, FVector4(C.Socks, C.Chest, C.Muzzle, 0));
			B.Mesh->SetRelativeScale3D(FVector(P.size * (P.kind == PersonKind::Cow ? 0.88f : 1.02f)));
			B.Mesh->SetVisibility(true);
			B.Mesh->SetComponentTickEnabled(true);
		}
		else if (bBird)
		{
			B.Parts[0]->SetStaticMesh(OrbitPersonLook::Thing(Bird(P.kind).Name));
			B.Parts[0]->SetVisibility(true);
			for (int32 N = 1; N < 3; ++N) { B.Parts[N]->SetVisibility(false); }
			B.Parts[0]->SetRelativeScale3D(FVector(P.size));
		}
	}

	FBeast& B = *Found;
	FVector Rule = OrbitMap::ToUnreal(P.at);
	if (P.act != Act::Fly && FVector::DistSquared(Rule, Eye()) < FMath::Square(6000.0))
	{
		if (B.FloorAt < 0 || Now - B.FloorAt > 0.2)
		{
			FVector Normal;
			const bool bRoom = Under(Rule, B.FloorZ, Normal);
			// The rules strew a flock round a door without looking for walls: whoever is inside one is not shown.
			if (B.Mesh) { B.Mesh->SetVisibility(bRoom); }
			else if (B.Parts[0]) { B.Parts[0]->SetVisibility(bRoom); }
			if (B.FloorAt < 0 && !bBird) { B.At.Z = B.FloorZ; }                                  // a bird comes down by itself
			B.FloorAt = Now;
		}
		Rule.Z = B.FloorZ;
	}
	else
	{
		B.FloorAt = -1;
		if (bBird && B.Parts[0]) { B.Parts[0]->SetVisibility(true); }
	}
	const double Share = 1 - FMath::Exp(-DeltaSeconds * 12.0);
	const FVector Speed = FVector(FMath::Cos(P.heading), FMath::Sin(P.heading), 0) * P.speed * 100;
	B.At += Speed * DeltaSeconds;
	B.At = FVector::DistSquared(B.At, Rule) > 300 * 300 ? Rule : FMath::Lerp(B.At, Rule, Share);
	B.Yaw += FMath::FindDeltaAngleDegrees(B.Yaw, FMath::RadiansToDegrees(P.heading) - 90) * float(Share);
	B.Clock += DeltaSeconds;

	if (B.Mesh)
	{
		UOrbitPersonBeast* Anim = Cast<UOrbitPersonBeast>(B.Mesh->GetAnimInstance());
		if (!Anim) { return; }
		const bool bCow = P.kind == PersonKind::Cow;
		const float Stride = bCow ? 0.85f + 0.45f * P.speed : 0.42f + 0.30f * P.speed;                 // metres, all four feet once
		B.Phase = FMath::Frac(B.Phase + P.speed * DeltaSeconds / (Stride * P.size));
		FOrbitBeastAsk& A = Anim->Ask;
		A.bCow = bCow;
		A.Act = P.act;
		A.ActTime = P.actTime;
		A.Seed = P.look;
		A.Phase = B.Phase;
		A.bTrots = !bCow && P.speed > 1.6f;
		A.Swing = P.speed < 0.05f ? 0 : FMath::Clamp(Stride * 0.30f / (bCow ? 0.95f : 0.34f), 0.0f, 0.62f);
		A.bLook = P.watches;
		A.LookAt = OrbitMap::ToUnreal(P.eyes);
		B.Mesh->SetWorldLocationAndRotation(B.At, FRotator(0, B.Yaw, 0));
		return;
	}
	if (!bBird) { return; }

	const FBirdFacts& F = Bird(P.kind);
	const bool bFlies = P.act == Act::Fly;
	if (bFlies != B.bFlies)
	{
		B.bFlies = bFlies;
		const FString Name(F.Name);
		B.Parts[0]->SetStaticMesh(OrbitPersonLook::Thing(bFlies ? *(Name + TEXT("_fly")) : F.Name));
		for (int32 N = 1; N < 3; ++N)
		{
			B.Parts[N]->SetStaticMesh(OrbitPersonLook::Thing(*(Name + TEXT("_wing"))));
			B.Parts[N]->SetVisibility(bFlies);
			B.Parts[N]->SetRelativeLocation(FVector(N == 1 ? F.Shoulder : -F.Shoulder, 2, F.High));
			B.Parts[N]->SetRelativeScale3D(FVector(N == 1 ? 1 : -1, 1, 1));
		}
	}
	float Nose = 0;
	if (bFlies)
	{
		// Some beats, then a glide. Climbing they beat all the time.
		const float Climb = DeltaSeconds > 1e-4f ? float(B.At.Z - B.LastZ) / DeltaSeconds : 0;
		B.Climb += (FMath::Clamp(Climb, -300.0f, 300.0f) - B.Climb) * float(Share) * 0.4f;
		const float Glides = B.Climb > 30 ? 0 : FMath::SmoothStep(0.1f, 0.5f, FMath::Sin(B.Clock * 1.3f + float(P.look % 7)));
		B.Phase += DeltaSeconds * F.Beat * FMath::Lerp(1.0f, 0.25f, Glides);
		const float Up = FMath::Sin(B.Phase * UE_TWO_PI) * F.Swing * FMath::Lerp(1.0f, 0.12f, Glides) + 0.12f;
		const float Twist = FMath::Cos(B.Phase * UE_TWO_PI) * 0.25f * (1 - Glides);
		// +x is the left wing: turning about the forward axis, which is y, lifts it with a negative angle.
		B.Parts[1]->SetRelativeRotation(FQuat(FVector::RightVector, -Up) * FQuat(FVector::ForwardVector, Twist));
		B.Parts[2]->SetRelativeRotation(FQuat(FVector::RightVector, Up) * FQuat(FVector::ForwardVector, Twist));
		Nose = FMath::Clamp(B.Climb * 0.10f, -25.0f, 30.0f);
	}
	else if (P.act == Act::Peck)
	{
		const float U = FMath::Frac(P.actTime * 0.8f + float(P.look % 10) * 0.1f);
		Nose = U < 0.45f ? -48 * FMath::Abs(FMath::Sin(U / 0.45f * UE_PI * 2)) : 0;
	}
	B.LastZ = B.At.Z;
	const float Hop = !bFlies && P.speed > 0.05f && P.kind != PersonKind::Egret ? FMath::Abs(FMath::Sin(B.Clock * 11)) * 2.5f : 0;
	// Pitch is about x, to the left: the nose is +y.
	const FQuat Turn = FQuat(FRotator(0, B.Yaw, 0)) * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Nose));
	B.Parts[0]->SetWorldLocationAndRotation(B.At + FVector(0, 0, Hop), Turn);
}

void AOrbitPeople::DropBeasts(const TSet<uint32>& Here)
{
	for (auto It = Beasts.CreateIterator(); It; ++It)
	{
		if (Here.Contains(It.Key())) { continue; }
		FBeast& B = *It.Value();
		if (B.Mesh) { B.Mesh->SetVisibility(false); B.Mesh->SetComponentTickEnabled(false); }
		for (UStaticMeshComponent* C : B.Parts) { if (C) { C->SetVisibility(false); } }
		SpareBeasts.Add(MoveTemp(It.Value()));
		It.RemoveCurrent();
	}
}

/** One cat in two squares, on a garden wall: always the same one on the same wall. */
void AOrbitPeople::Cats(const FOrbitSquareData& Square)
{
	FRandomStream R(Square.At.X * 7349 + Square.At.Y * 911 + 3);
	if (R.FRand() > 0.5f || Square.Solids.empty()) { return; }
	const int32 Count = int32(Square.Solids.size()), From = R.RandHelper(Count);
	for (int32 N = 0; N < FMath::Min(Count, 600); ++N)
	{
		const orbit::Solid& S = Square.Solids[size_t((From + N) % Count)];
		const float Thin = FMath::Min(S.half.x, S.half.z), Long = FMath::Max(S.half.x, S.half.z);
		if (FMath::Abs(S.pitch) > 0.02f || S.half.y < 0.45f || S.half.y > 1.0f || Thin > 0.16f || Thin < 0.06f || Long < 1.2f) { continue; }
		const FVector Corner(Square.At.X * OrbitMap::SquareCm, Square.At.Y * OrbitMap::SquareCm, 0);
		UStaticMesh* Model = OrbitPersonLook::Thing(TEXT("cat"));
		if (!Model) { return; }
		UStaticMeshComponent* C = NewStill();
		C->SetStaticMesh(Model);
		static const FLinearColor Coats[] = {{0.40f, 0.17f, 0.05f}, {0.03f, 0.027f, 0.025f}, {0.20f, 0.17f, 0.13f}, {0.55f, 0.51f, 0.44f}, {0.11f, 0.10f, 0.095f}};
		const FLinearColor& Colour = Coats[R.RandHelper(UE_ARRAY_COUNT(Coats))];
		C->SetCustomPrimitiveDataVector3(0, FVector(Colour.R, Colour.G, Colour.B));
		C->SetCullDistance(6000);
		const float Across = FMath::RadiansToDegrees(-S.yaw) + (S.half.x < S.half.z ? 90 : 0) + (R.FRand() < 0.5f ? 180 : 0);
		C->SetWorldLocationAndRotation(Corner + OrbitMap::ToUnreal({S.at.x, S.at.y + S.half.y, S.at.z}), FRotator(0, Across + R.FRandRange(-20.0f, 20.0f), 0));
		CatsOf.Add(Square.At, C);
		return;
	}
}
