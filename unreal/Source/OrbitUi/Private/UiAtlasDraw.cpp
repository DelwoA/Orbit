// How the map looks. The colours are the same as in pipeline/unreal/ui.py, which paints the picture for far away.
#include "UiAtlas.h"

#include "Algo/BinarySearch.h"

using orbit::Vec2;
using orbit::ui::Box;
using orbit::ui::View;
using OrbitStyle::Of;
using OrbitStyle::With;

namespace
{
const FLinearColor Outside = Of(46, 54, 51), Water = Of(158, 197, 214), ShoreLine = Of(92, 142, 168), ContourLine = Of(196, 170, 138), House = Of(200, 192, 178);
const FLinearColor HouseKinds[] = {House, Of(190, 158, 132), Of(214, 176, 92), Of(176, 170, 196)};

struct FRoadLook { FLinearColor Casing, Fill; float Width, Least, From; };      // metres, pixels, and the scale from which it is drawn
const FRoadLook Roads[] = {
	{Of(178, 170, 152), Of(246, 243, 234), 1.2f, 1.0f, 1.4f},
	{Of(186, 179, 164), Of(255, 255, 252), 4.4f, 1.6f, 0.55f},
	{Of(170, 160, 142), Of(255, 253, 244), 6, 2.2f, 0.4f},
	{Of(168, 138, 84), Of(250, 226, 160), 7.5f, 2.6f, 0.16f},
	{Of(160, 112, 52), Of(244, 190, 104), 9, 3.0f, 0},
	{Of(140, 54, 34), Of(222, 108, 74), 11, 3.6f, 0},
	{Of(96, 26, 20), Of(178, 62, 46), 15, 4.2f, 0}};
const FRoadLook& LookOf(int Rank) { return Roads[FMath::Clamp(Rank, 0, 6)]; }

const FLinearColor Signs[] = {Of(92, 96, 92), Of(172, 66, 34), Of(34, 88, 140), Of(38, 98, 70), Of(156, 90, 4), Of(108, 74, 38), Of(56, 58, 66), Of(18, 104, 124), Of(172, 32, 48), OrbitStyle::Ink};
}

// ---- The sheet ---------------------------------------------------------------------------------------------------------------------------

