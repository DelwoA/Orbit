#include "OrbitPersonLook.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "OrbitLog.h"

using orbit::Carry;
using orbit::Dress;
using orbit::PersonKind;

namespace
{
using FColour = FVector3f;

struct FPick
{
	explicit FPick(uint32 Seed) : R(int32(Seed * 2654435761u + 17u)) {}
	FRandomStream R;
	template <typename T, size_t N> const T& Of(const T (&List)[N]) { return List[R.RandHelper(int32(N))]; }
	bool Chance(float P) { return R.FRand() < P; }
};

// Every colour is linear.
constexpr float SkinShade[3] = {0.305f, 0.133f, 0.067f};                                          // of the pictures, SKIN in people_skin.py
FColour Tone(FPick& P)
{
	// From fair to dark, as one meets them here. Most are in the middle.
	const FColour Fair(0.400f, 0.190f, 0.100f), Middle(0.215f, 0.092f, 0.046f), Dark(0.085f, 0.036f, 0.020f);
	const float T = (P.R.FRand() + P.R.FRand()) * 0.5f;
	const FColour C = T < 0.5f ? FMath::Lerp(Fair, Middle, T * 2) : FMath::Lerp(Middle, Dark, T * 2 - 1);
	const float Warm = P.R.FRandRange(0.94f, 1.06f);
	return FColour(C.X / SkinShade[0] * Warm, C.Y / SkinShade[1], C.Z / SkinShade[2] / Warm);
}

const FColour Shirts[] = {{0.62f, 0.63f, 0.64f}, {0.70f, 0.69f, 0.64f}, {0.30f, 0.42f, 0.58f}, {0.10f, 0.17f, 0.32f}, {0.52f, 0.45f, 0.32f}, {0.20f, 0.05f, 0.05f}, {0.13f, 0.22f, 0.16f}, {0.035f, 0.04f, 0.05f},
	{0.42f, 0.30f, 0.42f}, {0.10f, 0.20f, 0.42f}, {0.28f, 0.29f, 0.30f}, {0.08f, 0.24f, 0.30f}, {0.55f, 0.52f, 0.20f}, {0.45f, 0.12f, 0.09f}};
const FColour Trousers[] = {{0.018f, 0.019f, 0.022f}, {0.022f, 0.030f, 0.055f}, {0.11f, 0.085f, 0.055f}, {0.075f, 0.075f, 0.075f}, {0.045f, 0.032f, 0.022f}, {0.24f, 0.19f, 0.12f}};
const FColour Bright[] = {{0.55f, 0.10f, 0.14f}, {0.60f, 0.25f, 0.05f}, {0.05f, 0.24f, 0.22f}, {0.30f, 0.05f, 0.22f}, {0.62f, 0.46f, 0.10f}, {0.06f, 0.10f, 0.34f}, {0.10f, 0.26f, 0.08f}, {0.60f, 0.30f, 0.32f},
	{0.18f, 0.03f, 0.05f}, {0.32f, 0.38f, 0.55f}, {0.66f, 0.62f, 0.52f}, {0.08f, 0.32f, 0.38f}};
const FColour Sarongs[] = {{0.05f, 0.09f, 0.22f}, {0.16f, 0.025f, 0.035f}, {0.03f, 0.10f, 0.07f}, {0.13f, 0.065f, 0.03f}, {0.10f, 0.10f, 0.11f}, {0.09f, 0.03f, 0.11f}, {0.03f, 0.14f, 0.18f}};
const FColour White(0.74f, 0.74f, 0.72f);

const TCHAR* const MenEveryday[] = {TEXT("m_shirt_a"), TEXT("m_shirt_b"), TEXT("m_shirt_c"), TEXT("m_shirt_d"), TEXT("m_tee_a"), TEXT("m_tee_b"), TEXT("m_tee_c"), TEXT("m_polo"), TEXT("m_shirt_c"), TEXT("m_shirt_d"),
	TEXT("m_sarong_a"), TEXT("m_sarong_b"), TEXT("m_office_c")};
const TCHAR* const MenSarong[] = {TEXT("m_sarong_a"), TEXT("m_sarong_b"), TEXT("m_sarong_c"), TEXT("m_sarong_d")};
const TCHAR* const MenOffice[] = {TEXT("m_office_a"), TEXT("m_office_b"), TEXT("m_office_c")};
const TCHAR* const OldMen[] = {TEXT("m_old_a"), TEXT("m_sarong_c"), TEXT("m_sarong_d"), TEXT("m_sarong_c")};
const TCHAR* const MenWork[] = {TEXT("m_worker_a"), TEXT("m_worker_b")};
const TCHAR* const WomenEveryday[] = {TEXT("f_blouse"), TEXT("f_tee"), TEXT("f_wrap"), TEXT("f_tunic"), TEXT("f_skirt"), TEXT("f_long_a"), TEXT("f_long_b"), TEXT("f_long_c"), TEXT("f_long_a"), TEXT("f_long_b"), TEXT("f_salwar"),
	TEXT("f_salwar"), TEXT("f_saree_a")};
const TCHAR* const WomenSaree[] = {TEXT("f_saree_a"), TEXT("f_saree_b"), TEXT("f_saree_c")};
const TCHAR* const WomenOffice[] = {TEXT("f_office"), TEXT("f_skirt"), TEXT("f_saree_a"), TEXT("f_saree_b"), TEXT("f_tunic")};
const TCHAR* const OldWomen[] = {TEXT("f_saree_c"), TEXT("f_long_c"), TEXT("f_long_b"), TEXT("f_saree_b")};
const TCHAR* const WomenWhite[] = {TEXT("f_long_c"), TEXT("f_long_a"), TEXT("f_saree_b")};
const TCHAR* const BoysSchool[] = {TEXT("b_school_a"), TEXT("b_school_b")};
const TCHAR* const GirlsSchool[] = {TEXT("g_school_a"), TEXT("g_school_b")};

/** Each mesh is looked for once. */
template <typename T> T* Load(const TCHAR* Folder, const TCHAR* Name)
{
	static TMap<FString, TStrongObjectPtr<T>> Known;
	const FString Key(Name);
	if (const TStrongObjectPtr<T>* Found = Known.Find(Key); Found && Found->IsValid()) { return Found->Get(); }
	if (Known.Contains(Key)) { return nullptr; }
	T* Asset = LoadObject<T>(nullptr, *FString::Printf(TEXT("/Game/People/%s/%s.%s"), Folder, Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Asset) { UE_LOG(LogOrbit, Warning, TEXT("There is no /Game/People/%s/%s: run Scripts/python.sh people.py"), Folder, Name); }
	Known.Add(Key, TStrongObjectPtr<T>(Asset));
	return Asset;
}

FVector4f With(const FColour& C, float W) { return FVector4f(C.X, C.Y, C.Z, W); }
FLinearColor Linear(const FColour& C) { return FLinearColor(C.X, C.Y, C.Z); }
}

static TSharedPtr<FStreamableHandle> All;                                                         // keeps them in memory

TConstArrayView<USkeletalMesh*> OrbitPersonLook::Models()
{
	static TArray<USkeletalMesh*> Found;
	if (Found.IsEmpty() && All)
	{
		TArray<UObject*> Assets;
		All->GetLoadedAssets(Assets);
		for (UObject* A : Assets) { if (USkeletalMesh* M = Cast<USkeletalMesh>(A); M && !M->GetName().StartsWith(TEXT("x_"))) { Found.Add(M); } }          // x_: animals
	}
	return Found;
}

TConstArrayView<UStaticMesh*> OrbitPersonLook::Things()
{
	static TArray<UStaticMesh*> Found;
	if (Found.IsEmpty() && All)
	{
		TArray<UObject*> Assets;
		All->GetLoadedAssets(Assets);
		for (UObject* A : Assets) { if (UStaticMesh* M = Cast<UStaticMesh>(A)) { Found.Add(M); } }
	}
	return Found;
}

bool OrbitPersonLook::Loaded()
{
	static bool bAsked = false;
	if (!bAsked)
	{
		bAsked = true;
		IAssetRegistry* Registry = IAssetRegistry::Get();
		if (!Registry) { return true; }
		TArray<FAssetData> Found;
		Registry->ScanPathsSynchronous({TEXT("/Game/People")});
		for (const TCHAR* Folder : {TEXT("/Game/People/Bodies"), TEXT("/Game/People/Things"), TEXT("/Game/People/Clips")}) { Registry->GetAssetsByPath(FName(Folder), Found); }
		TArray<FSoftObjectPath> Paths;
		for (const FAssetData& A : Found) { Paths.Add(A.GetSoftObjectPath()); }
		if (!Paths.IsEmpty()) { All = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths)); }
	}
	if (!All) { return true; }
	if (All->IsLoadingInProgress()) { return false; }
