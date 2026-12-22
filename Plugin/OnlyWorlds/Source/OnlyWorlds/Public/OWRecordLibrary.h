#pragma once
// The record profile (schema-dist profiles/record.md), for Blueprints and C++: the runs of a game a world's Characters
// took part in (a battle, a crossing, a match), kept in the world they live in. A run is an Event carrying the mark
// x_record ({tool, played_at, version?, seed?, outcome?, seats?}); who took part is the Event's characters alone; a
// Narrative that lists the Event in events and names a Character as protagonist or narrator is that Character's story
// of it. A Character's experience is the list RecordsOf reads, never a field on the Character. The core (OWRecord.h)
// does the work; this is its door, over an opened world (its elements as served) or a list of elements as JSON text.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWRecordLibrary.generated.h"

class UOWWorld;

/** One seat of a record's mark: a Character's id and the seat in the game's own words. Decoration, never who took part. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWRecordSeat
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Character;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Seat;
};

/** A record's mark as read: the two required members as written, each optional one with its bHas (false when null or missing). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWRecordMark
{
	GENERATED_BODY()

	/** The game's id, the tools list's form: a to z, 0 to 9 and -, 1 to 32. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Tool;

	/** When the run was played, real time, as written (YYYY-MM-DDTHH:MM:SS, an optional fraction, then an offset or none). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString PlayedAt;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasVersion = false;

	/** The engine's version; with the seed it fixes the engine's dice, not what a setup or a person chose. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Version;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasSeed = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Seed;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasOutcome = false;

	/** One lowercase word the game chose, 1 to 24 letters a to z. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Outcome;

	/** In the order written. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	TArray<FOWRecordSeat> Seats;
};

/** One Character's story of a record: As is protagonist (about them), narrator (told by them) or both. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWRecordStory
{
	GENERATED_BODY()

	/** The Narrative's id. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Id;

	/** As served; "" when it has none. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString As;
};

/** One record of a Character: the run's Event, its mark, this Character's seat and their stories of it. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWCharacterRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString EventId;

	/** As served; "" when it has none. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString EventName;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Tool;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString PlayedAt;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasVersion = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Version;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasSeed = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Seed;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasOutcome = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Outcome;

	/** The mark names a seat for this Character: Seat is it. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	bool bHasSeat = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	FString Seat;

	/** In code point order of their ids. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Record")
	TArray<FOWRecordStory> Stories;
};

/** A Character's records, and the mark on one Event. Pure: nothing is stored or written. */
UCLASS()
class ONLYWORLDS_API UOWRecords : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * A Character's records in an opened world (the profile's recordsOf), over its elements as served: every Event whose
	 * mark reads, not still proposed, whose characters list names CharacterId, each with the Narratives, not still
	 * proposed, whose events list names the Event and whose protagonist or narrator (or both) is the Character. Newest
	 * first by played_at read as an instant to the millisecond (never compared as text), a tie by the Event's id in code
	 * point order. A seat for a Character the Event does not list makes no record. An id no record names reads an empty
	 * list. False, Reason "no world", when World is none. Mirrors the Unity SDK's OWRecord.Of; the core's
	 * OWRecord::RecordsOf.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Record")
	static bool RecordsOf(const UOWWorld* World, const FString& CharacterId, TArray<FOWCharacterRecord>& Records, FString& Reason);

	/**
	 * The same over a world's elements as JSON text, a list of element bodies as this reader is served them (each with
	 * its type). False with Reason for text that is not JSON ("elements: " and where it fails) and for a value that is
	 * not a list (the core's sentence).
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Record")
	static bool RecordsOfJson(const FString& ElementsJson, const FString& CharacterId, TArray<FOWCharacterRecord>& Records,
		FString& Reason);

	/**
	 * The mark on one element of an opened world (the profile's recordMarkOf): true when the element is an Event whose
	 * x_record has the profile's shape. A broken writer never shows as a record: a value that is no object, a missing or
	 * malformed tool or played_at, or an optional member of the wrong kind is no mark; so is a mark on any element but an
	 * Event, and an id the world does not hold. Mirrors the Unity SDK's OWRecord.MarkOf; the core's OWRecord::MarkOf.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Record")
	static bool RecordMarkOf(const UOWWorld* World, const FString& ElementId, FOWRecordMark& Mark);
};
