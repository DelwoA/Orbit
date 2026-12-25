// The big map: one panel on the left with the search, the filters, what was found and the chosen place; the rest is map.
#include "OrbitUi.h"
#include "UiAtlas.h"
#include "UiScreen.h"
#include "UiTexts.h"
#include "UiWay.h"

using orbit::Vec2;

namespace
{
constexpr float Nearest = 9;                                 // pixels for a metre
constexpr int32 Columns = 8;
const TCHAR* const Letters = TEXT("abcdefghijklmnopqrstuvwxyz0123456789 <");      // for the gamepad; the last one deletes
const EUiGroup Filters[] = {EUiGroup::Food, EUiGroup::Shop, EUiGroup::Bank, EUiGroup::Faith, EUiGroup::School, EUiGroup::Fuel, EUiGroup::Bus, EUiGroup::Health};

FText FilterName(EUiGroup G)
{
	switch (G)
	{
	case EUiGroup::Food: return TXT("filter_food", "Food");
	case EUiGroup::Shop: return TXT("filter_shop", "Shops");
	case EUiGroup::Bank: return TXT("filter_bank", "Banks");
	case EUiGroup::Faith: return TXT("filter_faith", "Temples and churches");
	case EUiGroup::School: return TXT("filter_school", "Schools");
	case EUiGroup::Fuel: return TXT("filter_fuel", "Fuel");
	case EUiGroup::Bus: return TXT("filter_bus", "Bus stops");
	case EUiGroup::Health: return TXT("filter_health", "Doctors and medicine");
	default: return TXT("filter_town", "Towns and lakes");
	}
}

FText KindName(const FUiPlace& P)
{
	if (P.Group == EUiGroup::Town) { return P.bWater ? TXT("kind_of_water", "Lake or river") : P.Kind == TEXT("town") ? TXT("kind_of_town", "Town") : P.Kind == TEXT("road") ? TXT("kind_of_road", "Junction") : TXT("kind_of_area", "Area"); }
	return OrbitTexts::Of(TEXT("kind_") + P.Kind.ToString(), P.Kind.ToString());
}

class FMapScreen : public FUiScreen
{
	enum class EFocus : uint8 { Map, Search, List, Card };

public:
	explicit FMapScreen(UOrbitUi& InUi) : FUiScreen(InUi)
	{
		Now.middle = Ui.Here();
		Now.scale = 0.75f;
		Want = Now;
		Find();
	}
	virtual FName Name() const override { return TEXT("Map"); }
	virtual bool Typing() const override { return Focus == EFocus::Search && !Ui.Input().UsesPad(); }

	/** at <x> <z> <scale>, search <words>, filter <group>, place <name> */
	virtual void Take(const FString& Argument) override
	{
		FString What, Rest;
		if (!Argument.Split(TEXT(" "), &What, &Rest) || !Ui.Atlas()) { return; }
		TArray<FString> N;
		Rest.ParseIntoArrayWS(N);
		if (What == TEXT("at") && N.Num() == 3) { Now.middle = {FCString::Atof(*N[0]), FCString::Atof(*N[1])}; Now.scale = FCString::Atof(*N[2]); Want = Now; }
		if (What == TEXT("search")) { Focus = EFocus::Search; Words = Rest; Find(); }
		if (What == TEXT("filter")) { for (const EUiGroup G : Filters) { if (FUiAtlas::GroupName(G) == *Rest) { Only = G; Find(); } } }
		if (What == TEXT("place"))
		{
			const TArray<int32> Hits = Ui.Atlas()->Search(Rest, EUiGroup::None, Ui.Here(), 1);
			if (Hits.Num()) { Choose(Hits[0]); Now = Want; }
		}
	}

	// ---- What happens ------------------------------------------------------------------------------------------------------------------

	virtual void Step(float Seconds) override
	{
		const FUiInput& In = Ui.Input();
		if (Focus == EFocus::Map)
		{
			const FVector2f D = In.Direction();
			if (!D.IsZero())
			{
				bAnchor = false;
				Want.middle = Clamped(Now.middle + FromPen(D) * (900 * Seconds / Now.scale));
				Now.middle = Want.middle;
			}
		}
		if (Focus != EFocus::Search)
		{
			const float In1 = (In.Down(EKeys::Equals) || In.Down(EKeys::Add) ? 1 : 0) - (In.Down(EKeys::Hyphen) || In.Down(EKeys::Subtract) ? 1 : 0)
				+ In.Axis(EKeys::Gamepad_RightTriggerAxis) - In.Axis(EKeys::Gamepad_LeftTriggerAxis);
			if (FMath::Abs(In1) > 0.1f) { ZoomBy(FMath::Exp(In1 * Seconds * 2.2f), ToPen(Now.pin)); }
		}
		const float K = 1 - FMath::Exp(-Seconds * 11);
		Now.scale = Now.scale * FMath::Pow(Want.scale / Now.scale, K);
		if (bAnchor) { Now.middle = Now.middle + (AnchorMap - Now.toMap(AnchorAt)); Want.middle = Now.middle; bAnchor = FMath::Abs(Want.scale / Now.scale - 1) > 0.002f; }
		else { Now.middle = Now.middle + (Want.middle - Now.middle) * K; }
		Now.middle = Clamped(Now.middle);
	}

