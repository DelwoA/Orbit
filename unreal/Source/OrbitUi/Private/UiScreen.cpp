#include "UiScreen.h"

#include "Misc/App.h"
#include "OrbitUi.h"
#include "OrbitVehicle.h"
#include "UiOptions.h"
#include "UiTexts.h"

// ---- The widget --------------------------------------------------------------------------------------------------------------------------

void SOrbitUi::Construct(const FArguments& Args, UOrbitUi* InUi)
{
	Ui = InUi;
	SetCanTick(false);
	ForceVolatile(true);
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SOrbitUi::OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	Seen = Geometry;
	if (UOrbitUi* U = Ui.Get())
	{
		FUiPen Pen(Out, Geometry, Layer, U->Options().TextSize);
		U->Paint(Pen);
	}
	return Layer + 1;
}

FReply SOrbitUi::OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event)
{
	UOrbitUi* U = Ui.Get();
	if (!U || !U->Typing() || Event.GetCharacter() < 32 || Event.GetCharacter() == 127 || Event.IsControlDown() || Event.IsCommandDown()) { return FReply::Unhandled(); }
	U->Typed(Event.GetCharacter());
	return FReply::Handled();
}

FCursorReply SOrbitUi::OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	const UOrbitUi* U = Ui.Get();
	return FCursorReply::Cursor(U && U->IsOpen() && U->Input().UsesMouse() ? EMouseCursor::Default : EMouseCursor::None);
}

// ---- Rows --------------------------------------------------------------------------------------------------------------------------------

float FUiRows::Height(const FUiPen& Pen) const
{
	const float H = RowHeight(Pen);
	float Sum = 0;
	for (const FUiRow& R : Rows) { Sum += H + (R.bGap ? H * 0.4f : 0); }
	return Sum;
}

