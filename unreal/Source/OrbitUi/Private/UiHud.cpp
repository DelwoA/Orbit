#include "UiHud.h"

#include "OrbitInput.h"
#include "OrbitPlayer.h"
#include "OrbitSky.h"
#include "OrbitUi.h"
#include "OrbitVehicle.h"
#include "UiAtlas.h"
#include "UiOptions.h"
#include "UiScreen.h"
#include "UiTexts.h"
#include "UiWay.h"

using orbit::Vec2;
using OrbitStyle::Ink;
using OrbitStyle::Paper;
using OrbitStyle::Plate;
using OrbitStyle::With;

namespace
{
constexpr float Edge = 48;                                   // pixels between the display and the edge of the screen
constexpr float MapSize = 252;

/** Light words on whatever the camera sees: a halo is enough on a wall in the sun, a box would be in the way. */
FUiType On(EUiFont Font, float Px, FLinearColor Colour = Paper) { return FUiType{Font, Px, Colour}.WithHalo(FMath::Max(2.0f, Px * 0.07f), With(Ink, 0.85f)); }
}

// ---- What there is to say ----------------------------------------------------------------------------------------------------------------

void FUiHud::Say(const FText& Message, float Seconds)
{
	if (Messages.Num() && Messages.Last().Text.EqualTo(Message)) { Messages.Last().Left = Seconds; return; }
	if (Messages.Num() >= 3) { Messages.RemoveAt(0); }
	Messages.Add({Message, Seconds, {}});
}

void FUiHud::Subtitle(const FText& InWho, const FText& InWhat, float Seconds)
{
	Who = InWho;
	What = InWhat;
	SubtitleLeft = Seconds;
}

void FUiHud::Example(const FString& Name)
{
	Shows = Name;
	if (Name.IsEmpty()) { Now = {}; Messages.Empty(); SubtitleLeft = 0; return; }
	SinceStreet = SinceArea = 0;
	if (Name == TEXT("walk")) { Subtitle(TXT("example_who", "Woman at the stall"), TXT("example_says", "Mangoes, son? Sweet ones, from Embilipitiya."), 1000); }
	if (Name == TEXT("hurt")) { Say(TXT("example_message", "Your game is saved"), 1000); }
}

void FUiHud::ShowExample()
{
	const UOrbitInput* Keys = UOrbitInput::Get(&Ui);
	Now = {};
	if (Shows == TEXT("drive")) { Now.bDrives = Now.bRuns = true; Now.Gear = 3; Now.Speed = 42; Now.Revs = 0.61f; }
	if (Shows == TEXT("walk")) { Now.Prompt = {Keys->Use, FText::Format(TXT("prompt_in", "Get into the {0}"), OrbitTexts::Of(TEXT("vehicle_tuktuk")))}; }
	if (Shows == TEXT("hurt")) { Now.Health = 38; Now.Hurt = 0.6f; }
	SinceStreet = SinceArea = 0;
}

void FUiHud::Gather()
{
	if (!Shows.IsEmpty()) { ShowExample(); return; }
	Now = {};
	const AOrbitPlayer* P = Ui.Player();
	const UOrbitInput* Keys = UOrbitInput::Get(&Ui);
	if (!P || !Keys) { return; }
	Now.Health = P->GetHealth();
	Now.Hurt = P->GetHurt();
	if (const AOrbitVehicle* V = P->GetRiding(); V && P->GetDoing() == EOrbitDoing::Ride)
	{
		const auto& S = V->State;
		const auto& M = V->Model();
		Now.bDrives = true;
		Now.bRuns = S.running;
		Now.bDrowned = S.drowned;
		Now.Gear = S.gear;
		Now.Speed = FMath::Abs(V->SpeedKmh());
		Now.Revs = FMath::Clamp(S.rpm() / FMath::Max(M.engine.limit, 1.0f), 0.0f, 1.0f);
		const bool bTips = S.fallen || V->GetActorUpVector().Z < 0.4;
		if (bTips && Now.Speed < 10) { Now.Prompt = {Keys->Flip, TXT("prompt_flip", "Put it upright")}; }
		else if (Now.Speed < 4 && SinceDrive < 5) { Now.Prompt = {Keys->Use, TXT("prompt_out", "Get out")}; }
	}
	else if (P->GetDoing() == EOrbitDoing::Foot)
	{
		if (const AOrbitVehicle* Near = P->VehicleInReach())
		{
			const FText Name = OrbitTexts::Of(TEXT("vehicle_") + FString(Near->Model().name), Near->Model().title);
			Now.Prompt = {Keys->Use, FText::Format(Near->Model().twoWheels ? TXT("prompt_on", "Get on the {0}") : TXT("prompt_in", "Get into the {0}"), Name)};
		}
	}
}

