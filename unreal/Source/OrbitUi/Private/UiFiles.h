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

	/** Reads a file. When it is missing, cut short or `Good` refuses it, the one before; null when that is no better. */
	TSharedPtr<FJsonObject> Read(const FString& Path, TFunctionRef<bool(const FJsonObject&)> Good);

	/** Whether there is something at all, readable or not. */
	bool Exists(const FString& Path);

	void Remove(const FString& Path);
}