void FUiRows::Paint(FUiPen& Pen, const FUiBox& Box, bool bActive)
{
	const float H = RowHeight(Pen), Px = bBig ? 44 : 25, Pad = Pen.T(bBig ? 18.0f : 14.0f);
	Frame = Box;
	Total = Height(Pen);
	Places.SetNum(Rows.Num());
	At = FMath::Clamp(At, 0, FMath::Max(Rows.Num() - 1, 0));

	float Y = 0, Wanted = 0;
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		Y += Rows[i].bGap ? H * 0.4f : 0;
		if (i == At) { Wanted = Y; }
		Places[i].Box = FUiBox(Box.At.X, Y, Box.Size.X, H);
		Y += H;
	}
	const float Room = FMath::Max(Total - Box.Size.Y, 0.0f);
	if (Wanted - Scroll < H) { Scroll = Wanted - H; }
	if (Wanted + H * 2 - Scroll > Box.Size.Y) { Scroll = Wanted + H * 2 - Box.Size.Y; }
	Scroll = FMath::Clamp(Scroll, 0.0f, Room);
	Glide = Glide < 0 ? Wanted : FMath::FInterpTo(Glide, Wanted, float(FApp::GetDeltaTime()), 28.0f);

	if (Room > 0) { Pen.Clip(Box.Grown(2)); }
	for (FPlace& P : Places) { P.Box.At.Y += Box.At.Y - Scroll; }
	if (bActive && Chosen())
	{
		const FString Label = Rows[At].Label.ToString();
		const float Wide = bBig ? FMath::Min(Pen.Width(Label, Pen.Fitted(Label, {EUiFont::Title, Px}, Box.Size.X - Pad * 2)) + Pad * 2, Box.Size.X) : Box.Size.X;
		Pen.Fill(FUiBox(Box.At.X, Box.At.Y + Glide - Scroll + H * 0.04f, Wide, H * 0.92f), OrbitStyle::Plate, Pen.T(bBig ? 7.0f : 5.0f));
		Pen.Up();
	}
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const FUiRow& R = Rows[i];
		const FUiBox B = Places[i].Box;
		Places[i].Value = {};
		if (B.Bottom() < Box.At.Y || B.At.Y > Box.Bottom()) { continue; }
		const bool bOn = bActive && i == At;
		const FLinearColor Colour = bOn ? OrbitStyle::Ink : R.bOff ? OrbitStyle::With(OrbitStyle::Paper, 0.45f) : OrbitStyle::Paper;
		const float Base = B.At.Y + H * (bBig ? 0.70f : 0.66f);
		if (bBig)
		{
			const FUiType Type = Pen.Fitted(R.Label.ToString(), {EUiFont::Title, Px, Colour}, Box.Size.X - Pad * 2);
			Pen.Text({B.At.X + Pad, Base}, R.Label, bOn ? Type : Type.WithHalo(2, OrbitStyle::With(OrbitStyle::Ink, 0.5f)), EUiAlign::Left, Box.Size.X - Pad * 2);
			continue;
		}
		const FUiType Text{EUiFont::Text, Px, Colour}, Strong{EUiFont::Strong, Px, Colour};
		const float Split = R.Press ? Box.Size.X - Pad * 2 : Box.Size.X * 0.48f;
		Pen.Text({B.At.X + Pad, Base}, R.Label, Pen.Fitted(R.Label.ToString(), R.Press ? Strong : Text, Split), EUiAlign::Left, Split);
		if (R.Press) { continue; }
		const FUiBox V(B.At.X + Box.Size.X * 0.5f, B.At.Y, Box.Size.X * 0.5f - Pad, H);
		Places[i].Value = V;
		FUiMesh Mesh = Pen.Mesh();
		if (R.Get)
		{
			const int32 N = R.Get();
			const FString Now = R.Names.IsValidIndex(N) ? R.Names[N].ToString() : FString();
			const float Arrow = Pen.T(7), Mid = B.At.Y + H / 2;
			Pen.Text({V.Middle().X, Base}, Now, Pen.Fitted(Now, Strong, V.Size.X - Arrow * 6), EUiAlign::Middle, V.Size.X - Arrow * 6);
			const auto Sign = [&](float X, float Way, bool bCan)
			{
				const FVector2f P[] = {{X - Way * Arrow * 0.5f, Mid - Arrow}, {X + Way * Arrow * 0.5f, Mid}, {X - Way * Arrow * 0.5f, Mid + Arrow}};
				Mesh.Stroke(P, Pen.T(2.4f), OrbitStyle::With(Colour, bCan ? 1 : 0.25f));
			};
			Sign(V.At.X + Arrow, -1, N > 0);
			Sign(V.Right() - Arrow, 1, N < R.Names.Num() - 1);
		}
		else if (R.Read)
		{
			const float Share = FMath::Clamp((R.Read() - R.Least) / (R.Most - R.Least), 0.0f, 1.0f), Number = Pen.T(116);
			const FUiBox Track(V.At.X + Pen.T(6), B.At.Y + H / 2 - Pen.T(2), V.Size.X - Number - Pen.T(6), Pen.T(4));
			Pen.Fill(Track, OrbitStyle::With(Colour, 0.3f), Track.Size.Y / 2);
			Pen.Fill(FUiBox(Track.At.X, Track.At.Y, FMath::Max(Track.Size.X * Share, 1.0f), Track.Size.Y), bOn ? OrbitStyle::Ink : OrbitStyle::Plate, Track.Size.Y / 2);
			Mesh.Disc({Track.At.X + Track.Size.X * Share, Track.Middle().Y}, Pen.T(9), bOn ? OrbitStyle::Ink : OrbitStyle::Plate);
			Pen.Text({V.Right(), Base}, R.Say ? R.Say(R.Read()) : FText::AsNumber(R.Read()), Strong, EUiAlign::Right);
			Places[i].Value = Track;
		}
		Pen.Up();
		Pen.Draw(Mesh);
	}
	if (Room > 0)
	{
		Pen.Unclip();
		Pen.ScrollBar(Box, Total, Scroll);
	}
}

void FUiRows::Move(int32 By)
{
	for (int32 i = 0, To = At; i < Rows.Num(); ++i)
	{
		To = (To + By + Rows.Num()) % Rows.Num();
		if (!Rows[To].bOff) { At = To; return; }
	}
}

void FUiRows::Change(FUiRow& R, int32 By)
{
	if (R.Get)
	{
		const int32 To = R.Get() + By;
		if (R.Names.IsValidIndex(To)) { const TFunction<void(int32)> Put = R.Put; Put(To); }
	}
	else if (R.Read) { R.Write(FMath::Clamp(FMath::RoundToFloat((R.Read() + R.Step * By) / R.Step) * R.Step, R.Least, R.Most)); }
}

