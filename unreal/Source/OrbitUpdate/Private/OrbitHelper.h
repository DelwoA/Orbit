#pragma once

#include "CoreMinimal.h"

/** The program OrbitUpdater, which works beside the game. One at a time. */
class FOrbitHelper
{
public:
	~FOrbitHelper() { Stop(); }

	/** The words go to the program as they are, without a shell. `bGently`: it gives way to the game. */
	bool Start(const FString& Program, const TArray<FString>& Words, bool bGently);
	/** True once, when it has ended by itself. The answer is -1 when it crashed or was killed. */
	bool HasEnded(int32& Answer);
	/** Ends it now. All it writes is made to survive that. */
	void Stop();
	/** From now on it goes on alone, also when the game ends. */
	void LetGo() { Process = 0; }
	bool IsRunning() const { return Process > 0; }

private:
	int32 Process = 0;
};

/** What macOS knows about this app and this Mac. */
namespace OrbitMac
{
FString App();                                   // the path of Orbit.app, or empty when the game does not run from an app
FString Info(const TCHAR* Key);                  // a text from its Info.plist
TArray<FString> InfoList(const TCHAR* Key);
FString Chip();                                  // such as Apple M2 Pro
/** A window before the game has any. True when the first button was pressed. */
bool Ask(const FText& Title, const FText& Text, const FText& First, const FText& Second);
}