void FUiHud::WatchStreet(float Seconds)
{
	SinceStreet += Seconds;
	SinceArea += Seconds;
	const FUiAtlas* A = Ui.Atlas();
	if (!A) { return; }
	const int32 S = A->StreetAt(Ui.Here());
	const FString Name = S > 0 ? A->Streets[S].Shown() : FString();
	// At a junction one is on another street for a moment: only what stays counts.
	if (Name != StreetNext) { StreetNext = Name; StreetHeld = 0; }
	StreetHeld += Seconds;
	if (!Name.IsEmpty() && Name != Street && StreetHeld > 0.8f) { Street = Name; SinceStreet = 0; }
	if (const FUiPlace* P = A->AreaAt(Ui.Here()); P && P->Shown() != Area) { Area = P->Shown(); SinceArea = 0; SinceStreet = FMath::Min(SinceStreet, 0.01f); }
}

void FUiHud::Step(float Seconds)
{
	const bool bDrove = Now.bDrives;
	Gather();
	SinceDrive = Now.bDrives && !bDrove ? 0 : SinceDrive + Seconds;
	WatchStreet(Seconds);

	const bool bPlays = Ui.IsPlaying() || !Shows.IsEmpty();
	const FUiOptions& Set = Ui.Options();
	const bool bMap = Set.SmallMap == 2 || (Set.SmallMap == 1 && (Now.bDrives || Ui.Way().bOn || SinceStreet < 12 || !Shows.IsEmpty()));
	MapSeen.step(bPlays && bMap && Ui.Atlas() != nullptr, Seconds, 0.3f);
	StreetSeen.step(bPlays && FMath::Min(SinceStreet, SinceArea) < 6 && !Street.IsEmpty(), Seconds, 0.3f);
	DriveSeen.step(bPlays && Now.bDrives, Seconds, 0.3f);
	HealthSeen.step(bPlays && Now.Health < 99.5f, Seconds, 0.2f, 1.2f);
	TurnSeen.step(bPlays && Ui.Way().bOn && Ui.Way().bByRoad && Ui.Way().Route.found, Seconds, 0.3f);
	PromptSeen.step(bPlays && Now.Prompt.Action != nullptr, Seconds, 0.12f, 0.25f);
	if (Now.Prompt.Action) { LastPrompt = Now.Prompt; }

	// Further when one goes faster, but never in jumps.
	const float Wish = Now.bDrives ? 170 + Now.Speed / 3.6f * 7 : 120;
	Reach = FMath::FInterpTo(Reach, Wish, Seconds, 1.5f);

	for (int32 i = Messages.Num() - 1; i >= 0; --i)
	{
		FMessage& M = Messages[i];
		M.Left -= Seconds;
		M.Seen.step(M.Left > 0, Seconds, 0.2f, 0.5f);
		if (M.Left <= 0 && M.Seen.now <= 0) { Messages.RemoveAt(i); }
	}
	SubtitleLeft -= Seconds;
	SubtitleSeen.step(SubtitleLeft > 0 && Set.bSubtitles, Seconds, 0.12f, 0.3f);
}

// ---- Painting ----------------------------------------------------------------------------------------------------------------------------