#if WITH_EDITOR
	// In the editor a mesh is built after it is loaded, and the first one to use it waits for that.
	static bool bBuilt = false;
	if (!bBuilt)
	{
		TArray<UObject*> Assets;
		All->GetLoadedAssets(Assets);
		for (const UObject* A : Assets)
		{
			const UStaticMesh* Still = Cast<UStaticMesh>(A);
			const USkeletalMesh* Body = Cast<USkeletalMesh>(A);
			if ((Still && Still->IsCompiling()) || (Body && Body->IsCompiling())) { return false; }
		}
		bBuilt = true;
	}
#endif
	return true;
}

UStaticMesh* OrbitPersonLook::Thing(const TCHAR* Name) { return Load<UStaticMesh>(TEXT("Things"), Name); }

/** `Only`: this body and no other, for those who drive. */
static FOrbitPersonLook Build(PersonKind Kind, Dress Wears, Carry Has, uint32 Seed, float Size, const TCHAR* Only = nullptr)
{
	FPick P(Seed);
	FOrbitPersonLook L;
	const bool bOld = Kind == PersonKind::OldMan || Kind == PersonKind::OldWoman, bChild = Kind == PersonKind::Boy || Kind == PersonKind::Girl;
	L.bWoman = Kind == PersonKind::Woman || Kind == PersonKind::OldWoman || Kind == PersonKind::Girl;
	const TCHAR* Name = TEXT("m_shirt_a");
	FColour Up = P.Of(Shirts), Low = P.Of(Trousers), Other = P.Of(Shirts);
	float UpShare = 1, LowShare = 0.85f;
	int32 OnShirt = 0, OnSkirt = 0;
	float Vest = 0;

	if (Kind == PersonKind::Monk || Wears == Dress::Robe)
	{
		Name = TEXT("m_monk");
		static const FColour Robes[] = {{0.62f, 0.22f, 0.012f}, {0.55f, 0.17f, 0.012f}, {0.26f, 0.045f, 0.018f}, {0.70f, 0.30f, 0.02f}};
		Up = P.Of(Robes);
	}
	else if (Kind == PersonKind::Boy)
	{
		const bool bSchool = Wears != Dress::Everyday;
		Name = bSchool ? P.Of(BoysSchool) : TEXT("b_tee");
		if (bSchool) { Up = White; Low = Wears == Dress::School && P.Chance(0.55f) ? FColour(0.035f, 0.05f, 0.13f) : White; }
	}
	else if (Kind == PersonKind::Girl)
	{
		const bool bSchool = Wears != Dress::Everyday;
		Name = bSchool ? P.Of(GirlsSchool) : TEXT("g_tee");
		static const FColour Ties[] = {{0.20f, 0.012f, 0.02f}, {0.015f, 0.03f, 0.14f}, {0.02f, 0.11f, 0.04f}};
		if (bSchool) { Up = White; Low = Wears == Dress::White ? White : P.Of(Ties); } else { Up = P.Of(Bright); }
	}
	else if (!L.bWoman)
	{
		switch (Wears)
		{
		case Dress::Police: Name = TEXT("m_police"); Up = FColour(0.30f, 0.21f, 0.11f); Low = FColour(0.27f, 0.185f, 0.095f); LowShare = 1; Vest = P.Chance(0.7f) ? 1.0f : 0.0f; break;
		case Dress::Worker: Name = P.Of(MenWork); Vest = P.Chance(0.5f) ? 1.0f : 0.0f; break;
		case Dress::Office: Name = P.Of(MenOffice); Up = P.Chance(0.45f) ? White : P.Of(Shirts); OnShirt = P.Chance(0.3f) ? 4 : 0; break;
		case Dress::White: Name = P.Of(MenSarong); Up = Low = White; break;
		case Dress::Traditional: Name = P.Of(MenSarong); break;
		default: Name = bOld ? P.Of(OldMen) : P.Chance(0.03f) ? TEXT("m_kufi") : P.Of(MenEveryday); break;
		}
		if (Only) { Name = Only; }
		const bool bSarong = FCString::Strstr(Name, TEXT("sarong")) != nullptr;
		if (bSarong && Wears != Dress::White)
		{
			Low = P.Of(Sarongs);
			Other = P.Of(Sarongs) * 2.2f + FColour(0.05f, 0.05f, 0.05f);
			OnSkirt = P.Chance(0.7f) ? 1 : P.Chance(0.4f) ? 2 : 0;
			LowShare = 1;
		}
		else if (Wears == Dress::Everyday || Wears == Dress::Worker)
		{
			OnShirt = FCString::Strstr(Name, TEXT("polo")) ? 0 : P.Chance(0.30f) ? 5 : P.Chance(0.14f) ? 4 : P.Chance(0.10f) ? 6 : 0;
			if (P.Chance(0.35f)) { LowShare = 0; }                                // as in the picture: blue jeans
			if (P.Chance(0.12f) && OnShirt == 0) { UpShare = 0; }
		}
	}
	else
	{
		Up = P.Of(Bright);
		switch (Wears)
		{
		case Dress::Traditional: Name = P.Of(WomenSaree); break;
		case Dress::Office: Name = P.Of(WomenOffice); if (P.Chance(0.4f)) { Up = White; } break;
		case Dress::White: Name = P.Of(WomenWhite); Up = Low = Other = White; break;
		default: Name = bOld ? P.Of(OldWomen) : P.Chance(0.05f) ? TEXT("f_abaya") : P.Of(WomenEveryday); break;
		}
		if (Only) { Name = Only; }
		const bool bSaree = FCString::Strstr(Name, TEXT("saree")) != nullptr, bLong = FCString::Strstr(Name, TEXT("long")) != nullptr;
		if ((bSaree || bLong) && Wears != Dress::White)
		{
			Low = P.Of(Bright);
			Other = P.Of(Bright);
			OnSkirt = bSaree ? 3 : P.Chance(0.55f) ? 2 : 0;
			LowShare = 1;
			if (bSaree) { Up = P.Chance(0.6f) ? Other * 0.8f : Low * 0.7f; }
		}
		else if (Wears != Dress::White) { OnShirt = P.Chance(0.25f) ? 2 : 0; LowShare = P.Chance(0.4f) ? 0 : 0.85f; }
		if (FCString::Strcmp(Name, TEXT("f_abaya")) == 0) { UpShare = LowShare = 0; OnShirt = 0; }
	}
	L.Mesh = Load<USkeletalMesh>(TEXT("Bodies"), Name);

	// Clothes that were worn and washed for a year are neither new nor clean.
	const float Worn = P.R.FRandRange(0.72f, 1.0f);
	const float Grey = bOld ? P.R.FRandRange(0.55f, 1.0f) : !bChild && P.Chance(0.18f) ? P.R.FRandRange(0.1f, 0.4f) : 0;
	const bool bMan = Kind == PersonKind::Man || Kind == PersonKind::OldMan;
	// The strands of these two heads are cards with black undersides, which only suits black hair.
	const bool bCards = FCString::Strstr(Name, TEXT("m_tee")) || FCString::Strstr(Name, TEXT("m_worker_b"));
	L.Skin = With(Tone(P), bCards ? 0 : Grey);
	L.Upper = With(Up * Worn, UpShare);
	L.Lower = With(Low * P.R.FRandRange(0.8f, 1.05f), LowShare);
	L.Second = With(Other, float(OnShirt * 10 + OnSkirt));
	L.Face = FVector4f(bMan && P.Chance(bOld ? 0.45f : 0.50f) ? P.R.FRandRange(0.75f, 1.0f) : 0, bMan ? P.R.FRandRange(0.1f, 0.85f) : 0, Vest, 0);

	// Metres of somebody of the usual size, by whom the rules make taller and shorter ones. Children are given as a share of a grown one.
	const float Metres = (L.bWoman ? 1.56f : bChild ? 1.62f : 1.67f) * Size * (bOld ? 0.97f : 1.0f);
	if (L.Mesh)
	{
		const float High = float(L.Mesh->GetBounds().Origin.Z + L.Mesh->GetBounds().BoxExtent.Z) * 0.01f;
		L.Scale = FMath::Clamp(Metres / FMath::Max(High, 0.5f), 0.6f, 1.2f);
	}

	switch (Has)
	{
	case Carry::Bag:
		if (L.bWoman && P.Chance(0.6f)) { L.Things.Add({TEXT("handbag"), TEXT("L_Hand"), EOrbitPersonHang::Upright, FTransform(FVector(9, 0, 0)), Linear(P.Of(Trousers) * 1.6f)}); }
		else { static const FColour Bags[] = {{0.70f, 0.70f, 0.68f}, {0.55f, 0.10f, 0.12f}, {0.10f, 0.22f, 0.50f}, {0.12f, 0.34f, 0.12f}}; L.Things.Add({TEXT("shopping"), TEXT("L_Hand"), EOrbitPersonHang::Upright, FTransform(FVector(9, 0, 0)), Linear(P.Of(Bags))}); }
		break;
	case Carry::SchoolBag:
	{
		static const FColour Bags[] = {{0.02f, 0.03f, 0.10f}, {0.30f, 0.02f, 0.03f}, {0.015f, 0.015f, 0.018f}, {0.02f, 0.12f, 0.16f}, {0.40f, 0.05f, 0.18f}};
		L.Things.Add({TEXT("schoolbag"), TEXT("Spine2"), EOrbitPersonHang::Worn, FTransform::Identity, Linear(P.Of(Bags))});
		break;
	}
	case Carry::Basket: L.Things.Add({TEXT("basket"), TEXT("L_Forearm"), EOrbitPersonHang::Upright, FTransform(FVector(20, 0, 0)), FLinearColor(0.35f, 0.21f, 0.09f)}); break;
	default: break;
	}
	if (Wears == Dress::Worker && Vest > 0) { L.Things.Add({TEXT("hardhat"), TEXT("Head"), EOrbitPersonHang::Worn, FTransform::Identity, P.Chance(0.7f) ? FLinearColor(0.72f, 0.42f, 0.01f) : FLinearColor(0.7f, 0.7f, 0.7f)}); }
	else if (Kind == PersonKind::Man && Wears == Dress::Everyday && P.Chance(0.07f)) { L.Things.Add({TEXT("cap"), TEXT("Head"), EOrbitPersonHang::Worn, FTransform::Identity, Linear(P.Of(Shirts))}); }
	return L;
}