bool FUiRows::Act(EUiAct What)
{
	if (Rows.IsEmpty()) { return false; }
	At = FMath::Clamp(At, 0, Rows.Num() - 1);
	switch (What)
	{
	case EUiAct::Up: Move(-1); return true;
	case EUiAct::Down: Move(1); return true;
	case EUiAct::Left: Change(Rows[At], -1); return !Rows[At].Press;
	case EUiAct::Right: Change(Rows[At], 1); return !Rows[At].Press;
	case EUiAct::Accept:
	{
		// The function may make new rows, so it is called as a copy.
		FUiRow& R = Rows[At];
		if (R.bOff) { return true; }
		if (R.Press) { const TFunction<void()> Do = R.Press; Do(); }
		else if (R.Get) { const TFunction<void(int32)> Put = R.Put; const int32 To = (R.Get() + 1) % R.Names.Num(); Put(To); }
		return true;
	}
	default: return false;
	}
}

bool FUiRows::Mouse(const FUiMouse& M)
{
	if (M.What == FUiMouse::EWhat::Release) { const bool bWas = Dragged >= 0; Dragged = -1; return bWas; }
	const auto Slide = [&](int32 i)
	{
		FUiRow& R = Rows[i];
		const FUiBox& T = Places[i].Value;
		const float V = FMath::Lerp(R.Least, R.Most, FMath::Clamp((M.At.X - T.At.X) / FMath::Max(T.Size.X, 1.0f), 0.0f, 1.0f));
		R.Write(FMath::Clamp(FMath::RoundToFloat(V / R.Step) * R.Step, R.Least, R.Most));
	};
	if (Dragged >= 0 && Rows.IsValidIndex(Dragged) && M.What == FUiMouse::EWhat::Move) { Slide(Dragged); return true; }
	if (!Frame.Holds(M.At) || Places.Num() != Rows.Num()) { return false; }
	if (M.What == FUiMouse::EWhat::Wheel || M.What == FUiMouse::EWhat::Slide)
	{
		if (Total > Frame.Size.Y && FMath::Abs(M.Wheel) > 0.01f) { Move(M.Wheel > 0 ? -1 : 1); }
		return true;
	}
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		if (!Places[i].Box.Holds(M.At) || Rows[i].bOff) { continue; }
		if (M.What == FUiMouse::EWhat::Move) { if (M.Moved.SizeSquared() > 0) { At = i; } return true; }
		if (M.What != FUiMouse::EWhat::Press) { return true; }
		At = i;
		if (Rows[i].Read)
		{
			if (M.At.X > Places[i].Value.At.X - 20) { Dragged = i; Slide(i); }
		}
		else if (Rows[i].Get && Places[i].Value.Holds(M.At)) { Change(Rows[i], M.At.X < Places[i].Value.Middle().X ? -1 : 1); }
		else { Act(EUiAct::Accept); }
		return true;
	}
	return false;
}

// ---- Keys --------------------------------------------------------------------------------------------------------------------------------

FText UiKeys::Name(const FKey& K)
{
	if (K == EKeys::Escape) { return TXT("key_esc", "Esc"); }
	if (K == EKeys::Enter) { return TXT("key_enter", "Enter"); }
	if (K == EKeys::SpaceBar) { return TXT("key_space", "Space"); }
	if (K == EKeys::Tab) { return TXT("key_tab", "Tab"); }
	if (K == EKeys::Delete) { return TXT("key_delete", "Delete"); }
	if (K == EKeys::LeftShift || K == EKeys::RightShift) { return TXT("key_shift", "Shift"); }
	if (K == EKeys::LeftAlt) { return TXT("key_alt", "Option"); }
	if (K == EKeys::LeftMouseButton) { return TXT("key_left_click", "Left click"); }
	if (K == EKeys::RightMouseButton) { return TXT("key_right_click", "Right click"); }
	if (K == EKeys::MouseWheelAxis) { return TXT("key_wheel", "Wheel"); }
	if (K == EKeys::Mouse2D) { return TXT("key_mouse", "Mouse"); }
	if (K == EKeys::Gamepad_LeftShoulder) { return FText::FromString(TEXT("L1")); }
	if (K == EKeys::Gamepad_RightShoulder) { return FText::FromString(TEXT("R1")); }
	if (K == EKeys::Gamepad_LeftTrigger) { return FText::FromString(TEXT("L2")); }
	if (K == EKeys::Gamepad_RightTrigger) { return FText::FromString(TEXT("R2")); }
	if (K == EKeys::Gamepad_LeftThumbstick) { return FText::FromString(TEXT("L3")); }
	if (K == EKeys::Gamepad_RightThumbstick) { return FText::FromString(TEXT("R3")); }
	if (K == EKeys::Gamepad_Special_Left) { return TXT("key_view", "View"); }
	if (K == EKeys::Gamepad_Special_Right) { return TXT("key_menu", "Menu"); }
	if (K == EKeys::Gamepad_Left2D) { return TXT("key_left_stick", "Left stick"); }
	if (K == EKeys::Gamepad_Right2D) { return TXT("key_right_stick", "Right stick"); }
	return K.GetDisplayName(false);
}

