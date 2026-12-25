#include "OrbitGlb.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
constexpr uint32 Magic = 0x46546C67, JsonChunk = 0x4E4F534A, BinChunk = 0x004E4942;

struct FFile
{
	TSharedPtr<FJsonObject> Json;
	TConstArrayView64<uint8> Bin;

	TSharedPtr<FJsonObject> Item(const TCHAR* List, int32 Index) const
	{
		const TArray<TSharedPtr<FJsonValue>>* All;
		return Json->TryGetArrayField(List, All) && All->IsValidIndex(Index) ? (*All)[Index]->AsObject() : nullptr;
	}

	/** Numbers of one accessor as floats, whatever they are stored as. Whole numbers marked "normalized" become 0 to 1. */
	bool Floats(int32 Accessor, int32& Width, TArray<float>& Out) const
	{
		const TSharedPtr<FJsonObject> A = Item(TEXT("accessors"), Accessor);
		if (!A || A->HasField(TEXT("sparse"))) { return false; }
		const TSharedPtr<FJsonObject> V = Item(TEXT("bufferViews"), A->HasField(TEXT("bufferView")) ? A->GetIntegerField(TEXT("bufferView")) : -1);
		if (!V) { return false; }
		const FString Type = A->GetStringField(TEXT("type"));
		Width = Type == TEXT("SCALAR") ? 1 : Type == TEXT("VEC2") ? 2 : Type == TEXT("VEC3") ? 3 : Type == TEXT("VEC4") ? 4 : 0;
		const int32 Kind = A->GetIntegerField(TEXT("componentType")), Count = A->GetIntegerField(TEXT("count"));
		const int32 Bytes = Kind == 5126 || Kind == 5125 ? 4 : Kind == 5123 ? 2 : Kind == 5121 ? 1 : 0;
		if (Width == 0 || Bytes == 0 || Count < 0) { return false; }
		int32 Stride = Width * Bytes, At = 0, More = 0;
		V->TryGetNumberField(TEXT("byteStride"), Stride);
		V->TryGetNumberField(TEXT("byteOffset"), At);
		A->TryGetNumberField(TEXT("byteOffset"), More);
		if (Count > 0 && int64(At) + More + int64(Stride) * (Count - 1) + Width * Bytes > Bin.Num()) { return false; }
		bool bNormalized = false;
		A->TryGetBoolField(TEXT("normalized"), bNormalized);
		Out.SetNumUninitialized(Count * Width);
		for (int32 N = 0; N < Count; ++N)
		{
			const uint8* From = Bin.GetData() + At + More + int64(Stride) * N;
			for (int32 C = 0; C < Width; ++C, From += Bytes)
			{
				float& To = Out[N * Width + C];
				if (Kind == 5126) { FMemory::Memcpy(&To, From, 4); }
				else if (Kind == 5125) { uint32 I; FMemory::Memcpy(&I, From, 4); To = float(I); }
				else if (Kind == 5123) { uint16 I; FMemory::Memcpy(&I, From, 2); To = bNormalized ? I / 65535.0f : I; }
				else { To = bNormalized ? *From / 255.0f : *From; }
			}
		}
		return true;
	}
};

/** glTF: metres, y up. Unreal: centimetres, z up. Swapping two axes also changes the hand, so the triangles keep their order. */
FVector3f Turned(FVector V) { return FVector3f(float(V.X), float(V.Z), float(V.Y)); }

FMatrix PlaceOf(const FJsonObject& Node)
{
	const TArray<TSharedPtr<FJsonValue>>* L;
	const auto Get = [&](int32 I) { return (*L)[I]->AsNumber(); };
	if (Node.TryGetArrayField(TEXT("matrix"), L) && L->Num() == 16)
	{
		FMatrix M;
		for (int32 R = 0; R < 4; ++R) { for (int32 C = 0; C < 4; ++C) { M.M[R][C] = Get(R * 4 + C); } }
		return M;
	}
	FVector T = FVector::ZeroVector, S = FVector::OneVector;
	FQuat Q = FQuat::Identity;
	if (Node.TryGetArrayField(TEXT("translation"), L) && L->Num() == 3) { T = FVector(Get(0), Get(1), Get(2)); }
	if (Node.TryGetArrayField(TEXT("rotation"), L) && L->Num() == 4) { Q = FQuat(Get(0), Get(1), Get(2), Get(3)); }
	if (Node.TryGetArrayField(TEXT("scale"), L) && L->Num() == 3) { S = FVector(Get(0), Get(1), Get(2)); }
	return FScaleMatrix(S) * FQuatRotationMatrix(Q) * FTranslationMatrix(T);
}

