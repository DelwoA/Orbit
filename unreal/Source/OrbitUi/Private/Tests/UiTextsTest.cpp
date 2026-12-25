#include "Misc/AutomationTest.h"
#include "UiTexts.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUiTextsTest, "Orbit.Ui.Texts", EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FUiTextsTest::RunTest(const FString&)
{
	const FString Before = OrbitTexts::Language();
	const FText New = TXT("title_new", "New game");
	OrbitTexts::SetLanguage(TEXT("si"));
	const FString Sinhala = New.ToString();
	TestFalse(TEXT("Sinhala is not English"), Sinhala == TEXT("New game"));
	OrbitTexts::SetLanguage(TEXT("ta"));
	TestFalse(TEXT("Tamil is neither"), New.ToString() == Sinhala || New.ToString() == TEXT("New game"));
	// Unreal keeps the old text when the new language brings none.
	OrbitTexts::SetLanguage(TEXT("en"));
	TestEqual(TEXT("back in English"), New.ToString(), FString(TEXT("New game")));
	OrbitTexts::SetLanguage(Before);
	return true;
}

#endif