FKey UiKeys::For(EUiAct What, bool bPad)
{
	switch (What)
	{
	case EUiAct::Accept: return bPad ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Enter;
	case EUiAct::Back: return bPad ? EKeys::Gamepad_FaceButton_Right : EKeys::Escape;
	case EUiAct::Before: return bPad ? EKeys::Gamepad_LeftShoulder : EKeys::Q;
	case EUiAct::After: return bPad ? EKeys::Gamepad_RightShoulder : EKeys::E;
	case EUiAct::First: return bPad ? EKeys::Gamepad_FaceButton_Top : EKeys::Tab;
	case EUiAct::Second: return bPad ? EKeys::Gamepad_FaceButton_Left : EKeys::Delete;
	default: return EKeys::Invalid;
	}
}

namespace
{
/** 0 bottom, 1 right, 2 left, 3 top; -1 for another button. */
int32 Face(const FKey& K)
{
	return K == EKeys::Gamepad_FaceButton_Bottom ? 0 : K == EKeys::Gamepad_FaceButton_Right ? 1 : K == EKeys::Gamepad_FaceButton_Left ? 2 : K == EKeys::Gamepad_FaceButton_Top ? 3 : -1;
}
/** The four directions of the cross, as a step on the screen. */
bool Cross(const FKey& K, FVector2f& Way)
{
	if (K == EKeys::Gamepad_DPad_Up || K == EKeys::Up) { Way = {0, -1}; return true; }
	if (K == EKeys::Gamepad_DPad_Down || K == EKeys::Down) { Way = {0, 1}; return true; }
	if (K == EKeys::Gamepad_DPad_Left || K == EKeys::Left) { Way = {-1, 0}; return true; }
	if (K == EKeys::Gamepad_DPad_Right || K == EKeys::Right) { Way = {1, 0}; return true; }
	return false;
}
}

float UiKeys::Width(FUiPen& Pen, const FKey& Key, float Px)
{
	const float High = Pen.T(Px) * 1.5f;
	FVector2f Way;
	if (Face(Key) >= 0 || Cross(Key, Way)) { return High; }
	return FMath::Max(High, Pen.Width(Name(Key).ToString(), {EUiFont::Strong, Px}) + Pen.T(Px) * 0.8f);
}

