#include "UiAtlas.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UiTexts.h"

using orbit::Vec2;

const orbit::ui::Box FUiAtlas::Whole{{-orbit::area::HalfWide, -orbit::area::HalfLong}, {orbit::area::HalfWide, orbit::area::HalfLong}};

static const FString& InLanguage(const FString& Name, const FString& Sinhala, const FString& Tamil)
{
	const FString Now = OrbitTexts::Language();
	return Now == TEXT("si") && !Sinhala.IsEmpty() ? Sinhala : Now == TEXT("ta") && !Tamil.IsEmpty() ? Tamil : Name;
}
const FString& FUiPlace::Shown() const { return InLanguage(Name, Sinhala, Tamil); }
const FString& FUiStreet::Shown() const { return InLanguage(Name, Sinhala, Tamil); }

FName FUiAtlas::GroupName(EUiGroup Group)
{
	static const FName Names[] = {NAME_None, TEXT("food"), TEXT("shop"), TEXT("bank"), TEXT("faith"), TEXT("school"), TEXT("fuel"), TEXT("bus"), TEXT("health"), TEXT("town")};
	return Names[int32(Group)];
}

bool FUiAtlas::Load(bool bOwnNet)
{
	if (bOwnNet)
	{
		orbit::Arrays Graph;
		OwnNet = MakeUnique<orbit::RoadNet>();
		if (!OrbitMap::Read(TEXT("graph.bin"), Graph) || !OwnNet->read(Graph)) { return false; }
	}
	if (!Info.Load() || !LoadPlaces()) { return false; }
	if (OrbitMap::Read(TEXT("ui/map.bin"), Shapes))
	{
		// They are followed without a look while drawing. A table that does not fit the map is left out: a map without lakes is better than none.
		const FIntPoint Size = Info.Bounds.Max - Info.Bounds.Min;
		const size_t Squares = size_t(Size.X) * size_t(Size.Y);
		const auto Wrong = [](const char* Name) { UE_LOG(LogOrbit, Warning, TEXT("The %hs of ui/map.bin do not fit this map"), Name); };
		Houses = Shapes.floats("house");
		HouseSquares = Shapes.ints("house_s");
		if (!orbit::ui::followed(HouseSquares, Squares, 6, Houses.size())) { Wrong("houses"); Houses = {}; HouseSquares = {}; }
		const auto Take = [this, Squares, &Wrong](const char* Name)
		{
			const std::string N(Name);
			const FShape S{Shapes.floats(N + "_p"), Shapes.ints(N + "_l"), Shapes.ints(N + "_s")};
			if (!S.Lines.empty() && orbit::ui::followed(S.Squares, Squares, 1, S.Lines.size() - 1) && orbit::ui::followed(S.Lines, S.Lines.size() - 1, 2, S.Points.size())) { return S; }
			Wrong(Name);
			return FShape();
		};
		Lake = Take("lake");
		Shore = Take("shore");
		Stream = Take("stream");
		Contour = Take("contour");
		Path = Take("path");
	}
	return true;
}

void FUiAtlas::Finish(const orbit::RoadNet* OfTraffic)
{
	Net = OwnNet ? OwnNet.Get() : OfTraffic;
	MakeLines();
	MakeChains();
}

bool FUiAtlas::LoadPlaces()
{
	const FString File = FPaths::Combine(OrbitMap::Folder(), TEXT("ui/places.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogOrbit, Error, TEXT("Cannot read %s"), *File);
		return false;
	}
	const auto Words = [](const TSharedPtr<FJsonObject>& O, const TCHAR* Key) { FString S; O->TryGetStringField(Key, S); return S; };
	const auto Small = [](const FString& A, const FString& B, const FString& C)
	{
		// A name in another script counts as a word of its own.
		FString S = A;
		for (const FString& O : {B, C}) { if (!O.IsEmpty()) { S += TEXT(" ") + O; } }
		return S.ToLower();
	};

	TMap<FString, TSharedPtr<FJsonObject>> Towns;
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("towns"))) { Towns.Add(V->AsObject()->GetStringField(TEXT("name")), V->AsObject()); }
	for (int32 i = 0; i < Info.Landmarks.Num(); ++i)
	{
		const FOrbitPlace& L = Info.Landmarks[i];
		FUiPlace& P = Places.AddDefaulted_GetRef();
		P.Name = L.Name;
		if (const TSharedPtr<FJsonObject>* O = Towns.Find(L.Name)) { P.Sinhala = Words(*O, TEXT("si")); P.Tamil = Words(*O, TEXT("ta")); }
		P.Group = EUiGroup::Town;
		P.Kind = *L.Kind;
		P.bWater = L.Kind == TEXT("water");
		P.At = ToMap(L.At);
		P.Landmark = i;
		P.Small = Small(P.Name, P.Sinhala, P.Tamil);
	}

	struct FOrdered { FUiPlace Place; float Weight; };
	TArray<FOrdered> All;
	// What one looks for on a map comes first and gets the room.
	static const float First[] = {9, 5, 4, 3.4f, 1, 2, 1.6f, 0.6f, 1.8f, 0};
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("places")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FUiPlace P;
		P.Name = Words(O, TEXT("name"));
		P.Sinhala = Words(O, TEXT("si"));
		P.Tamil = Words(O, TEXT("ta"));
		P.Kind = *Words(O, TEXT("kind"));
		const FName Group(*Words(O, TEXT("group")));
		for (int32 g = 1; g < int32(EUiGroup::Town); ++g) { if (Group == GroupName(EUiGroup(g))) { P.Group = EUiGroup(g); } }
		P.At = {float(O->GetNumberField(TEXT("x"))), float(O->GetNumberField(TEXT("z")))};
		P.Small = Small(P.Name, P.Sinhala, P.Tamil);
		double Sure = 1;
		O->TryGetNumberField(TEXT("sure"), Sure);
		P.Sure = float(Sure);
		P.bByHand = Words(O, TEXT("source")) == TEXT("osm");
		All.Add({MoveTemp(P), First[int32(P.Group)] - float(Sure)});
	}
	All.StableSort([](const FOrdered& A, const FOrdered& B) { return A.Weight < B.Weight; });
	for (FOrdered& O : All) { Places.Add(MoveTemp(O.Place)); }

	const TSharedPtr<FJsonObject> Other = Root->GetObjectField(TEXT("streets"));
	for (const FString& Name : Info.Roads)
	{
		FUiStreet& S = Streets.AddDefaulted_GetRef();
		S.Name = Name;
		const TSharedPtr<FJsonObject>* O = nullptr;
		if (!Name.IsEmpty() && Other->TryGetObjectField(Name, O)) { S.Sinhala = Words(*O, TEXT("si")); S.Tamil = Words(*O, TEXT("ta")); }
		S.Small = Small(S.Name, S.Sinhala, S.Tamil);
	}
	return true;
}

