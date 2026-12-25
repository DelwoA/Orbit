#include "OrbitLamps.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "OrbitCore/Street.h"
#include "OrbitSky.h"
#include "OrbitWorld.h"

static TAutoConsoleVariable<int32> CVarLamps(TEXT("orbit.Lamps"), 24, TEXT("Street lamps round the camera that light the street"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarLampShadows(TEXT("orbit.LampShadows"), 4, TEXT("How many of them cast shadows"), ECVF_Scalability);

AOrbitLamps::AOrbitLamps()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AOrbitLamps::Choose(const FVector& Eye, int32 Count)
{
	struct FFound { FVector At; double Far; uint8 Kind; };
	TArray<FFound> Found;
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	if (!World) { return; }
	constexpr double Reach = 11000;
	World->ForEachSquare([&](const FOrbitSquareData& Data)
	{
		const FVector Corner(Data.At.X * OrbitMap::SquareCm, Data.At.Y * OrbitMap::SquareCm, 0);
		for (const orbit::StreetLight& L : Data.Lights)
		{
			const FVector At = Corner + OrbitMap::ToUnreal(L.at);
			const double Far = FVector::Dist(At, Eye);
			if (Far < Reach) { Found.Add({At, Far, uint8(L.kind)}); }
		}
	});
	Found.Sort([](const FFound& A, const FFound& B) { return A.Far < B.Far; });
	if (Found.Num() > Count) { Found.SetNum(Count); }
	for (FSlot& S : Slots) { S.bWanted = false; }
	// A lamp that is lit keeps its place; new ones take places that have gone dark.
	TArray<FFound> New;
	for (const FFound& F : Found)
	{
		FSlot* Has = Slots.FindByPredicate([&](const FSlot& S) { return S.Share > 0 && S.At.Equals(F.At, 1); });
		if (Has) { Has->bWanted = true; } else { New.Add(F); }
	}
	for (const FFound& F : New)
	{
		const int32 Free = Slots.IndexOfByPredicate([](const FSlot& S) { return !S.bWanted && S.Share <= 0; });
		if (Free == INDEX_NONE) { break; }                       // next time, when one has faded out
		FSlot& S = Slots[Free];
		S = {F.At, F.Kind, 0, 0, true};
		USpotLightComponent* L = Lights[Free];
		using Kind = orbit::StreetLight::Kind;
		const Kind K = Kind(F.Kind);
		S.Lumen = K == Kind::Sodium ? 9500 : K == Kind::Led ? 8000 : K == Kind::Canopy ? 6000 : 500;
		L->SetTemperature(K == Kind::Sodium ? 2000 : K == Kind::Led ? 5200 : K == Kind::Canopy ? 6000 : 2700);
		L->SetOuterConeAngle(K == Kind::Shrine ? 80 : 74);
		L->SetInnerConeAngle(K == Kind::Shrine ? 60 : 35);
		L->SetAttenuationRadius(K == Kind::Shrine ? 600 : 3200);
		L->SetWorldLocationAndRotation(F.At, FRotator(-90, 0, 0));
	}
}

void AOrbitLamps::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AOrbitSky* Sky = AOrbitSky::Get(GetWorld());
	const APlayerController* P = GetWorld()->GetFirstPlayerController();
	if (!Sky || !P || !P->PlayerCameraManager) { return; }
	const int32 Count = FMath::Clamp(CVarLamps.GetValueOnGameThread(), 0, 64);
	while (Lights.Num() < Count + 8)                             // some more, for those that fade out
	{
		USpotLightComponent* L = NewObject<USpotLightComponent>(this);
		L->SetMobility(EComponentMobility::Movable);
		L->SetupAttachment(RootComponent);
		L->IntensityUnits = ELightUnits::Lumens;
		L->bUseTemperature = true;
		L->SourceRadius = 8;
		L->SetIntensity(0);
		L->SetVisibility(false);
		L->bAffectsWorld = true;
		L->SetCastShadows(false);
		L->SetVolumetricScatteringIntensity(0.6f);
		L->RegisterComponent();
		Lights.Add(L);
		Slots.AddDefaulted();
	}
	const float Dark = Sky->Night();
	const FVector Eye = P->PlayerCameraManager->GetCameraLocation();
	Until -= DeltaSeconds;
	if (Until <= 0)
	{
		Until = 0.4f;
		if (Dark > 0.05f) { Choose(Eye, Count); } else { for (FSlot& S : Slots) { S.bWanted = false; } }
		// Shadows for the nearest ones: people and vehicles under a lamp need them most.
		TArray<int32> Order;
		for (int32 N = 0; N < Slots.Num(); ++N) { if (Slots[N].Share > 0) { Order.Add(N); } }
		Order.Sort([&](int32 A, int32 B) { return FVector::DistSquared(Slots[A].At, Eye) < FVector::DistSquared(Slots[B].At, Eye); });
		const int32 WithShadow = CVarLampShadows.GetValueOnGameThread();
		for (int32 N = 0; N < Order.Num(); ++N) { Lights[Order[N]]->SetCastShadows(N < WithShadow); }
	}
	for (int32 N = 0; N < Slots.Num(); ++N)
	{
		FSlot& S = Slots[N];
		const float Before = S.Share;
		S.Share = FMath::FInterpConstantTo(S.Share, S.bWanted ? 1.0f : 0.0f, DeltaSeconds, 1.2f);
		if (Before <= 0 && S.Share <= 0) { continue; }
		Lights[N]->SetVisibility(S.Share > 0);
		Lights[N]->SetIntensity(S.Lumen * S.Share * Dark);
	}
}