float UiKeys::Paint(FUiPen& Pen, FVector2f At, const FKey& Key, EUiPad Pad, float Px)
{
	using OrbitStyle::Ink;
	using OrbitStyle::Paper;
	const float High = Pen.T(Px) * 1.5f, Wide = Width(Pen, Key, Px);
	const FVector2f Middle(At.X + Wide / 2, At.Y - Pen.T(Px) * 0.34f);
	const int32 F = Face(Key);
	FVector2f Way;
	if (F >= 0)
	{
		FUiMesh Mesh = Pen.Mesh();
		Mesh.Disc(Middle, High / 2, Paper);
		if (Pad == EUiPad::Shapes)
		{
			const float R = High * 0.22f, W = High * 0.075f;
			if (F == 0)
			{
				const FVector2f A[] = {Middle + FVector2f(-R, -R), Middle + FVector2f(R, R)}, B[] = {Middle + FVector2f(R, -R), Middle + FVector2f(-R, R)};
				Mesh.Stroke(A, W, Ink);
				Mesh.Stroke(B, W, Ink);
			}
			else if (F == 1) { Mesh.Ring(Middle, R * 1.05f, W, Ink); }
			else if (F == 2) { const FVector2f S[] = {Middle + FVector2f(-R, -R), Middle + FVector2f(R, -R), Middle + FVector2f(R, R), Middle + FVector2f(-R, R)}; Mesh.Stroke(S, W, Ink, true); }
			else { const FVector2f S[] = {Middle + FVector2f(0, -R * 1.15f), Middle + FVector2f(R * 1.1f, R * 0.8f), Middle + FVector2f(-R * 1.1f, R * 0.8f)}; Mesh.Stroke(S, W, Ink, true); }
		}
		Pen.Draw(Mesh);
		Pen.Up();
		if (Pad == EUiPad::Letters)
		{
			static const TCHAR* const Letters[] = {TEXT("A"), TEXT("B"), TEXT("X"), TEXT("Y")};
			Pen.Text({Middle.X, At.Y}, FString(Letters[F]), {EUiFont::Strong, Px, Ink}, EUiAlign::Middle);
		}
		return Wide;
	}
	const FUiBox Box(At.X, Middle.Y - High / 2, Wide, High);
	Pen.Fill(Box, Paper, High * 0.2f);
	Pen.Up();
	if (Cross(Key, Way))
	{
		FUiMesh Mesh = Pen.Mesh();
		const FVector2f Side(-Way.Y, Way.X);
		const float R = High * 0.24f;
		const FVector2f P[] = {Middle + Way * R, Middle - Way * R * 0.7f + Side * R, Middle - Way * R * 0.7f - Side * R};
		Mesh.Polygon(P, Ink);
		Pen.Draw(Mesh);
	}
	else { Pen.Text({Middle.X, At.Y}, Name(Key), {EUiFont::Strong, Px, Ink}, EUiAlign::Middle); }
	return Wide;
}

static constexpr float HelpPx = 18, HelpKeyGap = 9, HelpGap = 28;

float UiKeys::HelpWidth(FUiPen& Pen, TConstArrayView<FHelp> Of)
{
	float Wide = 0;
	for (const FHelp& H : Of)
	{
		if (H.Key.IsValid()) { Wide += Width(Pen, H.Key, HelpPx) + (H.Does.IsEmpty() ? 5 : Pen.T(HelpKeyGap) + Pen.Width(H.Does.ToString(), {EUiFont::Text, 20}) + Pen.T(HelpGap)); }
	}
	return Wide;
}

void UiKeys::Help(FUiPen& Pen, FVector2f At, TConstArrayView<FHelp> Of, EUiPad Pad)
{
	const FUiType Type = FUiType{EUiFont::Text, 20, OrbitStyle::Paper}.WithHalo(2);
	for (const FHelp& H : Of)
	{
		if (!H.Key.IsValid()) { continue; }
		At.X += Paint(Pen, At, H.Key, Pad, HelpPx) + (H.Does.IsEmpty() ? 5 : Pen.T(HelpKeyGap));
		if (!H.Does.IsEmpty()) { At.X += Pen.Text(At, H.Does, Type) + Pen.T(HelpGap); }
	}
}

// ---- Marks -------------------------------------------------------------------------------------------------------------------------------

void UiMarks::Player(FUiMesh& Mesh, FVector2f At, float Turn, float Size, bool bCone)
{
	const FVector2f Way(FMath::Cos(Turn), FMath::Sin(Turn)), Side(-Way.Y, Way.X);
	if (bCone)
	{
		const FVector2f C[] = {At, At + Way * Size * 5 - Side * Size * 2.4f, At + Way * Size * 5.6f, At + Way * Size * 5 + Side * Size * 2.4f};
		Mesh.Polygon(C, OrbitStyle::With(OrbitStyle::Ink, 0.22f));
	}
	const auto Arrow = [&](float S, FLinearColor C)
	{
		// Two halves, because the shape is hollow at the back.
		const FVector2f Tip = At + Way * S, Notch = At - Way * S * 0.42f;
		const FVector2f A[] = {Tip, At - Way * S * 0.85f + Side * S * 0.78f, Notch}, B[] = {Tip, Notch, At - Way * S * 0.85f - Side * S * 0.78f};
		Mesh.Polygon(A, C);
		Mesh.Polygon(B, C);
	};
	Arrow(Size * 1.38f, OrbitStyle::Ink);
	Arrow(Size, OrbitStyle::Plate);
}

