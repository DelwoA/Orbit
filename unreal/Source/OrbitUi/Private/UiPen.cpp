#include "UiPen.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Internationalization/BreakIterator.h"
#include "Rendering/DrawElements.h"

// ---- Shapes ------------------------------------------------------------------------------------------------------------------------------

FUiMesh::FUiMesh(const FGeometry& Geometry, float InAlpha)
{
	Scale = Geometry.GetAccumulatedRenderTransform().TransformVector(FVector2f(1, 0)).X;
	Origin = Geometry.GetAccumulatedRenderTransform().TransformPoint(FVector2f::ZeroVector);
	Alpha = InAlpha;
	Pixel = Scale > 0 ? 1 / Scale : 1;
}

SlateIndex FUiMesh::Add(FVector2f P, FColor C, FVector2f Uv)
{
	FSlateVertex& V = Vertices.AddZeroed_GetRef();
	V.Position = Origin + P * Scale;
	V.Color = C;
	V.TexCoords[0] = Uv.X;
	V.TexCoords[1] = Uv.Y;
	V.TexCoords[2] = V.TexCoords[3] = 1;
	V.MaterialTexCoords = Uv;
	return SlateIndex(Vertices.Num() - 1);
}

void FUiMesh::Triangle(FVector2f A, FVector2f B, FVector2f C, FColor Colour)
{
	const SlateIndex At = Add(A, Colour);
	Add(B, Colour);
	Add(C, Colour);
	Indexes.Append({At, At + 1, At + 2});
}

void FUiMesh::Shade(const FUiBox& Box, FLinearColor From, FLinearColor To, bool bAcross)
{
	// Many steps with a smooth curve: with only two ends one sees where the shade starts.
	constexpr int32 Steps = 24;
	for (int32 i = 0; i <= Steps; ++i)
	{
		const float T = float(i) / Steps;
		FLinearColor C = FMath::Lerp(From, To, T);
		C.A = FMath::Lerp(From.A, To.A, FMath::SmoothStep(0.0f, 1.0f, T));
		const SlateIndex At = Add(bAcross ? FVector2f(Box.At.X + Box.Size.X * T, Box.At.Y) : FVector2f(Box.At.X, Box.At.Y + Box.Size.Y * T), Seen(C));
		Add(bAcross ? FVector2f(Box.At.X + Box.Size.X * T, Box.Bottom()) : FVector2f(Box.Right(), Box.At.Y + Box.Size.Y * T), Seen(C));
		if (i < Steps) { Indexes.Append({At, At + 1, At + 2, At + 2, At + 1, At + 3}); }
	}
}

void FUiMesh::Polygon(TConstArrayView<FVector2f> Round, FLinearColor Colour)
{
	const int32 N = Round.Num();
	if (N < 3) { return; }
	float Area = 0;
	for (int32 i = 0; i < N; ++i) { Area += FVector2f::CrossProduct(Round[i], Round[(i + 1) % N]); }
	const float Way = Area > 0 ? 1.0f : -1.0f;
	const FColor Full = Seen(Colour);
	FColor None = Full;
	None.A = 0;
	const SlateIndex First = SlateIndex(Vertices.Num());
	for (int32 i = 0; i < N; ++i)
	{
		const FVector2f In = (Round[i] - Round[(i + N - 1) % N]).GetSafeNormal(), Next = (Round[(i + 1) % N] - Round[i]).GetSafeNormal();
		const FVector2f Mean = (FVector2f(In.Y, -In.X) + FVector2f(Next.Y, -Next.X)) * 0.5f * Way;
		const FVector2f Out = Mean / FMath::Max(Mean.SizeSquared(), 0.25f) * (Pixel * 0.5f);
		Add(Round[i] - Out, Full);
		Add(Round[i] + Out, None);
	}
	for (int32 i = 0; i < N; ++i)
	{
		const SlateIndex A = First + i * 2, B = First + ((i + 1) % N) * 2;
		if (i > 0 && i < N - 1) { Indexes.Append({First, A, B}); }
		Indexes.Append({A, A + 1, B, B, A + 1, B + 1});
	}
}

