#pragma once
// The look: number plate yellow for what is chosen, paper white on ink for the rest. Real type and no boxes round everything.

#include "CoreMinimal.h"
#include "Fonts/SlateFontInfo.h"

enum class EUiFont : uint8
{
	Title,                                       // Stick No Bills: names, numbers, menus
	Heavy,
	Text,                                        // Yaldevi: everything one reads
	Strong
};

namespace OrbitStyle
{
	inline FLinearColor Of(uint8 R, uint8 G, uint8 B, float A = 1) { FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B)); C.A = A; return C; }
	inline FLinearColor With(FLinearColor C, float A) { C.A *= A; return C; }

	inline const FLinearColor Ink = Of(14, 19, 18), Plate = Of(251, 190, 19), Paper = Of(244, 241, 231);
	inline const FLinearColor Faded = Of(244, 241, 231, 0.70f), Line = Of(244, 241, 231, 0.18f);
	inline const FLinearColor Panel = Of(14, 19, 18, 0.88f), Way = Of(104, 38, 128), Bad = Of(214, 72, 52);

	/** `Px` is the height of the letters in pixels at 1920x1080. */
	FSlateFontInfo Font(EUiFont Which, float Px, int32 Outline = 0);
}