void UiMarks::Goal(FUiMesh& Mesh, FVector2f At, float Size)
{
	// A flag that stands on the spot.
	const FVector2f Pole[] = {At, At - FVector2f(0, Size * 2.4f)};
	const FVector2f Flag[] = {At - FVector2f(0, Size * 2.4f), At + FVector2f(Size * 1.7f, -Size * 1.85f), At - FVector2f(0, Size * 1.25f)};
	Mesh.Stroke(Pole, Size * 0.55f, OrbitStyle::Paper);
	Mesh.Stroke(Flag, Size * 0.4f, OrbitStyle::Paper, true);
	Mesh.Disc(At, Size * 0.42f, OrbitStyle::Paper);
	Mesh.Stroke(Pole, Size * 0.26f, OrbitStyle::Way);
	Mesh.Polygon(Flag, OrbitStyle::Way);
	Mesh.Disc(At, Size * 0.27f, OrbitStyle::Way);
}

void UiMarks::Vehicle(FUiMesh& Mesh, FVector2f At, float Size)
{
	// The front of a car, on a yellow plate.
	const auto Block = [&](float X, float Y, float W, float H, FLinearColor C) { const FVector2f P[] = {At + FVector2f(X, Y) * Size, At + FVector2f(X + W, Y) * Size, At + FVector2f(X + W, Y + H) * Size, At + FVector2f(X, Y + H) * Size}; Mesh.Polygon(P, C); };
	Block(-1.35f, -1.15f, 2.7f, 2.3f, OrbitStyle::Ink);
	Block(-1.2f, -1.0f, 2.4f, 2.0f, OrbitStyle::Plate);
	Block(-0.55f, -0.65f, 1.1f, 0.55f, OrbitStyle::Ink);
	Block(-0.85f, -0.1f, 1.7f, 0.55f, OrbitStyle::Ink);
	Block(-0.75f, 0.45f, 0.35f, 0.25f, OrbitStyle::Ink);
	Block(0.4f, 0.45f, 0.35f, 0.25f, OrbitStyle::Ink);
}

FVector UiMarks::PlaceOf(const AOrbitVehicle* Vehicle) { return Vehicle->GetActorLocation(); }

FUiBox PaintSide(FUiPen& Pen, const FText& Name, float Opening, float Wide, bool bWhole)
{
	using OrbitStyle::Ink;
	using OrbitStyle::Paper;
	using OrbitStyle::With;
	const float Before = Pen.Alpha;
	Pen.Alpha *= Opening;
	if (bWhole) { Pen.Fill(FUiBox(0, 0, Pen.Size.X, Pen.Size.Y), With(Ink, 0.68f)); Pen.Up(); }
	// Dark enough for white text on a white wall in the sun, and clear on the right, where the place is.
	FUiMesh Mesh = Pen.Mesh();
	Mesh.Shade(FUiBox(0, 0, Pen.Size.X * 0.36f, Pen.Size.Y), With(Ink, 0.90f), With(Ink, 0.80f), true);
	Mesh.Shade(FUiBox(Pen.Size.X * 0.36f, 0, Pen.Size.X * 0.34f, Pen.Size.Y), With(Ink, 0.80f), With(Ink, 0), true);
	Pen.Draw(Mesh);
	Pen.Up();
	const float X = 104 - 22 * (1 - Opening);
	// Big enough for everybody: it does not grow with the size of the text, or it would push the rows off the screen.
	Pen.Text({X, 214}, Name, Pen.Fitted(Name.ToString(), {EUiFont::Heavy, 92 / Pen.TextSize, Paper}, Pen.Size.X - X * 2), EUiAlign::Left, Pen.Size.X - X * 2);
	Pen.Alpha = Before;
	return FUiBox(X - Pen.T(18), 276, Pen.T(Wide), Pen.Size.Y - 276 - 150);
}