void FUiHud::Paint(FUiPen& Pen)
{
	const float Before = Pen.Alpha;
	if (Now.Hurt > 0.01f)
	{
		const FLinearColor Red = With(OrbitStyle::Bad, FMath::Min(Now.Hurt, 1.0f) * 0.45f), None = With(OrbitStyle::Bad, 0);
		FUiMesh Mesh = Pen.Mesh();
		const float W = 150;
		Mesh.Shade(FUiBox(0, 0, W, Pen.Size.Y), Red, None, true);
		Mesh.Shade(FUiBox(Pen.Size.X - W, 0, W, Pen.Size.Y), None, Red, true);
		Mesh.Shade(FUiBox(0, 0, Pen.Size.X, W * 0.6f), Red, None, false);
		Mesh.Shade(FUiBox(0, Pen.Size.Y - W * 0.6f, Pen.Size.X, W * 0.6f), None, Red, false);
		Pen.Draw(Mesh);
		Pen.Up();
	}
	if (MapSeen.now > 0) { Pen.Alpha = Before * MapSeen.alpha(); PaintMap(Pen); Pen.Up(); }
	// All in one column above the map, so that long names and subtitles never meet.
	const float Down = Pen.Size.Y - Edge - (MapSeen.now > 0 ? MapSize + 22 : 0);
	const float High = StreetSeen.now > 0 ? Pen.T(80) * StreetSeen.alpha() : 0;
	if (StreetSeen.now > 0) { Pen.Alpha = Before * StreetSeen.alpha(); PaintStreet(Pen, Edge, Down); }
	if (TurnSeen.now > 0) { Pen.Alpha = Before * TurnSeen.alpha(); PaintNextTurn(Pen, Edge, Down - High); }
	if (DriveSeen.now > 0) { Pen.Alpha = Before * DriveSeen.alpha(); PaintDrive(Pen); }
	if (PromptSeen.now > 0) { Pen.Alpha = Before * PromptSeen.alpha(); PaintPrompt(Pen); }
	if (HealthSeen.now > 0) { Pen.Alpha = Before * HealthSeen.alpha(); PaintHealth(Pen); }
	Pen.Alpha = Before;
}

void FUiHud::PaintMap(FUiPen& Pen)
{
	const FUiAtlas* Atlas = Ui.Atlas();
	if (!Atlas) { return; }
	const FUiOptions& Set = Ui.Options();
	const FUiBox Box(Edge, Pen.Size.Y - Edge - MapSize, MapSize, MapSize);
	orbit::ui::View View;
	View.middle = Ui.Here();
	View.turn = Set.bMapTurns ? -UE_HALF_PI - Ui.Looks() : 0;
	// When the map turns, most of what one sees lies ahead.
	View.pin = {Box.Middle().X, Box.At.Y + MapSize * (Set.bMapTurns ? 0.64f : 0.5f)};
	View.scale = MapSize * 0.64f / Reach;

	const TArray<orbit::Vec3> Ahead = Ui.Way().Ahead(Ui.Here());
	const AOrbitSky* Sky = AOrbitSky::Get(Ui.GetWorld());
	FUiMapLook Look;
	Look.bNames = false;
	Look.Night = Sky ? Sky->Night() * 0.75f : 0;
	Look.MarkSize = 9;
	Look.Closer = 3.2f;
	Look.Way = Ahead;
	Look.Sheet = Ui.Sheet();
	Look.Ground = Ui.Ground();
	Pen.Fill(Box.Grown(3), With(Ink, 0.85f), 5);
	Pen.Up();
	Atlas->Draw(Pen, Box, View, Look);
	Pen.Up();

	FUiMesh Mesh = Pen.Mesh();
	const orbit::ui::Box Frame{{Box.At.X + 14, Box.At.Y + 14}, {Box.Right() - 14, Box.Bottom() - 14}};
	bool bInside = false;
	if (const AOrbitVehicle* V = Ui.OwnVehicle(); V && !Now.bDrives)
	{
		const Vec2 At = View.toScreen(ToMap(UiMarks::PlaceOf(V)));
		if (orbit::length(ToMap(UiMarks::PlaceOf(V)) - Ui.Here()) < 600) { UiMarks::Vehicle(Mesh, ToPen(orbit::ui::onEdge(At, Frame, View.pin, bInside)), 7.5f); }
	}
	if (Ui.Way().bOn)
	{
		const orbit::ui::Box Flag{{Box.At.X + 12, Box.At.Y + 32}, {Box.Right() - 26, Box.Bottom() - 8}};
		UiMarks::Goal(Mesh, ToPen(orbit::ui::onEdge(View.toScreen(Ui.Way().To), Flag, View.pin, bInside)), 10);
	}
	UiMarks::Player(Mesh, ToPen(View.pin), Ui.Looks() + View.turn, 11, !Set.bMapTurns);
	Pen.Draw(Mesh);
	Pen.Up();
	if (Set.bMapTurns)
	{
		// Where north is, on the edge.
		const FVector2f N = ToPen(orbit::ui::onEdge(View.toScreen(Ui.Here() + Vec2{0, -100000}), Frame, View.pin, bInside));
		FUiMesh Disc = Pen.Mesh();
		Disc.Disc(N, 13, Paper);
		Disc.Disc(N, 11, Ink);
		Pen.Draw(Disc);
		Pen.Up();
		Pen.Text({N.X, N.Y + 5.5f}, FString(TEXT("N")), {EUiFont::Strong, 15, Paper}, EUiAlign::Middle);
	}
	Pen.Unclip();
}

