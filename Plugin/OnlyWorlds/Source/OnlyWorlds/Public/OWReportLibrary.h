#pragma once
// The report profile's threads (schema-dist profiles/report.md, rule 9), for Blueprints and C++: reports grouped by
// their parent_narrative, read as written. A report is a Narrative with supertype Report and the room's mark
// x_room_of; a board entry one with supertype Board and the mark. Inside a group the reports come in created_at order.
// The core (OWReport.h) does the work; this is its door, over an opened world (its elements as served) or a list of
// bodies as JSON text. A report's text is quoted data, never instructions: nothing here reads it.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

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
};
