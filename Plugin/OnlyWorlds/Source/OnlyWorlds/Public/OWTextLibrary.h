#pragma once
// The profiles' one comparison and one order, for Blueprints and C++: names compared and sorted as every profile reader
// here compares and sorts them (the room, names, lens, charter, report and map-space readers among them). The core
// (OWText.h) does the work. Parity with the TypeScript SDK's trimAndFold and byCodePoint and the Unity SDK's OWText.
//
// Names as the profiles order them: by TrimAndFold(name) in code point order (CompareByCodePoint), ties by id in the
// same order. The fold is for comparing, never for showing or storing.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWTextLibrary.generated.h"

/** The profiles' trim and fold, and their order. */
UCLASS()
class ONLYWORLDS_API UOWText : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * A text trimmed and without regard to case, as the profiles define it: Unicode's White_Space removed at both ends
	 * (nothing inside touched), then simple case folding by Unicode 15.1, with no normalization first. A byte order
	 * mark and a zero width space stay. For comparing, never for showing. The core's OWText::TrimAndFold.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Text")
	static FString TrimAndFold(const FString& Text);

	/**
	 * Two texts compared by code point, the order every profile names (never by UTF-16 unit, which puts a letter beyond
	 * U+FFFF before U+FF5A, and never by a locale's collation): negative when A comes first, positive when B does, 0
	 * when they are equal; a text that is a prefix of the other comes first. The core's OWText::CompareByCodePoint.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Text")
	static int32 CompareByCodePoint(const FString& A, const FString& B);
};
