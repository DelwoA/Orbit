#pragma once
// What all screens share: the widget that paints them, the rows of a menu, and the signs of keys and buttons.

#include "CoreMinimal.h"
#include "UiInput.h"
#include "UiPen.h"
#include "Widgets/SLeafWidget.h"

class AOrbitVehicle;
class UOrbitUi;

/** Covers the whole window and paints whatever UOrbitUi has open. */
class SOrbitUi : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SOrbitUi) {}
	SLATE_END_ARGS()
	void Construct(const FArguments& Args, UOrbitUi* InUi);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1, 1); }
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyChar(const FGeometry& Geometry, const FCharacterEvent& Event) override;
	virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override;

	mutable FGeometry Seen;

private:
	TWeakObjectPtr<UOrbitUi> Ui;
};

class FUiScreen
{
public:
	explicit FUiScreen(UOrbitUi& InUi) : Ui(InUi) {}
	virtual ~FUiScreen() = default;
	virtual FName Name() const = 0;
	virtual void Paint(FUiPen& Pen) = 0;
	virtual void Step(float Seconds) {}
	virtual void Act(EUiAct What) {}
	virtual void Mouse(const FUiMouse& What) {}
	virtual void Typed(TCHAR Letter) {}
	/** Letter keys write, they do not choose. */
	virtual bool Typing() const { return false; }
	/** WASD and the left stick move something; only the arrows and the cross choose. */
	virtual bool Flies() const { return false; }
	/** The world stands still behind it. */
	virtual bool Pauses() const { return true; }
	virtual bool ShowsCursor() const { return true; }
	/** From the console, for pictures. */
	virtual void Take(const FString& Argument) {}
	virtual void Closed() {}

	float Age = 0;                               // seconds since it opened
	/** 0 when it opens, 1 a moment later. */
	float Opening() const { const float T = FMath::Clamp(Age / 0.18f, 0.0f, 1.0f); return 1 - FMath::Cube(1 - T); }

protected:
	UOrbitUi& Ui;
};

/** One row of a menu. Which functions are set says what it is. */
struct FUiRow
{
	FText Label;
	FText Hint;                                  // explains the chosen row at the bottom of the screen
	TFunction<void()> Press;

	TArray<FText> Names;                         // one of several, left and right change it
	TFunction<int32()> Get;
	TFunction<void(int32)> Put;

	float Least = 0, Most = 1, Step = 0.05f;     // a number on a line
	TFunction<float()> Read;
	TFunction<void(float)> Write;
	TFunction<FText(float)> Say;

	bool bGap = false;                           // some room above it
	bool bOff = false;                           // cannot be chosen now
};

/** Rows below each other. One is chosen, on a yellow plate, by arrows, the pad or the mouse. */
class FUiRows
{
public:
	TArray<FUiRow> Rows;
	int32 At = 0;
	bool bBig = false;                           // the title and the pause menu

	void Paint(FUiPen& Pen, const FUiBox& Box, bool bActive = true);
	/** False when the rows do not use it. */
	bool Act(EUiAct What);
	bool Mouse(const FUiMouse& What);
	const FUiRow* Chosen() const { return Rows.IsValidIndex(At) ? &Rows[At] : nullptr; }
	float RowHeight(const FUiPen& Pen) const { return FMath::CeilToFloat(Pen.T(bBig ? 44.0f : 32.0f) * 1.5f); }
	float Height(const FUiPen& Pen) const;

private:
	void Move(int32 By);
	void Change(FUiRow& Row, int32 By);
	struct FPlace { FUiBox Box, Value; };
	TArray<FPlace> Places;                       // where they were painted last
	FUiBox Frame;
	float Scroll = 0, Total = 0;
	int32 Dragged = -1;
	float Glide = -1;                            // the plate slides to the chosen row
};

/** The signs of keys. */
namespace UiKeys
{
	/** Draws the key with its middle at the height of small letters on `At`. Returns the width. */
	float Paint(FUiPen& Pen, FVector2f At, const FKey& Key, EUiPad Pad, float Px = 20);
	float Width(FUiPen& Pen, const FKey& Key, float Px = 20);
	FText Name(const FKey& Key);

	/** The key or button for a meaning on screens. */
	FKey For(EUiAct What, bool bPad);

	struct FHelp { FKey Key; FText Does; };
	/** A row of keys and what they do, from the left. */
	void Help(FUiPen& Pen, FVector2f At, TConstArrayView<FHelp> Of, EUiPad Pad);
	float HelpWidth(FUiPen& Pen, TConstArrayView<FHelp> Of);
}

/** What both maps show of the player. */
namespace UiMarks
{
	/** `Turn` in radians, 0 to the right. With `bCone` one sees where they look. */
	void Player(FUiMesh& Mesh, FVector2f At, float Turn, float Size, bool bCone);
	void Goal(FUiMesh& Mesh, FVector2f At, float Size);
	void Vehicle(FUiMesh& Mesh, FVector2f At, float Size);
	FVector PlaceOf(const AOrbitVehicle* Vehicle);
}

/** The shade and the big name that all menus have in common. Returns the box for what comes below the name. `bWhole` darkens the rest of the screen too. */
FUiBox PaintSide(FUiPen& Pen, const FText& Name, float Opening, float Wide = 560, bool bWhole = false);

// One function for each screen; the classes are in the files.
TSharedRef<FUiScreen> MakeTitle(UOrbitUi& Ui);
TSharedRef<FUiScreen> MakePause(UOrbitUi& Ui);
TSharedRef<FUiScreen> MakeSlots(UOrbitUi& Ui);
TSharedRef<FUiScreen> MakeCredits(UOrbitUi& Ui);
TSharedRef<FUiScreen> MakeOptions(UOrbitUi& Ui);
TSharedRef<FUiScreen> MakeMap(UOrbitUi& Ui);
TSharedRef<FUiScreen> MakePhoto(UOrbitUi& Ui);
