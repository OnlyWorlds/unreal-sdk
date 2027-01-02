// The .owworld conformance set through the plugin: every generated fixture of the vendored schema-dist
// (fixtures/owworld/verdicts.json) opened with UOWLibrary, the reader verdict and the reason asserted, as the core's
// own runner (tests/test_archive.cpp) and the Unity SDK's NUnit class assert them.

#include "CoreMinimal.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include "OWBlueprintCall.h"
#include "OWConvert.h"
#include "OWFiles.h"
#include "OWJson.h"
#include "OWLibrary.h"
#include "OWWorldArchive.h"
#include "OWWorldObject.h"
#include "OWTestPaths.h"

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS

namespace
{
	using OnlyWorlds::OWJsonValue;

	constexpr EAutomationTestFlags OWTestFlags =
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	// verdicts.json, parsed once.
	const OWJsonValue& Verdicts()
	{
		static OWJsonValue Doc;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			OnlyWorlds::OWBytes Bytes;
			OnlyWorlds::OWFiles::Read(OWConvert::Utf8(OWTestPaths::Fixtures() / TEXT("verdicts.json")), Bytes);
			OnlyWorlds::OWJsonParseResult R = OnlyWorlds::OWJson::Parse(Bytes);
			if (R.ok) Doc = std::move(R.value);
		}
		return Doc;
	}

	FString Field(const OWJsonValue& V, const char* Key)
	{
		const OWJsonValue* X = V.Find(Key);
		return X && X->IsString() ? OWConvert::Str(X->Text()) : FString();
	}

	const OWJsonValue* FixtureList()
	{
		const OWJsonValue* F = Verdicts().Find("fixtures");
		return F && F->IsArray() ? F : nullptr;
	}

	bool Generated(const OWJsonValue& V) { return Field(V, "status") != TEXT("not_generated"); }

	// A fixture's test name: its file name, dots made underscores (a dot would split the automation tree).
	FString CaseName(const FString& File) { return File.Replace(TEXT("."), TEXT("_")); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWArchiveSetTest, "OnlyWorlds.Archive.Set", OWTestFlags)

bool FOWArchiveSetTest::RunTest(const FString& Parameters)
{
	const OWJsonValue* Fixtures = FixtureList();
	if (!TestNotNull(TEXT("verdicts.json parses, with its fixtures (") + OWTestPaths::Fixtures() + TEXT(")"), Fixtures))
	{
		return false;
	}
	int32 NumGenerated = 0;
	for (const OWJsonValue& V : Fixtures->Items())
	{
		if (Generated(V)) ++NumGenerated;
		else AddInfo(TEXT("not generated (on demand only, not run): ") + Field(V, "file"));
	}
	TArray<FString> OnDisk;
	IFileManager::Get().FindFiles(OnDisk, *(OWTestPaths::Fixtures() / TEXT("*.owworld")), true, false);
	TArray<FString> Zips;
	IFileManager::Get().FindFiles(Zips, *(OWTestPaths::Fixtures() / TEXT("*.zip")), true, false);
	TestEqual(TEXT("every generated fixture is on disk, and nothing else"), OnDisk.Num() + Zips.Num(), NumGenerated);
	TestEqual(TEXT("the set's 124 generated fixtures"), NumGenerated, 124);

	// The core's thirteen causes: section 4.7's twelve and section 4.8's name_case. A set from before the serial that adds
	// it (serial 145 lists twelve) holds all of them but that one; a set from after it, the same thirteen.
	const OWJsonValue* Reasons = Verdicts().Find("reasons");
	TSet<FString> Theirs, Mine;
	if (Reasons && Reasons->IsArray())
	{
		for (const OWJsonValue& R : Reasons->Items()) Theirs.Add(OWConvert::Str(R.Text()));
	}
	for (const char* R : OnlyWorlds::OWWorldArchive::Reasons) Mine.Add(OWConvert::Str(R));
	TestTrue(TEXT("the reasons are the spec's list"), Mine.Num() == 13 && Mine.Includes(Theirs) && Theirs.Num() >= 12);
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FOWArchiveConformanceTest, "OnlyWorlds.Archive.Conformance", OWTestFlags)

void FOWArchiveConformanceTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const OWJsonValue* Fixtures = FixtureList();
	if (!Fixtures) return;
	for (const OWJsonValue& V : Fixtures->Items())
	{
		if (!Generated(V)) continue;
		OutBeautifiedNames.Add(CaseName(Field(V, "file")));
		OutTestCommands.Add(Field(V, "file"));
	}
}

bool FOWArchiveConformanceTest::RunTest(const FString& Parameters)
{
	const OWJsonValue* Case = nullptr;
	for (const OWJsonValue& V : FixtureList()->Items())
	{
		if (Field(V, "file") == Parameters) Case = &V;
	}
	if (!TestNotNull(TEXT("the case is in verdicts.json"), Case)) return false;

	const FString Path = OWTestPaths::Fixtures() / Parameters;
	if (!TestTrue(TEXT("the fixture is on disk: ") + Path, FPaths::FileExists(Path))) return false;

	const FOWArchiveVerdict Verdict = UOWLibrary::CheckWorldFile(Path);
	const FString Expected = Field(*Case, "reader");
	TestEqual(FString::Printf(TEXT("reader verdict (%s: %s)"), *Verdict.Reason, *Verdict.Message),
		Verdict.bAccepted ? FString(TEXT("accept")) : FString(TEXT("refuse")), Expected);
	if (Expected == TEXT("refuse"))
	{
		TestEqual(TEXT("reason (") + Verdict.Message + TEXT(")"), Verdict.Reason, Field(*Case, "reason"));
		return true;
	}

	// Accepted: the world opens, under the id the reader found.
	FOWArchiveVerdict Again;
	UOWWorld* World = UOWLibrary::OpenWorldFile(Path, Again);
	if (!TestNotNull(TEXT("the world opens"), World)) return true;
	TestEqual(TEXT("the world's id"), World->GetId(), Verdict.WorldId);
	const FString Strips = Field(*Case, "strips");
	if (!Strips.IsEmpty())
	{
		TestFalse(Strips + TEXT(" stripped from the world"), World->Native()->info.Has(OWConvert::Utf8(Strips)));
	}
	// OW-4's junk (serial 169), as the core's runner reads it: the operating system's names a reader case lists under
	// left_out.junk are held by none of what the reader reads, silently (decision 150), and the same directories' other
	// files are held.
	const OWJsonValue* LeftOut = Case->Find("left_out");
	const OWJsonValue* Junk = LeftOut && LeftOut->IsObject() && !Case->Has("side") ? LeftOut->Find("junk") : nullptr;
	if (Junk && Junk->IsArray())
	{
		OnlyWorlds::OWArchiveRead R = OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Utf8(Path));
		TestTrue(TEXT("the file reads"), R.ok);
		for (const OWJsonValue& X : Junk->Items())
		{
			TestTrue(OWConvert::Str(X.Text()) + TEXT(" not held"), R.files.count(X.Text()) == 0);
		}
		int32 Held = 0;
		for (const auto& Kv : R.files)
		{
			if (Kv.first.rfind("records/", 0) == 0 || Kv.first.rfind("media/", 0) == 0) ++Held;
		}
		TestTrue(TEXT("the same directories' other files are held"), Held > 0);
	}
	// OW-9's round trip, as the core's runner makes it: read, pack the files, read again, every entry byte-equal.
	const OWJsonValue* RoundTrip = Case->Find("roundtrip");
	if (RoundTrip && RoundTrip->IsBool() && RoundTrip->AsBool())
	{
		OnlyWorlds::OWArchiveRead R = OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Utf8(Path));
		const std::string Top = R.prefix.empty() ? std::string() : R.prefix.substr(0, R.prefix.size() - 1);
		OnlyWorlds::OWPacked Packed = OnlyWorlds::OWWorldArchive::PackFiles(R.files, Top);
		OnlyWorlds::OWArchiveRead Back = OnlyWorlds::OWWorldArchive::Read(Packed.bytes);
		TestTrue(TEXT("round trip: the repacked file reads, every entry byte-equal"), Packed.ok && Back.ok && Back.files == R.files);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWArchiveWorldFaultTest, "OnlyWorlds.Archive.WorldFault", OWTestFlags)