FOrbitPersonLook OrbitPersonLook::Make(PersonKind Kind, Dress Wears, Carry Has, uint32 Seed, float Size) { return Build(Kind, Wears, Has, Seed, Size); }

FOrbitPersonLook OrbitPersonLook::Rider(orbit::vehicle::Kind In, uint32 Seed, int32 Seat)
{
	using orbit::vehicle::Kind;
	// DRIVERS in pipeline/unreal/player_look.py makes a second body of each of these, for the moment when the player pulls them out.
	static const TCHAR* const Men[] = {TEXT("m_shirt_c"), TEXT("m_shirt_a"), TEXT("m_polo"), TEXT("m_tee_a")};
	static const TCHAR* const Women[] = {TEXT("f_tee"), TEXT("f_salwar")};
	const uint32 Own = Seed + uint32(Seat) * 101u;
	FRandomStream R(int32(Seed * 31u + uint32(Seat) * 977u));
	const float Dice = R.FRand();
	const bool bDrives = Seat == 0, bWoman = bDrives ? In == Kind::Scooter && Dice < 0.45f : Dice < 0.5f;
	const orbit::Dress Wears = R.FRand() < 0.25f && !bDrives ? orbit::Dress::Office : orbit::Dress::Everyday;
	const TCHAR* const Only = !bDrives ? nullptr : bWoman ? Women[Seed % UE_ARRAY_COUNT(Women)] : Men[Seed % UE_ARRAY_COUNT(Men)];
	FOrbitPersonLook L = Build(bWoman ? PersonKind::Woman : PersonKind::Man, Wears, Carry::Nothing, Own, R.FRandRange(0.95f, 1.03f), Only);
	L.Things.Reset();
	if (In == Kind::Pulsar || In == Kind::Scooter) { L.Things.Add(Helmet(Seed / 3 + uint32(Seat))); }
	return L;
}

