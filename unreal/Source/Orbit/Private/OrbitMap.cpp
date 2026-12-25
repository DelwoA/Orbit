#include "OrbitMap.h"

#include "Dom/JsonObject.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "OrbitLog.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace OrbitMap
{
FString Folder()
{
	return FPaths::Combine(FPaths::ProjectContentDir(), TEXT("World"));
}

FString SquareFile(FIntPoint Square)
{
	return FString::Printf(TEXT("chunks/%d_%d.bin"), Square.X, Square.Y);
}

bool Read(const FString& Name, orbit::Arrays& Out)
{
	const FString Path = FPaths::Combine(Folder(), Name);
	TArray64<uint8> Raw;
	if (!FFileHelper::LoadFileToArray(Raw, *Path) || Raw.Num() < 5)
	{
		UE_LOG(LogOrbit, Error, TEXT("Cannot read %s"), *Path);
		return false;
	}
	uint32 Size = 0;
	FMemory::Memcpy(&Size, Raw.GetData(), sizeof(Size));
	if (Size > 512u << 20)
	{
		UE_LOG(LogOrbit, Error, TEXT("%s is damaged"), *Path);
		return false;
	}
	std::vector<uint8_t> Bytes(Size);
	if (!FCompression::UncompressMemory(NAME_Zlib, Bytes.data(), Size, Raw.GetData() + 4, Raw.Num() - 4) || !Out.read(std::move(Bytes)))
	{
		UE_LOG(LogOrbit, Error, TEXT("%s is damaged"), *Path);
		return false;
	}
	return true;
}
}

bool FOrbitWorldInfo::Load()
{
	const FString Path = FPaths::Combine(OrbitMap::Folder(), TEXT("world.json"));
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
	{
		UE_LOG(LogOrbit, Error, TEXT("Cannot read %s"), *Path);
		return false;
	}
	Bounds.Min = FIntPoint(Root->GetIntegerField(TEXT("x0")), Root->GetIntegerField(TEXT("z0")));
	Bounds.Max = FIntPoint(Root->GetIntegerField(TEXT("x1")), Root->GetIntegerField(TEXT("z1")));
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("landmarks")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FOrbitPlace& P = Landmarks.AddDefaulted_GetRef();
		P.Name = O->GetStringField(TEXT("name"));
		P.Kind = O->GetStringField(TEXT("group"));
		P.At = OrbitMap::ToUnreal({float(O->GetNumberField(TEXT("x"))), float(O->GetNumberField(TEXT("y"))), float(O->GetNumberField(TEXT("z")))});
		P.Yaw = FMath::RadiansToDegrees(O->GetNumberField(TEXT("heading")));
	}
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("places")))
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		FOrbitPlace& P = Places.AddDefaulted_GetRef();
		P.Name = O->GetStringField(TEXT("name"));
		P.Kind = O->GetStringField(TEXT("kind"));
		P.At = OrbitMap::ToUnreal({float(O->GetNumberField(TEXT("x"))), 0, float(O->GetNumberField(TEXT("z")))});
	}
	for (const TSharedPtr<FJsonValue>& V : Root->GetArrayField(TEXT("roads"))) { Roads.Add(V->AsString()); }
	const TArray<TSharedPtr<FJsonValue>>& Tower = Root->GetArrayField(TEXT("clock_tower"));
	if (Tower.Num() == 2) { ClockTower = OrbitMap::ToUnreal({float(Tower[0]->AsNumber()), 0, float(Tower[1]->AsNumber())}); }
	return true;
}
