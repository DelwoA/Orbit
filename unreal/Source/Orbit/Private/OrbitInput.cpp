#include "OrbitInput.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

UOrbitInput* UOrbitInput::Get(const UObject* World)
{
	UGameInstance* Game = World && World->GetWorld() ? World->GetWorld()->GetGameInstance() : nullptr;
	if (!Game) { return nullptr; }
	static const FName Name(TEXT("OrbitInput"));
	if (UOrbitInput* Found = FindObject<UOrbitInput>(Game, *Name.ToString())) { return Found; }
	UOrbitInput* Made = NewObject<UOrbitInput>(Game, Name);
	Game->RegisterReferencedObject(Made);
	Made->Build();
	return Made;
}

void UOrbitInput::Build()
{
	Keys = NewObject<UInputMappingContext>(this, TEXT("Keys"));
	const auto Action = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		return A;
	};
	const auto Button = [&](const TCHAR* Name, std::initializer_list<FKey> With)
	{
		UInputAction* A = Action(Name, EInputActionValueType::Boolean);
		for (const FKey& K : With) { Keys->MapKey(A, K); }
		return A;
	};
	/** A key that stands for one direction of a stick. */
	const auto Direction = [this](UInputAction* A, FKey Key, bool bUp, bool bMinus)
	{
		FEnhancedActionKeyMapping& M = Keys->MapKey(A, Key);
		if (bUp) { M.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Keys)); }
		if (bMinus) { M.Modifiers.Add(NewObject<UInputModifierNegate>(Keys)); }
	};
	const auto Stick = [this](UInputAction* A, FKey Key)
	{
		UInputModifierDeadZone* Dead = NewObject<UInputModifierDeadZone>(Keys);
		Dead->LowerThreshold = 0.15f;
		Keys->MapKey(A, Key).Modifiers.Add(Dead);
	};

	Move = Action(TEXT("Move"), EInputActionValueType::Axis2D);
	for (const FKey& K : {EKeys::W, EKeys::Up}) { Direction(Move, K, true, false); }
	for (const FKey& K : {EKeys::S, EKeys::Down}) { Direction(Move, K, true, true); }
	for (const FKey& K : {EKeys::D, EKeys::Right}) { Direction(Move, K, false, false); }
	for (const FKey& K : {EKeys::A, EKeys::Left}) { Direction(Move, K, false, true); }
	Stick(Move, EKeys::Gamepad_Left2D);
	Look = Action(TEXT("Look"), EInputActionValueType::Axis2D);
	Keys->MapKey(Look, EKeys::Mouse2D);
	Turn = Action(TEXT("Turn"), EInputActionValueType::Axis2D);
	Stick(Turn, EKeys::Gamepad_Right2D);
	Zoom = Action(TEXT("Zoom"), EInputActionValueType::Axis1D);
	Keys->MapKey(Zoom, EKeys::MouseWheelAxis);

	Run = Button(TEXT("Run"), {EKeys::LeftShift, EKeys::RightShift, EKeys::Gamepad_LeftThumbstick});
	Stroll = Button(TEXT("Stroll"), {EKeys::LeftAlt});
	Jump = Button(TEXT("Jump"), {EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom});
	Use = Button(TEXT("Use"), {EKeys::F, EKeys::E, EKeys::Gamepad_FaceButton_Top});
	Attack = Button(TEXT("Attack"), {EKeys::LeftMouseButton, EKeys::Gamepad_FaceButton_Left});
	Kick = Button(TEXT("Kick"), {EKeys::Q, EKeys::Gamepad_FaceButton_Right});
	Guard = Button(TEXT("Guard"), {EKeys::RightMouseButton, EKeys::Gamepad_LeftShoulder});
	Horn = Button(TEXT("Horn"), {EKeys::H, EKeys::Gamepad_DPad_Up});
	Lights = Button(TEXT("Lights"), {EKeys::L, EKeys::Gamepad_DPad_Down});
	Flip = Button(TEXT("Flip"), {EKeys::R, EKeys::Gamepad_FaceButton_Left});
	View = Button(TEXT("View"), {EKeys::C, EKeys::Gamepad_RightShoulder});
	Map = Button(TEXT("Map"), {EKeys::M, EKeys::Gamepad_Special_Left});
	Pause = Button(TEXT("Pause"), {EKeys::Escape, EKeys::Gamepad_Special_Right});
	Weather = Button(TEXT("Weather"), {EKeys::T});
	Time = Button(TEXT("Time"), {EKeys::Y});
	Photo = Button(TEXT("Photo"), {EKeys::P});
}
