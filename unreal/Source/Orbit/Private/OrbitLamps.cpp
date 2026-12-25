#include "OrbitLamps.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "OrbitCore/Street.h"
#include "OrbitSigns.h"
#include "OrbitSky.h"
#include "OrbitSquare.h"
#include "OrbitWorld.h"

static TAutoConsoleVariable<int32> CVarLamps(TEXT("orbit.Lamps"), 24, TEXT("Street lamps round the camera that light the street"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarRoomLamps(TEXT("orbit.RoomLamps"), 8, TEXT("Open shops round the camera whose lamps light the room"), ECVF_Scalability);
static TAutoConsoleVariable<int32> CVarLampShadows(TEXT("orbit.LampShadows"), 4, TEXT("How many of them cast shadows"), ECVF_Scalability);

AOrbitLamps::AOrbitLamps()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AOrbitLamps::Nearest(TArray<FLamp>& Found, int32 Count)
{
	Found.Sort([](const FLamp& A, const FLamp& B) { return A.Far < B.Far; });
	if (Found.Num() > Count) { Found.SetNum(Count); }
}

void AOrbitLamps::FindStreet(const FVector& Eye, int32 Count, TArray<FLamp>& Out) const
{
	constexpr double Reach = 11000;
	TArray<FLamp> Found;
	AOrbitWorld::Get(GetWorld())->ForEachSquare([&](const FOrbitSquareData& Data)
	{
		const FVector Corner(Data.At.X * OrbitMap::SquareCm, Data.At.Y * OrbitMap::SquareCm, 0);
		for (const orbit::StreetLight& L : Data.Lights)
		{
			const FVector At = Corner + OrbitMap::ToUnreal(L.at);
			const double Far = FVector::Dist(At, Eye);
			if (Far > Reach) { continue; }
			using Kind = orbit::StreetLight::Kind;
			const float Lumen = L.kind == Kind::Sodium ? 9500 : L.kind == Kind::Led ? 8000 : L.kind == Kind::Canopy ? 6000 : 500;
			const float Kelvin = L.kind == Kind::Sodium ? 2000 : L.kind == Kind::Led ? 5200 : L.kind == Kind::Canopy ? 6000 : 2700;
			Found.Add({At, int32(L.kind), Lumen, L.kind == Kind::Shrine ? 600.0f : 3200.0f, FLinearColor::MakeFromColorTemperature(Kelvin), Far});
		}
	});
	Nearest(Found, Count);
	Out.Append(Found);
}

void AOrbitLamps::FindRooms(const FVector& Eye, int32 Count, TArray<FLamp>& Out) const
{
	constexpr double Reach = 5000;
	TArray<FLamp> Found;
	const AOrbitWorld* World = AOrbitWorld::Get(GetWorld());
	World->ForEachSquare([&](const FOrbitSquareData& Data)
	{
		const FVector Corner(Data.At.X * OrbitMap::SquareCm, Data.At.Y * OrbitMap::SquareCm, 0);
		const TConstArrayView<FOrbitSigns::FShop> Shops = FOrbitSigns::Get().ShopsOf(Data.At);
		for (int32 N = 0; N < int32(Data.Buildings.rooms.size()); ++N)
		{
			const orbit::BuildingInfo::Room& R = Data.Buildings.rooms[size_t(N)];
			const FVector At = Corner + OrbitMap::ToUnreal(R.at + orbit::Vec3{0, R.half.y * 2 - 0.25f, 0});
			const double Far = FVector::Dist(At, Eye);
			if (Far > Reach) { continue; }
			if (!World->IsRoomOpen(Data.At, N)) { continue; }
			const FOrbitSigns::FShop* Shop = Shops.IsValidIndex(R.sign) ? &Shops[R.sign] : nullptr;
			// Tubes on the ceiling: about 120 lumens for each square metre of a shop, less in a dim one.
			const float Lumen = FMath::Clamp(480 * R.half.x * R.half.z, 2200.0f, 14000.0f) * (Shop ? FMath::Lerp(0.6f, 1.0f, Shop->RoomLight) : 0.8f);
			const float Wide = FMath::Min(FMath::Sqrt(FMath::Square(R.half.x) + FMath::Square(R.half.z)) + R.half.y * 2, 18.0f);
			Found.Add({At, Room, Lumen, Wide * 100, Shop ? Shop->RoomColour : FLinearColor::White, Far});
		}
	});
	Nearest(Found, Count);
	Out.Append(Found);
}

void AOrbitLamps::Choose(const TArray<FLamp>& Found)
{
	for (FSlot& S : Slots) { S.bWanted = false; }
	// A lamp that is lit keeps its place; new ones take places that have gone dark.
	TArray<const FLamp*> New;
	for (const FLamp& F : Found)
	{
		FSlot* Has = Slots.FindByPredicate([&](const FSlot& S) { return S.Share > 0 && S.At.Equals(F.At, 1); });
		if (Has) { Has->bWanted = true; } else { New.Add(&F); }
	}
	for (const FLamp* F : New)
	{
		const int32 Free = Slots.IndexOfByPredicate([](const FSlot& S) { return !S.bWanted && S.Share <= 0; });
		if (Free == INDEX_NONE) { break; }                       // next time, when one has faded out
		// The engine cuts off a colour above 1, which would turn a sodium lamp yellow and dim it: what is over goes into its strength.
		const float Most = FMath::Max(F->Colour.GetMax(), 0.01f);
		Slots[Free] = {F->At, F->Kind, F->Lumen * Most, 0, true};
		const bool bWide = F->Kind == Room || F->Kind == int32(orbit::StreetLight::Kind::Shrine);
		USpotLightComponent* L = Lights[Free];
		L->SetLightColor(F->Colour / Most);
		L->SetOuterConeAngle(bWide ? 80 : 74);
		L->SetInnerConeAngle(bWide ? 60 : 35);
		L->SetAttenuationRadius(F->Reach);
		L->SetWorldLocationAndRotation(F->At, FRotator(-90, 0, 0));
	}
}

void AOrbitLamps::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const AOrbitSky* Sky = AOrbitSky::Get(GetWorld());
	const APlayerController* P = GetWorld()->GetFirstPlayerController();
	if (!Sky || !P || !P->PlayerCameraManager) { return; }
	const int32 Count = FMath::Clamp(CVarLamps.GetValueOnGameThread(), 0, 64), Rooms = FMath::Clamp(CVarRoomLamps.GetValueOnGameThread(), 0, 32);
	while (Lights.Num() < Count + Rooms + 8)                             // some more, for those that fade out
	{
		USpotLightComponent* L = NewObject<USpotLightComponent>(this);
		L->SetMobility(EComponentMobility::Movable);
		L->SetupAttachment(RootComponent);
		L->IntensityUnits = ELightUnits::Lumens;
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
		TArray<FLamp> Found;
		if (AOrbitWorld::Get(GetWorld()))
		{
			if (Dark > 0.05f) { FindStreet(Eye, Count, Found); }
			FindRooms(Eye, Rooms, Found);
		}
		Choose(Found);
		// Shadows for the nearest ones: people and vehicles under a lamp need them most.
		TArray<int32> Order;
		for (int32 N = 0; N < Slots.Num(); ++N) { if (Slots[N].Share > 0 && Slots[N].Kind != Room) { Order.Add(N); } else { Lights[N]->SetCastShadows(false); } }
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
		Lights[N]->SetIntensity(S.Lumen * S.Share * (S.Kind == Room ? 1.0f : Dark));
	}
}
