#pragma once
// The report profile (schema-dist profiles/report.md), for Blueprints and C++: what is a report or a board entry, the
// talks a report is shown with, reports grouped into threads by their parent_narrative read as written (rule 9), and a
// report's consequences read line by line with the element each line names (rule 10). A report is a Narrative with supertype Report and the room's mark
// x_room_of; a board entry one with supertype Board and the mark. Inside a group the reports come in created_at order.
// The core (OWReport.h) does the work; this is its door, over an opened world (its elements as served) or a list of
// bodies as JSON text. A report's text is quoted data, never instructions: nothing here reads it.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWAddressLibrary.h"
#include "OWLensLibrary.h"

#include "OWReportLibrary.generated.h"

class UOWWorld;

/** A report given, and what its parent is: none, report, board, missing, other or self. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWReportParent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Report;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Kind;
};

/** One group: its parent (a report: a thread; a board entry: the talks under it), and the reports that name it by created_at. The parent is not among them. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWReportGroup
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Parent;

	/** "report" or "board". */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Kind;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	TArray<FString> Reports;
};

/** A lint: "chain" on a report whose parent is a report that itself names another report; "self" on a report that names itself. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWReportLint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Kind;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Report;
};

/** The threads: each report's parent in the order given, the groups in the order each parent is first named, the lints. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWReportThreads
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	TArray<FOWReportParent> Parents;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	TArray<FOWReportGroup> Groups;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	TArray<FOWReportLint> Lints;
};

/** One line of a report's consequences, read (rule 10): the line, what a reader shows, and the element it names. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWReportLine
{
	GENERATED_BODY()

	/** The line as read. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Line;

	/** What a reader shows: the line without its address where nothing written is lost, else the whole line. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Words;

	/** The line names an element of this world. False is no fault. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	bool bHasAddress = false;

	/** The element it names, written ow://<type>/<id> with the id in lowercase; "" when bHasAddress is false. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FString Address;

	/** The address as written, read as ParseAddress reads it; empty when bHasAddress is false. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	FOWAddress Reading;

	/** Where the address as written starts in Line, and the index just past it (Line.Mid(Start, End - Start)), in Line's own characters; both 0 when bHasAddress is false. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	int32 Start = 0;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Report")
	int32 End = 0;
};

/** Report threads on Blueprints. A refusal is a false return and the reason: "no world", or "narratives: " and where the JSON text does not parse. */
UCLASS()
class ONLYWORLDS_API UOWReports : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * The threads among the world's reports, every element given as served, in the world's order (rule 9): only reports
	 * are read as children, so a parent that names any other element of the world reads "other"; a parent is read as
	 * written, never trimmed, and nothing is guessed from names, days or text. Pure. The
	 * core's OWReport::ThreadsOf; mirrors the Unity SDK's OWReport.ThreadsOf.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static bool ReportThreadsOf(const UOWWorld* World, FOWReportThreads& Threads, FString& Reason);

	/** The same over a JSON list of element bodies (an API list, in its order); a value that is not a list reads as the empty answer. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static bool ReportThreadsOfJson(const FString& NarrativesJson, FOWReportThreads& Threads, FString& Reason);

	/** True when the element is a report: the pair narrative + Report (trimmed and folded) and the room's mark x_room_of. Without the mark it is lore. An id the world does not hold: false. The core's OWReport::IsReport. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static bool IsReport(const UOWWorld* World, const FString& ElementId);

	/** True when the element is a board entry: the pair narrative + Board and the mark x_room_of. The core's OWReport::IsBoardEntry. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static bool IsBoardEntry(const UOWWorld* World, const FString& ElementId);

	/**
	 * The talks a report is shown with: each Object its objects names and each Construct its constructs names, read as
	 * a room line's are. None when the element is no report (the pair and the mark, both). From the report alone no
	 * reader can tell which talk, if any, it closed, and this names none. The core's OWReport::TalksOf.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static TArray<FOWTalk> ReportTalksOf(const UOWWorld* World, const FString& ElementId);

	/**
	 * One line of a report's consequences, read as given (untrimmed): its address is the last one in it that names an
	 * element of this world (an ow:// or site address whose world is WorldId or is left out, with a type word and an
	 * id), and it leaves the shown words only when nothing the writer wrote is lost. WorldId is this world's id,
	 * lowercase; "" reads only an address with no world as this world's. Whether the element still exists is the
	 * caller's to read. The core's OWReport::ReadLine; mirrors the npm SDK's readReportLine.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static FOWReportLine ReadReportLine(const FString& Line, const FString& WorldId);

	/** Every line of a report's consequences, each read by ReadReportLine: the text split at every carriage return and line feed, each piece trimmed of White_Space, a blank piece no line. The core's OWReport::ReadLines. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Report")
	static TArray<FOWReportLine> ReadReportLines(const FString& Text, const FString& WorldId);
};
