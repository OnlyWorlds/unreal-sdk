#pragma once
// A listener for the edit session's, the draught's and the raw request's tests (OWEditNodesTests.cpp): a UObject whose
// UFUNCTIONs a node's OnSuccess and OnFailure are bound to with AddDynamic, as a graph's async node binds its custom
// events to them, each answer counted and kept. A test's own class: nothing else uses it.

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWClientNodes.h"

#include "OWEditNodesProbe.generated.h"

UCLASS(Transient)
class UOWEditNodesProbe : public UObject
{
	GENERATED_BODY()

public:
	int32 Successes = 0;
	int32 Failures = 0;

	// The last answer's pins, whichever delegate gave it.
	FString Json;
	int32 Status = 0;
	FOWApiError Error;

	int32 Answers() const { return Successes + Failures; }

	void Watch(UOWClientWrite* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWEditNodesProbe::JsonSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWEditNodesProbe::JsonFailed);
	}

	void Watch(UOWClientRead* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWEditNodesProbe::JsonSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWEditNodesProbe::JsonFailed);
	}

	void Watch(UOWClientRequest* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWEditNodesProbe::RequestSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWEditNodesProbe::RequestFailed);
	}

	UFUNCTION()
	void JsonSucceeded(const FString& InJson, const FOWApiError& InError)
	{
		++Successes;
		Json = InJson;
		Error = InError;
	}

	UFUNCTION()
	void JsonFailed(const FString& InJson, const FOWApiError& InError)
	{
		++Failures;
		Json = InJson;
		Error = InError;
	}

	UFUNCTION()
	void RequestSucceeded(const FString& InJson, int32 InStatus, const FOWApiError& InError)
	{
		++Successes;
		Json = InJson;
		Status = InStatus;
		Error = InError;
	}

	UFUNCTION()
	void RequestFailed(const FString& InJson, int32 InStatus, const FOWApiError& InError)
	{
		++Failures;
		Json = InJson;
		Status = InStatus;
		Error = InError;
	}
};
