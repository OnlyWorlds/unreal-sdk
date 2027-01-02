#pragma once
// Opening a world, for Blueprints and C++: a world folder, or an .owworld file held to every reader rule of the folder
// format (section 4.7); packing a folder, and an element deleted from one. The core does the work; this is its door.

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "OWShareReport.h"

#include "OWLibrary.generated.h"

class UOWWorld;

/** What a reader made of an .owworld file. */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWArchiveVerdict
{
	GENERATED_BODY()

	/** True when the file is a world every conforming reader opens. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	bool bAccepted = false;

	/** A refusal's one cause, from the folder format's list ("name_case", "unsafe_path", ...); "" when accepted. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString Reason;

	/** What was found, in words. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString Message;

	/**
	 * For a "not_a_world" whose world.json is there but cannot be read, what is wrong with it: "too_deep" (nested past
	 * 200) or "not_json". "" on every other refusal (no world.json, one that is JSON but no object, one with no id) and
	 * when accepted. Read this, never the message.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString WorldFault;

	/** The world's id, when accepted. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString WorldId;
};

/** What a reader made of the one-file world export onlyworlds.com hands an owner ("Export world"). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWExportVerdict
{
	GENERATED_BODY()

	/** True when the file is a world export and its world was read. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	bool bAccepted = false;

	/**
	 * A refusal's one cause: "no_file", "not_json" (not JSON, or JSON but no object), "too_deep" (nested past 200,
	 * counted from the file's top), "not_an_export" (a format other than onlyworlds-world-export, or no elements object: a
	 * world with none carries an empty one) or "no_world_id".
	 * "" when accepted. Read this, never the message.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString Reason;

	/** What was found, in words. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString Message;

	/** The world's id, when accepted. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString WorldId;

	/** The version of the OnlyWorlds standard the elements follow ("00.34.01"), as the file says it: information,
	 * never checked. "" when the file gives none. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString SchemaVersion;

	/** When the owner downloaded it (ISO 8601), as the file says it; "" when it gives none. */
	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString ExportedAt;
};

/** What kind of credential a key is, by its prefix. */
UENUM(BlueprintType)
enum class EOWKeyKind : uint8
{
	/** No key. */
	None,
	/** A key of no known shape, sent as a world key is. */
	Unknown,
	/** ow_w_: a world key that writes. */
	Write,
	/** ow_r_: a world key that reads. */
	Read,
	/** ow_a_: an account token. */
	Account,
	/** Ten ASCII digits: a legacy key. */
	Legacy,
};

/** One extension the server takes a file with, and its kind (.jpeg is jpg, .yml yaml). */
USTRUCT(BlueprintType)
struct ONLYWORLDS_API FOWFileExtension
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString Extension;

	UPROPERTY(BlueprintReadOnly, Category = "OnlyWorlds")
	FString Kind;
};