	virtual void Act(EUiAct What) override
	{
		const FUiAtlas* Atlas = Ui.Atlas();
		if (!Atlas) { if (What == EUiAct::Back || What == EUiAct::Map) { Ui.Back(); } return; }
		if (What == EUiAct::Map) { Ui.Back(); return; }
		if (What == EUiAct::First) { Focus = Focus == EFocus::Search ? EFocus::Map : EFocus::Search; bCard = false; return; }
		if ((What == EUiAct::Before || What == EUiAct::After) && Focus != EFocus::Search)
		{
			const int32 N = UE_ARRAY_COUNT(Filters) + 1, Old = 1 + int32(TArrayView<const EUiGroup>(Filters).Find(Only));
			const int32 New = (Old + (What == EUiAct::After ? 1 : N - 1)) % N;
			SetFilter(New == 0 ? EUiGroup::None : Filters[New - 1]);
			return;
		}
		if (What == EUiAct::Second && Focus != EFocus::Search && Ui.Way().bOn && !(Focus == EFocus::Map && Ui.Input().UsesPad())) { Ui.ClearGoal(); return; }

		switch (Focus)
		{
		case EFocus::Map:
			if (What == EUiAct::Accept) { Pick(ToPen(Now.pin)); }
			else if (What == EUiAct::Second) { if (Ui.Way().bOn) { Ui.ClearGoal(); } else { Ui.SetGoal(Now.middle, FString(), false); } }
			else if (What == EUiAct::Back) { if (Only != EUiGroup::None) { SetFilter(EUiGroup::None); } else { Ui.Back(); } }
			break;
		case EFocus::Search:
			if (Ui.Input().UsesPad() && ActLetters(What)) { break; }
			if (What == EUiAct::Down && Found.Num()) { Focus = EFocus::List; At = 0; }
			else if (What == EUiAct::Accept && Found.Num()) { Choose(Found[0]); }
			else if (What == EUiAct::Back) { if (Words.IsEmpty()) { Focus = EFocus::Map; } else { Words.Empty(); Find(); } }
			break;
		case EFocus::List:
			if (What == EUiAct::Up) { if (At == 0) { Focus = EFocus::Search; } else { --At; } }
			else if (What == EUiAct::Down) { At = FMath::Min(At + 1, Found.Num() - 1); }
			else if (What == EUiAct::Accept && Found.IsValidIndex(At)) { Choose(Found[At]); }
			else if (What == EUiAct::Back) { Focus = EFocus::Map; }
			break;
		case EFocus::Card:
			if (!Actions.Act(What) && What == EUiAct::Back) { bCard = false; Chosen = -1; Focus = bFromList ? EFocus::List : EFocus::Map; }
			break;
		}
	}

	virtual void Typed(TCHAR Sign) override
	{
		if (Sign == 8) { Words.LeftChopInline(1); }
		else if (Words.Len() < 40) { Words.AppendChar(Sign); }
		At = 0;
		Find();
	}

	virtual void Mouse(const FUiMouse& M) override
	{
		if (!Ui.Atlas()) { return; }
		Pointer = M.At;
		if (M.What == FUiMouse::EWhat::Release)
		{
			if (bCard && Actions.Mouse(M)) { return; }
			if (bDrag && Dragged < 6) { Pick(M.At); }
			bDrag = false;
			return;
		}
		if (bDrag && M.What == FUiMouse::EWhat::Move)
		{
			const FVector2f D = M.At - DragFrom;
			DragFrom = M.At;
			Dragged += D.Size();
			if (Dragged >= 6)
			{
				bAnchor = false;
				Now.middle = Clamped(Now.middle - FromPen(D) * (1 / Now.scale));
				Want = Now;
			}
			return;
		}
		if (Panel.Holds(M.At)) { MousePanel(M); return; }
		switch (M.What)
		{
		case FUiMouse::EWhat::Press: bDrag = true; Dragged = 0; DragFrom = M.At; if (Focus == EFocus::Search) { Focus = EFocus::Map; } break;
		case FUiMouse::EWhat::Wheel: ZoomBy(FMath::Pow(1.32f, M.Wheel), M.At); break;
		case FUiMouse::EWhat::Spread: ZoomBy(FMath::Exp(M.Wheel * 1.6f), M.At); break;
		case FUiMouse::EWhat::Slide: bAnchor = false; Now.middle = Clamped(Now.middle - FromPen(M.Moved) * (1 / Now.scale)); Want = Now; break;
		default: break;
		}
	}

	// ---- What one sees -----------------------------------------------------------------------------------------------------------------