bool FOWArchiveWorldFaultTest::RunTest(const FString& Parameters)
{
	// The TypeScript SDK's OwWorldFileError.worldFault (4.212.0) through the Blueprint verdict: a world.json that is
	// there and cannot be read says why; one with no id says nothing. The core's runner holds every vector
	// (tests/test_world_fault.cpp); this holds that the verdict carries the word.
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("OWWorldFault"));
	const std::string Wid = "019a9200-0000-7000-8000-000000000001";
	const std::string Deep = "{\"id\":\"" + Wid + "\",\"x\":" + std::string(200, '[') + std::string(200, ']') + "}";
	struct FFaultCase
	{
		FString Want;
		std::string Text;
	};
	const FFaultCase Cases[] = {
		{TEXT("too_deep"), Deep}, {TEXT("not_json"), "{nope"}, {FString(), "{\"name\":\"no id\"}"}};
	int32 N = 0;
	for (const FFaultCase& C : Cases)
	{
		OnlyWorlds::OWFileMap Files;
		Files["world.json"] = OnlyWorlds::OWBytes(C.Text.begin(), C.Text.end());
		const FString Path = Dir / FString::Printf(TEXT("fault%d.owworld"), N++);
		TestTrue(TEXT("written: ") + Path,
			OnlyWorlds::OWFiles::Write(OWConvert::Utf8(Path), OnlyWorlds::OWWorldArchive::PackFiles(Files, "w").bytes));
		const FOWArchiveVerdict Verdict = UOWLibrary::CheckWorldFile(Path);
		TestEqual(TEXT("not_a_world (") + Verdict.Message + TEXT(")"), Verdict.Reason, FString(TEXT("not_a_world")));
		TestEqual(TEXT("the fault: ") + (C.Want.IsEmpty() ? FString(TEXT("none")) : C.Want), Verdict.WorldFault, C.Want);
	}
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWArchiveShareNodesTest, "OnlyWorlds.Archive.ShareNodes", OWTestFlags)

