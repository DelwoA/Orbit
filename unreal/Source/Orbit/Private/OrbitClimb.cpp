#include "OrbitClimb.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "OrbitBody.h"
#include "OrbitMap.h"

using orbit::ClimbWay;

namespace
{
constexpr double Skin = 2.2;                     // the capsule floats this far above the ground, as the walking does it
constexpr float WallRate = 0.50f;                // metres per second that the movement for walls climbs

FVector Feet(const ACharacter& Who) { return Who.GetActorLocation() - FVector(0, 0, Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Skin); }
orbit::Vec2 Flat(const FVector& Way) { return {float(Way.X), float(Way.Y)}; }
}

orbit::Solids FOrbitClimb::Feel(const ACharacter& Who) const
{
	const UWorld* World = Who.GetWorld();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(OrbitClimb), false, &Who);
	const float Radius = Who.GetCapsuleComponent()->GetScaledCapsuleRadius() - 2, Half = Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 3;
	return {
		[World, Params](orbit::Vec3 From, orbit::Vec3 To)
		{
			orbit::Touch Out;
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, OrbitMap::ToUnreal(From), OrbitMap::ToUnreal(To), ECC_Pawn, Params)) { return Out; }
			Out.hit = true;
			Out.at = OrbitMap::FromUnreal(Hit.ImpactPoint);
			if (Hit.bStartPenetrating) { return Out; }          // it began inside something, which has no side there
			Out.normal = {float(Hit.ImpactNormal.X), float(Hit.ImpactNormal.Z), float(Hit.ImpactNormal.Y)};
			if (const UPrimitiveComponent* On = Hit.GetComponent(); On && On->Mobility == EComponentMobility::Movable) { Out.speed = float(On->GetComponentVelocity().Size()) * 0.01f; }
			return Out;
		},
		[World, Params, Radius, Half](orbit::Vec3 At)
		{
			return !World->OverlapBlockingTestByChannel(OrbitMap::ToUnreal(At) + FVector(0, 0, Half + 5), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, Half), Params);
		}};
}

bool FOrbitClimb::Start(const ACharacter& Who, const FVector& Toward, float Square, bool bWalls)
{
	if (!Rules.start(OrbitMap::FromUnreal(Feet(Who)), Flat(Toward), Feel(Who), Square)) { return false; }
	if (!bWalls && Rules.way() == ClimbWay::Wall) { Rules = orbit::Climb(); return false; }
	Shown = ClimbWay::None;
	return true;
}

bool FOrbitClimb::Lower(const ACharacter& Who, const FVector& Toward)
{
	Shown = ClimbWay::None;
	return Rules.lower(OrbitMap::FromUnreal(Feet(Who)), Flat(Toward), Feel(Who));
}

FVector FOrbitClimb::Speed() const { return OrbitMap::ToUnreal(Rules.speed); }
float FOrbitClimb::Yaw() const { return FMath::RadiansToDegrees(FMath::Atan2(Rules.into.y, Rules.into.x)); }

bool FOrbitClimb::Step(float DeltaSeconds, ACharacter& Who, const FVector2D& Stick, bool bLeap)
{
	const orbit::Solids Solids = Feel(Who);
	orbit::ClimbWish Wish{{float(Stick.X), float(Stick.Y)}, bLeap};
	for (float Left = FMath::Min(DeltaSeconds, 0.1f); Left > 1e-5f && Rules.going(); Left -= 1.0f / 60)
	{
		Rules.step(FMath::Min(Left, 1.0f / 60), Wish, Solids);
		Wish.leap = false;
	}
	const FVector At = OrbitMap::ToUnreal(Rules.feet) + FVector(0, 0, Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Skin);
	const FRotator Turn(0, FMath::FixedTurn(float(Who.GetActorRotation().Yaw), Yaw(), DeltaSeconds * 540), 0);
	Who.SetActorLocationAndRotation(At, Turn, false, nullptr, ETeleportType::TeleportPhysics);
	return Rules.going();
}