/** Leaves out points that lie less than `Reach` metres beside the line without them (Douglas and Peucker). */
static void Thin(std::span<const orbit::Vec3> Line, float Reach, TArray<Vec2>& Out)
{
	TArray<int32, TInlineAllocator<64>> Stack{0, int32(Line.size()) - 1};
	Out.Add(Line[0].flat());
	int32 From = 0;
	while (Stack.Num() > 1)
	{
		const int32 To = Stack.Last();
		const Vec2 A = Line[From].flat(), D = Line[To].flat() - A;
		const float Long = orbit::dot(D, D);
		float Worst = Reach * Reach;
		int32 At = -1;
		for (int32 i = From + 1; i < To; ++i)
		{
			const Vec2 P = Line[i].flat() - A;
			const float T = Long > 0 ? orbit::clamp01(orbit::dot(P, D) / Long) : 0;
			const Vec2 Off = P - D * T;
			if (orbit::dot(Off, Off) > Worst) { Worst = orbit::dot(Off, Off); At = i; }
		}
		if (At >= 0) { Stack.Add(At); continue; }
		Out.Add(Line[To].flat());
		From = To;
		Stack.Pop();
	}
}

void FUiAtlas::MakeLines()
{
	const auto Edges = Net->edges();
	Near.SetNum(Edges.size());
	Far.SetNum(Edges.size());
	Boxes.SetNum(Edges.size());
	for (int32 e = 0; e < int32(Edges.size()); ++e)
	{
		const auto Line = Net->line(e);
		ByRank.Add(e);
		if (Line.size() < 2) { continue; }
		for (const orbit::Vec3& P : Line) { Boxes[e].add(P.flat()); }
		Near[e].First = Points.Num();
		Thin(Line, 0.3f, Points);
		Near[e].Count = Points.Num() - Near[e].First;
		Far[e].First = Points.Num();
		Thin(Line, 2.5f, Points);
		Far[e].Count = Points.Num() - Far[e].First;
	}
	ByRank.StableSort([&](int32 A, int32 B) { return Edges[A].rank < Edges[B].rank; });
}

