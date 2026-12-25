#include "OrbitMeshes.h"

#include "Engine/StaticMesh.h"
#include "StaticMeshAttributes.h"

UStaticMesh* OrbitMeshes::Make(UObject* Owner, const FOrbitSheet& Sheet, UMaterialInterface* Material)
{
	const FName Slot = TEXT("sheet");
	FMeshDescription Description;
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector2f> Uvs = Attributes.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
	Uvs.SetNumChannels(1 + Sheet.MoreUv.Num());
	Description.ReserveNewVertices(Sheet.Points.Num());
	Description.ReserveNewVertexInstances(Sheet.Index.Num());
	Description.ReserveNewTriangles(Sheet.Index.Num() / 3);
	const FPolygonGroupID Group = Description.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	TArray<FVertexID> Vertices;
	Vertices.Reserve(Sheet.Points.Num());
	for (const FVector3f& P : Sheet.Points)
	{
		Vertices.Add(Description.CreateVertex());
		Positions[Vertices.Last()] = P;
	}
	for (int32 I = 0; I < Sheet.Index.Num(); I += 3)
	{
		FVertexInstanceID Corners[3];
		for (int32 K = 0; K < 3; ++K)
		{
			const int32 V = Sheet.Index[I + K];
			Corners[K] = Description.CreateVertexInstance(Vertices[V]);
			Normals[Corners[K]] = FVector3f::UpVector;
			if (!Sheet.Uv.IsEmpty()) { Uvs.Set(Corners[K], 0, Sheet.Uv[V]); }
			for (int32 More = 0; More < Sheet.MoreUv.Num(); ++More) { Uvs.Set(Corners[K], 1 + More, Sheet.MoreUv[More][V]); }
			if (!Sheet.Colour.IsEmpty()) { Colours[Corners[K]] = Sheet.Colour[V]; }
		}
		Description.CreateTriangle(Group, Corners);
	}
	UStaticMesh* Mesh = NewObject<UStaticMesh>(Owner, NAME_None, RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, Slot, Slot));
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bFastBuild = true;
	Params.bBuildSimpleCollision = false;
	Params.bCommitMeshDescription = false;
	Params.bMarkPackageDirty = false;
	Mesh->BuildFromMeshDescriptions({&Description}, Params);
	return Mesh;
}