void FUiMesh::Disc(FVector2f Middle, float Radius, FLinearColor Colour)
{
	TArray<FVector2f, TInlineAllocator<64>> Round;
	const int32 N = FMath::Clamp(int32(FMath::Sqrt(Radius / Pixel) * 7), 12, 64);
	for (int32 i = 0; i < N; ++i)
	{
		const float A = UE_TWO_PI * i / N;
		Round.Add(Middle + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
	}
	Polygon(Round, Colour);
}

void FUiMesh::Ring(FVector2f Middle, float Radius, float Width, FLinearColor Colour)
{
	TArray<FVector2f, TInlineAllocator<64>> Round;
	const int32 N = FMath::Clamp(int32(FMath::Sqrt(Radius / Pixel) * 7), 16, 64);
	for (int32 i = 0; i < N; ++i)
	{
		const float A = UE_TWO_PI * i / N;
		Round.Add(Middle + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radius);
	}
	Stroke(Round, Width, Colour, true);
}

void FUiMesh::Stroke(TConstArrayView<FVector2f> P, float Width, FLinearColor Colour, bool bClosed)
{
	const int32 N = P.Num();
	if (N < 2) { return; }
	// A line thinner than a pixel is drawn one pixel wide and fainter.
	if (Width < Pixel) { Colour.A *= Width / Pixel; Width = Pixel; }
	const FColor Full = Seen(Colour);
	FColor None = Full;
	None.A = 0;
	const float In = FMath::Max(Width * 0.5f - Pixel * 0.5f, 0.0f), Out = Width * 0.5f + Pixel * 0.5f;
	const SlateIndex First = SlateIndex(Vertices.Num());
	for (int32 i = 0; i < N; ++i)
	{
		const bool bStart = !bClosed && i == 0, bEnd = !bClosed && i == N - 1;
		const FVector2f Before = bStart ? FVector2f::ZeroVector : (P[i] - P[(i + N - 1) % N]).GetSafeNormal();
		const FVector2f After = bEnd ? FVector2f::ZeroVector : (P[(i + 1) % N] - P[i]).GetSafeNormal();
		const FVector2f A = bStart ? After : Before, B = bEnd ? Before : After;
		const FVector2f Mean = (FVector2f(-A.Y, A.X) + FVector2f(-B.Y, B.X)) * 0.5f;
		const FVector2f Side = Mean / FMath::Max(Mean.SizeSquared(), 0.3f);           // longer at a corner, but never a spike
		Add(P[i] - Side * Out, None);
		Add(P[i] - Side * In, Full);
		Add(P[i] + Side * In, Full);
		Add(P[i] + Side * Out, None);
	}
	for (int32 i = 0; i < (bClosed ? N : N - 1); ++i)
	{
		const SlateIndex A = First + i * 4, B = First + ((i + 1) % N) * 4;
		for (SlateIndex k = 0; k < 3; ++k) { Indexes.Append({A + k, A + k + 1, B + k, B + k, A + k + 1, B + k + 1}); }
	}
}

// ---- Letters -----------------------------------------------------------------------------------------------------------------------------

namespace
{
struct FShapeKey
{
	FString Text;
	uint8 Font;
	int32 Size, Halo;                            // in thousandths of a pixel, in pixels of the screen
	bool operator==(const FShapeKey& O) const { return Font == O.Font && Size == O.Size && Halo == O.Halo && Text.Equals(O.Text, ESearchCase::CaseSensitive); }
	friend uint32 GetTypeHash(const FShapeKey& K) { return HashCombineFast(FCrc::StrCrc32(*K.Text), HashCombineFast(uint32(K.Size), uint32(K.Font) * 31 + uint32(K.Halo))); }
};
struct FShaped { FShapedGlyphSequenceRef Glyphs; uint64 Used; };

/** Shaping Sinhala costs time, and most texts stay the same from frame to frame. */
TMap<FShapeKey, FShaped>& Shaped() { static TMap<FShapeKey, FShaped>* All = new TMap<FShapeKey, FShaped>(); return *All; }
}

TSharedRef<const FShapedGlyphSequence> FUiPen::Shape(const FString& Text, const FUiType& Type) const
{
	const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
	const float Px = Type.Px * TextSize;
	const FShapeKey Key{Text, uint8(Type.Font), FMath::RoundToInt32(Px * Scale * 1000), Type.Halo > 0 ? FMath::Max(1, FMath::RoundToInt32(Type.Halo * Scale)) : 0};
	TMap<FShapeKey, FShaped>& All = Shaped();
	if (FShaped* Found = All.Find(Key))
	{
		if (!Found->Glyphs->IsDirty()) { Found->Used = GFrameCounter; return Found->Glyphs; }
	}
	if (All.Num() > 1500)
	{
		for (auto It = All.CreateIterator(); It; ++It) { if (GFrameCounter - It->Value.Used > 120) { It.RemoveCurrent(); } }
	}
	// Slate multiplies the edge with the scale of the font, so the scale goes into the size of the letters here.
	const FSlateFontInfo Font = OrbitStyle::Font(Type.Font, Px * Scale, Key.Halo);
	const FShapedGlyphSequenceRef Made = FSlateApplication::Get().GetRenderer()->GetFontCache()->ShapeBidirectionalText(Text, Font, 1.0f, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::FullShaping);
	if (FShaped* Old = All.Find(Key)) { Old->Glyphs = Made; Old->Used = GFrameCounter; }
	else { All.Add(Key, {Made, GFrameCounter}); }
	return Made;
}

FUiPen::FUiPen(FSlateWindowElementList& InOut, const FGeometry& InGeometry, int32& InLayer, float InTextSize)
	: Size(InGeometry.GetLocalSize()), TextSize(InTextSize), Out(InOut), Geometry(InGeometry), Layer(InLayer)
{
}

FPaintGeometry FUiPen::Place(FVector2f At, FVector2f Of) const
{
	return Geometry.ToPaintGeometry(Of, FSlateLayoutTransform(At));
}

float FUiPen::Width(const FString& Text, const FUiType& Type) const
{
	return Text.IsEmpty() ? 0 : Shape(Text, Type)->GetMeasuredWidth() / Geometry.GetAccumulatedLayoutTransform().GetScale();
}

FUiType FUiPen::Fitted(const FString& Text, FUiType Type, float Most, float Least) const
{
	if (const float Wide = Width(Text, Type); Wide > Most && Wide > 0) { Type.Px *= FMath::Max(Most / Wide * 0.995f, Least); }
	return Type;
}

void FUiPen::ScrollBar(const FUiBox& Box, float Total, float Scroll)
{
	if (Total <= Box.Size.Y) { return; }
	const float Long = Box.Size.Y * Box.Size.Y / Total;
	Fill(FUiBox(Box.Right() + T(10), Box.At.Y + (Box.Size.Y - Long) * Scroll / (Total - Box.Size.Y), 3, Long), OrbitStyle::With(OrbitStyle::Paper, 0.5f), 1.5f);
}

FString FUiPen::Shortened(const FString& Text, const FUiType& Type, float Most) const
{
	if (Most <= 0 || Width(Text, Type) <= Most) { return Text; }
	// Between whole letters: a Sinhala vowel sign never stands without its consonant.
	const TSharedRef<IBreakIterator> Letters = FBreakIterator::CreateCharacterBoundaryIterator();
	Letters->SetString(Text);
	TArray<int32> Ends;
	for (int32 At = Letters->MoveToNext(); At != INDEX_NONE; At = Letters->MoveToNext()) { Ends.Add(At); }
	int32 Low = 0, High = Ends.Num();
	while (Low < High)
	{
		const int32 Mid = (Low + High) / 2;
		if (Width(Text.Left(Ends[Mid]).TrimEnd() + TEXT("\u2026"), Type) <= Most) { Low = Mid + 1; }
		else { High = Mid; }
	}
	return Low > 0 ? Text.Left(Ends[Low - 1]).TrimEnd() + TEXT("\u2026") : FString();
}

float FUiPen::Text(FVector2f At, const FString& Whole, const FUiType& Type, EUiAlign Align, float Most)
{
	const FString Text = Shortened(Whole, Type, Most);
	if (Text.IsEmpty()) { return 0; }
	const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
	const TSharedRef<const FShapedGlyphSequence> Glyphs = Shape(Text, Type);
	const float Wide = Glyphs->GetMeasuredWidth() / Scale, High = Glyphs->GetMaxTextHeight() / Scale;
	const float Ascent = (Glyphs->GetMaxTextHeight() + Glyphs->GetTextBaseline()) / Scale;
	const float X = Align == EUiAlign::Left ? At.X : Align == EUiAlign::Right ? At.X - Wide : At.X - Wide / 2;
	const FLinearColor Colour = OrbitStyle::With(Type.Colour, Alpha), Halo = OrbitStyle::With(Type.HaloColour, Alpha * Type.Colour.A);
	FSlateDrawElement::MakeShapedText(Out, Layer, Place(FVector2f(X, At.Y - Ascent), FVector2f(Wide, High)), ConstCastSharedRef<FShapedGlyphSequence>(Glyphs), ESlateDrawEffect::None, Colour, Halo);
	return Wide;
}

void FUiPen::TurnedText(FVector2f At, const FString& Text, const FUiType& Type, float Angle)
{
	if (Text.IsEmpty()) { return; }
	const float Scale = Geometry.GetAccumulatedLayoutTransform().GetScale();
	const TSharedRef<const FShapedGlyphSequence> Glyphs = Shape(Text, Type);
	const FVector2f Of(Glyphs->GetMeasuredWidth() / Scale, Glyphs->GetMaxTextHeight() / Scale);
	const float Ascent = (Glyphs->GetMaxTextHeight() + Glyphs->GetTextBaseline()) / Scale;
	// The middle of small letters, not of the whole line height, lies on the road.
	const FVector2f Pin(Of.X / 2, Ascent - Type.Px * TextSize * 0.30f);
	const FLinearColor Colour = OrbitStyle::With(Type.Colour, Alpha), Halo = OrbitStyle::With(Type.HaloColour, Alpha * Type.Colour.A);
	FSlateDrawElement::MakeRotatedShapedText(Out, Layer, Place(At - Pin, Of), ConstCastSharedRef<FShapedGlyphSequence>(Glyphs), ESlateDrawEffect::None, Colour, Halo, Angle, TOptional<FVector2f>(Pin), FSlateDrawElement::RelativeToElement);
}

float FUiPen::Paragraph(FVector2f At, float Wide, const FString& Whole, const FUiType& Type, float RowHeight, bool bDraw, EUiAlign Align)
{
	const float Row = Type.Px * TextSize * RowHeight;
	const float X = Align == EUiAlign::Left ? At.X : Align == EUiAlign::Middle ? At.X + Wide / 2 : At.X + Wide;
	float Y = At.Y;
	TArray<FString> Lines;
	Whole.ParseIntoArrayLines(Lines, false);
	const TSharedRef<IBreakIterator> Breaks = FBreakIterator::CreateLineBreakIterator();
	const auto Put = [&](const FString& Of)
	{
		Y += Row;
		if (bDraw) { Text(FVector2f(X, Y - Row * 0.28f), Of, Type, Align, Wide); }
	};
	for (const FString& L : Lines)
	{
		if (L.IsEmpty()) { Y += Row * 0.5f; continue; }
		Breaks->SetString(L);
		int32 Start = 0, End = 0;
		for (int32 Next = Breaks->MoveToNext(); Next != INDEX_NONE; Next = Breaks->MoveToNext())
		{
			if (End > Start && Width(L.Mid(Start, Next - Start).TrimEnd(), Type) > Wide)
			{
				Put(L.Mid(Start, End - Start).TrimEnd());
				Start = End;
			}
			End = Next;
		}
		if (Start < L.Len()) { Put(L.Mid(Start).TrimEnd()); }
	}
	return Y - At.Y;
}

// ---- Boxes and pictures ------------------------------------------------------------------------------------------------------------------

static const FSlateBrush* White()
{
	static const FSlateBrush* Brush = FCoreStyle::Get().GetBrush("WhiteBrush");
	return Brush;
}

void FUiPen::Fill(const FUiBox& Box, FLinearColor Colour, float Radius)
{
	if (Radius <= 0)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Place(Box.At, Box.Size), White(), ESlateDrawEffect::None, OrbitStyle::With(Colour, Alpha));
		return;
	}
	const FSlateRoundedBoxBrush Brush(FLinearColor::White, Radius);
	FSlateDrawElement::MakeBox(Out, Layer, Place(Box.At, Box.Size), &Brush, ESlateDrawEffect::None, OrbitStyle::With(Colour, Alpha));
}

