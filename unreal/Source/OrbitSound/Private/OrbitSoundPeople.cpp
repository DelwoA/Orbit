// People and animals on the street, as the rules of the crowd move them.
#include "OrbitMap.h"
#include "OrbitPeople.h"
#include "OrbitSound.h"

using namespace orbit::sound;

namespace
{
constexpr float StepsWithin = 10, CriesWithin = 90;          // metres

bool IsWoman(orbit::PersonKind K) { return K == orbit::PersonKind::Woman || K == orbit::PersonKind::OldWoman || K == orbit::PersonKind::Girl; }

bool IsChild(orbit::PersonKind K) { return K == orbit::PersonKind::Boy || K == orbit::PersonKind::Girl; }
}

void UOrbitSound::People()
{
	const AOrbitPeople* All = AOrbitPeople::Get(GetWorld());
	const orbit::Crowd* Rules = All ? All->Rules() : nullptr;
	if (!Rules) { return; }
	const orbit::Vec3 Here = OrbitMap::FromUnreal(Ear);
	TMap<uint32, float> Phases;
	for (const orbit::CrowdPerson& P : Rules->people())
	{
		const float D = orbit::length(P.at - Here);
		if (D > CriesWithin) { continue; }
		const FVector At = OrbitMap::ToUnreal(P.at);
		if (P.shouts)
		{
			if (P.kind == orbit::PersonKind::Dog) { Play(TEXT("Bark"), At + FVector(0, 0, 50), 0.6f, Group::Surroundings, 6, 0.9f + 0.03f * (P.look % 8)); }
			else if (!orbit::isAnimal(P.kind))
			{
				const bool bHurt = P.act == orbit::Act::Lie || P.act == orbit::Act::Reel;
				Cry(At + FVector(0, 0, 150), IsWoman(P.kind), bHurt, 0.4f, IsChild(P.kind) ? 1.3f : 1);
			}
		}
		// Steps only of those who pass close by. The left foot comes down at 0 and the right one half way.
		if (D > StepsWithin || orbit::isAnimal(P.kind) || (P.act != orbit::Act::Walk && P.act != orbit::Act::Run)) { continue; }
		Phases.Add(P.id, P.phase);
		if (const float* Was = PhaseWas.Find(P.id); Was && FMath::FloorToInt32(*Was * 2) != FMath::FloorToInt32(P.phase * 2)) { Step(At, P.act == orbit::Act::Run ? 0.45f : 0.12f); }
	}
	PhaseWas = MoveTemp(Phases);
}
