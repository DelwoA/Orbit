#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/** Small files that must survive a crash in the middle of writing: options and saves. */
namespace OrbitFiles
{
	/** The folder for options and saves; another one with -saves=<folder>, for tests. */
	FString Folder();

	/** Writes to a file beside it first. What was there before stays as <name>.before, unless it was broken. */
	bool Write(const FString& Path, const TSharedRef<FJsonObject>& Data);

	enum class EVerdict : uint8 { Good, Damaged, Newer };

	/** Reads a file. When it is missing, cut short or damaged, the one before; null when that is no better.
	 *  A file from a newer Orbit is whole: the one before must not stand in for it, or the next save would push it out. */
	TSharedPtr<FJsonObject> Read(const FString& Path, TFunctionRef<EVerdict(const FJsonObject&)> Judge);

	/** Whether there is something at all, readable or not. */
	bool Exists(const FString& Path);

	void Remove(const FString& Path);
}
