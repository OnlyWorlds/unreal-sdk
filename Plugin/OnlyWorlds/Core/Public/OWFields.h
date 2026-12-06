#pragma once
// Which keys of an element body are the world's own fields (schema-dist's README, "Reading schema.json", serial 153):
// an element's base fields and its type's fields, each under the key it has in a body (a Pin's generic link is
// element_type and element_id, never element), and any key that starts with an extension prefix, matched as written.
// Not fields: `world` (it names the element's world, and a served body does not carry it), every key the server adds
// and every mark it sets, whatever its prefix (x_served_trimmed), and any other key, whether a list names it or not.
// The lists are generated from the vendored server_fields.json and schema.json (codegen/generate_fields.py), never
// typed; the marks and the base fields are internal (OWFieldsIn.h). The 14 cases the distribution publishes are
// tests/test_fields.cpp.

#include "OWApi.h"

#include <string>
#include <string_view>
#include <vector>

namespace OnlyWorlds {
namespace OWFields {

// The keys the server adds to an element body it serves (server_fields.json's server_fields, in its order): the type,
// the times and change_seq, and who made the element and its last write, through which door.
OW_API const std::vector<std::string>& ServerFields();
// The prefixes that make a key an extension field of the world (server_fields.json's extension_prefixes).
OW_API const std::vector<std::string>& ExtensionPrefixes();

// True when `key` in an element body of type `type` is one of the element's own fields. Both are matched as written,
// case included (STR on a Character, never str). A type that is not one of the 22 has only its prefixed keys. The rule
// is about keys: a field with an unset value is still a field. The TypeScript SDK's isOwnField.
OW_API bool IsOwnField(std::string_view type, std::string_view key);

}  // namespace OWFields
}  // namespace OnlyWorlds
