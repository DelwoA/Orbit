#pragma once
// Keys, mouse and gamepad for the screens. While a screen is open it gets everything before the game does; while one plays, this only watches
// which device is used and waits for the keys that open a screen.

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"
#include "InputCoreTypes.h"
#include "UiRules.h"

class UOrbitUi;
class UInputAction;

/** What a key means on a screen, whichever device it is on. */
enum class EUiAct : uint8
{
	Up, Down, Left, Right,                       // arrows, WASD, the pad's cross or its left stick; again and again while held
	Accept, Back,
	Before, After,                               // the tab before and after: Q and E, shoulder buttons
	First, Second,                               // two more things a screen can do: Tab and Delete, the left and the upper button of the pad
	Map, Pause                                   // the keys of the game that open these screens
};

/** Which signs the buttons of the pad have. */
enum class EUiPad : uint8 { Letters, Shapes };

struct FUiMouse
{
	enum class EWhat : uint8 { Move, Press, Release, Wheel, Slide, Spread } What = EWhat::Move;
	FVector2f At = FVector2f::ZeroVector;        // in the pen's pixels
	FVector2f Moved = FVector2f::ZeroVector;     // since the last event; for Slide, what two fingers on a trackpad did
	float Wheel = 0;                             // notches, or how far the fingers spread
	bool bDown = false;                          // the left button
};

class FUiInput : public IInputProcessor
{
public:
	explicit FUiInput(UOrbitUi& Ui);

	virtual void Tick(const float DeltaTime, FSlateApplication& App, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event) override;
	virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent* Gesture) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("OrbitUi"); }

	/** Each frame: directions that are held down act again and again. */
	void Step(float DeltaSeconds);
	/** Forgets what is held, when a screen opens or closes. */
	void Forget();

	bool Down(const FKey& Key) const { return Held.Contains(Key); }
	float Axis(const FKey& Key) const { const float* V = Axes.Find(Key); return V ? *V : 0; }
	/** WASD, the left stick and, unless `bLettersOnly`, the arrows; x right, y down. */
	FVector2f Direction(bool bLettersOnly = false) const;

	bool UsesPad() const { return bPad; }
	EUiPad Pad() const { return Signs; }
	/** The mouse was the last thing that was moved on a screen. */
	bool UsesMouse() const { return bMouse && !bPad; }

	/** The key or button that does something in the game, for the device in use. */
	static FKey KeyOf(const UInputAction* Action, bool bForPad);

private:
	bool Mine() const;
	/** This key means nothing now, because letters write or fly. */
	bool Silent(const FKey& Key) const;
	void Send(EUiAct Act);
	bool SendMouse(const FPointerEvent& Event, FUiMouse::EWhat What);
	void Uses(bool bNowPad);

	UOrbitUi& Ui;
	TSet<FKey> Held;
	TMap<FKey, float> Axes;
	orbit::ui::Held Again[4];
	bool bPad = false, bMouse = false, bButton = false;
	EUiPad Signs = EUiPad::Letters;
};