void FUiAtlas::DrawShapes(FUiPen& Pen, const View& V, const Box& Seen, FLinearColor Dim) const
{
	const int32 X0 = Info.Bounds.Min.X, Z0 = Info.Bounds.Min.Y, Across = Info.Bounds.Max.X - X0;
	const FIntPoint From(FMath::Max(FMath::FloorToInt32(Seen.from.x / 256), X0), FMath::Max(FMath::FloorToInt32(Seen.from.y / 256), Z0));
	const FIntPoint To(FMath::Min(FMath::FloorToInt32(Seen.to.x / 256), Info.Bounds.Max.X - 1), FMath::Min(FMath::FloorToInt32(Seen.to.y / 256), Info.Bounds.Max.Y - 1));
	const auto Each = [&](auto&& Do) { for (int32 z = From.Y; z <= To.Y; ++z) { for (int32 x = From.X; x <= To.X; ++x) { Do(size_t((z - Z0) * Across + x - X0)); } } };
	FUiMesh Mesh = Pen.Mesh();
	TArray<FVector2f> Line;
	const auto Lines = [&](const FShape& S, FLinearColor Colour, float Width)
	{
		if (S.Squares.empty()) { return; }
		Each([&](size_t Square)
		{
			for (int32 l = S.Squares[Square]; l < S.Squares[Square + 1]; ++l)
			{
				Line.Reset();
				for (int32 p = S.Lines[l]; p < S.Lines[l + 1]; ++p) { Line.Add(ToPen(V.toScreen({S.Points[p * 2], S.Points[p * 2 + 1]}))); }
				Mesh.Stroke(Line, Width, Colour);
			}
		});
	};
	Lines(Contour, With(ContourLine * Dim, 0.6f), 1);
	if (!Lake.Squares.empty())
	{
		const FColor Blue = Mesh.Seen(Water * Dim);
		Each([&](size_t Square)
		{
			for (int32 l = Lake.Squares[Square]; l < Lake.Squares[Square + 1]; ++l)
			{
				for (int32 p = Lake.Lines[l]; p + 2 < Lake.Lines[l + 1]; p += 3)
				{
					FVector2f T[3];
					for (int32 k = 0; k < 3; ++k) { T[k] = ToPen(V.toScreen({Lake.Points[(p + k) * 2], Lake.Points[(p + k) * 2 + 1]})); }
					Mesh.Triangle(T[0], T[1], T[2], Blue);
				}
			}
		});
	}
	Lines(Shore, ShoreLine * Dim, 1.4f);
	Lines(Stream, ShoreLine * Dim, FMath::Max(1.2f, V.scale * 2.5f));
	if (V.scale > 0.6f && !HouseSquares.empty())
	{
		const float Clear = orbit::smooth(0.6f, 0.9f, V.scale);
		const bool bSoft = V.scale > 1.4f;
		Each([&](size_t Square)
		{
			for (int32 h = HouseSquares[Square]; h < HouseSquares[Square + 1]; ++h)
			{
				const float* H = Houses.data() + h * 6;
				const Vec2 At = V.toScreen({H[0], H[1]});
				const float Reach = (H[2] + H[3]) * V.scale;
				if (At.x < -Reach || At.y < -Reach || At.x > Pen.Size.X + Reach || At.y > Pen.Size.Y + Reach) { continue; }
				const Vec2 Way = orbit::turned(H[4] + V.turn), A = Way * (H[2] * V.scale), B = Vec2{-Way.y, Way.x} * (H[3] * V.scale);
				const FVector2f Q[] = {ToPen(At - A - B), ToPen(At + A - B), ToPen(At + A + B), ToPen(At - A + B)};
				const FLinearColor Colour = With(HouseKinds[FMath::Clamp(int32(H[5]), 0, 3)] * Dim, Clear);
				if (bSoft) { Mesh.Polygon(Q, Colour); continue; }
				const FColor C = Mesh.Seen(Colour);
				const SlateIndex First = Mesh.Add(Q[0], C);
				for (int32 k = 1; k < 4; ++k) { Mesh.Add(Q[k], C); }
				Mesh.Indexes.Append({First, First + 1, First + 2, First, First + 2, First + 3});
			}
		});
	}
	if (V.scale > 1.2f) { Lines(Path, With(Of(168, 138, 104) * Dim, 0.9f), FMath::Max(1.2f, V.scale * 1.1f)); }
	Pen.Draw(Mesh);
}

void FUiAtlas::DrawRoads(FUiPen& Pen, const View& V, const Box& Seen, FLinearColor Dim) const
{
	// All edges of the roads first and then their surfaces, so that junctions are open.
	const auto Edges = Net->edges();
	TArray<int32> Wanted;
	for (const int32 e : ByRank)
	{
		if (V.scale >= LookOf(Edges[e].rank).From && Boxes[e].grown(8).meets(Seen)) { Wanted.Add(e); }
	}
	FUiMesh Mesh = Pen.Mesh();
	TArray<TArray<FVector2f>> Lines;
	Lines.SetNum(Wanted.Num());
	for (int32 i = 0; i < Wanted.Num(); ++i)
	{
		const FLine& L = V.scale < 0.6f ? Far[Wanted[i]] : Near[Wanted[i]];
		Lines[i].Reserve(L.Count);
		for (int32 p = 0; p < L.Count; ++p) { Lines[i].Add(ToPen(V.toScreen(Points[L.First + p]))); }
	}
	const float Edge = V.scale < 0.3f ? 0.8f : 1.1f;
	for (const bool bFill : {false, true})
	{
		for (int32 i = 0; i < Wanted.Num(); ++i)
		{
			const FRoadLook& R = LookOf(Edges[Wanted[i]].rank);
			const float Width = FMath::Max(R.Least, R.Width * V.scale);
			// Lanes and paths appear bit by bit.
			const float Clear = R.From > 0 ? orbit::smooth(R.From, R.From * 1.4f, V.scale) : 1;
			Mesh.Stroke(Lines[i], bFill ? Width : Width + Edge * 2, With((bFill ? R.Fill : R.Casing) * Dim, Clear));
		}
	}
	Pen.Draw(Mesh);
}

