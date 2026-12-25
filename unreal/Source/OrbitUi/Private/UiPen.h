#pragma once
// Draws one frame of the interface. Everything is painted anew each frame, so there are no widgets to keep in step with the game.
// Places and sizes are pixels at 1920x1080; Slate scales them for the window.

#include "CoreMinimal.h"
#include "Fonts/ShapedTextFwd.h"
#include "Layout/Geometry.h"
#include "Rendering/RenderingCommon.h"
#include "UiStyle.h"

class FSlateWindowElementList;
class FShapedGlyphSequence;
struct FSlateBrush;

struct FUiBox
{
	FVector2f At = FVector2f::ZeroVector, Size = FVector2f::ZeroVector;
	FUiBox() = default;
	FUiBox(float X, float Y, float W, float H) : At(X, Y), Size(W, H) {}
	float Right() const { return At.X + Size.X; }
	float Bottom() const { return At.Y + Size.Y; }
	FVector2f Middle() const { return At + Size * 0.5f; }
	bool Holds(FVector2f P) const { return P.X >= At.X && P.Y >= At.Y && P.X < Right() && P.Y < Bottom(); }
	FUiBox Grown(float By) const { return FUiBox(At.X - By, At.Y - By, Size.X + By * 2, Size.Y + By * 2); }
};

/** How a text looks. */
struct FUiType
{
	EUiFont Font = EUiFont::Text;
	float Px = 22;
	FLinearColor Colour = OrbitStyle::Paper;
	float Halo = 0;                              // pixels of an edge round the letters, so that they can be read on a picture
	FLinearColor HaloColour = OrbitStyle::With(OrbitStyle::Ink, 0.75f);

	FUiType With(FLinearColor C) const { FUiType T = *this; T.Colour = C; return T; }
	FUiType WithHalo(float H, FLinearColor C = OrbitStyle::With(OrbitStyle::Ink, 0.75f)) const { FUiType T = *this; T.Halo = H; T.HaloColour = C; return T; }
};

enum class EUiAlign : uint8 { Left, Middle, Right };

/** Triangles with soft edges, one pixel wide: Slate does not smooth them itself. Points are in the pen's pixels. */
class FUiMesh
{
public:
	explicit FUiMesh(const FGeometry& Geometry, float Alpha);

	void Polygon(TConstArrayView<FVector2f> Round, FLinearColor Colour);              // convex, either way round
	void Disc(FVector2f Middle, float Radius, FLinearColor Colour);
	void Ring(FVector2f Middle, float Radius, float Width, FLinearColor Colour);
	void Stroke(TConstArrayView<FVector2f> Points, float Width, FLinearColor Colour, bool bClosed = false);
	void Triangle(FVector2f A, FVector2f B, FVector2f C, FColor Colour);              // hard edges, for areas that join
	void Shade(const FUiBox& Box, FLinearColor From, FLinearColor To, bool bAcross);
	bool IsEmpty() const { return Indexes.IsEmpty(); }

	/** What the colour is on the screen, with the alpha of the pen. */
	FColor Seen(FLinearColor C) const { C.A *= Alpha; return C.ToFColor(true); }
	SlateIndex Add(FVector2f P, FColor C, FVector2f Uv = FVector2f(0.5f, 0.5f));

	TArray<FSlateVertex> Vertices;
	TArray<SlateIndex> Indexes;
	float Pixel;                                 // one pixel of the screen, in the pen's pixels

private:
	FVector2f Origin;
	float Scale, Alpha;
};

class FUiPen
{
public:
	FUiPen(FSlateWindowElementList& Out, const FGeometry& Geometry, int32& Layer, float TextSize);

	const FVector2f Size;                        // of the whole screen
	const float TextSize;                        // what the player set, 1 to 1.5
	float Alpha = 1;                             // of everything that is drawn from now on

	void Fill(const FUiBox& Box, FLinearColor Colour, float Radius = 0);
	void Frame(const FUiBox& Box, FLinearColor Colour, float Width, float Radius = 0);
	void Picture(const FUiBox& Box, const FSlateBrush& Brush, FLinearColor Tint = FLinearColor::White);

	/** A row of text whose letters stand on `At`. Returns its width. Longer texts than `Most` end with three dots. */
	float Text(FVector2f At, const FString& Text, const FUiType& Type, EUiAlign Align = EUiAlign::Left, float Most = 0);
	float Text(FVector2f At, const FText& Of, const FUiType& Type, EUiAlign Align = EUiAlign::Left, float Most = 0) { return Text(At, Of.ToString(), Type, Align, Most); }
	/** Turned by an angle (radians) round the middle of the text, which is at `At`. */
	void TurnedText(FVector2f At, const FString& Text, const FUiType& Type, float Angle);
	float Width(const FString& Text, const FUiType& Type) const;
	/** The same type in a smaller size when the text would be wider than `Most`, but never below the part `Least` of its size. */
	FUiType Fitted(const FString& Text, FUiType Type, float Most, float Least = 0.7f) const;
	/** Several rows. Returns the height; `Draw` false only measures. */
	float Paragraph(FVector2f At, float Wide, const FString& Text, const FUiType& Type, float RowHeight = 1.4f, bool bDraw = true, EUiAlign Align = EUiAlign::Left);
	/** Pixels that a text of this size takes with the player's own setting. */
	float T(float Px) const { return Px * TextSize; }

	FUiMesh Mesh() const { return FUiMesh(Geometry, Alpha); }
	void Draw(const FUiMesh& Mesh, const FSlateBrush* Picture = nullptr);

	/** Beside a box whose content is higher than the box: how far one has scrolled. */
	void ScrollBar(const FUiBox& Box, float Total, float Scroll);

	void Clip(const FUiBox& Box);
	void Unclip();

	/** The next things are drawn on top of the earlier ones. Without it, a box with round corners and one without have no order. */
	void Up() { ++Layer; }

	FSlateWindowElementList& Out;
	const FGeometry& Geometry;

private:
	FPaintGeometry Place(FVector2f At, FVector2f Of) const;
	TSharedRef<const FShapedGlyphSequence> Shape(const FString& Text, const FUiType& Type) const;
	FString Shortened(const FString& Text, const FUiType& Type, float Most) const;

	int32& Layer;
};
