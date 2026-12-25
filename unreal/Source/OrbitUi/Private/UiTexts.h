#pragma once

#include "Internationalization/Text.h"

/** One text of the interface. Every key has a line in Texts with Sinhala and Tamil; pipeline/unreal/ui.py checks that. */
#define TXT(Key, English) NSLOCTEXT("Orbit", Key, English)

namespace OrbitTexts
{
	/** Gives the table to Unreal's text system. Once, when the module starts. */
	void Register();

	/** en, si or ta; empty for the language of the computer when the game has it, and English otherwise. */
	void SetLanguage(const FString& Code);
	/** The one that is shown now. */
	FString Language();

	/** A text whose key is only known while the game runs, such as "kind_temple" or "vehicle_bus". */
	FText Of(const FString& Key, const FString& English = FString());

	/** 4:12 pm */
	FText Clock(float Hour);
	/** 340 m, 1.2 km */
	FText Distance(float Metres);
}
