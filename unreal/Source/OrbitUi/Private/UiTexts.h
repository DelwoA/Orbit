#pragma once

#include "Internationalization/Text.h"

/** One text of the interface. Every key has a line in Texts/*.csv with Sinhala and Tamil; pipeline/unreal/ui.py checks that. */
#define TXT(Key, English) NSLOCTEXT("Orbit", Key, English)

namespace OrbitTexts
{
	/** Gives the table to Unreal's text system. Once, when the module starts. */
	void Register();

	/** en, si or ta; empty for the language of the computer when the game has it, and English otherwise. */
	void SetLanguage(const FString& Code);
	/** The one that is shown now. */
	FString Language();

	/** What a kind of place is called: restaurant, temple, bus and so on. */
	FText Kind(FName Word);
}
