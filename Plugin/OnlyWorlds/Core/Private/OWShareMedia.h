#pragma once
// Which files under media/ a share carries (schema-dist's README, "Handing a world on", rule 4): those that something
// which travels names. Asked by OWWorldArchive.cpp's share; no header a game includes.

#include "OWWorldArchive.h"

#include <set>
#include <string>
#include <vector>

namespace OnlyWorlds {

struct OWElement;

// Of the files under media/ in `files`, those named by `world` (world.json as it travels) or by one of `elements` (those
// whose files travel), in one of two ways. By its path: it stands in a string value, however deep, the string read
// percent-decoded as UTF-8, and as written too for a path that itself holds a percent sign; where several paths fit at
// one place of a reading, the longest alone. By a picture's id: a Map's image_media_id names the note <id>.meta.json,
// anywhere under media/, and the file beside it that the note's `filename` names, both or neither.
std::set<std::string> MediaNamed(const OWFileMap& files, const OWJsonValue& world, const std::vector<const OWElement*>& elements);

}  // namespace OnlyWorlds