void FUiAtlas::MakeChains()
{
	// A street is many short edges between junctions. For its name they are joined to long lines.
	const auto Edges = Net->edges();
	TMultiMap<TPair<int32, int32>, int32> AtNode;                  // (name, node) to edges
	for (int32 e = 0; e < int32(Edges.size()); ++e)
	{
		if (Edges[e].name <= 0 || Edges[e].name >= Streets.Num() || Near[e].Count < 2) { continue; }
		AtNode.Add({Edges[e].name, Edges[e].a}, e);
		AtNode.Add({Edges[e].name, Edges[e].b}, e);
	}
	TBitArray<> Used(false, int32(Edges.size()));
	TArray<float> Longest;
	Longest.SetNumZeroed(Streets.Num());
	for (int32 e = 0; e < int32(Edges.size()); ++e)
	{
		if (Used[e] || Edges[e].name <= 0 || Edges[e].name >= Streets.Num() || Near[e].Count < 2) { continue; }
		FChain C;
		C.Street = Edges[e].name;
		C.Rank = Edges[e].rank;
		Used[e] = true;
		C.Points.Append(Points.GetData() + Near[e].First, Near[e].Count);
		for (const bool bBack : {false, true})
		{
			if (bBack) { Algo::Reverse(C.Points); }
			int32 Node = bBack ? Edges[e].a : Edges[e].b;
			while (true)
			{
				const Vec2 End = C.Points.Last(), Way = orbit::normal(End - C.Points.Last(1));
				int32 Next = -1;
				float Best = 0.3f;                             // not round a sharp corner
				TArray<int32, TInlineAllocator<8>> There;
				AtNode.MultiFind({C.Street, Node}, There);
				for (const int32 n : There)
				{
					if (Used[n]) { continue; }
					const FLine& L = Near[n];
					const bool bAway = Edges[n].a == Node;
					const Vec2 Go = bAway ? Points[L.First + 1] - Points[L.First] : Points[L.First + L.Count - 2] - Points[L.First + L.Count - 1];
					if (const float Fit = orbit::dot(orbit::normal(Go), Way); Fit > Best) { Best = Fit; Next = n; }
				}
				if (Next < 0) { break; }
				Used[Next] = true;
				const FLine& L = Near[Next];
				const bool bAway = Edges[Next].a == Node;
				for (int32 i = 1; i < L.Count; ++i) { C.Points.Add(Points[bAway ? L.First + i : L.First + L.Count - 1 - i]); }
				Node = bAway ? Edges[Next].b : Edges[Next].a;
			}
		}
		float Along = 0;
		for (int32 i = 0; i < C.Points.Num(); ++i)
		{
			if (i > 0) { Along += orbit::length(C.Points[i] - C.Points[i - 1]); }
			C.Along.Add(Along);
			C.Box.add(C.Points[i]);
		}
		FUiStreet& S = Streets[C.Street];
		if (Along > Longest[C.Street])
		{
			Longest[C.Street] = Along;
			S.At = C.Points[Algo::LowerBound(C.Along, Along / 2)];
			S.Rank = C.Rank;
		}
		Chains.Add(MoveTemp(C));
	}
	Chains.StableSort([](const FChain& A, const FChain& B) { return A.Rank > B.Rank; });
}

void FUiAtlas::PlacesNear(Vec2 At, float Reach, TArray<int32>& Out) const
{
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		const Vec2 D = Places[i].At - At;
		if (FMath::Abs(D.x) < Reach && FMath::Abs(D.y) < Reach && orbit::length(D) < Reach) { Out.Add(i); }
	}
}

int32 FUiAtlas::StreetAt(Vec2 P) const
{
	const orbit::RoadNet::Near N = Net->nearest(P, 25);
	return N.edge >= 0 && Net->edges()[N.edge].name > 0 && Net->edges()[N.edge].name < Streets.Num() ? Net->edges()[N.edge].name : -1;
}

const FUiPlace* FUiAtlas::AreaAt(Vec2 P) const
{
	const FUiPlace* Best = nullptr;
	float Nearest = 1e30f;
	for (const FUiPlace& T : Places)
	{
		if (T.Group != EUiGroup::Town) { break; }
		const float D = orbit::length(T.At - P);
		if (!T.bWater && T.Kind != TEXT("road") && D < Nearest) { Nearest = D; Best = &T; }
	}
	return Best;
}

TArray<int32> FUiAtlas::Search(const FString& Typed, EUiGroup Only, Vec2 From, int32 Most) const
{
	struct FHit { int32 At; float Weight; };
	TArray<FHit> Hits;
	const FString Words = Typed.TrimStartAndEnd().ToLower();
	const auto View = [](const FString& S) { return std::u16string_view(reinterpret_cast<const char16_t*>(*S), size_t(S.Len())); };
	static_assert(sizeof(TCHAR) == sizeof(char16_t));
	const auto Try = [&](int32 At, const FString& Small, Vec2 P, float Less)
	{
		const int Fit = orbit::ui::fits(View(Small), View(Words));
		if (Fit < 0) { return; }
		// A better fit is worth two kilometres, so that the near one of two equal names comes first.
		Hits.Add({At, float(Fit) * 2000 + orbit::length(P - From) + Less});
	};
	for (int32 i = 0; i < Places.Num(); ++i)
	{
		if (Only == EUiGroup::None ? !Words.IsEmpty() : Places[i].Group == Only) { Try(i, Places[i].Small, Places[i].At, Places[i].Group == EUiGroup::Town ? -3000 : 0); }
	}
	if (Only == EUiGroup::None && !Words.IsEmpty())
	{
		for (int32 i = 1; i < Streets.Num(); ++i) { Try(Places.Num() + i, Streets[i].Small, Streets[i].At, -500); }
	}
	Hits.Sort([](const FHit& A, const FHit& B) { return A.Weight < B.Weight; });
	TArray<int32> Out;
	for (int32 i = 0; i < FMath::Min(Hits.Num(), Most); ++i) { Out.Add(Hits[i].At); }
	return Out;
}

int32 FUiAtlas::PlaceUnder(FVector2f At) const
{
	for (int32 i = Drawn.Num() - 1; i >= 0; --i)
	{
		if ((Drawn[i].At - At).Size() < Drawn[i].Radius + 4) { return Drawn[i].Place; }
	}
	return -1;
}
