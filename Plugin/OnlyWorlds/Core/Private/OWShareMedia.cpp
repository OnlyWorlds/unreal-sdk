#include "OWShareMedia.h"
#include "OWWorld.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string_view>

namespace OnlyWorlds {

namespace {

constexpr std::string_view Media = "media/";
constexpr std::string_view Note = ".meta.json";

bool StartsWith(std::string_view s, std::string_view head) { return s.substr(0, head.size()) == head; }
bool EndsWith(std::string_view s, std::string_view tail) {
    return s.size() >= tail.size() && s.substr(s.size() - tail.size()) == tail;
}

int Hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The bytes as UTF-8 text, each part that is none as one U+FFFD: a sequence cut short is one part, as the WHATWG decoder
// and Python's read it.
void AppendAsUtf8(std::string& out, const std::string& bytes) {
    for (size_t i = 0; i < bytes.size();) {
        const uint8_t lead = static_cast<uint8_t>(bytes[i]);
        const size_t size = lead < 0x80 ? 1 : lead >= 0xC2 && lead <= 0xDF ? 2 : lead >= 0xE0 && lead <= 0xEF ? 3
                            : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
        // The second byte's range is narrower after four leads: no overlong form, no surrogate, nothing past U+10FFFF.
        uint8_t low = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
        uint8_t high = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;
        size_t n = 1;
        while (n < size && i + n < bytes.size()) {
            const uint8_t next = static_cast<uint8_t>(bytes[i + n]);
            if (next < low || next > high) break;
            low = 0x80;
            high = 0xBF;
            ++n;
        }
        if (size != 0 && n == size) out.append(bytes, i, n);
        else out += "\xEF\xBF\xBD";
        i += n;
    }
}

// The text with its percent escapes read as UTF-8, each run of them together; a percent sign that begins none stays.
std::string Unescaped(std::string_view text) {
    std::string out, run;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        run.clear();
        while (i + 2 < text.size() && text[i] == '%' && Hex(text[i + 1]) >= 0 && Hex(text[i + 2]) >= 0) {
            run.push_back(static_cast<char>(Hex(text[i + 1]) * 16 + Hex(text[i + 2])));
            i += 3;
        }
        if (!run.empty()) AppendAsUtf8(out, run);
        else out.push_back(text[i++]);
    }
    return out;
}

// Finds, at each place a text says "media/", the longest of its paths that fits there. Looked up among the sorted paths,
// so the work grows with the texts and never with texts times paths.
class Finder {
public:
    // `paths` in byte order.
    explicit Finder(std::vector<std::string_view> paths) : order_(std::move(paths)) {
        // Each path's longest beginning that is a path too. The longest a text begins with is then the last path that
        // does not sort after it, or the first that fits among that path's ever shorter beginnings.
        for (size_t i = 0; i < order_.size(); ++i) {
            size_t before = i == 0 ? None : i - 1;
            while (before != None && !StartsWith(order_[i], order_[before])) before = shorter_[before];
            shorter_.push_back(before);
            longest_ = std::max(longest_, order_[i].size());
        }
    }

    void Find(std::string_view text, std::set<std::string>& named) const {
        if (order_.empty()) return;
        for (size_t at = text.find(Media); at != std::string_view::npos; at = text.find(Media, at + 1)) {
            const std::string_view rest = text.substr(at, longest_);
            const auto after = std::upper_bound(order_.begin(), order_.end(), rest);
            size_t near = after == order_.begin() ? None : static_cast<size_t>(after - order_.begin()) - 1;
            while (near != None && !StartsWith(rest, order_[near])) near = shorter_[near];
            if (near != None) named.emplace(order_[near]);
        }
    }

private:
    static constexpr size_t None = static_cast<size_t>(-1);
    std::vector<std::string_view> order_;
    std::vector<size_t> shorter_;
    size_t longest_ = 0;
};

// The pictures the Maps among `elements` hold by id, each with its note. A note that is no JSON object, whose filename is
// no plain file name or has no such file beside it, and two notes with one name, name nothing.
void MapPictures(const OWFileMap& files, const std::vector<std::string_view>& media,
                 const std::vector<const OWElement*>& elements, std::set<std::string>& named) {
    std::map<std::string_view, std::vector<std::string_view>> notes;  // by file name
    for (std::string_view path : media)
        if (EndsWith(path, Note)) notes[path.substr(path.rfind('/') + 1)].push_back(path);
    for (const OWElement* e : elements) {
        const OWJsonValue* id = e->Type() == "map" ? e->body.Find("image_media_id") : nullptr;
        if (!id || !id->IsString()) continue;
        const std::string name = id->Text() + std::string(Note);
        const auto found = notes.find(name);
        if (found == notes.end() || found->second.size() != 1) continue;
        const std::string note(found->second[0]);
        const OWJsonParseResult r = OWJson::Parse(files.at(note));
        const OWJsonValue* filename = r.ok && r.value.IsObject() ? r.value.Find("filename") : nullptr;
        if (!filename || !filename->IsString()) continue;
        const std::string& file = filename->Text();
        if (file.find_first_of("/\\") != std::string::npos || file.find("..") != std::string::npos) continue;
        const std::string picture = note.substr(0, note.rfind('/') + 1) + file;
        if (!files.count(picture)) continue;
        named.insert(note);
        named.insert(picture);
    }
}

}  // namespace

std::set<std::string> MediaNamed(const OWFileMap& files, const OWJsonValue& world, const std::vector<const OWElement*>& elements) {
    std::set<std::string> named;
    std::vector<std::string_view> media, with_percent;  // in the map's order, UTF-8 bytes
    for (auto it = files.lower_bound(std::string(Media)); it != files.end() && StartsWith(it->first, Media); ++it) {
        media.push_back(it->first);
        if (it->first.find('%') != std::string::npos) with_percent.push_back(it->first);
    }
    if (media.empty()) return named;
    MapPictures(files, media, elements, named);

    const Finder decoded(media), as_written(with_percent);
    std::vector<const OWJsonValue*> stack{&world};
    for (const OWElement* e : elements) stack.push_back(&e->body);
    while (!stack.empty()) {
        const OWJsonValue* v = stack.back();
        stack.pop_back();
        if (v->IsString()) {
            const std::string& text = v->Text();
            if (text.find('%') == std::string::npos) {
                decoded.Find(text, named);
            } else {
                // Each reading names its own files. As written, only a path with a percent sign of its own is looked for:
                // "media/gate.png%20old.jpg" names "media/gate.png old.jpg", and not "media/gate.png" with it.
                decoded.Find(Unescaped(text), named);
                as_written.Find(text, named);
            }
        } else if (v->IsArray() || v->IsObject()) {
            for (const OWJsonValue& child : v->Items()) stack.push_back(&child);  // a value, never a key
        }
    }
    return named;
}

}  // namespace OnlyWorlds
