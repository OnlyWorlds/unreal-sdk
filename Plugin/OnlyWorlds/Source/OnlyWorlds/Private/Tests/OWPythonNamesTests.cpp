// The names the editor's Python gives the plugin's structs, classes and functions. Unreal drops a bool's leading b and
// writes the rest in snake case, so bIntercalary and Intercalary were one name there: the editor warned at every start
// and only one of the two could be read. A member that would clash carries a ScriptName. Read from the reflection, so
// a struct or a node a release adds is held like the rest.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

#include "OWCalendarLibrary.h"
#include "OWTestPaths.h"

#if WITH_DEV_AUTOMATION_TESTS && OW_REPO_TESTS && WITH_METADATA

namespace
{
	// A member's name with what Python drops or evens out taken off: the ScriptName when it has one, else its own; a
	// bool's b; the underscores and the case. Two names equal in Python are equal here.
	FString PythonPropertyKey(const FProperty& Property)
	{
		FString Name = Property.HasMetaData(TEXT("ScriptName")) ? Property.GetMetaData(TEXT("ScriptName")) : Property.GetName();
		if (Property.IsA<FBoolProperty>() && Name.Len() > 1 && Name[0] == TEXT('b') && FChar::IsUpper(Name[1])) Name.RightChopInline(1);
		return Name.Replace(TEXT("_"), TEXT("")).ToLower();
	}

	FString PythonFunctionKey(const UFunction& Function)
	{
		const FString Name = Function.HasMetaData(TEXT("ScriptName")) ? Function.GetMetaData(TEXT("ScriptName")) : Function.GetName();
		return Name.Replace(TEXT("_"), TEXT("")).ToLower();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWPythonNamesTest, "OnlyWorlds.Python.Names",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FOWPythonNamesTest::RunTest(const FString& Parameters)
{
	int32 Types = 0, Members = 0;
	TSet<FString> Walked;
	auto Hold = [this, &Members](TMap<FString, FString>& Names, const FString& Owner, const FString& Key, const FString& Name)
	{
		++Members;
		if (const FString* Other = Names.Find(Key))
			AddError(FString::Printf(TEXT("%s: %s and %s are one name in Python; give one a ScriptName"), *Owner, **Other, *Name));
		else
			Names.Add(Key, Name);
	};

	for (TObjectIterator<UStruct> It; It; ++It)
	{
		const UStruct* Type = *It;
		if (Type->GetOutermost()->GetName() != TEXT("/Script/OnlyWorlds")) continue;
		++Types;
		Walked.Add(Type->GetName());

		// A struct's or a class's members, or a function's parameters: each a set of names of its own.
		TMap<FString, FString> Names;
		const FString Owner = Type->GetPathName();
		for (TFieldIterator<FProperty> P(Type, EFieldIteratorFlags::ExcludeSuper); P; ++P)
			Hold(Names, Owner, PythonPropertyKey(**P), P->GetName());
		if (const UClass* Class = Cast<UClass>(Type))
			for (TFieldIterator<UFunction> F(Class, EFieldIteratorFlags::ExcludeSuper); F; ++F)
				Hold(Names, Owner, PythonFunctionKey(**F), F->GetName());
	}

	TestTrue(TEXT("the walk met the step's struct"), Walked.Contains(TEXT("OWStepBreakdown")));
	TestTrue(TEXT("and the calendar's nodes"), Walked.Contains(TEXT("OWCalendars")) && Walked.Contains(TEXT("BreakdownStep")));
	AddInfo(FString::Printf(TEXT("types and functions walked: %d, names held: %d"), Types, Members));

	// The day's own name keeps the standard's word; the flag is the one renamed.
	const FProperty* Name = FOWStepBreakdown::StaticStruct()->FindPropertyByName(TEXT("Intercalary"));
	const FProperty* Flag = FOWStepBreakdown::StaticStruct()->FindPropertyByName(TEXT("bIntercalary"));
	if (!TestTrue(TEXT("both members are there"), Name && Flag)) return false;
	TestEqual(TEXT("Intercalary keeps its name"), PythonPropertyKey(*Name), FString(TEXT("intercalary")));
	TestEqual(TEXT("bIntercalary is is_intercalary"), PythonPropertyKey(*Flag), FString(TEXT("isintercalary")));
	return true;
}

#endif