bool AddMesh(const FFile& File, int32 MeshIndex, const FMatrix& Place, TArray<FOrbitGlbSection>& Out, FString& Why)
{
	const TSharedPtr<FJsonObject> Mesh = File.Item(TEXT("meshes"), MeshIndex);
	if (!Mesh) { Why = TEXT("a mesh is missing"); return false; }
	const FMatrix ForNormals = Place.InverseFast().GetTransposed();
	const bool bMirrored = Place.RotDeterminant() < 0;
	for (const TSharedPtr<FJsonValue>& Value : Mesh->GetArrayField(TEXT("primitives")))
	{
		const TSharedPtr<FJsonObject> P = Value->AsObject(), Has = P->GetObjectField(TEXT("attributes"));
		int32 Mode = 4, Material = -1, Source = -1;
		P->TryGetNumberField(TEXT("mode"), Mode);
		P->TryGetNumberField(TEXT("material"), Material);
		if (Mode != 4) { Why = TEXT("only triangles are supported"); return false; }
		const TSharedPtr<FJsonObject> M = File.Item(TEXT("materials"), Material);
		const FString Name = M ? M->GetStringField(TEXT("name")) : TEXT("none");

		int32 Wide = 0, UvWide = 0, ColourWide = 0;
		TArray<float> Points, Normals, Uv, Uv1, Colours, Index;
		if (!Has->TryGetNumberField(TEXT("POSITION"), Source) || !File.Floats(Source, Wide, Points) || Wide != 3) { Why = TEXT("no positions"); return false; }
		if (!Has->TryGetNumberField(TEXT("NORMAL"), Source) || !File.Floats(Source, Wide, Normals) || Normals.Num() != Points.Num()) { Why = TEXT("no normals"); return false; }
		const int32 Count = Points.Num() / 3;
		if (Has->TryGetNumberField(TEXT("TEXCOORD_0"), Source) && (!File.Floats(Source, UvWide, Uv) || Uv.Num() != Count * 2)) { Why = TEXT("bad UVs"); return false; }
		if (Has->TryGetNumberField(TEXT("TEXCOORD_1"), Source) && (!File.Floats(Source, UvWide, Uv1) || Uv1.Num() != Count * 2)) { Why = TEXT("bad second UVs"); return false; }
		if (Has->TryGetNumberField(TEXT("COLOR_0"), Source) && (!File.Floats(Source, ColourWide, Colours) || Colours.Num() != Count * ColourWide || ColourWide < 3)) { Why = TEXT("bad colours"); return false; }
		if (P->TryGetNumberField(TEXT("indices"), Source))
		{
			if (!File.Floats(Source, Wide, Index)) { Why = TEXT("bad indices"); return false; }
		}
		else
		{
			for (int32 N = 0; N < Count; ++N) { Index.Add(float(N)); }
		}
		if (Index.Num() % 3 != 0 || Count > (1 << 24)) { Why = TEXT("bad triangles"); return false; }   // a float holds whole numbers up to there

		FOrbitGlbSection* S = Out.FindByPredicate([&](const FOrbitGlbSection& Q) { return Q.Material == Name; });
		if (!S)
		{
			S = &Out.AddDefaulted_GetRef();
			S->Material = Name;
		}
		const int32 First = S->Points.Num();
		if (!Uv1.IsEmpty()) { S->Uv1.SetNumZeroed(First); }
		for (int32 N = 0; N < Count; ++N)
		{
			const FVector At = Place.TransformPosition(FVector(Points[N * 3], Points[N * 3 + 1], Points[N * 3 + 2]));
			const FVector Out3 = ForNormals.TransformVector(FVector(Normals[N * 3], Normals[N * 3 + 1], Normals[N * 3 + 2])).GetSafeNormal();
			S->Points.Add(Turned(At * 100));
			S->Normals.Add(Turned(Out3));
			S->Uv.Add(Uv.IsEmpty() ? FVector2f::ZeroVector : FVector2f(Uv[N * 2], Uv[N * 2 + 1]));
			if (!Uv1.IsEmpty() || !S->Uv1.IsEmpty()) { S->Uv1.Add(Uv1.IsEmpty() ? FVector2f::ZeroVector : FVector2f(Uv1[N * 2], Uv1[N * 2 + 1])); }
			const float* C = Colours.IsEmpty() ? nullptr : &Colours[N * ColourWide];
			S->Colours.Add(C ? FVector4f(C[0], C[1], C[2], ColourWide > 3 ? C[3] : 1) : FVector4f(0.5f, 0.5f, 0.5f, 1));
		}
		for (int32 N = 0; N < Index.Num(); N += 3)
		{
			const int32 A = int32(Index[N]), B = int32(Index[N + 1]), C = int32(Index[N + 2]);
			if (FMath::Max3(A, B, C) >= Count) { Why = TEXT("an index points past the end"); return false; }
			S->Index.Append(bMirrored ? TArray<int32>{First + A, First + C, First + B} : TArray<int32>{First + A, First + B, First + C});
		}
	}
	return true;
}