	virtual void Paint(FUiPen& Pen) override
	{
		using OrbitStyle::Ink;
		using OrbitStyle::Paper;
		const FUiAtlas* Atlas = Ui.Atlas();
		const FUiBox All(0, 0, Pen.Size.X, Pen.Size.Y);
		Panel = FUiBox(40, 40, Pen.T(460), Pen.Size.Y - 80);
		if (!Atlas)
		{
			Pen.Fill(All, Ink);
			Pen.Up();
			Pen.Text(All.Middle(), TXT("map_loading", "The map is being read"), {EUiFont::Text, 26, Paper}, EUiAlign::Middle);
			return;
		}
		if (bFirst) { bFirst = false; Find(); }
		Pen.Alpha = Opening();
		Now.pin = Want.pin = {(Panel.Right() + Pen.Size.X) / 2, Pen.Size.Y / 2};
		Room = {Pen.Size.X - Panel.Right(), Pen.Size.Y};
		Now.middle = Clamped(Now.middle);
		Least = FMath::Max(Room.x / (FUiAtlas::Whole.to.x - FUiAtlas::Whole.from.x), Room.y / (FUiAtlas::Whole.to.y - FUiAtlas::Whole.from.y));

		const FUiWay& Way = Ui.Way();
		const TArray<orbit::Vec3> Ahead = Way.Ahead(Ui.Here());
		FUiMapLook Look;
		Look.Only = Only;
		Look.Way = Ahead;
		Look.Sheet = Ui.Sheet();
		Look.Ground = Ui.Ground();
		Look.Chosen = Chosen;
		Look.MarkSize = Pen.T(14);
		Atlas->Draw(Pen, All, Now, Look);
		PaintMarks(Pen, *Atlas);
		Pen.Unclip();
		Pen.Up();
		PaintPanel(Pen, *Atlas);
		PaintBottom(Pen);
	}

private:
	Vec2 Clamped(Vec2 P) const { return orbit::ui::kept(P, Room * (0.5f / Now.scale), FUiAtlas::Whole); }

	void ZoomBy(float By, FVector2f Under)
	{
		if (!bAnchor || (FromPen(Under) - AnchorAt).x != 0 || (FromPen(Under) - AnchorAt).y != 0) { AnchorAt = FromPen(Under); AnchorMap = Now.toMap(AnchorAt); }
		bAnchor = true;
		Want.scale = FMath::Clamp(Want.scale * By, Least, Nearest);
	}

	void Find()
	{
		if (!Ui.Atlas()) { return; }
		// With nothing asked for, the towns: they are the places one travels to.
		const bool bNothing = Words.TrimStartAndEnd().IsEmpty() && Only == EUiGroup::None;
		Found = Ui.Atlas()->Search(Words, bNothing ? EUiGroup::Town : Only, Ui.Here(), 80);
		At = FMath::Clamp(At, 0, FMath::Max(Found.Num() - 1, 0));
		Scroll = 0;
	}

	void SetFilter(EUiGroup To)
	{
		Only = To;
		bCard = false;
		Chosen = -1;
		At = 0;
		if (Focus == EFocus::Card) { Focus = EFocus::Map; }
		Find();
	}

	/** A result of the search: a place or a street. */
	void Choose(int32 What)
	{
		const FUiAtlas& A = *Ui.Atlas();
		bFromList = Focus == EFocus::List || Focus == EFocus::Search;
		const bool bPlace = What < A.Places.Num();
		Chosen = bPlace ? What : -1;
		Street = bPlace ? -1 : What - A.Places.Num();
		Spot = bPlace ? A.Places[What].At : A.Streets[Street].At;
		OpenCard();
		bAnchor = false;
		Want.middle = Spot;
		Want.scale = FMath::Max(Now.scale, bPlace && A.Places[What].Group == EUiGroup::Town ? 0.9f : 2.4f);
	}

	/** Whatever is under this spot of the screen. */
	void Pick(FVector2f Under)
	{
		const FUiAtlas& A = *Ui.Atlas();
		bFromList = false;
		Chosen = A.PlaceUnder(Under);
		Spot = Chosen >= 0 ? A.Places[Chosen].At : Now.toMap(FromPen(Under));
		Street = Chosen >= 0 ? -1 : A.StreetAt(Spot);
		OpenCard();
	}

	void OpenCard()
	{
		bCard = true;
		Focus = EFocus::Card;
		Actions = {};
	}

	FString SpotName() const
	{
		const FUiAtlas& A = *Ui.Atlas();
		if (Chosen >= 0) { return A.Places[Chosen].Shown().IsEmpty() ? KindName(A.Places[Chosen]).ToString() : A.Places[Chosen].Shown(); }
		return Street > 0 ? A.Streets[Street].Shown() : TXT("map_spot", "This spot").ToString();
	}

