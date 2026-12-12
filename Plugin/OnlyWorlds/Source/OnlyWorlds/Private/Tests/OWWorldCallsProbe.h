#pragma once
// A listener for the account world nodes' tests (OWWorldCallsTests.cpp): a UObject whose UFUNCTIONs a node's OnSuccess
// and OnFailure are bound to with AddDynamic, as a graph's async node binds its custom events to them, each answer
// counted and kept. A test's own class: nothing else uses it.

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWSignInNodes.h"

#include "OWWorldCallsProbe.generated.h"

UCLASS(Transient)
class UOWWorldCallsProbe : public UObject
{
	GENERATED_BODY()

public:
	int32 Successes = 0;
	int32 Failures = 0;

	// The last answer's pins, whichever delegate gave it.
	FOWAccountWorldCreated Created;
	TArray<FOWAccountWorld> Worlds;
	FOWApiError Error;

	int32 Answers() const { return Successes + Failures; }

	void Watch(UOWClientCreateAccountWorld* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWWorldCallsProbe::CreatedSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWWorldCallsProbe::CreatedFailed);
	}

	void Watch(UOWClientListAccountWorlds* Node)
	{
		Node->OnSuccess.AddDynamic(this, &UOWWorldCallsProbe::ListSucceeded);
		Node->OnFailure.AddDynamic(this, &UOWWorldCallsProbe::ListFailed);
	}

	UFUNCTION()
	void CreatedSucceeded(const FOWAccountWorldCreated& InWorld, const FOWApiError& InError)
	{
		++Successes;
		Created = InWorld;
		Error = InError;
	}

	UFUNCTION()
	void CreatedFailed(const FOWAccountWorldCreated& InWorld, const FOWApiError& InError)
	{
		++Failures;
		Created = InWorld;
		Error = InError;
	}

	UFUNCTION()
	void ListSucceeded(const TArray<FOWAccountWorld>& InWorlds, const FOWApiError& InError)
	{
		++Successes;
		Worlds = InWorlds;
		Error = InError;
	}

	UFUNCTION()
	void ListFailed(const TArray<FOWAccountWorld>& InWorlds, const FOWApiError& InError)
	{
		++Failures;
		Worlds = InWorlds;
		Error = InError;
	}
};