void FUiHud::PaintStreet(FUiPen& Pen, float Left, float Down)
{
	const float Most = Pen.Size.X * 0.36f;
	Pen.Text({Left, Down - 8}, Area, On(EUiFont::Text, 23), EUiAlign::Left, Most);
	Pen.Text({Left, Down - 8 - Pen.T(32)}, Street, On(EUiFont::Title, 40), EUiAlign::Left, Most);
}

void FUiHud::PaintNextTurn(FUiPen& Pen, float Left, float Down)
{
	const FUiWay& Way = Ui.Way();
	const FUiAtlas* Atlas = Ui.Atlas();
	const orbit::RoadNet::Step* Next = nullptr;
	for (const orbit::RoadNet::Step& S : Way.Route.steps)
	{
		if (S.along > Way.Progress.along + 4 && S.bend != orbit::RoadNet::Bend::Straight) { Next = &S; break; }
	}
	const float High = Pen.T(56), Mid = Down - High / 2;
	const FVector2f M(Left + High / 2, Mid);
	FUiMesh Mesh = Pen.Mesh();
	Mesh.Disc(M, High / 2, OrbitStyle::Way);
	const float R = High * 0.25f;
	const auto Arrow = [&](TConstArrayView<FVector2f> Line)
	{
		Mesh.Stroke(Line, High * 0.09f, Paper);
		const FVector2f Tip = Line.Last(), D = (Tip - Line[Line.Num() - 2]).GetSafeNormal(), S(-D.Y, D.X);
		const FVector2f Head[] = {Tip + D * R * 0.65f, Tip - S * R * 0.65f, Tip + S * R * 0.65f};
		Mesh.Polygon(Head, Paper);
	};
	const auto Bend = Next ? Next->bend : orbit::RoadNet::Bend::Straight;
	if (Bend == orbit::RoadNet::Bend::Straight) { const FVector2f L[] = {M + FVector2f(0, R * 1.3f), M - FVector2f(0, R * 0.7f)}; Arrow(L); }
	else if (Bend == orbit::RoadNet::Bend::Back) { const FVector2f L[] = {M + FVector2f(R * 0.6f, R * 1.2f), M + FVector2f(R * 0.6f, -R * 0.4f), M + FVector2f(0, -R), M + FVector2f(-R * 0.6f, -R * 0.4f), M + FVector2f(-R * 0.6f, R * 0.4f)}; Arrow(L); }
	else { const float S = Bend == orbit::RoadNet::Bend::Left ? -1 : 1; const FVector2f L[] = {M + FVector2f(-S * R * 0.5f, R * 1.3f), M + FVector2f(-S * R * 0.5f, -R * 0.2f), M + FVector2f(S * R * 0.6f, -R * 0.2f)}; Arrow(L); }
	Pen.Draw(Mesh);

	const FString Into = Next && Atlas && Atlas->Streets.IsValidIndex(Next->name) && Next->name > 0 ? Atlas->Streets[Next->name].Shown() : FString();
	const float X = Left + High + 14, Most = Pen.Size.X * 0.32f;
	if (Next)
	{
		const FText Far = OrbitTexts::Distance(Next->along - Way.Progress.along);
		Pen.Text({X, Mid - Pen.T(2)}, Far, On(EUiFont::Title, 30), EUiAlign::Left, Most);
		Pen.Text({X, Mid + Pen.T(24)}, Into.IsEmpty() ? TXT("way_small_road", "Unnamed road").ToString() : Into, On(EUiFont::Text, 20), EUiAlign::Left, Most);
	}
	else
	{
		Pen.Text({X, Mid - Pen.T(2)}, OrbitTexts::Distance(Way.Left()), On(EUiFont::Title, 30), EUiAlign::Left, Most);
		Pen.Text({X, Mid + Pen.T(24)}, Way.Name.IsEmpty() ? TXT("way_mark", "Your mark").ToString() : Way.Name, On(EUiFont::Text, 20), EUiAlign::Left, Most);
	}
}

