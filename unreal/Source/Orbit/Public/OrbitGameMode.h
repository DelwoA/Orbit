#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "OrbitGameMode.generated.h"

/** Starts the world: the squares, the sky and the player. */
UCLASS()
class ORBIT_API AOrbitGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AOrbitGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
};
