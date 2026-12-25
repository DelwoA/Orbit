#include "OrbitMake.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Landscape.h"
#include "LandscapeInfo.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "OrbitGlb.h"
#include "OrbitLog.h"
#include "StaticMeshAttributes.h"

bool UOrbitMake::MakeLand(const FString& HeightFile, int32 Across, int32 Down, FVector2D CornerMetres, UMaterialInterface* Material)
{
	constexpr int32 Quads = 63, Sections = 2;                    // as in pipeline/unreal/land.py
	const int32 Wide = Across * Quads * Sections + 1, Deep = Down * Quads * Sections + 1;
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	TArray64<uint8> Raw;
	if (!World || !FFileHelper::LoadFileToArray(Raw, *HeightFile) || Raw.Num() != int64(Wide) * Deep * 2)
	{
		UE_LOG(LogOrbit, Error, TEXT("%s does not hold %d x %d heights"), *HeightFile, Wide, Deep);
		return false;
	}
	for (TActorIterator<ALandscapeProxy> It(World); It; ++It) { It->Destroy(); }

	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Wide * Deep);
	FMemory::Memcpy(Heights.GetData(), Raw.GetData(), Raw.Num());
	Raw.Empty();

	// Metal draws with a scale that has 15 bits for its number (FCompressedTransform): steps of 1/128 here. The exact scale is rounded down, each square is
	// drawn 3.4 mm too small, and the sky shines through between them. This one is rounded up, so they overlap by 5 mm. The land grows from its
	// middle, by 3 cm at the edge of the map.
	const double Exact = 25600.0 / (Quads * Sections), Step = (FMath::FloorToDouble(Exact * 128) + 0.52) / 128;
	const double Grown = (Step - Exact) * Quads * Sections * 0.5;
	ALandscape* Land = World->SpawnActor<ALandscape>(FVector(CornerMetres.X * 100 - Grown * Across, CornerMetres.Y * 100 - Grown * Down, 0), FRotator::ZeroRotator);
	// A height step is 1/128 of the scale in centimetres. land.py uses 512 steps for a metre.
	Land->SetActorRelativeScale3D(FVector(Step, Step, 100.0 * 128 / 512));
	Land->LandscapeMaterial = Material;
	Land->bUseDynamicMaterialInstance = true;                    // each square gets its own maps while the game runs
	Land->StaticLightingLOD = 3;
	Land->LODBlendRange = 1;
	const TMap<FGuid, TArray<uint16>> HeightLayers{{FGuid(), MoveTemp(Heights)}};
	const TMap<FGuid, TArray<FLandscapeImportLayerInfo>> PaintLayers{{FGuid(), {}}};
	Land->Import(FGuid::NewGuid(), 0, 0, Wide - 1, Deep - 1, Sections, Quads, HeightLayers, nullptr, PaintLayers, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
	Land->SetActorLabel(TEXT("Land"));
	ULandscapeInfo* Info = Land->GetLandscapeInfo();
	if (!Info) { return false; }
	Info->UpdateLayerInfoMap(Land);
	Land->RegisterAllComponents();
	Land->ForceUpdateLayersContent();
	Land->MarkPackageDirty();
	UE_LOG(LogOrbit, Display, TEXT("Land: %d squares"), Land->LandscapeComponents.Num());
	return Land->LandscapeComponents.Num() == Across * Down;
}

