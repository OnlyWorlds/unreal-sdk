#pragma once
// OWFields' internal lists, generated beside the public ones (OWFields.generated.cpp): read by OWFields::IsOwnField and
// the tests, and kept out of the public header as the TypeScript SDK keeps its marks internal.

#include <string>
#include <vector>

namespace OnlyWorlds {
namespace OWFields {

// The marks the server sets on an element it serves (server_fields.json's marks): hidden, known_of, x_served_trimmed.
const std::vector<std::string>& Marks();
// The fields every element has, as schema.json's base lists them (`world` among them; it is a field of no element).
const std::vector<std::string>& BaseFields();

}  // namespace OWFields
}  // namespace OnlyWorlds