	bool ActLetters(EUiAct What)
	{
		const int32 N = FCString::Strlen(Letters), X = Letter % Columns;
		switch (What)
		{
		case EUiAct::Left: Letter = X > 0 ? Letter - 1 : Letter; return true;
		case EUiAct::Right: Letter = FMath::Min(Letter + (X < Columns - 1 ? 1 : 0), N - 1); return true;
		case EUiAct::Up: Letter = Letter >= Columns ? Letter - Columns : Letter; return true;
		case EUiAct::Down: if (Letter + Columns >= N) { return false; } Letter += Columns; return true;
		case EUiAct::Accept: Typed(Letters[Letter] == TEXT('<') ? TCHAR(8) : Letters[Letter]); return true;
		default: return false;
		}
	}

	void MousePanel(const FUiMouse& M)
	{
		const bool bPress = M.What == FUiMouse::EWhat::Press;
		if (bPress && Field.Holds(M.At)) { Focus = EFocus::Search; bCard = false; Chosen = -1; return; }
		for (int32 i = 0; i < UE_ARRAY_COUNT(Filters); ++i)
		{
			if (Chips[i].Holds(M.At)) { Hover = i; if (bPress) { SetFilter(Only == Filters[i] ? EUiGroup::None : Filters[i]); } return; }
		}
		Hover = -1;
		if (bCard)
		{
			if (bPress && CardBack.Holds(M.At)) { bCard = false; Chosen = -1; Focus = EFocus::List; return; }
			Actions.Mouse(M);
			return;
		}
		if (!List.Holds(M.At)) { return; }
		if (M.What == FUiMouse::EWhat::Wheel) { Scroll = FMath::Clamp(Scroll - M.Wheel * RowHigh * 1.5f, 0.0f, FMath::Max(Found.Num() * RowHigh - List.Size.Y, 0.0f)); bFree = true; }
		else if (M.What == FUiMouse::EWhat::Slide) { Scroll = FMath::Clamp(Scroll - M.Moved.Y, 0.0f, FMath::Max(Found.Num() * RowHigh - List.Size.Y, 0.0f)); bFree = true; }
		const int32 Row = FMath::FloorToInt32((M.At.Y - List.At.Y + Scroll) / RowHigh);
		if (!Found.IsValidIndex(Row)) { return; }
		if (M.What == FUiMouse::EWhat::Move && !M.Moved.IsZero()) { At = Row; bFree = true; if (Focus == EFocus::Map) { Focus = EFocus::List; } }
		if (bPress) { Focus = EFocus::List; At = Row; Choose(Found[Row]); }
	}

	// ---- Painting ----------------------------------------------------------------------------------------------------------------------

	void PaintMarks(FUiPen& Pen, const FUiAtlas& Atlas) const
	{
		using OrbitStyle::Ink;
		using OrbitStyle::Paper;
		using OrbitStyle::Plate;
		const auto On = [&](Vec2 P) { return ToPen(Now.toScreen(P)); };
		FUiMesh Mesh = Pen.Mesh();
		if (const AOrbitVehicle* V = Ui.OwnVehicle()) { UiMarks::Vehicle(Mesh, On(ToMap(UiMarks::PlaceOf(V))), Pen.T(11)); }
		if (Ui.Way().bOn) { UiMarks::Goal(Mesh, On(Ui.Way().To), Pen.T(13)); }
		if (bCard && Chosen < 0) { Mesh.Ring(On(Spot), Pen.T(13), 5, Ink); Mesh.Ring(On(Spot), Pen.T(13), 2.5f, Plate); }
		if (Ui.HasGame() || Ui.IsTour()) { UiMarks::Player(Mesh, On(Ui.Here()), Ui.Looks() + Now.turn, Pen.T(15), true); }
		const bool bCross = Focus == EFocus::Map && !Ui.Input().UsesMouse();
		if (bCross)
		{
			const FVector2f C = ToPen(Now.pin);
			for (const float W : {5.0f, 2.0f})
			{
				for (const FVector2f D : {FVector2f(1, 0), FVector2f(-1, 0), FVector2f(0, 1), FVector2f(0, -1)}) { const FVector2f L[] = {C + D * 7, C + D * 20}; Mesh.Stroke(L, W, W > 3 ? Paper : Ink); }
			}
		}
		Pen.Up();
		Pen.Draw(Mesh);

		// The name of the mark under the pointer.
		const FVector2f Under = bCross ? ToPen(Now.pin) : Pointer;
		const int32 P = Panel.Holds(Under) || bCard ? -1 : Atlas.PlaceUnder(Under);
		if (P >= 0 && Atlas.Places[P].Group != EUiGroup::Town)
		{
			const FString Name = Atlas.Places[P].Shown().IsEmpty() ? KindName(Atlas.Places[P]).ToString() : Atlas.Places[P].Shown();
			const FUiType Type{EUiFont::Strong, 20, Paper};
			const float Wide = Pen.Width(Name, Type), High = Pen.T(34);
			const FVector2f M = On(Atlas.Places[P].At);
			Pen.Up();
			Pen.Fill(FUiBox(M.X - Wide / 2 - 12, M.Y - Pen.T(24) - High, Wide + 24, High), Ink, 5);
			Pen.Up();
			Pen.Text({M.X, M.Y - Pen.T(24) - High * 0.3f}, Name, Type, EUiAlign::Middle);
		}
	}