bool FOWArchiveShareNodesTest::RunTest(const FString& Parameters)
{
	// How a game ships a world without what its owner hid, as a graph makes it: Open World File on the file, then Pack
	// To File on the world it gives, with As Share. The rule is the core's (tests/test_pack.cpp); this holds the nodes:
	// the pin reaches it, and is not the one beside it. The set's own two sides, a copy and the share of the same world.
	const FString Copy = OWTestPaths::Fixtures() / TEXT("pass-OW-23-copy-carries-unread.owworld");
	const FString Share = OWTestPaths::Fixtures() / TEXT("pass-OW-23-share-leaves-unread-out.owworld");
	const OnlyWorlds::OWArchiveRead Whole = OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Utf8(Copy));
	const OnlyWorlds::OWArchiveRead Cut = OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Utf8(Share));
	const std::string Veiled = "elements/character/veiled--0000ab05.json";
	if (!TestTrue(TEXT("both sides read, the hidden element in the copy alone"),
			Whole.ok && Cut.ok && Whole.files.count(Veiled) == 1 && Cut.files.count(Veiled) == 0))
	{
		return false;
	}
	const FString Dir = OWTestPaths::Scratch(TEXT("share-nodes"));
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	TestTrue(TEXT("a folder to write in"), IFileManager::Get().MakeDirectory(*Dir, true));

	OWBlueprintTest::FCall Open(*this, UOWLibrary::StaticClass(), TEXT("OpenWorldFile"), nullptr, false);
	Open.SetString(TEXT("Path"), Copy);
	Open.Invoke();
	const FObjectProperty* Ret = CastField<FObjectProperty>(Open.Return());
	UOWWorld* World = Ret ? Cast<UOWWorld>(Ret->GetObjectPropertyValue_InContainer(Open.GetFrame())) : nullptr;
	if (!TestNotNull(TEXT("Open World File gives a world"), World)) return false;

	const auto Read = [](const FString& Path) { return OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Utf8(Path)); };
	for (const bool bShare : {true, false})
	{
		const FString Name = bShare ? TEXT("share") : TEXT("copy");
		const FString Out = Dir / Name + TEXT(".owworld");
		OWBlueprintTest::FCall Pack(*this, UOWWorld::StaticClass(), TEXT("PackToFile"), World, false);
		Pack.SetString(TEXT("ArchivePath"), Out);
		Pack.SetBool(TEXT("bAsShare"), bShare);
		Pack.Invoke();
		TestTrue(TEXT("Pack To File, ") + Name, Pack.ReturnBool());
		TestEqual(TEXT("no error, ") + Name, Pack.Out<FStrProperty>(TEXT("Error")), FString());
		const OnlyWorlds::OWArchiveRead Back = Read(Out);
		TestTrue(Name + TEXT(": the set's files, byte for byte"), Back.ok && Back.files == (bShare ? Cut.files : Whole.files));
	}
	TestTrue(TEXT("the share opens as a world"), UOWLibrary::CheckWorldFile(Dir / TEXT("share.owworld")).bAccepted);

	// The same from a world folder, Pack World Folder.
	const FString Folder = Dir / TEXT("abbey");
	for (const auto& Kv : Whole.files)
	{
		TestTrue(TEXT("written"), OnlyWorlds::OWFiles::Write(OWConvert::Path(Folder / OWConvert::Str(Kv.first)), Kv.second));
	}
	OWBlueprintTest::FCall PackFolder(*this, UOWLibrary::StaticClass(), TEXT("PackWorldFolder"), nullptr, false);
	PackFolder.SetString(TEXT("Folder"), Folder);
	PackFolder.SetString(TEXT("ArchivePath"), Dir / TEXT("folder-share.owworld"));
	PackFolder.SetBool(TEXT("bAsShare"), true);
	PackFolder.Invoke();
	TestTrue(TEXT("Pack World Folder, a share"), PackFolder.ReturnBool());
	const OnlyWorlds::OWArchiveRead FromFolder = Read(Dir / TEXT("folder-share.owworld"));
	TestTrue(TEXT("the folder's share: the set's files, byte for byte"), FromFolder.ok && FromFolder.files == Cut.files);

	// The two nodes that tell what stayed out: the set's own lists, one hidden, six unread, one of media.
	const auto Told = [&](OWBlueprintTest::FCall& Call, const FString& Name)
	{
		const UScriptStruct* S = FOWShareReport::StaticStruct();
		const void* Data = Call.OutStruct(TEXT("Report"), S);
		if (!TestNotNull(Name + TEXT(": a report"), Data)) return;
		const FOWShareReport& Report = *static_cast<const FOWShareReport*>(Data);
		TestTrue(Name + TEXT(": the hidden element named"), Report.HiddenLeftOut == TArray<FString>{ OWConvert::Str(Veiled) });
		TestEqual(Name + TEXT(": the six files read as no element"), Report.UnreadLeftOut.Num(), 6);
		TestTrue(Name + TEXT(": the picture nothing names"), Report.MediaLeftOut == TArray<FString>{ TEXT("media/a.png") });
	};
	OWBlueprintTest::FCall ShareFolder(*this, UOWLibrary::StaticClass(), TEXT("ShareWorldFolder"), nullptr, false);
	ShareFolder.SetString(TEXT("Folder"), Folder);
	ShareFolder.SetString(TEXT("ArchivePath"), Dir / TEXT("told-folder.owworld"));
	ShareFolder.Invoke();
	TestTrue(TEXT("Share World Folder"), ShareFolder.ReturnBool());
	Told(ShareFolder, TEXT("Share World Folder"));
	TestTrue(TEXT("Share World Folder: the set's files"), Read(Dir / TEXT("told-folder.owworld")).files == Cut.files);
	OWBlueprintTest::FCall ShareWorld(*this, UOWWorld::StaticClass(), TEXT("ShareToFile"), World, false);
	ShareWorld.SetString(TEXT("ArchivePath"), Dir / TEXT("told-world.owworld"));
	ShareWorld.Invoke();
	TestTrue(TEXT("Share To File"), ShareWorld.ReturnBool());
	Told(ShareWorld, TEXT("Share To File"));
	TestTrue(TEXT("Share To File: the set's files"), Read(Dir / TEXT("told-world.owworld")).files == Cut.files);
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWArchiveRecordsNameTest, "OnlyWorlds.Archive.RecordsName", OWTestFlags)

