#include "UiStyle.h"

#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "OrbitMap.h"

namespace
{
/** Latin and Sinhala are in the font itself. Tamil comes from another one, for its letters only. */
TSharedRef<FCompositeFont> Family(const TCHAR* Own, const TCHAR* Tamil)
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::Combine(OrbitMap::Folder(), TEXT("ui")));
	const TSharedRef<FCompositeFont> Made = MakeShared<FStandaloneCompositeFont>();
	Made->DefaultTypeface.AppendFont(TEXT("Regular"), Folder / Own, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
	FCompositeSubFont& Sub = Made->SubTypefaces.AddDefaulted_GetRef();
	Sub.Typeface.AppendFont(TEXT("Regular"), Folder / Tamil, EFontHinting::None, EFontLoadingPolicy::LazyLoad);
	Sub.CharacterRanges.Add(FInt32Range(FInt32Range::BoundsType::Inclusive(0x0B80), FInt32Range::BoundsType::Inclusive(0x0BFF)));
	Sub.ScalingFactor = 0.9f;                    // Tamil letters are wide and tall beside these fonts
	return Made;
}
}

FSlateFontInfo OrbitStyle::Font(EUiFont Which, float Px, int32 Outline)
{
	// Never deleted: Unreal's own lists that know them are gone before the end of the program.
	static const TArray<TSharedRef<FCompositeFont>>& Fonts = *new TArray<TSharedRef<FCompositeFont>>{Family(TEXT("Title.ttf"), TEXT("TamilStrong.ttf")),
		Family(TEXT("Heavy.ttf"), TEXT("TamilStrong.ttf")), Family(TEXT("Text.ttf"), TEXT("Tamil.ttf")), Family(TEXT("Strong.ttf"), TEXT("TamilStrong.ttf"))};
	return FSlateFontInfo(Fonts[int32(Which)], Px * 0.75f, TEXT("Regular"), FFontOutlineSettings(Outline));
}
