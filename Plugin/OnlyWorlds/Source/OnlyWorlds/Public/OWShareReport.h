#pragma once
// What a share left out, for whoever makes it: the answer of Share World Folder and Share To File.

#include "CoreMinimal.h"

#include "OWShareReport.generated.h"

/**
 * The files of a world a share left out, each by its path inside the world ("elements/character/ana--0000ab01.json"). Show
 * it to whoever makes the share; the share itself holds none of it.
 */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWShareReport
{
	GENERATED_BODY()

	/** The hidden elements' files. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	TArray<FString> HiddenLeftOut;

	/**
	 * Files under elements/ and spatial/ that the reader does not serve as an element (a file cut short, a note, one in a
	 * deeper folder), or whose id another file holds too: files to mend or move, to have them in the share.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	TArray<FString> UnreadLeftOut;

	/** Files under media/ that nothing in the share names. Write a picture's path into the element it belongs to, to have it there. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	TArray<FString> MediaLeftOut;
};
