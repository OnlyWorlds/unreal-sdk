#pragma once
// An edit session on Blueprints: a UObject around the core's OnlyWorlds::OWEdit (OWEdit.h), which does the work. Begin
// it on an element right after reading it, change fields on it, and commit it with the CommitEdit node
// (OWClientNodes.h): only the fields that changed are patched.
//
// A patch replaces every key it sends, so sending a whole element read an hour ago undoes whatever anyone else wrote
// in that hour. The session keeps the element as read and compares: a changed key, an added key and a key cleared to
// null go; the server's own keys, an untouched extension field and a text field moved between null and "" do not; the
// read's left_out_seal rides along with any patch that sends something. Numbers compare by value (180 and 180.0 are one),
// objects and lists deep.
//
// To edit through a struct (FOWCharacter and the rest), write the struct back with Get<Type>Json and lay it over the
// held element with MergeJson: the struct holds no extension and no seal, and the merge keeps both, so only the
// fields the struct really changed are sent.
//
// Keep the edit in a variable for as long as the graph works on it: nothing else keeps it from the garbage collector.

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "OWEdit.h"

#include <memory>

#include "OWEditObject.generated.h"

UCLASS(BlueprintType)
class ONLYWORLDS_API UOWEdit : public UObject
{
	GENERATED_BODY()

public:
	/**
	 * Start a session on an element as read (a read node's Json, or UOWWorld::GetElementJson), right after reading it:
	 * what it holds now is what a commit compares against. Edit is always made; false with Reason when ElementJson is
	 * not JSON text, not a JSON object, or a known-of stub (known_of true: its empty fields are not the element's, so
	 * read the element whole first). A refused session builds an empty patch, and its commit answers the refusal,
	 * nothing sent.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	static bool BeginEdit(const FString& ElementJson, UOWEdit*& Edit, FString& Reason);

	/** Set a field to a string ("" is the field unset, as the server stores it). */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void SetString(const FString& Key, const FString& Value);

	/** Set a field to a whole number. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void SetInt(const FString& Key, int64 Value);

	/** Set a field to a number (a NaN or an infinity is refused by name when the commit sends it). */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void SetNumber(const FString& Key, double Value);

	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void SetBool(const FString& Key, bool Value);

	/** Set a single link field to an element's id; "" clears it (null). */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void SetLink(const FString& Key, const FString& Id);

	/** Set a link list field to these ids, the whole list (a patch replaces a list whole). */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit", meta = (AutoCreateRefTerm = "Ids"))
	void SetIds(const FString& Key, const TArray<FString>& Ids);

	/** Clear a field: it is sent as an explicit null (a text field's null reaches the wire as ""). */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void ClearField(const FString& Key);

	/** Set a field to any JSON value, given as JSON text (an object, a list of numbers). False with Reason, nothing changed, when it is not JSON text. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	bool SetJson(const FString& Key, const FString& ValueJson, FString& Reason);

	/**
	 * Lay a struct's JSON (Get<Type>Json) over the element, as MergeElementJson does: each key the struct sets lands in
	 * place, every other key (the extensions, the seal, the server's stamps) is kept, and where the struct's value is
	 * unset and the element's is unset or absent, or both are the same number, the element's is kept. So an unchanged
	 * struct changes nothing. False with Reason, nothing changed: text that is not a JSON object, or a different id.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	bool MergeJson(const FString& StructJson, FString& Reason);

	/** The element as it is now, as JSON text. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Edit")
	FString GetElementJson() const;

	/** What a commit would send, as JSON text: "{}" when nothing changed or the session was refused. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Edit")
	FString BuildPatchJson() const;

	/** True when at least one field would be sent. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Edit")
	bool HasChanges() const;

	/** The names of the fields a commit would send, in the element's order (the seal left out: it rides along). */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Edit")
	TArray<FString> GetChangedFields() const;

	/** The element's id as read, else "". */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Edit")
	FString GetId() const;

	/** Why BeginEdit refused the element, else "". */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds|Edit")
	FString GetError() const;

	/** Take the element as it is now as the new start, dropping what was pending. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds|Edit")
	void Rebase();

	/** The core's session, for C++ callers (nullptr before BeginEdit made it). */
	OnlyWorlds::OWEdit* Native() const { return Session.get(); }

private:
	/** Sets a key on the element unless the session was refused (a refused session's element is not an object). */
	void Put(const FString& Key, OnlyWorlds::OWJsonValue Value);

	std::unique_ptr<OnlyWorlds::OWEdit> Session;
	/** Why BeginEdit refused text that is not JSON (the core never saw it); "" otherwise. */
	FString NotJson;
};
