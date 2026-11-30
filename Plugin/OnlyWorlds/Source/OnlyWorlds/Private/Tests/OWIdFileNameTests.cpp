// A new element's id is checked as <id>.json, whatever its name (folder spec section 3.2, schema-dist serial 150),
// through the plugin's UOWWorld::WriteFolder: a world built here in memory with one character, written to a scratch
// folder. The id "con" named Bob would be the file bob--con.json, and is refused all the same, since con.json is a
// Windows device name; the refusal is the core's, in the TypeScript SDK's words, and nothing is written. An id that is
// one plain file name is written at its short name. The core's suite holds every case of the dist's case files
// (tests/test_unsafe_id_cases.cpp); this test watches the one that moved, as a game meets it.

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

#include "OWJson.h"
#include "OWWorld.h"
#include "OWWorldObject.h"
#include "OWTestPaths.h"

#include <memory>
#include <string>

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace
{
	using OnlyWorlds::OWJsonValue;

	constexpr EAutomationTestFlags OWTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	// A world holding one new character with this id and name.
	UOWWorld* IdWorld(const std::string& Id, const std::string& Name)
	{
		const std::string World = "{\"id\": \"0191f3a2-7c4e-7b1a-9d2e-3f4a5b6c7d8e\", \"name\": \"W\"}";
		std::unique_ptr<OnlyWorlds::OWWorld> Native =
			OnlyWorlds::OWWorld::FromFiles({{"world.json", OnlyWorlds::OWBytes(World.begin(), World.end())}});
		OWJsonValue Body = OWJsonValue::Object();
		Body.Set("id", OWJsonValue::String(Id));
		Body.Set("type", OWJsonValue::String("character"));
		Body.Set("name", OWJsonValue::String(Name));
		Native->Add("character", std::move(Body));
		UOWWorld* Out = NewObject<UOWWorld>(GetTransientPackage());
		Out->SetNative(std::move(Native));
		return Out;
	}

	// Every file under a folder (none when it is not there).
	int32 FileCount(const FString& Root)
	{
		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(Found, *Root, TEXT("*"), true, false);
		return Found.Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWIdFileNameTest, "OnlyWorlds.World.IdAsFileName", OWTestFlags)

bool FOWIdFileNameTest::RunTest(const FString& Parameters)
{
	const FString Out = OWTestPaths::Scratch(TEXT("IdAsFileName"));
	IFileManager::Get().DeleteDirectory(*Out, false, true);

	// A device name with a name: the named file would pass, and the id is refused.
	{
		FString Error;
		UOWWorld* World = IdWorld("con", "Bob");
		TestFalse(TEXT("con named Bob: WriteFolder refuses"), World->WriteFolder(Out / TEXT("con"), false, Error));
		TestEqual(TEXT("con named Bob: in the TypeScript SDK's words"), Error,
			FString(TEXT("character element id \"con\" cannot be a file name: as \"con.json\" it is a Windows device name.")));
		TestEqual(TEXT("con named Bob: nothing written"), FileCount(Out / TEXT("con")), 0);
	}

	// A character Windows refuses before the tail: the short name bob--onger-id.json would pass, and the id is refused.
	{
		FString Error;
		UOWWorld* World = IdWorld("a*b-longer-id", "Bob");
		TestFalse(TEXT("a*b-longer-id named Bob: WriteFolder refuses"), World->WriteFolder(Out / TEXT("star"), false, Error));
		TestEqual(TEXT("a*b-longer-id named Bob: in the TypeScript SDK's words"), Error,
			FString(TEXT("character element id \"a*b-longer-id\" cannot be a file name: as \"a*b-longer-id.json\" it holds a "
				"reserved or control character.")));
		TestEqual(TEXT("a*b-longer-id named Bob: nothing written"), FileCount(Out / TEXT("star")), 0);
	}

	// A plain id with the same name: written at its short name.
	{
		FString Error;
		UOWWorld* World = IdWorld("c-1", "Bob");
		TestTrue(TEXT("c-1 named Bob: written (") + Error + TEXT(")"), World->WriteFolder(Out / TEXT("plain"), false, Error));
		TestTrue(TEXT("c-1 named Bob: at elements/character/bob--c-1.json"),
			FPaths::FileExists(Out / TEXT("plain/elements/character/bob--c-1.json")));
	}

	IFileManager::Get().DeleteDirectory(*Out, false, true);
	return true;
}

#endif
