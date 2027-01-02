#pragma once
// The picture a Map holds by its id (schema-dist's README, "Handing a world on", rule 4, "By a picture's id"). Asked by
// the share (OWShareMedia.cpp) and by the map frame (OWFrame.cpp), so both read one rule; no header a game includes.

#include "OWWorldArchive.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace OnlyWorlds {

struct OWElement;

// A picture and the note beside it, by path inside the world; both "" for none.
struct OWMapPicture {
    std::string note, file;
};

// The pictures among a world's files. Keeps `files` by reference: it must outlive this, unchanged.
class OWMapPictures {
public:
    explicit OWMapPictures(const OWFileMap& files);

    // The picture of a Map by its image_media_id: the note <id>.meta.json, anywhere under media/, and the file beside it
    // that the note's `filename` names. None when the element is no Map or its image_media_id no string; when no note has
    // that name, or two or more do; when the note is no JSON object, or its filename no string, or one that holds /, a
    // backslash or ..; and when no such file is there. A file whose name, or a folder's on its way, begins with a dot is
    // none of the world's, so neither a note nor a picture.
    OWMapPicture Of(const OWElement& map) const;

private:
    const OWFileMap& files_;
    std::map<std::string_view, std::vector<std::string_view>> notes_;  // path by file name
};

}  // namespace OnlyWorlds
