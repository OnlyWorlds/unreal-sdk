#pragma once
// The strand profile (schema-dist profiles/strand.md), for Blueprints and C++: a world in miniature, one story read
// off four links the standard already has. The World's mark x_strand names the story (a Narrative), one of its events
// and one of that Event's locations; the hero is the story's protagonist, and where the hero is now is the hero's
// location. The core (OWStrand.h) does the work; this is its door over an opened world, read as one lens reader sees
// it. A front door's strand as served rides on FOWReadingAids (UOWCharter::ReadingAidsOf) as JSON text, which
// ServedStrand reads into the same struct, never recomputed.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWLensLibrary.h"

#include "OWStrandLibrary.generated.h"

class UOWWorld;

/** A filled strand slot: the element's id, the kind the slot holds (narrative, event, location, character), and its name as the reader is served it ("" when it has none). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWStrandSlot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FString Id;

	/** The standard's lowercase word for the kind: now holds a location. Fetch the id by it. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FString Type;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FString Name;
};

/** The strand: five slots, each with its bHas (an empty slot is what there is to make next, never an error), and whether then and now are one place. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWWorldStrand
{
	GENERATED_BODY()

	/** The story: the Narrative the mark names. With none, every slot is empty. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bHasNarrative = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FOWStrandSlot Narrative;

	/** The happening: the Event the mark names, when it is in the story's events. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bHasEvent = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FOWStrandSlot Event;

	/** The place, then: the Location the mark names, when it is in the event's locations. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bHasLocation = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FOWStrandSlot Location;

	/** The hero: the story's protagonist. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bHasCharacter = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FOWStrandSlot Character;

	/** The place, now: the hero's location. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bHasNow = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	FOWStrandSlot Now;

	/** Then and now are both filled: bSame says whether with one id (ids, never names). */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bHasSame = false;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds|Strand")
	bool bSame = false;
};

/**
 * The world's strand on Blueprints. A refusal is a false return and the reason: "no world", or the core's sentence for
 * a caller's mistake.
 */
UCLASS()
class ONLYWORLDS_API UOWStrand : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * The world's strand as the reader sees it (the profile's strandOf): the mark read from the world's world.json
	 * (x_strand, as stored), its elements as served, the hidden mark read from each body, through the lens reader's own
	 * view. bOpen: the world is open to anyone (only then does a Public reader read anything of it), the World's
	 * public_read, as on UOWCharter::CharterOf. A held world (UOWWorldCache::GetHeldWorld) keeps no x_strand, so its
	 * strand is empty: read a front door's (ReadingAidsOf) or open the world's folder. Pure. The core's
	 * OWStrand::StrandOf; mirrors the Unity SDK's OWStrand.Of.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Strand")
	static bool StrandOf(const UOWWorld* World, const FOWLensReader& Reader, bool bOpen, FOWWorldStrand& Strand, FString& Reason);

	/**
	 * A strand as a server serves it, read into its slots, never recomputed: StrandJson is FOWReadingAids.StrandJson (a
	 * front door's reading_aids.strand), or any {narrative, event, location, character, now, same} object as JSON text.
	 * A slot that is not an object with a string id reads empty, a name that is not a string "", a missing type the kind
	 * the slot holds (a server from before slots carried one), and same a bool or empty. False, and an empty strand,
	 * when there is none: "" (bHasStrand false), text that is not JSON, null or anything not an object. Pure. The core's
	 * OWStrand::Served.
	 */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Strand")
	static bool ServedStrand(const FString& StrandJson, FOWWorldStrand& Strand);
};
