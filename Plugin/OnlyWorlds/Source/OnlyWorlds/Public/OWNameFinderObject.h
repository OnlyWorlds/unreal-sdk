#pragma once
// Element names found in prose, on Blueprints: a UObject around the core's OnlyWorlds::OWNameFinder (OWNameFinder.h),
// which does the work. Make one from a world's names once, then Find in each text: a line of dialogue, a quest log, a
// tooltip. It finds and never writes: what the game does with a found name (a hover, a link the player follows) is the
// game's. A rule of the TypeScript SDK (nameFinder) and the Python package (name_finder), not of the standard.
//
// Start and End count the FString's characters (UTF-16 units, as Mid and Find count them), so
// Text.Mid(Start, End - Start) is the name as the text writes it, whatever letters come before it.
//
// Keep the finder in a variable for as long as the graph uses it: nothing else keeps it from the garbage collector.

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWNameFinder.h"

#include <memory>

#include "OWNameFinderObject.generated.h"

class UOWWorld;

/** How a name is compared with the text. None is refused: there is no default, so a finder never gets the other rule by a pin left unset. */
UENUM(BlueprintType)
enum class EOWNameCase : uint8
{
	/** Refused: choose Exact or Folded. */
	None = 0,
	/** As written: another case is another word. */
	Exact = 1,
	/** By simple case folding (Unicode 15.1): CONSUL holds the name Consul; a sharp s is never two letters. */
	Folded = 2,
};

/** One name found in a text. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWNameFound
{
	GENERATED_BODY()

	/** The index of the name's first character: the FString's UTF-16 units, as Mid counts them. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	int32 Start = 0;

	/** The index just past the name's last character, in the same units. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	int32 End = 0;

	/** The name as the text writes it: Text.Mid(Start, End - Start). Under Folded, its case may differ from the element's. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	FString Name;

	/** The id of the element the name belongs to. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	FString ElementId;

	/** The element's place in the list the finder was made from (the world's elements of the types asked, in its order, or the JSON list). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	int32 Element = 0;
};

/** A name two or more elements hold: Find answers nothing for it, and this says that it is there. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWNameShared
{
	GENERATED_BODY()

	/** As the finder compares it: trimmed of white space, folded under Folded. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	FString Name;

	/** The elements that hold it, two at least, in the order given. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Names")
	TArray<FString> ElementIds;
};

UCLASS(BlueprintType)
class ONLYWORLDS_API UOWNameFinder : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * A finder of the names of an opened world's elements, as served, of Types ("character", "location"; empty: every
	 * type), in the world's order. NameFields are the fields an element is found by, each value a text (one name) or a
	 * list (its texts are names; anything else in it is passed over); empty is name alone, and {name, x_aliases} finds
	 * an element by its aliases too. Finder is always made; false when it holds a mistake (GetError says which: no
	 * world, a NameCase of None), and then it finds nothing.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Names", meta = (AutoCreateRefTerm = "Types,NameFields"))
	static bool MakeNameFinder(const UOWWorld* World, const TArray<FString>& Types, EOWNameCase NameCase,
		const TArray<FString>& NameFields, UOWNameFinder*& Finder);

	/**
	 * The same over a JSON list of element bodies (a list read over the API), each an object with a non-empty text id.
	 * False when the text is not JSON or the list is a mistake (not a list, an element that is not an object or has no
	 * id); GetError says which.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Names", meta = (AutoCreateRefTerm = "NameFields"))
	static bool MakeNameFinderFromJson(const FString& ElementsJson, EOWNameCase NameCase, const TArray<FString>& NameFields,
		UOWNameFinder*& Finder);

	/**
	 * Every name found in Text, in order, none overlapping. A whole name only: the character on each side is not a
	 * letter, a combining mark, a decimal digit or an underscore, in any script, so "Kira's" holds Kira and "Kiran" does
	 * not. A name is three characters at least. Where several start at one place, the longest is taken ("Iron Gate"
	 * over "Iron"). A name two elements share is never answered (GetShared lists it). Nothing is read inside an
	 * address, a Markdown link, a web address or an autolink; with bMarkdown, nor inside code, an HTML tag or a
	 * reference definition. Text is compared as written, with no Unicode normalisation.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Names")
	TArray<FOWNameFound> Find(const FString& Text, bool bMarkdown) const;

	/** Every name two or more elements hold, in the order each was first met. A name too short to be looked for is not here. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Names")
	TArray<FOWNameShared> GetShared() const;

	/** "" unless the finder was made from a mistake. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Names")
	FString GetError() const;

	/** The core's finder, for C++ callers (nullptr before a Make). */
	const OnlyWorlds::OWNameFinder* Native() const { return Core.get(); }

private:
	static UOWNameFinder* Make(const OnlyWorlds::OWJsonValue& Elements, EOWNameCase NameCase, const TArray<FString>& NameFields);

	std::unique_ptr<OnlyWorlds::OWNameFinder> Core;
	// Each element's id, by its place in the list the finder was made from.
	TArray<FString> Ids;
	// A mistake caught before the core saw the call (no world, text that is not JSON); the core's own otherwise.
	FString Mistake;
};