void FUiHud::PaintDrive(FUiPen& Pen)
{
	const float Right = Pen.Size.X - Edge, Down = Pen.Size.Y - Edge;
	// A bar for the engine, and above it the number.
	const float Wide = Pen.T(230), Bar = 9;
	Pen.Fill(FUiBox(Right - Wide - 2, Down - Bar - 2, Wide + 4, Bar + 4), With(Ink, 0.8f), 4);
	Pen.Up();
	const bool bRed = Now.Revs > Now.Red;
	Pen.Fill(FUiBox(Right - Wide, Down - Bar, Wide * FMath::Min(Now.Revs, Now.Red), Bar), Paper);
	if (bRed) { Pen.Fill(FUiBox(Right - Wide * (1 - Now.Red), Down - Bar - 3, Wide * (Now.Revs - Now.Red), Bar + 6), OrbitStyle::Bad); }
	Pen.Up();
	Pen.Fill(FUiBox(Right - Wide * (1 - Now.Red) - 1, Down - Bar - 5, 2, Bar + 10), With(Paper, 0.9f));       // where the red begins

	const float Base = Down - 34;
	const FText Kmh = TXT("speed_unit", "km/h");
	const FUiType Small = On(EUiFont::Strong, 22);
	const float UnitWide = Pen.Width(Kmh.ToString(), Small);
	Pen.Text({Right, Base}, Kmh, Small, EUiAlign::Right);
	Pen.Text({Right - UnitWide - 12, Base}, FString::FromInt(FMath::RoundToInt32(Now.Speed)), On(EUiFont::Heavy, 100), EUiAlign::Right);

	const FString Gear = Now.Gear < 0 ? TEXT("R") : Now.Gear == 0 ? TEXT("N") : FString::FromInt(Now.Gear);
	const float P = Pen.T(42);
	const FUiBox Sign(Right - Wide, Base - P + 4, P, P);
	Pen.Fill(Sign, Plate, 6);
	Pen.Up();
	Pen.Text({Sign.Middle().X, Sign.Middle().Y + Pen.T(11)}, Gear, {EUiFont::Heavy, 31, Ink}, EUiAlign::Middle);

	if (Now.bDrowned || !Now.bRuns)
	{
		Pen.Text({Right, Base - Pen.T(92)}, Now.bDrowned ? TXT("engine_drowned", "Water in the engine") : TXT("engine_off", "Engine off"), On(EUiFont::Strong, 23), EUiAlign::Right);
	}
}

