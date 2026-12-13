#pragma once
// The presentation sidecar (schema-dist presentation.json), for Blueprints and C++: each type's colour group and its
// icon, the defaults a tool may override. A visual aid for drawing the 22 types, not part of the standard; the colour
// itself stays the game's, so no colour value is here: map each of the four group words to a colour of your own. The
// group is a key for drawing, never a classification and never a label. The core (OWPresentation.h) does the work.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWPresentationLibrary.generated.h"

UCLASS()
class ONLYWORLDS_API UOWPresentation : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** A type's colour group, one of GroupOrder's words (blue, green, pink, amber); "" for a word that is not one of the 22 type slugs ("character", as stored). The graph's FOWGraphNode.Family is the same word. Mirrors the Unity SDK's OWPresentation.GroupOf. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Presentation")
	static FString GroupOf(const FString& Type);

	/** A type's icon, a Material Symbols name; "" for a word that is not one of the 22 type slugs. Mirrors the Unity SDK's OWPresentation.IconOf. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Presentation")
	static FString IconOf(const FString& Type);

	/** The four group words in the sidecar's order (colors.order): every type's group is one of them. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Presentation")
	static TArray<FString> GroupOrder();

	/** The 22 type slugs, in the sidecar's order (schema.json's). The core's OWPresentation::Types. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Presentation")
	static TArray<FString> Types();
};
