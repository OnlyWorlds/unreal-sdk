#include "OWLibrary.h"

#include "OWConvert.h"
#include "OWClient.h"
#include "OWId.h"
#include "OWMedia.h"
#include "OWLog.h"
#include "OWShareReportOf.h"
#include "OWWorld.h"
#include "OWWorldArchive.h"
#include "OWWorldExport.h"
#include "OWWorldObject.h"
#include "UObject/Package.h"

using OWConvert::Str;
using OWConvert::Utf8;

namespace
{
	FOWArchiveVerdict VerdictOf(const OnlyWorlds::OWArchiveRead& R)
	{
		FOWArchiveVerdict V;
		V.bAccepted = R.ok;
		V.Reason = Str(R.reason);
		V.Message = Str(R.message);
		V.WorldFault = Str(R.world_fault);
		V.WorldId = Str(R.world_id);
		return V;
	}

	UOWWorld* Wrap(std::unique_ptr<OnlyWorlds::OWWorld> World)
	{
		UOWWorld* Out = NewObject<UOWWorld>(GetTransientPackage());
		Out->SetNative(std::move(World));
		return Out;
	}
}

UOWWorld* UOWLibrary::OpenWorldFolder(const FString& Path, FString& Error)
{
	const std::string Native = OWConvert::Path(Path);
	std::unique_ptr<OnlyWorlds::OWWorld> World = OnlyWorlds::OWWorld::ReadFolder(Native);
	if (!World)
	{
		// world.json, elements/ or spatial/ in another case (name_case, both spellings named) and a world.json that is a
		// link (link) say so; else no world.json.
		const std::string Why = OnlyWorlds::OWWorld::FolderFault(Native);
		Error = Why.empty() ? TEXT("no world.json in ") + Path : Path + TEXT(" is refused, ") + Str(Why);
		UE_LOG(LogOnlyWorlds, Log, TEXT("OpenWorldFolder: %s"), *Error);
		return nullptr;
	}
	Error.Reset();
	return Wrap(std::move(World));
}

UOWWorld* UOWLibrary::OpenWorldFile(const FString& Path, FOWArchiveVerdict& Verdict)
{
	OnlyWorlds::OWArchiveRead R = OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Path(Path));
	Verdict = VerdictOf(R);
	if (!R.ok)
	{
		UE_LOG(LogOnlyWorlds, Log, TEXT("OpenWorldFile: %s refused (%s: %s)"), *Path, *Verdict.Reason, *Verdict.Message);
		return nullptr;
	}
	std::unique_ptr<OnlyWorlds::OWWorld> World = OnlyWorlds::OWWorld::FromFiles(R.files);
	return World ? Wrap(std::move(World)) : nullptr;  // never null after an accepted read: the archive refuses first
}

UOWWorld* UOWLibrary::OpenWorldExport(const FString& Path, FOWExportVerdict& Verdict)
{
	OnlyWorlds::OWExportRead R = OnlyWorlds::OWWorldExport::ReadFile(OWConvert::Path(Path));
	Verdict = FOWExportVerdict();
	Verdict.bAccepted = R.ok;
	Verdict.Reason = Str(R.reason);
	Verdict.Message = Str(R.message);
	Verdict.WorldId = Str(R.world_id);
	Verdict.SchemaVersion = Str(R.schema_version);
	Verdict.ExportedAt = Str(R.exported_at);
	if (!R.ok || !R.world)
	{
		UE_LOG(LogOnlyWorlds, Log, TEXT("OpenWorldExport: %s refused (%s: %s)"), *Path, *Verdict.Reason, *Verdict.Message);
		return nullptr;
	}
	return Wrap(std::move(R.world));
}

FOWArchiveVerdict UOWLibrary::CheckWorldFile(const FString& Path)
{
	return VerdictOf(OnlyWorlds::OWWorldArchive::ReadFile(OWConvert::Path(Path)));
}

bool UOWLibrary::PackWorldFolder(const FString& Folder, const FString& ArchivePath, FString& Error,
	bool bIncludeAuthorFields, bool bAsShare)
{
	OnlyWorlds::OWPacked P = OnlyWorlds::OWWorldArchive::Pack(OWConvert::Path(Folder), OWConvert::Path(ArchivePath),
		false, false, bIncludeAuthorFields, !bAsShare);
	Error = P.ok ? FString() : Str(P.message);
	if (P.ok && bAsShare) LogShare(P, ArchivePath);
	return P.ok;
}

bool UOWLibrary::ShareWorldFolder(const FString& Folder, const FString& ArchivePath, FOWShareReport& Report, FString& Error)
{
	const OnlyWorlds::OWPacked P = OnlyWorlds::OWWorldArchive::Pack(OWConvert::Path(Folder), OWConvert::Path(ArchivePath),
		false, false, false, false);
	Error = P.ok ? FString() : Str(P.message);
	Report = P.ok ? ShareReportOf(P) : FOWShareReport();
	return P.ok;
}

bool UOWLibrary::DeleteElementFromFolder(const FString& Folder, const FString& Id, FString& Error)
{
	// "" stays "" for the core, which refuses it by name; anything else is taken from the project's folder when relative.
	std::string Why;
	const bool bRemoved = OnlyWorlds::OWWorld::DeleteElement(Folder.IsEmpty() ? std::string() : OWConvert::Path(Folder), Utf8(Id), &Why);
	Error = Str(Why);
	return bRemoved;
}

FString UOWLibrary::NewId()
{
	return Str(OnlyWorlds::OWId::NewId());
}

EOWKeyKind UOWLibrary::KeyKindOf(const FString& Key)
{
	switch (OnlyWorlds::OWClient::KindOf(Utf8(Key)))
	{
	case OnlyWorlds::OWKeyKind::None: return EOWKeyKind::None;
	case OnlyWorlds::OWKeyKind::Unknown: return EOWKeyKind::Unknown;
	case OnlyWorlds::OWKeyKind::Write: return EOWKeyKind::Write;
	case OnlyWorlds::OWKeyKind::Read: return EOWKeyKind::Read;
	case OnlyWorlds::OWKeyKind::Account: return EOWKeyKind::Account;
	case OnlyWorlds::OWKeyKind::Legacy: return EOWKeyKind::Legacy;
	}
	return EOWKeyKind::Unknown;
}

bool UOWLibrary::IsKnownOfJson(const FString& ElementJson)
{
	const std::string Text = Utf8(ElementJson);
	OnlyWorlds::OWJsonParseResult Parsed = OnlyWorlds::OWJson::Parse(std::string_view(Text));
	return Parsed.ok && Parsed.value.IsObject() && OnlyWorlds::OWClient::IsKnownOf(Parsed.value);
}

FString UOWLibrary::FileKindOf(const FString& Name)
{
	return Str(OnlyWorlds::OWMedia::FileKindOf(Utf8(Name)));
}

TArray<FOWFileExtension> UOWLibrary::FileExtensions()
{
	TArray<FOWFileExtension> Out;
	for (const std::pair<std::string, std::string>& E : OnlyWorlds::OWMedia::FileExtensions())
	{
		FOWFileExtension& Row = Out.AddDefaulted_GetRef();
		Row.Extension = Str(E.first);
		Row.Kind = Str(E.second);
	}
	return Out;
}