void FUiHud::PaintPrompt(FUiPen& Pen)
{
	if (!LastPrompt.Action) { return; }
	const FKey Key = FUiInput::KeyOf(LastPrompt.Action, Ui.Input().UsesPad());
	const FUiType Type = On(EUiFont::Strong, 26);
	const float Words = Pen.Width(LastPrompt.Does.ToString(), Type), Cap = UiKeys::Width(Pen, Key, 24), Gap = 14;
	const float X = (Pen.Size.X - Cap - Gap - Words) / 2, Y = Pen.Size.Y - 170;
	UiKeys::Paint(Pen, {X, Y}, Key, Ui.Input().Pad(), 24);
	Pen.Up();
	Pen.Text({X + Cap + Gap, Y}, LastPrompt.Does, Type);
}

void FUiHud::PaintHealth(FUiPen& Pen)
{
	const float High = Pen.T(30), Wide = Pen.T(220), X = Edge, Y = Edge;
	const float Part = FMath::Clamp(Now.Health / 100, 0.0f, 1.0f);
	FUiMesh Mesh = Pen.Mesh();
	const FVector2f M(X + High / 2, Y + High / 2);
	const FLinearColor Colour = Part < 0.25f ? OrbitStyle::Bad : Paper;
	Mesh.Disc(M, High / 2 + 2, With(Ink, 0.85f));
	const float A = High * 0.32f, B = High * 0.12f;
	const FVector2f Up[] = {M + FVector2f(-B, -A), M + FVector2f(B, -A), M + FVector2f(B, A), M + FVector2f(-B, A)};
	const FVector2f Across[] = {M + FVector2f(-A, -B), M + FVector2f(A, -B), M + FVector2f(A, B), M + FVector2f(-A, B)};
	Mesh.Polygon(Up, Colour);
	Mesh.Polygon(Across, Colour);
	Pen.Draw(Mesh);
	const FUiBox Bar(X + High + 12, Y + High / 2 - 6, Wide, 12);
	Pen.Fill(Bar.Grown(2), With(Ink, 0.85f), 4);
	Pen.Up();
	Pen.Fill(FUiBox(Bar.At.X, Bar.At.Y, Wide * Part, Bar.Size.Y), Colour);
	if (Part < 0.25f)
	{
		Pen.Up();
		Pen.Text({Bar.Right() + 14, Bar.At.Y + 14}, FText::Format(TXT("health_low", "{0} %"), FMath::CeilToInt32(Now.Health)), On(EUiFont::Strong, 21));
	}
}

void FUiHud::PaintMessages(FUiPen& Pen)
{
	const float Before = Pen.Alpha;
	float Y = 96;
	for (const FMessage& M : Messages)
	{
		Pen.Alpha = Before * M.Seen.alpha();
		const FUiType Type{EUiFont::Strong, 25, Paper};
		const FString Words = M.Text.ToString();
		const float Wide = Pen.Width(Words, Type) + 44, High = Pen.T(48);
		Pen.Fill(FUiBox((Pen.Size.X - Wide) / 2, Y - High * 0.68f, Wide, High), With(Ink, 0.88f), 8);
		Pen.Up();
		Pen.Text({Pen.Size.X / 2, Y}, Words, Type, EUiAlign::Middle);
		Y += (High + 8) * M.Seen.alpha();
	}
	if (SubtitleSeen.now > 0)
	{
		Pen.Alpha = Before * SubtitleSeen.alpha();
		const FString Words = Who.IsEmpty() ? What.ToString() : FText::Format(TXT("subtitle", "{0}: {1}"), Who, What).ToString();
		const FUiType Type{EUiFont::Text, 27, Paper};
		const float Most = FMath::Min(Pen.Size.X * 0.6f, 1100.0f), Wide = FMath::Min(Pen.Width(Words, Type), Most);
		const float High = Pen.Paragraph({0, 0}, Wide + 1, Words, Type, 1.35f, false);
		const FUiBox Box((Pen.Size.X - Wide) / 2, Pen.Size.Y - 96 - High, Wide, High);
		Pen.Fill(FUiBox(Box.At.X - 20, Box.At.Y - 10, Box.Size.X + 40, Box.Size.Y + 20), With(Ink, 0.85f), 6);
		Pen.Up();
		Pen.Paragraph(Box.At, Wide + 1, Words, Type, 1.35f, true);
	}
	Pen.Alpha = Before;
}
