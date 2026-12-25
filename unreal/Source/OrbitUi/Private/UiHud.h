#pragma once
// What is on the screen while one plays. Each frame Step gathers what there is to say, and Paint only draws that, so pictures can show an example.

#include "CoreMinimal.h"
#include "UiPen.h"
#include "UiRules.h"

class UOrbitUi;
class UInputAction;

class FUiHud
{
public:
	explicit FUiHud(UOrbitUi& InUi) : Ui(InUi) {}

	void Step(float Seconds);
	void Paint(FUiPen& Pen);
	/** Messages and subtitles: also over an open screen. */
	void PaintMessages(FUiPen& Pen);

	void Say(const FText& Message, float Seconds);
	void Subtitle(const FText& Who, const FText& What, float Seconds);
	/** For pictures without a player: "drive", "walk", "hurt". Empty goes back to the real thing. */
	void Example(const FString& Name);

private:
	struct FPrompt { const UInputAction* Action = nullptr; FText Does; };
	struct FFacts
	{
		bool bDrives = false, bRuns = false, bDrowned = false;
		int32 Gear = 0;
		float Speed = 0, Revs = 0, Red = 0.85f;  // km/h; parts of the engine's limit
		float Health = 100, Hurt = 0;
		FPrompt Prompt;
	};
	void Gather();
	void ShowExample();
	void WatchStreet(float Seconds);
	void PaintMap(FUiPen& Pen);
	void PaintStreet(FUiPen& Pen, float Left, float Down);
	void PaintNextTurn(FUiPen& Pen, float Left, float Down);
	void PaintDrive(FUiPen& Pen);
	void PaintPrompt(FUiPen& Pen);
	void PaintHealth(FUiPen& Pen);

	UOrbitUi& Ui;
	FFacts Now;
	FString Shows;                               // the example
	FString Street, Area, StreetNext;
	float SinceStreet = 100, SinceArea = 100, StreetHeld = 0, SinceDrive = 100, Reach = 120;
	orbit::ui::Shown MapSeen, StreetSeen, DriveSeen, PromptSeen, HealthSeen, TurnSeen;
	FPrompt LastPrompt;                          // still fading away

	struct FMessage { FText Text; float Left; orbit::ui::Shown Seen; };
	TArray<FMessage> Messages;
	FText Who, What;
	float SubtitleLeft = 0;
	orbit::ui::Shown SubtitleSeen;
};