bool AddNode(const FFile& File, int32 NodeIndex, const FMatrix& Parent, int32 Depth, bool bBelow, TArray<FOrbitGlbSection>& Out, FString& Why)
{
	const TSharedPtr<FJsonObject> Node = File.Item(TEXT("nodes"), NodeIndex);
	if (!Node || Depth > 32) { Why = TEXT("a node is missing"); return false; }
	const FMatrix Place = PlaceOf(*Node) * Parent;
	int32 Mesh = -1;
	if (Node->TryGetNumberField(TEXT("mesh"), Mesh) && !AddMesh(File, Mesh, Place, Out, Why)) { return false; }
	const TArray<TSharedPtr<FJsonValue>>* Children;
	if (bBelow && Node->TryGetArrayField(TEXT("children"), Children))
	{
		for (const TSharedPtr<FJsonValue>& C : *Children)
		{
			if (!AddNode(File, int32(C->AsNumber()), Place, Depth + 1, true, Out, Why)) { return false; }
		}
	}
	return true;
}
}

bool OrbitGlb::Read(const FString& Path, const FString& NodeName, bool bBelow, TArray<FOrbitGlbSection>& Out, FString& Why)
{
	TArray64<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw, *Path)) { Why = TEXT("it cannot be read"); return false; }
	const auto Word = [&](int64 At) { uint32 W = 0; if (At + 4 <= Raw.Num()) { FMemory::Memcpy(&W, Raw.GetData() + At, 4); } return W; };
	if (Word(0) != Magic || Word(4) != 2) { Why = TEXT("it is not a glTF 2 binary"); return false; }
	FFile File;
	for (int64 At = 12; At + 8 <= Raw.Num();)
	{
		const int64 Size = Word(At), Kind = Word(At + 4);
		if (At + 8 + Size > Raw.Num()) { Why = TEXT("it ends too early"); return false; }
		if (Kind == JsonChunk)
		{
			const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Raw.GetData() + At + 8), int32(Size));
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString::ConstructFromPtrSize(Text.Get(), Text.Length())), File.Json);
		}
		else if (Kind == BinChunk) { File.Bin = TConstArrayView64<uint8>(Raw.GetData() + At + 8, Size); }
		At += 8 + Size;
	}
	if (!File.Json) { Why = TEXT("its description cannot be read"); return false; }

	const TArray<TSharedPtr<FJsonValue>>* Nodes;
	if (!File.Json->TryGetArrayField(TEXT("nodes"), Nodes)) { Why = TEXT("it has no nodes"); return false; }
	if (!NodeName.IsEmpty())
	{
		for (int32 N = 0; N < Nodes->Num(); ++N)
		{
			FString Name;
			if ((*Nodes)[N]->AsObject()->TryGetStringField(TEXT("name"), Name) && Name == NodeName)
			{
				return AddNode(File, N, PlaceOf(*(*Nodes)[N]->AsObject()).InverseFast(), 0, bBelow, Out, Why);
			}
		}
		Why = FString::Printf(TEXT("it has no node %s"), *NodeName);
		return false;
	}
	TSet<int32> Below;
	for (const TSharedPtr<FJsonValue>& N : *Nodes)
	{
		const TArray<TSharedPtr<FJsonValue>>* Children;
		if (N->AsObject()->TryGetArrayField(TEXT("children"), Children)) { for (const auto& C : *Children) { Below.Add(int32(C->AsNumber())); } }
	}
	for (int32 N = 0; N < Nodes->Num(); ++N)
	{
		if (!Below.Contains(N) && !AddNode(File, N, FMatrix::Identity, 0, true, Out, Why)) { return false; }
	}
	return true;
}
