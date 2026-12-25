#pragma once

#include "CoreMinimal.h"

class APlayerController;
class UGameUserSettings;
class UWorld;

/** What the player can set, apart from the graphics groups, the window and the frame limit: Unreal keeps those in GameUserSettings.ini. */
struct FUiOptions
{
	float Master = 0.8f, Effects = 1, Vehicles = 1, Surroundings = 1, Music = 0.7f, Voices = 1;
	float MouseSpeed = 1, StickSpeed = 1;
	bool bInvert = false, bVibration = true, bLife = true;
	float FieldOfView = 75;                      // degrees across the screen
	bool bMotionBlur = true, bFilmGrain = false;
	bool bCustom = false;                        // the single groups of the graphics are shown
	FString Language;                            // en, si, ta; empty: as the computer
	float TextSize = 1;
	bool bSubtitles = true, bMapTurns = true;
	int32 SmallMap = 1;                          // 0 never, 1 when it helps, 2 always
	float Traffic = 1, People = 1;               // times what the graphics preset has

	bool bFirst = true;                          // there was no file yet

	void Load();
	void Save() const;
	/** Tells the engine and the other parts of the game. */
	void Apply(APlayerController* Player) const;

	/** Low 0, Medium 1, High 2, Ultra 3; -1 when the groups differ. */
	static int32 Preset();
	static void SetPreset(int32 To);
	/** What this Mac can show, for the first start. */
	static int32 PresetForThisMac();
	static UGameUserSettings* Graphics();

private:
	template <class Visitor> void Each(Visitor&& Do);
};