UCLASS()
class ONLYWORLDS_API UOWLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Open a world folder (the folder holding world.json). A relative path is taken from the project's folder.
	 * nullptr, with Error set, when there is no world there, and when the folder holds world.json, elements/ or spatial/
	 * in another case and not as written (Elements/, World.JSON): those names are read as written, so the world would
	 * read as empty, and Error names the cause, name_case, and both spellings. No link inside the folder is followed (a
	 * symbolic link, a Windows junction): each is named in GetErrors, and a world.json that is one is refused, the cause
	 * link. The folder itself may be a link.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static UOWWorld* OpenWorldFolder(const FString& Path, FString& Error);

	/** Open an .owworld file. nullptr when a reader refuses it; the verdict says why. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static UOWWorld* OpenWorldFile(const FString& Path, FOWArchiveVerdict& Verdict);

	/**
	 * Open the one-file world export onlyworlds.com hands an owner from their world's page (a .json file whose format
	 * is onlyworlds-world-export). A relative path is taken from the project's folder. The world opens as a world folder
	 * does, local and with no folder (GetRoot is ""): an element with no id, or whose id another element holds, is
	 * skipped and named in GetErrors, and so is a whole group whose key is none of the 22 types;
	 * WriteFolder writes it as a world folder. nullptr when the file is refused; the verdict says why.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static UOWWorld* OpenWorldExport(const FString& Path, FOWExportVerdict& Verdict);

	/** Hold an .owworld file to the reader rules without keeping the world. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static FOWArchiveVerdict CheckWorldFile(const FString& Path);

	/** Pack a world folder as a portable .owworld file (its api block stripped, private records left out, and who wrote
	 * each element left out: the six author fields, unless bIncludeAuthorFields, for a copy of your own folder). A copy
	 * by default, every element file whole; bAsShare packs a file to hand to someone else (folder spec 4.8): elements
	 * marked hidden, every file the reader could not read as one element, and every file under media/ that nothing in the
	 * share names, are left out (Share World Folder tells which; here
	 * the log does). A folder with a link inside
	 * it (a symbolic link, a Windows junction) where a file or folder would be packed is refused, nothing written, and
	 * Error names the cause, link, and its path. So is one whose list of records is not called records/RECORDS.json as
	 * written (records/records.json): nothing would say which are private. Error names the cause, name_case, and the file
	 * to rename. */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static bool PackWorldFolder(const FString& Folder, const FString& ArchivePath, FString& Error,
		bool bIncludeAuthorFields = false, bool bAsShare = false);

	/**
	 * Pack a world folder as an .owworld file made for somebody else: PackWorldFolder with bAsShare, and Report tells what
	 * stayed out of it. False when refused, nothing written: Error says why, and Report is empty.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static bool ShareWorldFolder(const FString& Folder, const FString& ArchivePath, FOWShareReport& Report, FString& Error);

	/**
	 * Remove the element with this id from the world folder on disk (the folder holding world.json; a relative path is
	 * taken from the project's folder), wherever in it the element sits: every file holding Id as its body's id,
	 * compared as written, in every type folder, since an element's type may have changed since it was written. Only
	 * what OpenWorldFolder reads from is searched (a type folder under elements/, the four under spatial/, a .json file
	 * in lower case not starting with a dot) and no link is followed, so nothing else is removed: world.json, media/ and
	 * every other file stay, and nothing outside the folder is touched.
	 * A world opened from this folder still holds the element: UOWWorld::RemoveElement takes it out of memory.
	 * True when a file was removed. False with Error "" when no file holds the id (a second delete), or there is no
	 * folder. False with Error set, nothing removed: an empty Folder or Id, a folder holding world.json, elements/ or
	 * spatial/ in another case (name_case, both spellings named) or a world.json that is a link (link). False with Error
	 * naming the file when one could not be removed. The core's OWWorld::DeleteElement.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static bool DeleteElementFromFolder(const FString& Folder, const FString& Id, FString& Error);

	/**
	 * A new element id as the standard mints one: a UUIDv7 in its lowercase 8-4-4-4-12 form, carrying the clock's Unix
	 * milliseconds. For an element made in a Blueprint before it is written: give it to AddElement, or to the elements
	 * of one BulkWrite that link to each other (a create with no id gets one minted by the client). Callable, not pure:
	 * each call mints a new one. Ids sort by creation only roughly (never order elements by id; created_at is creation
	 * order). The core's OWId::NewId.
	 */
	UFUNCTION(BlueprintCallable, Category = "OnlyWorlds")
	static FString NewId();

	/** A key's kind by its prefix: ow_w_ Write, ow_r_ Read, ow_a_ Account, ten ASCII digits Legacy, "" None, anything else Unknown. The core's OWClient::KindOf; the TypeScript SDK's detectKeyKind. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	static EOWKeyKind KeyKindOf(const FString& Key);

	/** True for a known-of stub (its known_of is the JSON true), never a whole element: a body read over the API, as JSON text. Absent, false, any other value, or text that is no object: false. A write refuses a stub. The core's OWClient::IsKnownOf. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	static bool IsKnownOfJson(const FString& ElementJson);

	/** The kind a file name's extension gives, read as the server reads it: the last path part, what follows its last dot (which must have something before it), trimmed and lower-cased. "" when there is none or the server takes no file with it (svg, gif, docx). The core's OWMedia::FileKindOf; the TypeScript SDK's fileKindOf. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	static FString FileKindOf(const FString& Name);

	/** Every extension the server takes a file with and its kind, in the TypeScript SDK's FILE_EXTENSIONS order: for a file picker. The core's OWMedia::FileExtensions. */
	UFUNCTION(BlueprintPure, Category = "OnlyWorlds")
	static TArray<FOWFileExtension> FileExtensions();
};
