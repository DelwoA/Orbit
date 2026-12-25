#include "OrbitCamera.h"

#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "OrbitWorld.h"

void FOrbitCamera::Place(float DeltaSeconds, const UWorld& World, const FScene& Scene, FMinimalViewInfo& Out)
{
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	Clock += Dt;
	Shaking = FMath::FInterpConstantTo(Shaking, 0.0f, Dt, 1.8f);
	const FRotationMatrix Way(Scene.Look);
	const FVector Ahead = Way.GetUnitAxis(EAxis::X), Right = Way.GetUnitAxis(EAxis::Y), Up = Way.GetUnitAxis(EAxis::Z);
	const bool bRides = Scene.Vehicle != nullptr;

	// From the feet to the wheel and back in one smooth move; but not when the body was put somewhere else.
	if (bCut || FVector::DistSquared(Head, Scene.Head) > FMath::Square(1200.0)) { Lag = FVector::ZeroVector; Head = Scene.Head; Share = 1; bCut = false; Was = Scene.Vehicle; Behind = Zoom; }
	if (Was != Scene.Vehicle) { Lag = Head - Scene.Head; Was = Scene.Vehicle; }
	Lag *= FMath::Exp(-Dt * 4.5f);
	const FVector Wish = Scene.Head + Lag;
	const float Close = bRides ? 60.0f : Scene.bGlide ? 6.0f : 18.0f;
	Head.X = FMath::FInterpTo(Head.X, Wish.X, Dt, Close);
	Head.Y = FMath::FInterpTo(Head.Y, Wish.Y, Dt, Close);
	Head.Z = FMath::FInterpTo(Head.Z, Wish.Z, Dt, bRides ? 60.0f : Scene.bGlide ? 6.0f : 9.0f);                          // steps and kerbs are smoothed

	Fast = FMath::FInterpTo(Fast, bRides ? FMath::Clamp((Scene.Speed - 1200) / 2600, 0.0f, 1.0f) : FMath::SmoothStep(330.0f, 670.0f, Scene.Speed) * 0.45f, Dt, 3);
	Fov = FMath::FInterpTo(Fov, (Shot == EOrbitShot::Eyes && Scene.bGlance ? 48.0f : Settings.FieldOfView) + Fast * 13, Dt, 6);
	FVector Life = FVector::ZeroVector;
	float Roll = 0;
	if (Settings.bLife)
	{
		// Running: a slow drift of a centimetre or two, no rocking with each step, which makes people sick.
		const float Runs = bRides ? 0 : FMath::SmoothStep(300.0f, 670.0f, Scene.Speed);
		Life = (Right * FMath::PerlinNoise1D(Clock * 1.7f) * 3.5f + Up * FMath::PerlinNoise1D(Clock * 2.3f + 40) * 2.5f) * Runs;
		const float Hard = Shaking * Shaking;
		Life += (Right * FMath::PerlinNoise1D(Clock * 21) + Up * FMath::PerlinNoise1D(Clock * 23 + 9)) * 16 * Hard;
		Roll = FMath::PerlinNoise1D(Clock * 17 + 70) * 5 * Hard;
	}
	Out.FOV = Fov;
	Out.Rotation = Scene.Look;
	Out.Rotation.Roll += Roll;

	FCollisionQueryParams Skip(SCENE_QUERY_STAT(OrbitCamera), false, Scene.Self);
	// The vehicle that threw the player off is still round them for a moment: it must not push the eye into their back.
	if (Scene.Vehicle) { Left = Scene.Vehicle; LeftFor = 0; }
	else { LeftFor += Dt; }
	if (const AActor* Near = Left.Get(); Near && (Scene.Vehicle || (Scene.bGlide && LeftFor < 1.5f))) { Skip.AddIgnoredActor(Near); }
	if (Shot == EOrbitShot::Eyes)
	{
		Far = 0;
		FVector Eye = Scene.Face + Life * 0.4f;
		FHitResult Wall;
		const FVector Neck = Scene.Self ? FVector(Scene.Self->GetActorLocation().X, Scene.Self->GetActorLocation().Y, Eye.Z) : Eye;
		if (!bRides && World.SweepSingleByChannel(Wall, Neck, Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(11), Skip)) { Eye = Wall.Location; }
		Out.Location = Eye;
		if (Scene.bGlance) { Out.Rotation.Pitch = FMath::ClampAngle(Scene.Look.Pitch - 16, -60, 60); }
		return;
	}

	const bool bFar = Shot == EOrbitShot::Far;
	Behind = FMath::FInterpTo(Behind, (Scene.Back > 0 ? Scene.Back + (Zoom - 300) * 0.6f : Zoom) * (bFar ? (bRides ? 1.6f : 2.2f) : 1.0f) + Fast * 40, Dt, 4);
	Aside = FMath::FInterpTo(Aside, bRides || bFar ? 0.0f : 38.0f, Dt, 4);
	// First to the side of the head, then back from there: a wall beside the player must not hide them.
	const FCollisionShape Ball = FCollisionShape::MakeSphere(14);
	FHitResult Hit;
	FVector Shoulder = Head + FVector(Right.X, Right.Y, 0) * Aside;
	if (World.SweepSingleByChannel(Hit, Head, Shoulder, FQuat::Identity, ECC_Camera, Ball, Skip)) { Shoulder = Hit.bStartPenetrating ? Head : Hit.Location; }
	const FVector Goal = Shoulder - Ahead * Behind + FVector(0, 0, bRides ? 35 : 14);
	const bool bWall = World.SweepSingleByChannel(Hit, Shoulder, Goal, FQuat::Identity, ECC_Camera, Ball, Skip);
	const float Room = bWall ? FMath::Max(Hit.Time, 0.05f) : 1;
	// In at once, so that nothing is ever between the eye and the body; out slowly, once the way has been free for a moment.
	Free = bWall ? 0 : Free + Dt;
	if (Room < Share) { Share = Room; }
	else if (bWall || Free > 0.25f) { Share = FMath::FInterpTo(Share, Room, Dt, 4); }
	FVector At = FMath::Lerp(Shoulder, Goal, double(Share));
	// Above the water, too.
	if (const AOrbitWorld* Land = AOrbitWorld::Get(&World)) { At.Z = FMath::Max(At.Z, double(Land->GroundFacts(At.X, At.Y).WaterLevel) * 100 + 25); }
	Far = float(FVector::Dist(At, Head));
	Out.Location = At + Life * FMath::Min(Share * 2, 1.0f);
}