void FUiAtlas::Draw(FUiPen& Pen, const FUiBox& Frame, const View& V, const FUiMapLook& Look) const
{
	Drawn.Reset();
	Pen.Clip(Frame);
	const float Bright = FMath::Lerp(1.0f, 0.34f, Look.Night);
	const FLinearColor Dim(Bright, Bright, Bright * 1.04f, 1);
	Pen.Fill(Frame, Outside * Dim);
	View Local = V;                                             // Seen() counts from the corner of the frame
	Local.pin = V.pin - FromPen(Frame.At);
	const Box Seen = orbit::ui::seen(Local, FromPen(Frame.Size)).grown(4);

	// The pictures: with everything on them far away, only the ground near by, where roads and houses are drawn as lines and areas.
	const auto Sheet = [&](const FSlateBrush* Picture, float Clear)
	{
		if (Clear <= 0) { return; }
		FUiMesh Mesh = Pen.Mesh();
		const FColor C = Mesh.Seen(With(Picture ? Dim : Of(236, 233, 222) * Dim, Clear));
		const Vec2 Corners[] = {Whole.from, {Whole.to.x, Whole.from.y}, Whole.to, {Whole.from.x, Whole.to.y}};
		const FVector2f Uv[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
		for (int32 i = 0; i < 4; ++i) { Mesh.Add(ToPen(V.toScreen(Corners[i])), C, Uv[i]); }
		Mesh.Indexes.Append({0, 1, 2, 0, 2, 3});
		Pen.Draw(Mesh, Picture);
	};
	// The big map ends like a sheet of paper; without this, roads and lakes would run on into the dark.
	const bool bSheetEnds = V.turn == 0;
	if (bSheetEnds)
	{
		const FVector2f From = ToPen(V.toScreen(Whole.from)), To = ToPen(V.toScreen(Whole.to));
		Pen.Clip(FUiBox(From.X, From.Y, To.X - From.X, To.Y - From.Y));
	}
	const float Close = orbit::smooth(0.5f, 0.7f, V.scale);
	Sheet(Look.Ground, 1);
	Pen.Up();
	if (Close > 0) { DrawShapes(Pen, V, Seen, Dim); }
	Pen.Up();
	if (Look.Sheet) { Sheet(Look.Sheet, 1 - Close); }
	Pen.Up();
	DrawRoads(Pen, V, Seen, Dim);
	if (bSheetEnds) { Pen.Unclip(); }
	Pen.Up();

	if (Look.Way.Num() > 1)
	{
		TArray<FVector2f> Line;
		for (const orbit::Vec3& P : Look.Way)
		{
			const FVector2f S = ToPen(V.toScreen(P.flat()));
			if (Line.IsEmpty() || (S - Line.Last()).SizeSquared() > 4) { Line.Add(S); }
		}
		FUiMesh Mesh = Pen.Mesh();
		const float Width = FMath::Clamp(9 * V.scale, 5.0f, 12.0f);
		Mesh.Stroke(Line, Width + 4, OrbitStyle::Paper);
		Mesh.Stroke(Line, Width, OrbitStyle::Way);
		Pen.Draw(Mesh);
		Pen.Up();
	}

	orbit::ui::Taken Taken;
	if (Look.bMarks || Look.bNames) { DrawPlaces(Pen, Frame, V, Seen, Look, Taken); }
	if (Look.bNames) { DrawStreetNames(Pen, Frame, V, Seen, Look, Taken); }
	Pen.Up();
}

// ---- Names -------------------------------------------------------------------------------------------------------------------------------

void FUiAtlas::DrawStreetNames(FUiPen& Pen, const FUiBox& Frame, const View& V, const Box& Seen, const FUiMapLook& Look, orbit::ui::Taken& Taken) const
{
	const FUiType Main{EUiFont::Strong, 17, Of(54, 26, 16), 2.5f, Of(255, 250, 238, 0.9f)}, Small{EUiFont::Text, 16, Of(52, 50, 44), 2.5f, Of(255, 253, 246, 0.9f)};
	struct FWritten { int32 Street; Vec2 At; };
	TArray<FWritten> Written;
	const auto Point = [](const FChain& C, float S)
	{
		const int32 i = FMath::Clamp(int32(Algo::LowerBound(C.Along, S)), 1, C.Points.Num() - 1);
		const float Step = C.Along[i] - C.Along[i - 1];
		return C.Points[i - 1] + (C.Points[i] - C.Points[i - 1]) * (Step > 0 ? orbit::clamp01((S - C.Along[i - 1]) / Step) : 0);
	};
	for (const FChain& C : Chains)
	{
		if (V.scale < (C.Rank >= 5 ? 0.3f : C.Rank >= 3 ? 0.5f : 1.3f)) { continue; }
		if (!C.Box.meets(Seen)) { continue; }
		const FUiType& Type = C.Rank >= 3 ? Main : Small;
		const FString& Name = Streets[C.Street].Shown();
		const float Wide = Pen.Width(Name, Type), Half = Wide / 2 / V.scale, Long = C.Along.Last();
		if (Long < Half * 2 * 1.05f) { continue; }
		// The names stay where they are while one zooms: the distance between them doubles, it does not slide.
		const float Step = FMath::Min(Long, FMath::Pow(2.0f, FMath::RoundToFloat(FMath::Log2(700 / V.scale))));
		for (float S = Step / 2; S <= Long; S += Step)
		{
			const float At = FMath::Clamp(S, Half, Long - Half);
			const Vec2 A = V.toScreen(Point(C, At - Half)), M = V.toScreen(Point(C, At)), B = V.toScreen(Point(C, At + Half));
			if (!Frame.Grown(Half).Holds(ToPen(M))) { continue; }
			if (orbit::length(M - (A + B) * 0.5f) > 7) { continue; }   // too bent for a straight name
			// Where one stretch of a street ends and the next begins, once is enough.
			if (Written.ContainsByPredicate([&](const FWritten& W) { return W.Street == C.Street && orbit::length(W.At - M) < Wide + 160; })) { continue; }
			bool bFree = true;
			Box Parts[5];
			for (int32 k = 0; k < 5; ++k) { Parts[k].add(orbit::lerp({A.x, 0, A.y}, {B.x, 0, B.y}, k / 4.0f).flat()); Parts[k] = Parts[k].grown(Pen.T(9)); }
			for (const Box& P : Parts) { bFree &= Taken.free(P); }
			if (!bFree) { continue; }
			for (const Box& P : Parts) { Taken.add(P); }
			Written.Add({C.Street, M});
			float Angle = std::atan2(B.y - A.y, B.x - A.x);
			if (FMath::Abs(Angle) > UE_HALF_PI) { Angle -= UE_PI * FMath::Sign(Angle); }
			Pen.TurnedText(ToPen(M), Name, Type, Angle);
		}
	}
}

void FUiAtlas::DrawPlaces(FUiPen& Pen, const FUiBox& Frame, const View& V, const Box& Seen, const FUiMapLook& Look, orbit::ui::Taken& Taken) const
{
	const FUiType Town{EUiFont::Heavy, 30, OrbitStyle::Ink, 3, Of(255, 253, 246, 0.85f)}, Area{EUiFont::Title, 24, Of(44, 48, 44), 3, Of(255, 253, 246, 0.8f)};
	const FUiType Lakes{EUiFont::Strong, 19, Of(24, 72, 100), 2.5f, Of(232, 244, 250, 0.8f)}, Name{EUiFont::Text, 17, Of(32, 34, 32), 2.5f, Of(255, 253, 246, 0.9f)};
	FUiMesh Marks = Pen.Mesh();
	const auto Around = [](FVector2f At, float Wide, float Up, float Down) { return Box{{At.X - Wide / 2, At.Y - Up}, {At.X + Wide / 2, At.Y + Down}}; };
	const bool bFilter = Look.Only != EUiGroup::None;
	const float MarksFrom = bFilter ? 0 : 1.5f / Look.Closer, NamesFrom = bFilter ? 0.9f : 2.2f;
	// The small map is for finding the way: few marks, whole ones, and none on the player.
	const bool bSmall = Look.Closer > 1;
	const float Apart = bSmall ? Look.MarkSize : 0;
	if (bSmall) { Taken.add(Around(ToPen(V.pin), 36, 18, 18)); }

	for (int32 i = 0; i < Places.Num(); ++i)
	{
		const FUiPlace& P = Places[i];
		const bool bChosen = i == Look.Chosen;
		if (!bChosen && !Seen.holds(P.At)) { continue; }
		const FVector2f At = ToPen(V.toScreen(P.At));
		if (P.Group == EUiGroup::Town && !bChosen)
		{
			if (!Look.bNames || (bFilter && V.scale > 0.8f)) { continue; }
			const bool bTown = P.Kind == TEXT("town");
			if (P.Kind == TEXT("road") && V.scale < 0.3f) { continue; }
			const FUiType& Type = P.bWater ? Lakes : bTown ? Town : Area;
			const float Wide = Pen.Width(P.Shown(), Type), High = Pen.T(Type.Px);
			if (!Taken.take(Around(At, Wide + 8, High * 0.55f, High * 0.55f))) { continue; }
			Pen.Text(At + FVector2f(0, High * 0.34f), P.Shown(), Type, EUiAlign::Middle);
			Drawn.Add({At, High * 0.6f, i});
			continue;
		}
		if (!Look.bMarks && !bChosen) { continue; }
		if (!bChosen && (bFilter ? P.Group != Look.Only : V.scale < MarksFrom)) { continue; }
		if (P.Group == EUiGroup::None && !bChosen)
		{
			// Offices, salons and workshops: a dot, and the name when there is much room.
			if (V.scale < 2.8f || bSmall || !Taken.take(Around(At, 10, 5, 5))) { continue; }
			Marks.Disc(At, 4.5f, OrbitStyle::Paper);
			Marks.Disc(At, 3.2f, Signs[0]);
			Drawn.Add({At, 6, i});
		}
		else
		{
			const float R = bChosen ? Look.MarkSize * 1.5f : Look.MarkSize;
			if (bSmall && !Frame.Grown(-R - 2).Holds(At)) { continue; }
			if (!Taken.take(Around(At, (R + Apart) * 2, R + Apart, R + Apart)) && !bChosen) { continue; }
			if (!bChosen) { Mark(Marks, At, R, P.Group); }
			Drawn.Add({At, R, i});
		}
		if (Look.bNames && !bChosen && V.scale >= (P.Group == EUiGroup::None ? 3.6f : NamesFrom))
		{
			const float Wide = FMath::Min(Pen.Width(P.Shown(), Name), Pen.T(230)), Down = Look.MarkSize + Pen.T(17);
			const FVector2f Base = At + FVector2f(0, Down);
			if (Taken.take(Around(Base, Wide + 6, Pen.T(14), Pen.T(5)))) { Pen.Text(Base, P.Shown(), Name, EUiAlign::Middle, Pen.T(230)); }
		}
	}
	if (Places.IsValidIndex(Look.Chosen)) { Mark(Marks, ToPen(V.toScreen(Places[Look.Chosen].At)), Look.MarkSize * 1.5f, Places[Look.Chosen].Group, true); }
	Pen.Draw(Marks);
}

// ---- Signs -------------------------------------------------------------------------------------------------------------------------------

void FUiAtlas::Mark(FUiMesh& Mesh, FVector2f At, float R, EUiGroup Group, bool bChosen)
{
	const FLinearColor Back = bChosen ? OrbitStyle::Plate : Signs[int32(Group)], Front = bChosen ? OrbitStyle::Ink : OrbitStyle::Paper;
	Mesh.Disc(At, R + (bChosen ? 3 : 1.6f), bChosen ? OrbitStyle::Ink : OrbitStyle::Paper);
	Mesh.Disc(At, R, Back);
	const auto Piece = [&](std::initializer_list<FVector2f> Round, FLinearColor C)
	{
		TArray<FVector2f, TInlineAllocator<24>> P;
		for (const FVector2f& Q : Round) { P.Add(At + Q * R); }
		Mesh.Polygon(P, C);
	};
	const auto Block = [&](float X, float Y, float W, float H, FLinearColor C) { Piece({{X, Y}, {X + W, Y}, {X + W, Y + H}, {X, Y + H}}, C); };
	const auto Half = [&](FVector2f Middle, float Wide, float High)                 // half a disc, up when High is negative
	{
		TArray<FVector2f, TInlineAllocator<24>> P;
		for (int32 i = 0; i <= 12; ++i) { const float A = UE_PI * i / 12; P.Add(At + (Middle + FVector2f(FMath::Cos(A) * Wide, FMath::Sin(A) * High)) * R); }
		Mesh.Polygon(P, Front);
	};
	const auto Line = [&](std::initializer_list<FVector2f> Along, float Width)
	{
		TArray<FVector2f, TInlineAllocator<24>> P;
		for (const FVector2f& Q : Along) { P.Add(At + Q * R); }
		Mesh.Stroke(P, Width * R, Front);
	};
	switch (Group)
	{
	case EUiGroup::Food:                                                            // a bowl of rice
		Half({0, 0.02f}, 0.58f, 0.52f);
		Half({0, -0.06f}, 0.42f, -0.36f);
		break;
	case EUiGroup::Shop:                                                            // a bag
		Piece({{-0.42f, -0.14f}, {0.42f, -0.14f}, {0.52f, 0.54f}, {-0.52f, 0.54f}}, Front);
		Line({{-0.22f, -0.1f}, {-0.2f, -0.4f}, {0, -0.54f}, {0.2f, -0.4f}, {0.22f, -0.1f}}, 0.13f);
		break;
	case EUiGroup::Bank:                                                            // columns under a gable
		Piece({{-0.62f, -0.16f}, {0, -0.6f}, {0.62f, -0.16f}}, Front);
		for (const float X : {-0.44f, -0.09f, 0.26f}) { Block(X, -0.08f, 0.18f, 0.42f, Front); }
		Block(-0.58f, 0.38f, 1.16f, 0.16f, Front);
		break;
	case EUiGroup::Faith:                                                           // a dagoba
		Half({0, 0.32f}, 0.46f, -0.56f);
		Block(-0.6f, 0.34f, 1.2f, 0.16f, Front);
		Block(-0.13f, -0.36f, 0.26f, 0.16f, Front);
		Piece({{-0.09f, -0.34f}, {0, -0.8f}, {0.09f, -0.34f}}, Front);
		break;
	case EUiGroup::School:                                                          // an open book
		Piece({{-0.62f, -0.36f}, {-0.05f, -0.2f}, {-0.05f, 0.46f}, {-0.62f, 0.3f}}, Front);
		Piece({{0.62f, -0.36f}, {0.05f, -0.2f}, {0.05f, 0.46f}, {0.62f, 0.3f}}, Front);
		break;
	case EUiGroup::Fuel:                                                            // a pump
		Block(-0.42f, -0.52f, 0.56f, 1.04f, Front);
		Block(-0.31f, -0.4f, 0.34f, 0.28f, Back);
		Line({{0.14f, 0.1f}, {0.32f, 0.1f}, {0.34f, 0.36f}, {0.48f, 0.34f}, {0.48f, -0.16f}, {0.3f, -0.38f}}, 0.11f);
		break;
	case EUiGroup::Bus:                                                             // the front of a bus
		Block(-0.46f, -0.54f, 0.92f, 0.92f, Front);
		Block(-0.34f, -0.38f, 0.68f, 0.38f, Back);
		Block(-0.4f, 0.38f, 0.2f, 0.18f, Front);
		Block(0.2f, 0.38f, 0.2f, 0.18f, Front);
		Block(-0.34f, 0.14f, 0.16f, 0.12f, Back);
		Block(0.18f, 0.14f, 0.16f, 0.12f, Back);
		break;
	case EUiGroup::Health:                                                          // a cross
		Block(-0.15f, -0.5f, 0.3f, 1.0f, Front);
		Block(-0.5f, -0.15f, 1.0f, 0.3f, Front);
		break;
	case EUiGroup::Town:
		Mesh.Ring(At, R * 0.42f, R * 0.2f, Front);
		break;
	default:
		Mesh.Disc(At, R * 0.32f, Front);
		break;
	}
}