	void PaintPanel(FUiPen& Pen, const FUiAtlas& Atlas)
	{
		using OrbitStyle::Ink;
		using OrbitStyle::Paper;
		using OrbitStyle::Plate;
		using OrbitStyle::With;
		const FLinearColor Soft = With(Paper, 0.78f);
		Pen.Fill(Panel, Ink, 10);
		Pen.Up();
		const float Left = Panel.At.X + 26, Wide = Panel.Size.X - 52;
		float Y = Panel.At.Y + 24;

		// ---- The search
		const bool bSearch = Focus == EFocus::Search;
		Field = FUiBox(Left, Y, Wide, Pen.T(52));
		Pen.Fill(Field, With(Paper, 0.10f), 6);
		Pen.Frame(Field, bSearch ? Plate : With(Paper, 0.5f), bSearch ? 2.5f : 1, 6);
		Pen.Up();
		const FUiType Typing{EUiFont::Text, 22, Paper};
		const float Base = Field.At.Y + Field.Size.Y * 0.65f;
		if (Words.IsEmpty() && !bSearch) { Pen.Text({Left + 16, Base}, FText::Format(TXT("map_search", "Search {0} places and all streets"), Atlas.Places.Num()), Typing.With(Soft), EUiAlign::Left, Wide - 32); }
		else
		{
			const float W = Words.IsEmpty() ? 0 : Pen.Text({Left + 16, Base}, Words, Typing, EUiAlign::Left, Wide - 40);
			if (bSearch && FMath::Fmod(Age, 1.0f) < 0.6f) { Pen.Fill(FUiBox(Left + 18 + W, Field.At.Y + Field.Size.Y * 0.24f, 2, Field.Size.Y * 0.52f), Plate); }
		}
		Y = Field.Bottom() + 18;

		// ---- The letters for the gamepad
		if (bSearch && Ui.Input().UsesPad())
		{
			const float Cell = Wide / Columns, High = Pen.T(42);
			for (int32 i = 0; i < FCString::Strlen(Letters); ++i)
			{
				const FUiBox B(Left + (i % Columns) * Cell, Y + (i / Columns) * High, Cell - 4, High - 4);
				const bool bOn = i == Letter;
				Pen.Fill(B, bOn ? Plate : With(Paper, 0.08f), 4);
				Pen.Up();
				const FString Sign = Letters[i] == TEXT(' ') ? TXT("key_space", "Space").ToString() : Letters[i] == TEXT('<') ? TXT("key_delete", "Delete").ToString() : FString::Chr(Letters[i]);
				Pen.Text({B.Middle().X, B.At.Y + B.Size.Y * 0.68f}, Sign, {EUiFont::Strong, Sign.Len() > 1 ? 16.0f : 22.0f, bOn ? Ink : Paper}, EUiAlign::Middle, B.Size.X);
			}
			Y += FMath::DivideAndRoundUp(FCString::Strlen(Letters), Columns) * High + 12;
		}

		// ---- The filters: signs in a row, and the name of the chosen one below them
		const float Cell = Wide / UE_ARRAY_COUNT(Filters), R = FMath::Min(Cell * 0.36f, Pen.T(20));
		FUiMesh Signs = Pen.Mesh();
		for (int32 i = 0; i < UE_ARRAY_COUNT(Filters); ++i)
		{
			Chips[i] = FUiBox(Left + i * Cell, Y, Cell, R * 2 + 10);
			const FVector2f M(Chips[i].Middle().X, Y + R + 4);
			FUiAtlas::Mark(Signs, M, R, Filters[i], Filters[i] == Only);
			if (Filters[i] == Only) { Signs.Ring(M, R + 5, 2, Plate); }
		}
		Pen.Draw(Signs);
		Pen.Up();
		Y += R * 2 + 14;
		const EUiGroup Named = Only != EUiGroup::None ? Only : Hover >= 0 && Ui.Input().UsesMouse() ? Filters[Hover] : EUiGroup::None;
		const FText Head = Named != EUiGroup::None ? FilterName(Named) : Words.IsEmpty() ? FilterName(EUiGroup::Town) : FText::Format(TXT("map_hits", "{0} found"), Found.Num());
		Y += Pen.T(26);
		Pen.Text({Left, Y}, Head, {EUiFont::Title, 27, Paper}, EUiAlign::Left, Wide);
		Y += 14;
		Pen.Fill(FUiBox(Left, Y, Wide, 1), With(Paper, 0.25f));
		Y += 6;

		const FUiBox Rest(Left, Y, Wide, Panel.Bottom() - 22 - Y);
		if (bCard) { PaintCard(Pen, Atlas, Rest); }
		else { PaintList(Pen, Atlas, Rest); }
	}

