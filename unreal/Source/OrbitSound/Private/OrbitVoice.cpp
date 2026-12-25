#include "OrbitVoice.h"

#include "Sound/SoundGenerator.h"

namespace
{
class FOrbitVoiceGenerator final : public ISoundGenerator
{
public:
	explicit FOrbitVoiceGenerator(TSharedRef<FOrbitVoiceShared, ESPMode::ThreadSafe> In) : Shared(In) {}

	virtual int32 OnGenerateAudio(float* Out, int32 Count) override
	{
		float Want = 0;
		orbit::sound::VoiceInput Input;
		TUniquePtr<orbit::sound::Voice> Old;             // is deleted after the lock is given back
		{
			FScopeLock Hold(&Shared->Lock);
			Input = Shared->Input;
			if (Shared->Next && Gain <= 0) { Old = MoveTemp(Voice); Voice = MoveTemp(Shared->Next); }
			Want = Shared->Next ? 0 : Shared->Gain;
		}
		if (!Voice || (Gain <= 0 && Want <= 0))
		{
			FMemory::Memzero(Out, Count * sizeof(float));
			Shared->bSilent = true;
			return Count;
		}
		Shared->bSilent = false;
		Voice->set(Input);
		Voice->render(std::span<float>(Out, size_t(Count)));
		// The loudness moves evenly over the block, so that no frame of the game can be heard as a step.
		const float Step = (Want - Gain) / Count;
		for (int32 I = 0; I < Count; ++I) { Gain += Step; Out[I] *= Gain; }
		Gain = Want;
		return Count;
	}
	virtual int32 GetDesiredNumSamplesToRenderPerCallback() const override { return 512; }

private:
	TSharedRef<FOrbitVoiceShared, ESPMode::ThreadSafe> Shared;
	TUniquePtr<orbit::sound::Voice> Voice;
	float Gain = 0;
};
}

void UOrbitVoice::Open(int32 SamplesPerSecond)
{
	Rate = SamplesPerSecond;
	Initialize(Rate);
	Start();
}

bool UOrbitVoice::Init(int32& SampleRate)
{
	SampleRate = Rate;
	NumChannels = 1;
	PreferredBufferLength = 512;
	return true;
}

ISoundGeneratorPtr UOrbitVoice::CreateSoundGenerator(const FSoundGeneratorInitParams&)
{
	return MakeShared<FOrbitVoiceGenerator, ESPMode::ThreadSafe>(Shared);
}

void UOrbitVoice::Become(orbit::vehicle::Kind Kind, uint32 Look, const orbit::sound::VoiceInput& Input)
{
	TUniquePtr<orbit::sound::Voice> Made = MakeUnique<orbit::sound::Voice>(Kind, Look, float(Rate));
	Made->set(Input);
	FScopeLock Hold(&Shared->Lock);
	Shared->Next = MoveTemp(Made);
	Shared->Input = Input;
	Shared->Gain = 0;
	Shared->bSilent = false;
}

void UOrbitVoice::Tell(const orbit::sound::VoiceInput& Input, float Gain)
{
	FScopeLock Hold(&Shared->Lock);
	Shared->Input = Input;
	Shared->Gain = Gain;
}

void UOrbitVoice::Hush()
{
	FScopeLock Hold(&Shared->Lock);
	Shared->Gain = 0;
}