UStaticMesh* UOrbitMake::MakeMesh(const FString& File, const FString& Asset, const TMap<FString, UMaterialInterface*>& Materials, const FString& Node, bool bNanite, bool bAlone)
{
	TArray<FOrbitGlbSection> Sections;
	FString Why;
	if (!OrbitGlb::Read(File, Node, !bAlone, Sections, Why) || Sections.IsEmpty())
	{
		UE_LOG(LogOrbit, Error, TEXT("%s %s: %s"), *File, *Node, Why.IsEmpty() ? TEXT("it is empty") : *Why);
		return nullptr;
	}
	Sections.RemoveAll([&](const FOrbitGlbSection& S)
	{
		UMaterialInterface* const* M = Materials.Find(S.Material);
		if (M && *M) { return false; }
		UE_LOG(LogOrbit, Log, TEXT("%s: %s is left out"), *Asset, *S.Material);
		return true;
	});
	if (Sections.IsEmpty())
	{
		UE_LOG(LogOrbit, Error, TEXT("%s: none of its materials is known"), *File);
		return nullptr;
	}
	const FString Name = FPackageName::GetShortName(Asset);
	UPackage* Package = CreatePackage(*Asset);
	Package->FullyLoad();
	UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name);
	const bool bNew = Mesh == nullptr;
	if (bNew) { Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone); }
	Mesh->PreEditChange(nullptr);
	Mesh->GetStaticMaterials().Reset();
	Mesh->SetNumSourceModels(1);
	FMeshBuildSettings& Settings = Mesh->GetSourceModel(0).BuildSettings;
	Settings.bRecomputeNormals = false;
	Settings.bRecomputeTangents = true;                          // the materials do not use them, but the mesh has to have some
	Settings.bUseFullPrecisionUVs = true;                        // UVs are in metres
	Settings.bGenerateLightmapUVs = false;
	Settings.bRemoveDegenerates = true;

	FMeshDescription* Description = Mesh->CreateMeshDescription(0);
	FStaticMeshAttributes Attributes(*Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
	const bool bTwoSets = Sections.ContainsByPredicate([](const FOrbitGlbSection& S) { return !S.Uv1.IsEmpty(); });
	if (bTwoSets) { Uvs.SetNumChannels(2); }
	for (const FOrbitGlbSection& S : Sections)
	{
		const FName Slot(*S.Material);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Materials.FindChecked(S.Material), Slot, Slot));
		const FPolygonGroupID Group = Description->CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
		TArray<FVertexID> Vertices;
		Vertices.Reserve(S.Points.Num());
		for (const FVector3f& P : S.Points)
		{
			Vertices.Add(Description->CreateVertex());
			Positions[Vertices.Last()] = P;
		}
		for (int32 I = 0; I < S.Index.Num(); I += 3)
		{
			FVertexInstanceID Corners[3];
			for (int32 K = 0; K < 3; ++K)
			{
				const int32 V = S.Index[I + K];
				Corners[K] = Description->CreateVertexInstance(Vertices[V]);
				Normals[Corners[K]] = S.Normals[V];
				Uvs.Set(Corners[K], 0, S.Uv[V]);
				if (bTwoSets) { Uvs.Set(Corners[K], 1, S.Uv1.IsEmpty() ? FVector2f::ZeroVector : S.Uv1[V]); }
				// The builder turns colours into sRGB bytes. The material wants the number of the file, so undo that here.
				const FVector4f& C = S.Colours[V];
				const auto Byte = [](float F) { return uint8(FMath::RoundToInt(FMath::Clamp(F, 0.0f, 1.0f) * 255)); };
				Colours[Corners[K]] = FVector4f(FLinearColor(FColor(Byte(C.X), Byte(C.Y), Byte(C.Z), Byte(C.W))));
			}
			Description->CreateTriangle(Group, Corners);
		}
	}
	Mesh->CommitMeshDescription(0);
	FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
	Nanite.bEnabled = bNanite;
	if (bTwoSets) { Nanite.ShapePreservation = ENaniteShapePreservation::PreserveArea; }             // plants: far leaves grow a little, or the crown would thin out
	if (bAlone) { Nanite.NormalPrecision = 12; }                 // vehicles: with the usual 8 bits the sun on a smooth roof breaks up into cracks
	Mesh->SetNaniteSettings(Nanite);
	Mesh->SetImportVersion(EImportStaticMeshVersion::LastVersion);
	Mesh->CreateBodySetup();
	Mesh->PostEditChange();
	Package->MarkPackageDirty();
	if (bNew) { FAssetRegistryModule::AssetCreated(Mesh); }
	return Mesh;
}