	void PaintList(FUiPen& Pen, const FUiAtlas& Atlas, const FUiBox& Box)
	{
		using OrbitStyle::Ink;
		using OrbitStyle::Paper;
		using OrbitStyle::With;
		List = FUiBox(Box.At.X - 12, Box.At.Y, Box.Size.X + 24, Box.Size.Y);
		RowHigh = Pen.T(62);
		if (Found.IsEmpty())
		{
			Pen.Paragraph({Box.At.X, Box.At.Y + 10}, Box.Size.X, TXT("map_nothing", "Nothing has this name. Try the start of a word, in English, Sinhala or Tamil.").ToString(), {EUiFont::Text, 21, With(Paper, 0.86f)});
			return;
		}
		const bool bActive = Focus == EFocus::List;
		if (bActive && !Ui.Input().UsesMouse()) { bFree = false; }
		if (bActive && !bFree) { Scroll = FMath::Clamp(Scroll, (At + 1) * RowHigh - Box.Size.Y, At * RowHigh); }
		Scroll = FMath::Clamp(Scroll, 0.0f, FMath::Max(Found.Num() * RowHigh - Box.Size.Y, 0.0f));
		Pen.Clip(List);
		FUiMesh Signs = Pen.Mesh();
		if (bActive) { Pen.Fill(FUiBox(List.At.X, Box.At.Y + At * RowHigh - Scroll, List.Size.X, RowHigh), OrbitStyle::Plate, 5); Pen.Up(); }
		for (int32 i = FMath::Max(FMath::FloorToInt32(Scroll / RowHigh), 0); i < Found.Num() && i * RowHigh - Scroll < Box.Size.Y; ++i)
		{
			const bool bPlace = Found[i] < Atlas.Places.Num(), bOn = bActive && i == At;
			const float Top = Box.At.Y + i * RowHigh - Scroll, TextX = Box.At.X + Pen.T(48);
			const FLinearColor Colour = bOn ? Ink : Paper;
			const FUiPlace* P = bPlace ? &Atlas.Places[Found[i]] : nullptr;
			const FUiStreet* S = bPlace ? nullptr : &Atlas.Streets[Found[i] - Atlas.Places.Num()];
			const FVector2f M(Box.At.X + Pen.T(18), Top + RowHigh / 2);
			if (P) { FUiAtlas::Mark(Signs, M, Pen.T(16), P->Group); }
			else
			{
				// A piece of road.
				const FVector2f L[] = {M + FVector2f(-Pen.T(14), Pen.T(6)), M + FVector2f(-Pen.T(2), Pen.T(2)), M + FVector2f(Pen.T(14), -Pen.T(7))};
				Signs.Stroke(L, Pen.T(10), With(Colour, 0.45f));
				Signs.Stroke(L, Pen.T(2), bOn ? OrbitStyle::Plate : Ink);
			}
			const FString Name = P ? P->Shown() : S->Shown();
			const FText Far = OrbitTexts::Distance(orbit::length((P ? P->At : S->At) - Ui.Here()));
			Pen.Text({TextX, Top + RowHigh * 0.43f}, Name.IsEmpty() ? KindName(*P).ToString() : Name, {EUiFont::Strong, 21, Colour}, EUiAlign::Left, Box.Right() - TextX);
			Pen.Text({TextX, Top + RowHigh * 0.80f}, FText::Format(TXT("map_row", "{0}, {1}"), P ? KindName(*P) : TXT("map_street", "Street"), Far), {EUiFont::Text, 18, With(Colour, bOn ? 0.9f : 0.75f)}, EUiAlign::Left, Box.Right() - TextX);
		}
		Pen.Up();
		Pen.Draw(Signs);
		Pen.Unclip();
		Pen.ScrollBar(FUiBox(Box.At.X, Box.At.Y, Box.Size.X, Box.Size.Y), Found.Num() * RowHigh, Scroll);
	}