void FOrbitPersonLook::Dress(USkeletalMeshComponent& Body) const
{
	const FVector4f Colours[] = {Skin, Upper, Lower, Second, Face};
	for (int32 N = 0; N < UE_ARRAY_COUNT(Colours); ++N) { Body.SetCustomPrimitiveDataVector4(N * 4, FVector4(Colours[N])); }
}

FOrbitPersonThing OrbitPersonLook::Helmet(uint32 Seed)
{
	static const FLinearColor Colours[] = {{0.012f, 0.012f, 0.014f}, {0.35f, 0.01f, 0.012f}, {0.55f, 0.55f, 0.55f}, {0.012f, 0.03f, 0.16f}, {0.05f, 0.05f, 0.055f}};
	return {TEXT("helmet"), TEXT("Head"), EOrbitPersonHang::Worn, FTransform::Identity, Colours[Seed % UE_ARRAY_COUNT(Colours)]};
}

FOrbitPersonThing OrbitPersonLook::Phone() { return {TEXT("phone"), TEXT("R_Hand"), EOrbitPersonHang::Turned, FTransform(FVector(9, 0, 0)), FLinearColor(0.012f, 0.012f, 0.014f), true}; }

FOrbitPersonThing OrbitPersonLook::Umbrella(uint32 Seed, bool bOpen)
{
	static const FLinearColor Colours[] = {{0.012f, 0.012f, 0.014f}, {0.012f, 0.012f, 0.014f}, {0.02f, 0.03f, 0.11f}, {0.20f, 0.012f, 0.02f}, {0.02f, 0.12f, 0.09f}, {0.34f, 0.10f, 0.22f}, {0.10f, 0.22f, 0.40f}};
	return {bOpen ? TEXT("umbrella") : TEXT("umbrella_shut"), TEXT("R_Hand"), EOrbitPersonHang::Upright, FTransform(FVector(9, 0, 0)), Colours[Seed % UE_ARRAY_COUNT(Colours)]};
}