void FUiPen::Frame(const FUiBox& Box, FLinearColor Colour, float Width, float Radius)
{
	// The tint fills the inside, the edge has its own colour.
	const FSlateRoundedBoxBrush Brush(FLinearColor::Transparent, Radius, OrbitStyle::With(Colour, Alpha), Width);
	FSlateDrawElement::MakeBox(Out, Layer, Place(Box.At, Box.Size), &Brush, ESlateDrawEffect::None, FLinearColor::Transparent);
}

void FUiPen::Picture(const FUiBox& Box, const FSlateBrush& Brush, FLinearColor Tint)
{
	FSlateDrawElement::MakeBox(Out, Layer, Place(Box.At, Box.Size), &Brush, ESlateDrawEffect::None, OrbitStyle::With(Tint, Alpha));
}

void FUiPen::Draw(const FUiMesh& Mesh, const FSlateBrush* Picture)
{
	if (Mesh.IsEmpty()) { return; }
	const FSlateResourceHandle Handle = Picture ? FSlateApplication::Get().GetRenderer()->GetResourceHandle(*Picture) : FSlateResourceHandle();
	FSlateDrawElement::MakeCustomVerts(Out, Layer, Handle, Mesh.Vertices, Mesh.Indexes, nullptr, 0, 1);
}

void FUiPen::Clip(const FUiBox& Box)
{
	Out.PushClip(FSlateClippingZone(Place(Box.At, Box.Size)));
}

void FUiPen::Unclip()
{
	Out.PopClip();
}