	void PaintCard(FUiPen& Pen, const FUiAtlas& Atlas, const FUiBox& Box)
	{
		using OrbitStyle::Paper;
		using OrbitStyle::With;
		const FUiPlace* P = Chosen >= 0 ? &Atlas.Places[Chosen] : nullptr;
		const FUiStreet* S = !P && Street > 0 ? &Atlas.Streets[Street] : nullptr;
		const FLinearColor Soft = With(Paper, 0.86f);
		float Y = Box.At.Y + 8;
		CardBack = FUiBox(Box.At.X, Y, Box.Size.X, Pen.T(34));
		FUiMesh Mesh = Pen.Mesh();
		const FVector2f Arrow[] = {{Box.At.X + Pen.T(9), Y + Pen.T(9)}, {Box.At.X + Pen.T(2), Y + Pen.T(16)}, {Box.At.X + Pen.T(9), Y + Pen.T(23)}};
		Mesh.Stroke(Arrow, Pen.T(2.4f), Soft);
		Pen.Draw(Mesh);
		Pen.Text({Box.At.X + Pen.T(20), Y + Pen.T(23)}, TXT("map_to_list", "Back to the list"), {EUiFont::Text, 19, Soft});
		Y += Pen.T(42);
		const FString Name = SpotName();
		Y += Pen.Paragraph({Box.At.X, Y}, Box.Size.X, Name, {EUiFont::Title, 36, Paper}, 1.15f) + 4;
		for (const FString& Other : {P ? P->Name : S ? S->Name : FString(), P ? P->Sinhala : S ? S->Sinhala : FString(), P ? P->Tamil : S ? S->Tamil : FString()})
		{
			if (!Other.IsEmpty() && Other != Name) { Y += Pen.Paragraph({Box.At.X, Y}, Box.Size.X, Other, {EUiFont::Text, 22, Soft}, 1.4f); }
		}
		const FText Far = OrbitTexts::Distance(orbit::length(Spot - Ui.Here()));
		const FText Kind = P ? KindName(*P) : S ? TXT("map_street", "Street") : FText::FromString(Atlas.AreaAt(Spot) ? Atlas.AreaAt(Spot)->Shown() : FString());
		Y += Pen.T(6) + Pen.Paragraph({Box.At.X, Y + Pen.T(6)}, Box.Size.X, FText::Format(TXT("map_kind_far", "{0}, {1} from you"), Kind, Far).ToString(), {EUiFont::Strong, 21, Paper});
		Y += Pen.T(4) + Pen.Paragraph({Box.At.X, Y + Pen.T(4)}, Box.Size.X, Truth(P, S).ToString(), {EUiFont::Text, 19, Soft}, 1.35f);

		FillActions();
		const FUiBox Rows(Box.At.X - 12, Y + Pen.T(20), Box.Size.X + 24, Actions.Height(Pen) + 2);
		Actions.Paint(Pen, Rows, Focus == EFocus::Card);
		Pen.Up();
		Y = Rows.Bottom() + Pen.T(24);
		if (P && Ui.Found().Contains(FUiAtlas::KeyOf(*P))) { Pen.Text({Box.At.X, Y}, TXT("map_been", "You have been here."), {EUiFont::Text, 19, Soft}); }
	}

	/** The classes of docs/unreal.md in plain words. Nothing on this map is class A, and nothing invented has a name on it. */
	static FText Truth(const FUiPlace* P, const FUiStreet* S)
	{
		if (P && P->Group == EUiGroup::Town) { return TXT("truth_town", "The place comes from open map data. Nobody has checked the spelling in Sinhala and Tamil yet."); }
		if (P && P->bByHand) { return TXT("truth_hand", "Open map data: somebody entered this place by hand. It may be a few metres off."); }
		if (P && P->Sure >= 0.75f) { return TXT("truth_listed", "Open map data from business listings. Very likely there, but it may be a few metres off."); }
		if (P && P->Sure >= 0.45f) { return TXT("truth_perhaps", "Open map data from business listings. It may have moved or closed."); }
		if (P) { return TXT("truth_unsure", "Open map data from business listings, and not sure at all: it may never have been here."); }
		if (S) { return TXT("truth_street", "The street and its name come from open map data. Its width is worked out from the kind of road."); }
		return TXT("truth_spot", "The ground here is worked out from satellite measurements.");
	}

	void FillActions()
	{
		Actions.Rows.Reset();
		const auto Add = [this](const FText& Label, TFunction<void()> Do) { FUiRow& R = Actions.Rows.AddDefaulted_GetRef(); R.Label = Label; R.Press = MoveTemp(Do); };
		const FUiWay& Way = Ui.Way();
		const bool bHere = Way.bOn && orbit::length(Way.To - Spot) < 3;
		if (Ui.HasGame())
		{
			if (!(bHere && Way.bByRoad)) { Add(TXT("map_way", "Show the way"), [this] { Ui.SetGoal(Spot, SpotName(), true); if (Ui.Way().bOn) { Ui.Resume(); } }); }
			if (!bHere) { Add(TXT("map_mark", "Put a mark"), [this] { Ui.SetGoal(Spot, SpotName(), false); }); }
			else { Add(TXT("map_unmark", "Take the mark away"), [this] { Ui.ClearGoal(); }); }
			Add(TXT("map_travel", "Travel there now"), [this] { Ui.Travel(Spot, FText::FromString(SpotName())); });
		}
		else { Add(TXT("map_start", "Start a new game here"), [this] { Ui.StartAt(Spot, FText::FromString(SpotName())); }); }
		// To compare the game with the real place. They open in the browser, and nothing of them is used in the game.
		const auto Page = [this](bool bStreetView) { FPlatformProcess::LaunchURL(UTF8_TO_TCHAR(orbit::ui::earthPage(Spot, bStreetView).c_str()), nullptr, nullptr); };
		Add(TXT("map_street_view", "The real place in Street View"), [Page] { Page(true); });
		Add(TXT("map_google", "The real place in Google Maps"), [Page] { Page(false); });
	}

