#pragma once

#include "CoreMinimal.h"

/** How far a new version of the game is. */
enum class EOrbitUpdate : uint8
{
	Off,                                         // this copy does not update itself: it has no helper, because package.sh did not make it
	Current,                                     // nothing new, or not looked yet
	Found,                                       // Act() downloads it
	Loading,                                     // Percent() goes from 0 to 100
	Ready,                                       // Act() installs it: the game ends and starts again
	Failed                                       // Note() says why, Act() tries again
};

/**
 * What the menus show about updates, and the two things a player can do about them. All calls come from the game thread.
 * The work is done by a program of its own inside the app, Contents/Helpers/OrbitUpdater: see docs/unreal-release.md.
 */
class IOrbitUpdates
{
public:
	/** The updater of this game, or null where there is nothing to update: the editor and a tour. The state may be Off. */
	static ORBITUPDATE_API TSharedPtr<IOrbitUpdates> Get();
	/** The version of this game. */
	static ORBITUPDATE_API FString OwnVersion();

	virtual ~IOrbitUpdates() = default;
	virtual EOrbitUpdate State() const = 0;
	virtual FString Version() const = 0;         // of the new one, such as 0.4.0
	virtual float Percent() const = 0;
	virtual FText Note() const = 0;              // what is new, or what went wrong, in one plain sentence
	virtual void Act() = 0;

	/** Whether Later() can still do something: an installation that was asked for goes on. */
	virtual bool MayWait() const { return true; }
	/** Not now: the state is Current until the game starts again or a newer version comes out. A download that runs is stopped, and goes on from there next time. */
	virtual void Later() {}
	/** Megabytes that Act() still has to download. 0 when it is not known. */
	virtual int32 Megabytes() const { return 0; }
};
