#pragma once
// One world in Unreal: a UObject around the core's OnlyWorlds::OWWorld, which does the work. Open one with
// UOWLibrary (a world folder or an .owworld file); read its elements as structs with UOWElements (OWModels.h).

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWShareReport.h"
#include "OWWorld.h"

#include <memory>

#include "OWWorldObject.generated.h"

UCLASS(BlueprintType)
class ONLYWORLDS_API UOWWorld : public UObject
{
	GENERATED_BODY()

public:
	/** Takes a world the core read. */
	void SetNative(std::unique_ptr<OnlyWorlds::OWWorld> InWorld);
	/** The core's world, for C++ callers (nullptr before SetNative). */
	OnlyWorlds::OWWorld* Native() const { return World.get(); }

	/** world.json's id. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	FString GetId() const;

	/** world.json's name. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	FString GetWorldName() const;

	/** The folder the world was read from ("" for a world from an .owworld file). */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	FString GetRoot() const;

	/** How many elements the world holds. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	int32 GetElementCount() const;

	/** The ids of the elements of one type ("character"), in the order read; every element's when Type is "". */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	TArray<FString> GetElementIds(const FString& Type) const;

	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	bool HasElement(const FString& Id) const;

	/** An element's type ("character"): its declared type, else its folder's. "" when there is no such element. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	FString GetElementType(const FString& Id) const;

	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	FString GetElementName(const FString& Id) const;

	/** An element's file as JSON, in the folder format's layout. "" when there is no such element. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	FString GetElementJson(const FString& Id) const;

	/** Set a string field of an element; the element is then written in the folder format's form. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool SetStringField(const FString& Id, const FString& Key, const FString& Value);

	/** Set an integer field of an element. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool SetIntField(const FString& Id, const FString& Key, int64 Value);

	/**
	 * Take the element with this id out of the world held in memory, under every type that holds it: no read here
	 * serves it any more, and WriteFolder and PackToFile write it no more. True when one was taken out; false for an id
	 * the world does not hold, and for "". The id is compared as written. Its file on disk stays (WriteFolder adds and
	 * writes, never removes): for a world opened from a folder, also call UOWLibrary::DeleteElementFromFolder with
	 * GetRoot. The core's OWWorld::Remove.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool RemoveElement(const FString& Id);

	/**
	 * Add a new element of Type ("character") to the world held in memory, its body as JSON text; WriteFolder then
	 * writes it under the folder format's file name, and PackToFile packs it. An id the world already holds in the same
	 * type is one element: the new body takes the held one's place and keeps its file. A writer mints no id: give the
	 * body its own (UOWLibrary::NewId mints one). False with Reason, nothing added: no world, Type "", "element: " and
	 * where the text does not parse, a body that is not an object, or one with no id that is a non-empty string. The
	 * core's OWWorld::Add.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool AddElement(const FString& Type, const FString& ElementJson, FString& Reason);

	/**
	 * Set a key of world.json ("name", "description") to a value given as JSON text ("\"Sikelia\"" for a string);
	 * world.json is then written in the folder format's form. False with Reason: no world, Key "", or "value: " and
	 * where the text does not parse. The core's OWWorld::SetInfo.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool SetWorldInfo(const FString& Key, const FString& ValueJson, FString& Reason);

	/** What could not be read, one line each. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	TArray<FString> GetErrors() const;

	/**
	 * Write the world to a folder: every file an edit did not touch keeps the bytes it was read with. With
	 * bOnlyEdited, only the files an edit changed (to write back into the folder it was read from).
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool WriteFolder(const FString& Path, bool bOnlyEdited, FString& Error);

	/** Pack the world as a portable .owworld file (its api block stripped, private records left out, and who wrote
	 * each element left out: the six author fields, unless bIncludeAuthorFields, for a copy of your own folder). A copy
	 * by default, every element file whole; bAsShare packs a file to hand to someone else (folder spec 4.8): elements
	 * marked hidden, every file the reader could not read as one element, and every file under media/ that nothing in the
	 * share names, are left out (Share To File tells which; here the log
	 * does). False, nothing written, when refused: Error says why, as for a list of records not called
	 * records/RECORDS.json as written (the cause, name_case, and the file to rename). */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool PackToFile(const FString& ArchivePath, FString& Error, bool bIncludeAuthorFields = false, bool bAsShare = false);

	/**
	 * Pack the world as an .owworld file made for somebody else: PackToFile with bAsShare, and Report tells what stayed out
	 * of it. False when refused, nothing written: Error says why, and Report is empty.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	bool ShareToFile(const FString& ArchivePath, FOWShareReport& Report, FString& Error);

private:
	std::unique_ptr<OnlyWorlds::OWWorld> World;
};