bool FOWArchiveRecordsNameTest::RunTest(const FString& Parameters)
{
	// A list of records called records/records.json is found by no reader, so nothing says which records are private: each
	// of the four nodes that pack a world answers false, names the cause and the file, and writes nothing. Called
	// RECORDS.json, the same world packs and its private record stays home. The rule is the core's
	// (tests/test_records_manifest_name.cpp); this holds that its refusal reaches a graph.
	const FString Dir = OWTestPaths::Scratch(TEXT("records-name"));
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	const auto Bytes = [](const std::string& S) { return OnlyWorlds::OWBytes(S.begin(), S.end()); };
	for (const bool bAsWritten : {false, true})
	{
		const FString Name = bAsWritten ? TEXT("RECORDS.json") : TEXT("records.json");
		const FString Folder = Dir / (bAsWritten ? TEXT("right") : TEXT("other"));
		OnlyWorlds::OWFileMap Files;
		Files["world.json"] = Bytes("{\"id\": \"w1\", \"name\": \"W\"}");
		Files["records/" + OWConvert::Utf8(Name)] = Bytes("[{\"producer\": \"lab\", \"private\": true}]");
		Files["records/lab/secret.txt"] = Bytes("private");
		for (const auto& Kv : Files)
		{
			TestTrue(TEXT("written"), OnlyWorlds::OWFiles::Write(OWConvert::Path(Folder / OWConvert::Str(Kv.first)), Kv.second));
		}
		FString OpenError;
		UOWWorld* World = UOWLibrary::OpenWorldFolder(Folder, OpenError);
		if (!TestNotNull(Name + TEXT(": the world opens, ") + OpenError, World)) return false;

		for (const TCHAR* Node : {TEXT("PackWorldFolder"), TEXT("ShareWorldFolder"), TEXT("PackToFile"), TEXT("ShareToFile")})
		{
			const FString At = Name + TEXT(", ") + Node;
			const bool bOnFolder = FString(Node).EndsWith(TEXT("Folder"));
			const FString Out = Folder + TEXT("-") + Node + TEXT(".owworld");
			OWBlueprintTest::FCall Call(*this, bOnFolder ? UOWLibrary::StaticClass() : UOWWorld::StaticClass(), Node,
				bOnFolder ? nullptr : World, false);
			if (bOnFolder) Call.SetString(TEXT("Folder"), Folder);
			Call.SetString(TEXT("ArchivePath"), Out);
			Call.Invoke();
			const FString Error = Call.Out<FStrProperty>(TEXT("Error"));
			TestEqual(At + TEXT(": packed (") + Error + TEXT(")"), Call.ReturnBool(), bAsWritten);
			TestEqual(At + TEXT(": a file"), FPaths::FileExists(Out), bAsWritten);
			if (bAsWritten)
			{
				const OnlyWorlds::OWArchiveRead Back = OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Utf8(Out));
				TestTrue(At + TEXT(": the private record stays home"), Back.ok && Back.files.count("records/lab/secret.txt") == 0);
			}
			else
			{
				TestTrue(At + TEXT(": the cause and the file, got ") + Error,
					Error.Contains(TEXT("name_case: records/records.json has to be called RECORDS.json"), ESearchCase::CaseSensitive));
			}
		}
	}
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	return true;
}

#endif  // WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS
