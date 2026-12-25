#include "UiInput.h"

#include "Engine/GameViewportClient.h"
#include "EnhancedActionKeyMapping.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputDeviceSubsystem.h"
#include "InputMappingContext.h"
#include "OrbitInput.h"
#include "OrbitUi.h"
#include "Widgets/SWindow.h"

namespace
{
struct FDirection { EUiAct Act; FKey Keys[3]; FKey Stick; float Sign; };
const FDirection* Directions()
{
	static const FDirection All[] = {
		{EUiAct::Up, {EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up}, EKeys::Gamepad_LeftY, 1},
		{EUiAct::Down, {EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down}, EKeys::Gamepad_LeftY, -1},
		{EUiAct::Left, {EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left}, EKeys::Gamepad_LeftX, -1},
		{EUiAct::Right, {EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right}, EKeys::Gamepad_LeftX, 1}};
	return All;
}

bool IsLetter(const FKey& Key)
{
	return Key == EKeys::W || Key == EKeys::A || Key == EKeys::S || Key == EKeys::D || Key == EKeys::Q || Key == EKeys::E || Key == EKeys::M || Key == EKeys::SpaceBar
		|| Key == EKeys::P || Key == EKeys::F;
}
}

FUiInput::FUiInput(UOrbitUi& InUi) : Ui(InUi)
{
}

bool FUiInput::Mine() const
{
	// In the editor there are other windows, and their keys are not ours.
	const TSharedPtr<SWindow> Window = Ui.Window();
	return Window && FSlateApplication::Get().GetActiveTopLevelWindow() == Window;
}

FKey FUiInput::KeyOf(const UInputAction* Action, bool bForPad)
{
	const UOrbitInput* Input = Action ? Cast<UOrbitInput>(Action->GetOuter()) : nullptr;
	if (Input && Input->Keys)
	{
		for (const FEnhancedActionKeyMapping& M : Input->Keys->GetMappings())
		{
			if (M.Action == Action && M.Key.IsGamepadKey() == bForPad) { return M.Key; }
		}
	}
	return EKeys::Invalid;
}

void FUiInput::Uses(bool bNowPad)
{
	if (bNowPad && !bPad)
	{
		if (const UInputDeviceSubsystem* Devices = UInputDeviceSubsystem::Get())
		{
			const FString Name = Devices->GetMostRecentlyUsedHardwareDevice(FSlateApplicationBase::SlateAppPrimaryPlatformUser).HardwareDeviceIdentifier.ToString();
			Signs = Name.Contains(TEXT("Dual")) || Name.Contains(TEXT("PS")) || Name.Contains(TEXT("PlayStation")) ? EUiPad::Shapes : EUiPad::Letters;
		}
	}
	bPad = bNowPad;
	if (bPad) { bMouse = false; }
}

void FUiInput::Forget()
{
	Held.Reset();
	Axes.Reset();
	bButton = false;
	for (orbit::ui::Held& H : Again) { H = {}; }
}

void FUiInput::Send(EUiAct Act)
{
	Ui.Act(Act);
}

bool FUiInput::Silent(const FKey& K) const
{
	const bool bFly = K == EKeys::W || K == EKeys::A || K == EKeys::S || K == EKeys::D || K == EKeys::Q || K == EKeys::E;
	return (Ui.Typing() && IsLetter(K)) || (Ui.Flies() && bFly);
}

FVector2f FUiInput::Direction(bool bLettersOnly) const
{
	FVector2f D(Axis(EKeys::Gamepad_LeftX), -Axis(EKeys::Gamepad_LeftY));
	if (D.Size() < 0.15f) { D = FVector2f::ZeroVector; }
	const FDirection* All = Directions();
	const FVector2f Ways[] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
	for (int32 i = 0; i < 4; ++i)
	{
		for (const FKey& K : All[i].Keys)
		{
			if (Down(K) && !(Ui.Typing() && IsLetter(K)) && !(bLettersOnly && !IsLetter(K))) { D += Ways[i]; break; }
		}
	}
	return D.GetClampedToMaxSize(1);
}

void FUiInput::Step(float DeltaSeconds)
{
	// Another window hears when these keys are let go, and this one never would.
	if (!Mine()) { Forget(); return; }
	if (!Ui.IsOpen()) { return; }
	const FDirection* All = Directions();
	for (int32 i = 0; i < 4; ++i)
	{
		bool bNow = !Ui.Flies() && Axis(All[i].Stick) * All[i].Sign > 0.55f;
		for (const FKey& K : All[i].Keys) { bNow |= Down(K) && !Silent(K); }
		if (Again[i].step(bNow, DeltaSeconds)) { Send(All[i].Act); }
	}
}

bool FUiInput::HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	if (!Mine()) { return false; }
	const FKey Key = Event.GetKey();
	Uses(Key.IsGamepadKey());
	bMouse = false;
	const UOrbitInput* Game = UOrbitInput::Get(Ui.GetWorld());
	const auto Is = [&](const UInputAction* A) { return A && (Key == KeyOf(A, false) || Key == KeyOf(A, true)); };

	if (!Ui.IsOpen())
	{
		if (!Game || Event.IsRepeat() || !Ui.IsPlaying()) { return Ui.IsBusy(); }
		if (Is(Game->Pause)) { Ui.Show(TEXT("Pause")); return true; }
		if (Is(Game->Map)) { Ui.Show(TEXT("Map")); return true; }
		if (Is(Game->Photo)) { Ui.Show(TEXT("Photo")); return true; }
		return false;
	}

	// Commands such as Cmd+Q belong to the system, and the console key to the engine.
	if (Event.IsCommandDown() || Key == EKeys::Tilde) { return false; }
	if (Event.IsRepeat())
	{
		if (Key == EKeys::BackSpace) { Ui.Typed(8); }
		return true;
	}
	Held.Add(Key);
	const bool bTyping = Ui.Typing() && !Key.IsGamepadKey();
	const FDirection* All = Directions();
	for (int32 i = 0; i < 4; ++i)
	{
		for (const FKey& K : All[i].Keys)
		{
			if (K != Key || Silent(K)) { continue; }
			if (Again[i].step(true, 0.001f)) { Send(All[i].Act); }          // now, so that the shortest press counts
			return true;
		}
	}
	if (Key == EKeys::BackSpace && bTyping) { Ui.Typed(8); }
	else if (Silent(Key)) {}
	else if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) { Send(EUiAct::Accept); }
	else if (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right) { Send(EUiAct::Back); }
	else if (Key == EKeys::Q || Key == EKeys::PageUp || Key == EKeys::Gamepad_LeftShoulder) { Send(EUiAct::Before); }
	else if (Key == EKeys::E || Key == EKeys::PageDown || Key == EKeys::Gamepad_RightShoulder) { Send(EUiAct::After); }
	else if (Key == EKeys::Tab || Key == EKeys::Gamepad_FaceButton_Top) { Send(EUiAct::First); }
	else if (Key == EKeys::Delete || Key == EKeys::Gamepad_FaceButton_Left) { Send(EUiAct::Second); }
	else if (Game && Is(Game->Map)) { Send(EUiAct::Map); }
	else if (Game && Is(Game->Pause)) { Send(EUiAct::Pause); }
	return true;
}

bool FUiInput::HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	// The game may hold this key since before the screen opened, so it hears of it too.
	Held.Remove(Event.GetKey());
	return false;
}

bool FUiInput::HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event)
{
	if (!Mine()) { return false; }
	const float V = Event.GetAnalogValue();
	Axes.Add(Event.GetKey(), V);
	if (FMath::Abs(V) > 0.3f) { Uses(true); }
	return Ui.IsOpen() || Ui.IsBusy();
}

bool FUiInput::SendMouse(const FPointerEvent& Event, FUiMouse::EWhat What)
{
	FUiMouse M;
	M.What = What;
	M.bDown = bButton;
	const FGeometry& G = Ui.ScreenGeometry();
	M.At = FVector2f(G.AbsoluteToLocal(Event.GetScreenSpacePosition()));
	M.Moved = FVector2f(Event.GetCursorDelta()) / FMath::Max(G.GetAccumulatedLayoutTransform().GetScale(), 0.01f);
	M.Wheel = Event.GetWheelDelta();
	Ui.Mouse(M);
	return true;
}

bool FUiInput::HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!Mine()) { return false; }
	if (Event.GetCursorDelta().SizeSquared() > 1) { bPad = false; bMouse = true; }
	if (!Ui.IsOpen()) { return Ui.IsBusy(); }
	SendMouse(Event, FUiMouse::EWhat::Move);
	return false;                                               // the cursor itself still has to be moved
}

bool FUiInput::HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!Mine() || !Ui.IsOpen()) { return Mine() && Ui.IsBusy(); }
	// The bar of the window stays the system's.
	if (!Ui.ScreenGeometry().IsUnderLocation(Event.GetScreenSpacePosition())) { return false; }
	bPad = false;
	bMouse = true;
	if (Event.GetEffectingButton() == EKeys::RightMouseButton) { Send(EUiAct::Back); return true; }
	if (Event.GetEffectingButton() != EKeys::LeftMouseButton) { return true; }
	bButton = true;
	return SendMouse(Event, FUiMouse::EWhat::Press);
}

bool FUiInput::HandleMouseButtonUpEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!Mine() || !Ui.IsOpen() || Event.GetEffectingButton() != EKeys::LeftMouseButton || !bButton) { return false; }
	bButton = false;
	SendMouse(Event, FUiMouse::EWhat::Release);
	return true;
}

bool FUiInput::HandleMouseButtonDoubleClickEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	return HandleMouseButtonDownEvent(App, Event);
}

bool FUiInput::HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent* Gesture)
{
	if (!Mine() || !Ui.IsOpen()) { return Mine() && Ui.IsBusy(); }
	if (Gesture && Gesture->GetGestureType() == EGestureEvent::Magnify)
	{
		FUiMouse M;
		M.What = FUiMouse::EWhat::Spread;
		M.At = FVector2f(Ui.ScreenGeometry().AbsoluteToLocal(Event.GetScreenSpacePosition()));
		M.Wheel = float(Gesture->GetGestureDelta().X + Gesture->GetGestureDelta().Y);
		Ui.Mouse(M);
		return true;
	}
	if (Gesture && Gesture->GetGestureType() == EGestureEvent::Scroll)
	{
		FUiMouse M;
		M.What = FUiMouse::EWhat::Slide;
		M.At = FVector2f(Ui.ScreenGeometry().AbsoluteToLocal(Event.GetScreenSpacePosition()));
		M.Moved = FVector2f(Gesture->GetGestureDelta());
		M.Wheel = Event.GetWheelDelta();
		Ui.Mouse(M);
		return true;
	}
	return SendMouse(Event, FUiMouse::EWhat::Wheel);
}
