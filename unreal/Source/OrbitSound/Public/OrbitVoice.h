#pragma once

#include "Components/SynthComponent.h"
#include "CoreMinimal.h"
#include "OrbitCore/SoundVehicle.h"

#include "OrbitVoice.generated.h"

/** What the game thread and the thread that makes the sound tell each other. */
struct FOrbitVoiceShared
{
	FCriticalSection Lock;                       // held for a moment only
	orbit::sound::VoiceInput Input;
	TUniquePtr<orbit::sound::Voice> Next;        // another vehicle, once the last one has faded out
	float Gain = 0;
	std::atomic<bool> bSilent{true};
};

/** Plays one vehicle, sample by sample. A few of these are kept and go from one vehicle to the next. */
UCLASS(NotBlueprintable, Transient)
class ORBITSOUND_API UOrbitVoice : public USynthComponent
{
	GENERATED_BODY()

public:
	/** Starts the source, silent. Call it once. */
	void Open(int32 SamplesPerSecond);

	/** From now on it is this vehicle. */
	void Become(orbit::vehicle::Kind Kind, uint32 Look, const orbit::sound::VoiceInput& Input);
	void Tell(const orbit::sound::VoiceInput& Input, float Gain);
	void Hush();
	bool IsSilent() const { return Shared->bSilent; }

protected:
	virtual bool Init(int32& SampleRate) override;
	virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;

private:
	TSharedRef<FOrbitVoiceShared, ESPMode::ThreadSafe> Shared = MakeShared<FOrbitVoiceShared, ESPMode::ThreadSafe>();
	int32 Rate = 24000;
};
