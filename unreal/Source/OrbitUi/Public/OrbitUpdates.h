#pragma once

#include "CoreMinimal.h"

/** How far a new version of the game is. */
enum class EOrbitUpdate : uint8
{
	Off,                                         // this copy does not update itself
	Current,                                     // nothing new, or not looked yet
	Found,                                       // Act() downloads it
	Loading,                                     // Percent() goes from 0 to 100
	Ready,                                       // Act() installs it: the game ends and starts again
	Failed                                       // Note() says why, Act() tries again
};

/** What the menus show about updates. The updater makes one of these and gives it to UOrbitUi::SetUpdates. All calls come from the game thread. */
class IOrbitUpdates
{
public:
	virtual ~IOrbitUpdates() = default;
	virtual EOrbitUpdate State() const = 0;
	virtual FString Version() const = 0;         // of the new one, such as 0.4.0
	virtual float Percent() const = 0;
	virtual FText Note() const = 0;              // what is new, or what went wrong, in one plain sentence
	virtual void Act() = 0;
};
