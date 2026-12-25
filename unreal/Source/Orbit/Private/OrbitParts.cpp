#include "OrbitParts.h"

#include "OrbitCore/Inside.h"
#include "OrbitCore/Kit.h"
#include "OrbitCore/Street.h"
#include "OrbitCore/Trees.h"
#include "OrbitSquare.h"

void OrbitParts::Add(TMap<FOrbitPartKey, FOrbitBatch>& To, const orbit::Part& P)
{
	FOrbitBatch& B = To.FindOrAdd({P.set, P.range, P.id});
	B.Places.Add(Place(P));
	B.Data.Append({P.colour.r, P.colour.g, P.colour.b, P.wear, P.seed, P.extra});
}

void OrbitParts::Add(FOrbitSquareData& To, const orbit::Placed& From)
{
	for (const orbit::Part& P : From.parts) { Add(To.Batches, P); }
	To.Solids.insert(To.Solids.end(), From.solids.begin(), From.solids.end());
}

TConstArrayView<const char*> OrbitParts::Names(orbit::PartSet Set)
{
	switch (Set)
	{
	case orbit::PartSet::Kit: return MakeConstArrayView(orbit::KitNames, orbit::KitCount);
	case orbit::PartSet::Street: return MakeConstArrayView(orbit::StreetNames.data(), int32(orbit::StreetNames.size()));
	case orbit::PartSet::Trees: return MakeConstArrayView(orbit::TreeNames.data(), int32(orbit::TreeNames.size()));
	case orbit::PartSet::Inside: return MakeConstArrayView(orbit::InsideNames, orbit::InsideCount);
	default: return {};
	}
}

const TCHAR* OrbitParts::Folder(orbit::PartSet Set)
{
	switch (Set)
	{
	case orbit::PartSet::Kit: return TEXT("Kit");
	case orbit::PartSet::Street: return TEXT("Street");
	case orbit::PartSet::Signs: return TEXT("Signs");
	case orbit::PartSet::Inside: return TEXT("Inside");
	default: return TEXT("Trees");
	}
}
