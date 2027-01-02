#include "OWMapPictures.h"
#include "OWWorld.h"

namespace OnlyWorlds {

namespace {

constexpr std::string_view Media = "media/";
constexpr std::string_view Note = ".meta.json";

bool Ends(std::string_view s, std::string_view tail) {
    return s.size() >= tail.size() && s.substr(s.size() - tail.size()) == tail;
}

}  // namespace

OWMapPictures::OWMapPictures(const OWFileMap& files) : files_(files) {
    for (auto it = files.lower_bound(std::string(Media)); it != files.end(); ++it) {
        const std::string_view path = it->first;
        if (path.substr(0, Media.size()) != Media) break;
        if (Ends(path, Note) && path.find("/.") == std::string_view::npos) notes_[path.substr(path.rfind('/') + 1)].push_back(path);
    }
}

OWMapPicture OWMapPictures::Of(const OWElement& map) const {
    const OWJsonValue* id = map.Type() == "map" ? map.body.Find("image_media_id") : nullptr;
    if (!id || !id->IsString()) return {};
    const std::string name = id->Text() + std::string(Note);
    const auto found = notes_.find(name);
    if (found == notes_.end() || found->second.size() != 1) return {};
    OWMapPicture out;
    out.note = std::string(found->second[0]);
    const OWJsonParseResult r = OWJson::Parse(files_.at(out.note));
    const OWJsonValue* filename = r.ok && r.value.IsObject() ? r.value.Find("filename") : nullptr;
    if (!filename || !filename->IsString()) return {};
    const std::string& file = filename->Text();
    if (file.empty() || file[0] == '.' || file.find_first_of("/\\") != std::string::npos || file.find("..") != std::string::npos) return {};
    out.file = out.note.substr(0, out.note.rfind('/') + 1) + file;
    if (!files_.count(out.file)) return {};
    return out;
}

}  // namespace OnlyWorlds
