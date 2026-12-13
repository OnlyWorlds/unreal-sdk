#include "OWReportLibrary.h"

#include "OWConvert.h"
#include "OWJson.h"
#include "OWLensDoor.h"
#include "OWOpenersLibrary.h"
#include "OWReport.h"
#include "OWWorld.h"
#include "OWWorldObject.h"

#include <string>
#include <utility>
#include <vector>

namespace
{
	using OnlyWorlds::OWJsonValue;

	FOWReportThreads ThreadsOfCore(const OnlyWorlds::OWReportThreads& Got)
	{
		FOWReportThreads Out;
		for (const std::pair<std::string, std::string>& P : Got.parents)
		{
			FOWReportParent& Row = Out.Parents.AddDefaulted_GetRef();
			Row.Report = OWConvert::Str(P.first);
			Row.Kind = OWConvert::Str(P.second);
		}
		for (const OnlyWorlds::OWReportGroup& G : Got.groups)
		{
			FOWReportGroup& Row = Out.Groups.AddDefaulted_GetRef();
			Row.Parent = OWConvert::Str(G.parent);
			Row.Kind = OWConvert::Str(G.kind);
			for (const std::string& R : G.reports) Row.Reports.Add(OWConvert::Str(R));
		}
		for (const OnlyWorlds::OWReportLint& L : Got.lints)
		{
			FOWReportLint& Row = Out.Lints.AddDefaulted_GetRef();
			Row.Kind = OWConvert::Str(L.kind);
			Row.Report = OWConvert::Str(L.report);
		}
		return Out;
	}

	FOWReportThreads ThreadsOver(const std::vector<OWJsonValue>& Bodies)
	{
		std::vector<const OWJsonValue*> Given;
		Given.reserve(Bodies.size());
		for (const OWJsonValue& B : Bodies) Given.push_back(&B);
		return ThreadsOfCore(OnlyWorlds::OWReport::ThreadsOf(Given));
	}
}

bool UOWReports::ReportThreadsOf(const UOWWorld* World, FOWReportThreads& Threads, FString& Reason)
{
	Threads = FOWReportThreads();
	Reason.Reset();
	const OnlyWorlds::OWWorld* Native = OWLensDoor::NativeOf(World);
	if (!Native)
	{
		Reason = TEXT("no world");
		return false;
	}
	// Every element as served, in the world's order: only reports are read as children, and a parent that names any
	// other element of the world reads "other", never "missing".
	std::vector<OWJsonValue> Bodies;
	Bodies.reserve(Native->elements.size());
	for (const OnlyWorlds::OWElement& E : Native->elements) Bodies.push_back(UOWOpeners::ServedElement(E));
	Threads = ThreadsOver(Bodies);
	return true;
}

bool UOWReports::ReportThreadsOfJson(const FString& NarrativesJson, FOWReportThreads& Threads, FString& Reason)
{
	Threads = FOWReportThreads();
	Reason.Reset();
	OWJsonValue List;
	bool bGiven = false;
	if (!OWLensDoor::ReadText(NarrativesJson, TEXT("narratives: "), List, bGiven, Reason)) return false;
	std::vector<OWJsonValue> Bodies;
	if (bGiven && List.IsArray())
	{
		for (const OWJsonValue& B : List.Items()) Bodies.push_back(B);
	}
	Threads = ThreadsOver(Bodies);
	return true;
}
