#pragma once

#include "OWConvert.h"
#include "OWLog.h"
#include "OWShareReport.h"
#include "OWWorldArchive.h"

// The core's three lists as the nodes give them.
inline FOWShareReport ShareReportOf(const OnlyWorlds::OWPacked& Packed)
{
	FOWShareReport Report;
	for (const std::string& Path : Packed.hidden_left_out) Report.HiddenLeftOut.Add(OWConvert::Str(Path));
	for (const std::string& Path : Packed.unread_left_out) Report.UnreadLeftOut.Add(OWConvert::Str(Path));
	for (const std::string& Path : Packed.media_left_out) Report.MediaLeftOut.Add(OWConvert::Str(Path));
	return Report;
}

// A pack with bAsShare gives no report, so what it left out is said in the log: the hidden counted, every other named.
inline void LogShare(const OnlyWorlds::OWPacked& Packed, const FString& ArchivePath)
{
	const FOWShareReport Report = ShareReportOf(Packed);
	UE_LOG(LogOnlyWorlds, Log, TEXT("the share %s leaves out %d hidden elements, %d files read as no element and %d files of media nothing in it names"),
		*ArchivePath, Report.HiddenLeftOut.Num(), Report.UnreadLeftOut.Num(), Report.MediaLeftOut.Num());
	for (const FString& Path : Report.UnreadLeftOut) UE_LOG(LogOnlyWorlds, Log, TEXT("left out, read as no element or its id in another file too: %s"), *Path);
	for (const FString& Path : Report.MediaLeftOut) UE_LOG(LogOnlyWorlds, Log, TEXT("left out, nothing in the share names it: %s"), *Path);
}
