#include "OrbitClip.h"

#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "OrbitLog.h"

UAnimSequence* UOrbitClip::MakeClip(const FString& File, const FString& Asset, USkeleton* Skeleton, const TArray<FName>& Bones, int32 FramesPerSecond)
{
	constexpr int32 Wide = 7;
	TArray<uint8> Raw;
	const int32 Row = Bones.Num() * Wide * sizeof(float);
	if (!Skeleton || Row == 0 || FramesPerSecond <= 0 || !FFileHelper::LoadFileToArray(Raw, *File) || Raw.Num() < Row * 2 || Raw.Num() % Row != 0)
	{
		UE_LOG(LogOrbit, Error, TEXT("%s is no movement of %d bones"), *File, Bones.Num());
		return nullptr;
	}
	const int32 Frames = Raw.Num() / Row;
	const float* Data = reinterpret_cast<const float*>(Raw.GetData());

	const FString Name = FPackageName::GetShortName(Asset);
	UPackage* Package = CreatePackage(*Asset);
	Package->FullyLoad();
	UAnimSequence* Clip = FindObject<UAnimSequence>(Package, *Name);
	const bool bNew = Clip == nullptr;
	if (bNew) { Clip = NewObject<UAnimSequence>(Package, *Name, RF_Public | RF_Standalone); }
	Clip->SetSkeleton(Skeleton);
	IAnimationDataController& C = Clip->GetController();
	C.OpenBracket(NSLOCTEXT("Orbit", "Clip", "Movement"), false);
	C.InitializeModel();
	C.RemoveAllBoneTracks(false);
	C.SetFrameRate(FFrameRate(FramesPerSecond, 1), false);
	C.SetNumberOfFrames(FFrameNumber(Frames - 1), false);
	TArray<FVector3f> At, Size;
	TArray<FQuat4f> Turn;
	Size.Init(FVector3f::OneVector, Frames);
	for (int32 B = 0; B < Bones.Num(); ++B)
	{
		if (Skeleton->GetReferenceSkeleton().FindBoneIndex(Bones[B]) == INDEX_NONE) { continue; }
		At.Reset(Frames);
		Turn.Reset(Frames);
		for (int32 F = 0; F < Frames; ++F)
		{
			const float* V = Data + (F * Bones.Num() + B) * Wide;
			At.Emplace(V[0], V[1], V[2]);
			FQuat4f Q(V[3], V[4], V[5], V[6]);
			Q.Normalize();
			if (F > 0) { Q.EnforceShortestArcWith(Turn.Last()); }
			Turn.Add(Q);
		}
		C.AddBoneCurve(Bones[B], false);
		C.SetBoneTrackKeys(Bones[B], At, Turn, Size, false);
	}
	C.NotifyPopulated();
	C.CloseBracket(false);
	Clip->PostEditChange();
	Package->MarkPackageDirty();
	if (bNew) { FAssetRegistryModule::AssetCreated(Clip); }
	return Clip;
}
