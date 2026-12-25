#include "OrbitPersonClips.h"

#include "Animation/AnimSequenceBase.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "OrbitMap.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FVector2f FOrbitPersonClip::TravelAt(float Time) const
{
	if (Travel.IsEmpty()) { return FVector2f::ZeroVector; }
	const float F = FMath::Clamp(Time * 30, 0.0f, float(Travel.Num() - 1));
	const int32 N = FMath::Min(int32(F), Travel.Num() - 1);
	return FMath::Lerp(Travel[N], Travel[FMath::Min(N + 1, Travel.Num() - 1)], F - float(N));
}

const UOrbitPersonClips* UOrbitPersonClips::Get(const UObject* World)
{
	UGameInstance* Game = World && World->GetWorld() ? World->GetWorld()->GetGameInstance() : nullptr;
	if (!Game) { return nullptr; }
	static const TCHAR* const Name = TEXT("OrbitPersonClips");
	if (UOrbitPersonClips* Found = FindObject<UOrbitPersonClips>(Game, Name)) { return Found; }
	UOrbitPersonClips* Made = NewObject<UOrbitPersonClips>(Game, Name);
	Game->RegisterReferencedObject(Made);
	Made->Load();
	return Made;
}

void UOrbitPersonClips::Load()
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(OrbitMap::Folder(), TEXT("people.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogOrbit, Error, TEXT("people.json cannot be read, so nobody on the street can move. Make it with Scripts/python.sh people.py"));
		return;
	}
	for (const auto& Entry : Root->GetObjectField(TEXT("clips"))->Values)
	{
		const TSharedPtr<FJsonObject> O = Entry.Value->AsObject();
		FOrbitPersonClip C;
		C.Name = FName(FString(Entry.Key));
		C.Asset = LoadObject<UAnimSequenceBase>(nullptr, *FString::Printf(TEXT("/Game/People/Clips/%s.%s"), *C.Name.ToString(), *C.Name.ToString()));
		if (!C.Asset) { UE_LOG(LogOrbit, Warning, TEXT("There is no movement %s for the people"), *C.Name.ToString()); continue; }
		Assets.Add(C.Asset);
		C.Seconds = FMath::Max(C.Asset->GetPlayLength(), 0.01f);
		O->TryGetBoolField(TEXT("loop"), C.bLoop);
		O->TryGetNumberField(TEXT("speed"), C.Speed);
		O->TryGetNumberField(TEXT("way"), C.Way);
		const TArray<TSharedPtr<FJsonValue>>* Way;
		if (O->TryGetArrayField(TEXT("travel"), Way))
		{
			for (const TSharedPtr<FJsonValue>& V : *Way) { const TArray<TSharedPtr<FJsonValue>>& P = V->AsArray(); C.Travel.Emplace(float(P[0]->AsNumber()), float(P[1]->AsNumber())); }
		}
		Clips.Add(C.Name, MoveTemp(C));
	}
	// Only now, when the table no longer grows and its entries stay where they are.
	const auto List = [this](std::initializer_list<const TCHAR*> Names, TArray<const FOrbitPersonClip*>& Into)
	{
		for (const TCHAR* Name : Names) { if (const FOrbitPersonClip* C = Find(Name); C && C->Speed > 1) { Into.Add(C); } }
		Into.Sort([](const FOrbitPersonClip& A, const FOrbitPersonClip& B) { return A.Speed < B.Speed; });
	};
	List({TEXT("m_walk_stroll_01"), TEXT("m_walk_neutral_01"), TEXT("m_walk_neutral_02"), TEXT("m_run_slow_01"), TEXT("m_run_neutral"), TEXT("m_run_fast_01")}, Men);
	List({TEXT("f_walk_stroll_01"), TEXT("f_walk_neutral_01"), TEXT("f_walk_fast_01"), TEXT("f_run_neutral"), TEXT("f_run_fast_01")}, Women);
	UE_LOG(LogOrbit, Display, TEXT("%d movements for the people"), Clips.Num());
}
