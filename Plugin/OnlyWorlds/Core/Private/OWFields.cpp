// OWFields.h's predicate; the lists are OWFields.generated.cpp.

#include "OWFields.h"

#include "OWFieldsIn.h"
#include "OWLens.h"

#include <algorithm>

namespace OnlyWorlds {
namespace OWFields {

namespace {

// The base field that names the element's world and is not a field of it (rulings.yaml required-world-wire-caveat).
constexpr std::string_view WorldKey = "world";

bool Holds(const std::vector<std::string>& names, std::string_view key) {
    return std::find(names.begin(), names.end(), key) != names.end();
}

}  // namespace

bool IsOwnField(std::string_view type, std::string_view key) {
    if (key.empty() || Holds(ServerFields(), key) || Holds(Marks(), key)) return false;
    for (const std::string& prefix : ExtensionPrefixes())
        if (key.substr(0, prefix.size()) == prefix) return true;
    if (!Holds(OWLens::TypeOrder(), type) || key == WorldKey) return false;
    if (Holds(BaseFields(), key)) return true;
    for (const OWLens::OWLensField& f : OWLens::FieldsOf(type))
        if (key == f.name) return true;
    return false;
}

}  // namespace OWFields
}  // namespace OnlyWorlds
