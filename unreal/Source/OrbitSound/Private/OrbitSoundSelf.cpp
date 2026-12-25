// The person one plays: steps, breath, clothes, blows and doors.
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OrbitPlayer.h"
#include "OrbitSound.h"
#include "OrbitVehicle.h"
#include "OrbitWorld.h"

using namespace orbit::sound;
using orbit::vehicle::Surface;

namespace
{
bool HasDoors(const AOrbitVehicle& V) { return !V.Model().twoWheels && V.Kind != orbit::vehicle::Kind::Tuktuk; }
}

void UOrbitSound::Self(float Dt)
{
	const APlayerController* Control = GetWorld()->GetFirstPlayerController();
	AOrbitPlayer* Who = Control ? Cast<AOrbitPlayer>(Control->GetPawn()) : nullptr;
	if (Who != Player)
	{
		if (Player) { Player->OnNoise.RemoveAll(this); }
		Player = Who;
		if (Player) { Player->OnNoise.AddUObject(this, &UOrbitSound::OnNoise); }
	}
	Riding = Player ? Player->GetRiding() : nullptr;
	if (!Player) { return; }

	const EOrbitDoing Doing = Player->GetDoing();
	const bool bRides = Doing == EOrbitDoing::Ride && Riding;
	if (bRides && HasDoors(*Riding))
	{
		if (!bBelt && (SinceBelt += Dt) > 0.9f) { bBelt = true; Play(TEXT("BeltOn"), Player->HipsAt(), 0.35f, Group::Effects); }
	}
	else
	{
		if (bBelt) { Play(TEXT("BeltOff"), Player->HipsAt(), 0.35f, Group::Effects); }
		bBelt = false;
		SinceBelt = 0;
	}

	// Out of breath: faster and louder the less is left, in and out in turn.
	const float Effort = Doing == EOrbitDoing::Ride || Doing == EOrbitDoing::Down ? 0 : 1 - Player->GetBreath();
	if (Effort < 0.25f) { BreathWait = 0.3f; bBreathIn = true; return; }
	if ((BreathWait -= Dt) > 0) { return; }
	BreathWait = FMath::Lerp(1.15f, 0.44f, Effort) * (bBreathIn ? 0.9f : 1.1f);
	Play(bBreathIn ? TEXT("BreathIn") : TEXT("BreathOut"), Player->HipsAt() + FVector(0, 0, 65), 0.10f + 0.35f * Effort, Group::Voices, 2, Dice.range(0.95f, 1.06f));
	bBreathIn = !bBreathIn;
}

void UOrbitSound::Step(const FVector& At, float Strength)
{
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	Surface On = World->GroundFacts(At.X, At.Y).Surface;
	const float Above = float(At.Z - World->GroundHeight(At.X, At.Y)) * 0.01f;
	// On a floor, a wall or a roof. Under a high roof of metal the sheet itself rings.
	if (Above > 0.5f) { On = Above > 2.2f && Around.tin > FMath::Max(Around.asbestos, Around.tiles) ? Surface::Metal : Surface::Concrete; }
	static const TCHAR* Names[] = {TEXT("StepAsphalt"), TEXT("StepConcrete"), TEXT("StepLaterite"), TEXT("StepGravel"), TEXT("StepGrass"), TEXT("StepMud"), TEXT("StepMetal")};
	static_assert(int32(Surface::Metal) == UE_ARRAY_COUNT(Names) - 1);
	const float Level = FMath::Lerp(0.18f, 0.60f, Strength), Pitch = Dice.range(0.93f, 1.07f);
	Play(Names[int32(On)], At, Level, Group::Effects, 2.5f, Pitch);
	if (Now.wet > 0.5f && Above < 0.5f && On != Surface::Mud) { Play(TEXT("StepWater"), At, Level * 0.5f * Now.wet, Group::Effects, 2.5f, Dice.range(1.0f, 1.3f)); }
	if (Strength > 0.4f) { Play(TEXT("Cloth"), At + FVector(0, 0, 90), 0.16f * Strength, Group::Effects, 2, Dice.range(0.9f, 1.15f)); }
}