	void PaintBottom(FUiPen& Pen)
	{
		using OrbitStyle::Ink;
		using OrbitStyle::Paper;
		const float Y = Pen.Size.Y - 44, Right = Pen.Size.X - 40;
		// A scale: the longest round length that fits.
		float Metres = 10;
		for (const float M : {20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f}) { if (M * Now.scale < 150) { Metres = M; } }
		const float Long = Metres * Now.scale;
		// On a pale strip, so that names on the map do not run into it. From the right: the sources, then the scale.
		const FUiType Small{EUiFont::Text, 17, Ink};
		const FString Sources = TEXT("\u00A9 OpenStreetMap contributors, Overture Maps");
		const FString Far = (Metres < 1000 ? FText::Format(TXT("far_m", "{0} m"), int32(Metres)) : FText::Format(TXT("far_km", "{0} km"), int32(Metres / 1000))).ToString();
		const float SourcesWide = Pen.Width(Sources, Small), FarWide = Pen.Width(Far, Small), LineX = Right - 14 - SourcesWide - 26 - Long;
		Pen.Fill(FUiBox(LineX - 12 - FarWide - 14, Y - Pen.T(24), Right - LineX + 12 + FarWide + 14, Pen.T(36)), OrbitStyle::With(Paper, 0.92f), 6);
		Pen.Up();
		FUiMesh Mesh = Pen.Mesh();
		const FVector2f L[] = {{LineX, Y - 13}, {LineX, Y - 3}, {LineX + Long, Y - 3}, {LineX + Long, Y - 13}};
		Mesh.Stroke(L, 2, Ink);
		Pen.Draw(Mesh);
		Pen.Text({LineX - 12, Y}, Far, Small, EUiAlign::Right);
		Pen.Text({Right - 14, Y}, Sources, Small, EUiAlign::Right);

		const bool bPad = Ui.Input().UsesPad();
		TArray<UiKeys::FHelp> Help;
		if (!Ui.Input().UsesMouse())
		{
			if (Focus == EFocus::Map) { Help.Add({UiKeys::For(EUiAct::Accept, bPad), TXT("map_pick", "What is here?")}); }
			Help.Add({UiKeys::For(EUiAct::First, bPad), Focus == EFocus::Search ? TXT("title_map", "Map") : TXT("map_do_search", "Search")});
			if (Focus != EFocus::Search) { Help.Add({UiKeys::For(EUiAct::Before, bPad), FText::GetEmpty()}); Help.Add({UiKeys::For(EUiAct::After, bPad), TXT("map_filter", "Filter")}); }
			if (bPad) { Help.Add({EKeys::Gamepad_LeftTrigger, FText::GetEmpty()}); Help.Add({EKeys::Gamepad_RightTrigger, TXT("map_zoom", "Zoom")}); }
			else if (Focus != EFocus::Search) { Help.Add({EKeys::Hyphen, FText::GetEmpty()}); Help.Add({EKeys::Equals, TXT("map_zoom", "Zoom")}); }
		}
		Help.Add({UiKeys::For(EUiAct::Back, bPad), TXT("do_back", "Back")});
		// On a dark strip, because the map below is bright.
		const float Wide = UiKeys::HelpWidth(Pen, Help);
		Pen.Fill(FUiBox(Panel.Right() + 20, Y - Pen.T(28), Wide + 28, Pen.T(44)), OrbitStyle::With(Ink, 0.9f), 6);
		Pen.Up();
		UiKeys::Help(Pen, {Panel.Right() + 36, Y}, Help, Ui.Input().Pad());
	}

	orbit::ui::View Now, Want;
	float Least = 0.12f;
	bool bAnchor = false;
	Vec2 AnchorMap, AnchorAt;
	Vec2 Room{1420, 1080};                       // the part of the screen beside the panel, in pixels

	EFocus Focus = EFocus::Map;
	FString Words;
	EUiGroup Only = EUiGroup::None;
	TArray<int32> Found;
	int32 At = 0, Letter = 0, Hover = -1;
	float Scroll = 0, RowHigh = 60;
	bool bFree = false, bFirst = true;           // the wheel scrolled the list, so it does not follow the chosen row

	bool bCard = false, bFromList = false;
	int32 Chosen = -1, Street = -1;              // a place, or a street, or neither: a spot on the ground
	Vec2 Spot;
	FUiRows Actions;

	bool bDrag = false;
	float Dragged = 0;
	FVector2f DragFrom = FVector2f::ZeroVector, Pointer = FVector2f(-1, -1);
	FUiBox Panel, Field, List, CardBack, Chips[UE_ARRAY_COUNT(Filters)];
};
}

TSharedRef<FUiScreen> MakeMap(UOrbitUi& Ui) { return MakeShared<FMapScreen>(Ui); }
