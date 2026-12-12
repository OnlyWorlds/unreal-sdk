#pragma once
// The landing profile (schema-dist profiles/landing.md) and the most-linked reading beside it, for Blueprints and C++:
// a world's first picture at a door, read from the graph UOWGraph::Read answers for the visitor, so it holds exactly
// what that reader may see. A real world shows its most-linked Characters, each with what it links; a small world
// shows its gaps, each an invitation to make the world bigger. The core (OWLanding.h) does the work; this is its door.
//
// Structure only, never coordinates: a layout is the drawing tool's (UOWLayout), keyed by id. "The most linked" is
// never "where to start": where a world has a Guide (UOWCharter), the Guide is the start.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWGraphLibrary.h"

#include "OWLandingLibrary.generated.h"

/** LandingOf's options, each a whole number of 1 or more; a value not given (its bHas false) is the default. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWLandingOptions
{
	GENERATED_BODY()

	/** Heads is given: how many clusters at most. Default 5. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Landing")
	bool bHasHeads = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Landing")
	int64 Heads = 0;

	/** Hops is given: how far a head reaches, a step following an edge either way. Default 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Landing")
	bool bHasHops = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Landing")
	int64 Hops = 0;

	/** Size is given: the node count at which the mode turns from gaps to graph. Default 24. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Landing")
	bool bHasSize = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "OnlyWorlds|Landing")
	int64 Size = 0;
};

/** A node a head reaches: its steps from the head (0 for the head itself) and its degree (UOWGraph::DegreeOf's). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWLandingMember
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	int64 Hops = 0;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	int64 Degree = 0;
};

/** One head and what joins it: the head first, then by hops, then by degree (highest first), then by id in code point order. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWLandingCluster
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Head;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	TArray<FOWLandingMember> Members;
};

/** One gap: Kind is orphan (degree 0), near_orphan (degree 1), no_place (a Character whose location names no Location node) or nobody_here (a Location no Character's location names). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWLandingGap
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Kind;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Id;
};

/** What LandingOf answers: the core's OWWorldLanding. Both parts are always read; Mode says which a door draws first. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWWorldLanding
{
	GENERATED_BODY()

	/** "gaps" when the graph has fewer nodes than Size, "graph" otherwise. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Mode;

	/** The size the mode was read at. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	int64 Size = 0;

	/** In the heads' order: the Characters with an edge and not known-of, most linked first, ties by id in code point order. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	TArray<FOWLandingCluster> Clusters;

	/** The nodes no head reaches, by degree (highest first), then by id. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	TArray<FOWGraphDegree> Unclustered;

	/** In the kinds' order (orphan, near_orphan, no_place, nobody_here), then by id; a node can carry several. A known-of node is never one. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	TArray<FOWLandingGap> Gaps;
};

/** One of the most linked: its id, its name as the graph holds it, its degree. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWLinked
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Id;

	/** The node holds a name that is a text: Name is it. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	bool bHasName = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	int64 Degree = 0;
};

/** One type's most linked, highest first, ties by id in code point order. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWMostLinkedType
{
	GENERATED_BODY()

	/** The type as stored. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	FString Type;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	TArray<FOWLinked> Elements;
};

/** What MostLinkedOf answers: the core's OWMostLinked. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWMostLinked
{
	GENERATED_BODY()

	/** The count per type it was read at. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	int64 PerType = 0;

	/** By type, the types in code point order; a type with nothing to pick is left out. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Landing")
	TArray<FOWMostLinkedType> ByType;
};

/**
 * A world's first picture and its most linked, over a graph UOWGraph::Read answered for the reader. A refusal is a
 * false return and the option's name as Reason (heads, hops, size; per_type), nothing read.
 */
UCLASS()
class ONLYWORLDS_API UOWLanding : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * The landing profile's landingOf. Degree counts every edge, in or out, once at each node it touches (a mirror pair
	 * is two edges, a link to itself counts once). Heads: the Characters with at least one edge and not known-of, most
	 * linked first, the first Heads. A node within Hops steps of a head joins the head it is fewest steps from, a tie
	 * going to the higher-ranked head. Gaps read only a Character's location edge to a Location node, so a place the
	 * reader may not see reads as none. False, Reason the first option below 1 in the order heads, hops, size. Pure.
	 * Mirrors the Unity SDK's OWLanding.Of; the core's OWLanding::LandingOf.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Landing", meta = (AutoCreateRefTerm = "Options"))
	static bool LandingOf(const FOWWorldGraph& Graph, const FOWLandingOptions& Options, FOWWorldLanding& Landing, FString& Reason);

	/**
	 * The most linked elements of each type: for each type, its nodes by degree, highest first, ties by id, at most
	 * PerType of each (3 when bHasPerType is false): a few of every type, never one ranking. A node of degree 0 and a
	 * known-of node are never picked. False, Reason "per_type", for a PerType below 1 or past 2^53 - 1. Pure. Mirrors
	 * the Unity SDK's OWMostLinked.Of; the core's OWLanding::MostLinkedOf.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Landing")
	static bool MostLinkedOf(const FOWWorldGraph& Graph, bool bHasPerType, int64 PerType, FOWMostLinked& MostLinked, FString& Reason);
};