void FOrbitClimb::Show(float DeltaSeconds, const UOrbitClips& Clips, FOrbitBodyAsk& Ask)
{
	const ClimbWay Now = Rules.way();
	const bool bNew = Now != Shown;
	const FVector In(Rules.into.x, Rules.into.y, 0), Up = FVector::UpVector, Right(-Rules.into.y, Rules.into.x, 0);
	Ask.bFeet = false;
	Ask.Velocity = FVector::ZeroVector;
	Ask.Lean = Ask.Bow = FVector2f::ZeroVector;
	/** Vault, jump and pull up go as far as the rules are. */
	const auto Along01 = [&](const TCHAR* Name, float Blend, float To = 1)
	{
		const FOrbitClip* Clip = Clips.Find(Name);
		if (bNew) { Ask.Play(Clip, Blend); }
		if (Clip) { Ask.Time = Rules.done * Clip->Seconds * To; }
	};
	switch (Now)
	{
	case ClimbWay::Vault: Along01(TEXT("vault"), 0.15f); break;
	case ClimbWay::Pull: Along01(TEXT("pull_up"), 0.2f); break;
	case ClimbWay::Jump:
	{
		if (bNew) { Ask.Play(Clips.Find(TEXT("jump")), 0.12f, 1.2f); }
		break;
	}
	case ClimbWay::Hang: if (bNew) { Ask.Play(Clips.Find(TEXT("hang")), 0.25f); } break;
	case ClimbWay::Wall:
	{
		const FOrbitClip* Clip = Clips.Find(TEXT("climb_wall"));
		if (bNew) { Ask.Play(Clip, 0.25f); Along = 0; }
		if (Clip)
		{
			// The movement goes on only as far as the body does.
			Along = FMath::Fmod(Along + DeltaSeconds * Rules.pace / WallRate + Clip->Seconds, Clip->Seconds);
			Ask.Time = Along;
		}
		break;
	}
	default: break;
	}
	Shown = Now;

	// The hands on the edge. Going along it one hand moves after the other.
	const FVector Hold[2] = {OrbitMap::ToUnreal(Rules.left), OrbitMap::ToUnreal(Rules.right)};
	const float Press = Now == ClimbWay::Pull ? FMath::SmoothStep(0.25f, 0.6f, Rules.done) : Now == ClimbWay::Vault ? 1.0f : 0.0f;        // from hanging under the hand to pushing down on it
	for (int32 N = 0; N < 2; ++N)
	{
		FHand& H = Hands[N];
		FOrbitReach& Reach = Ask.Limbs[N];
		if (!Rules.hold) { H.bOn = false; Reach.Free(7); continue; }
		if (!H.bOn) { H = {Hold[N], Hold[N], -1, true}; }
		const FHand& Other = Hands[1 - N];
		if (H.Moves < 0 && Other.Moves < 0 && FVector::DistSquared(H.At, Hold[N]) > FMath::Square(18.0)) { H.Moves = 0; H.From = H.At; }
		FVector Shift = FVector::ZeroVector;
		if (H.Moves >= 0)
		{
			H.Moves += DeltaSeconds / 0.26f;
			const float U = FMath::Clamp(H.Moves, 0.0f, 1.0f);
			H.At = FMath::Lerp(H.From, Hold[N] + Right * Rules.pace * 14, double(FMath::SmoothStep(0.0f, 1.0f, U)));
			Shift = Up * FMath::Sin(U * UE_PI) * 7 - In * FMath::Sin(U * UE_PI) * 3;
			if (H.Moves >= 1) { H.Moves = -1; }
		}
		// The rules give the place for the palm; what is asked for is the wrist.
		const FVector Wrist = FMath::Lerp(-In * 11 - Up * 5, -In * 6 + Up * 7, double(Press));
		Reach.Go(H.At + Shift + Wrist, 9);
	}
	Ask.Grip = Now == ClimbWay::Hang ? 0.5f : 0;
	Ask.Fists = 0;
}
