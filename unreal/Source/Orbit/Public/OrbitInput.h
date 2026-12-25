#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OrbitInput.generated.h"

class UInputAction;
class UInputMappingContext;

/** Every key and button of the game, made in code so that they can be read and changed in one place. */
UCLASS(Transient)
class ORBIT_API UOrbitInput : public UObject
{
	GENERATED_BODY()

public:
	/** Made on first use, and shared by everyone. */
	static UOrbitInput* Get(const UObject* World);

	UPROPERTY() TObjectPtr<UInputMappingContext> Keys;
	UPROPERTY() TObjectPtr<UInputAction> Move;           // x right, y forward
	UPROPERTY() TObjectPtr<UInputAction> Look;           // the mouse
	UPROPERTY() TObjectPtr<UInputAction> Turn;           // the right stick, per second
	UPROPERTY() TObjectPtr<UInputAction> Zoom;
	UPROPERTY() TObjectPtr<UInputAction> Run;
	UPROPERTY() TObjectPtr<UInputAction> Stroll;
	UPROPERTY() TObjectPtr<UInputAction> Jump;
	UPROPERTY() TObjectPtr<UInputAction> Use;
	UPROPERTY() TObjectPtr<UInputAction> Attack;
	UPROPERTY() TObjectPtr<UInputAction> Kick;
	UPROPERTY() TObjectPtr<UInputAction> Guard;
	UPROPERTY() TObjectPtr<UInputAction> Horn;
	UPROPERTY() TObjectPtr<UInputAction> Lights;
	UPROPERTY() TObjectPtr<UInputAction> Flip;
	UPROPERTY() TObjectPtr<UInputAction> View;
	UPROPERTY() TObjectPtr<UInputAction> Map;
	UPROPERTY() TObjectPtr<UInputAction> Pause;
	UPROPERTY() TObjectPtr<UInputAction> Weather;
	UPROPERTY() TObjectPtr<UInputAction> Time;
	UPROPERTY() TObjectPtr<UInputAction> Photo;

private:
	void Build();
};