void UOrbitSound::Cry(const FVector& At, bool bWoman, bool bHurt, float Level, float Pitch)
{
	Play(bHurt ? (bWoman ? TEXT("HurtWoman") : TEXT("HurtMan")) : (bWoman ? TEXT("ShoutWoman") : TEXT("ShoutMan")), At, Level, Group::Voices, 4, Pitch * Dice.range(0.94f, 1.06f));
}

void UOrbitSound::OnNoise(EOrbitNoise Noise, const FVector& At, float Strength)
{
	const float Any = Dice.range(0.93f, 1.07f);
	switch (Noise)
	{
	case EOrbitNoise::Step: Step(At, Strength); break;
	case EOrbitNoise::Jump:
		Step(At, 0.5f);
		Play(TEXT("Cloth"), At + FVector(0, 0, 90), 0.25f, Group::Effects, 2, Any);
		break;
	case EOrbitNoise::Land:
		Step(At, FMath::Max(Strength, 0.3f));
		if (Strength > 0.2f) { Play(TEXT("Land"), At, 0.25f + 0.5f * Strength, Group::Effects, 3, Any); }
		break;
	case EOrbitNoise::Grab: Play(TEXT("Grab"), At, 0.15f + 0.3f * Strength, Group::Effects, 2, Any); break;
	case EOrbitNoise::Stroke: Play(TEXT("Stroke"), At, 0.5f * Strength + 0.1f, Group::Effects, 3, Any); break;
	// Wading makes small splashes at each step; a fall into the water makes a big one.
	case EOrbitNoise::Splash: Play(Strength > 0.3f && Player && Player->GetDoing() != EOrbitDoing::Foot ? TEXT("Splash") : TEXT("StepWater"), At, 0.2f + 0.6f * Strength, Group::Effects, 4, Any); break;
	case EOrbitNoise::Whoosh: Play(TEXT("Whoosh"), At, 0.35f * Strength, Group::Effects, 2, Any); break;
	case EOrbitNoise::Punch: Play(TEXT("Punch"), At, 0.35f + 0.4f * Strength, Group::Effects, 3, Any); break;
	case EOrbitNoise::Block: Play(TEXT("Block"), At, 0.35f + 0.3f * Strength, Group::Effects, 3, Any); break;
	case EOrbitNoise::Hurt: Cry(At, false, true, 0.25f + 0.4f * Strength); break;
	case EOrbitNoise::Thump:
		if (Riding) { Play(Strength > 0.45f ? TEXT("CrashBig") : TEXT("CrashSmall"), At, 0.3f + 0.6f * Strength, Group::Vehicles, 6, Any); }
		else { Play(TEXT("Thump"), At, 0.3f + 0.6f * Strength, Group::Effects, 4, Any); }
		break;
	case EOrbitNoise::Door:
	{
		// Which vehicle: the one whose handle that is.
		const AOrbitVehicle* Car = Riding;
		double Least = FMath::Square(500.0);
		for (const TWeakObjectPtr<AOrbitVehicle>& V : Free)
		{
			if (!Car && V.IsValid() && FVector::DistSquared(V->GetActorLocation(), At) < Least) { Least = FVector::DistSquared(V->GetActorLocation(), At); Car = V.Get(); }
		}
		const bool bShuts = Strength > 0.8f;
		if (Car && !HasDoors(*Car)) { Play(TEXT("Grab"), At, 0.3f, Group::Effects, 2, Any); }
		else if (Car && Car->Kind == orbit::vehicle::Kind::Bus) { Play(bShuts ? TEXT("DoorBusShut") : TEXT("DoorBusOpen"), At, 0.5f, Group::Vehicles, 4, 1); }
		else { Play(bShuts ? TEXT("DoorShut") : TEXT("DoorOpen"), At, bShuts ? 0.55f : 0.35f, Group::Vehicles, 3, Any); }
		break;
	}
	}
}
