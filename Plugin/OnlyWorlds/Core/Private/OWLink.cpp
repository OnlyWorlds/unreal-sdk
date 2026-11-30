#include "OWLink.h"

#include <algorithm>
#include <utility>

namespace OnlyWorlds {

namespace OWLinkRefusal {
const char* const TooLong = "too_long";
const char* const NoLine = "no_line";
const char* const NoReceiver = "no_receiver";
const char* const PortTaken = "port_taken";
const char* const BadPort = "bad_port";
const char* const Running = "running";
const char* const Unavailable = "unavailable";
}  // namespace OWLinkRefusal

namespace {
// The most bytes a reader takes: the line, then "\r\n".
constexpr size_t ReadCap = OWLink::MaxLineBytes + 2;
}  // namespace

size_t OWLinkLineReader::Feed(std::string_view bytes) {
    if (done_) return 0;
    const size_t room = ReadCap - got_.size();
    const std::string_view piece = bytes.substr(0, std::min(bytes.size(), room));
    const size_t newline = piece.find('\n');
    if (newline != std::string_view::npos) {
        got_.append(piece.data(), newline);
        End();
        return newline + 1;
    }
    got_.append(piece.data(), piece.size());
    if (got_.size() == ReadCap) {
        // The cap and two more, and no "\n": too long, whatever follows.
        refusal_ = OWLinkRefusal::TooLong;
        done_ = true;
        got_.clear();
    }
    return piece.size();
}

void OWLinkLineReader::Close() {
    if (done_) return;
    if (got_.empty()) {
        refusal_ = OWLinkRefusal::NoLine;
        done_ = true;
        return;
    }
    End();
}

void OWLinkLineReader::Expire() {
    if (done_) return;
    refusal_ = OWLinkRefusal::NoLine;
    done_ = true;
    got_.clear();
}

size_t OWLinkLineReader::Wants() const { return done_ ? 0 : ReadCap - got_.size(); }

// The bytes that came are the whole line: one "\r" at its end is its ending, and the cap is counted without it.
void OWLinkLineReader::End() {
    done_ = true;
    if (!got_.empty() && got_.back() == '\r') got_.pop_back();
    if (got_.size() > OWLink::MaxLineBytes) {
        refusal_ = OWLinkRefusal::TooLong;
        got_.clear();
        return;
    }
    line_ = std::move(got_);
    got_.clear();
}

namespace OWLink {

const char* const Accepted = "ok";
const char* const RefusedPrefix = "refused ";

std::optional<std::string> RequestLine(std::string_view link) {
    if (link.find_first_of("\r\n") != std::string_view::npos) return std::nullopt;
    std::string line(link);
    line += '\n';
    return line;
}

OWLinkHeard Hear(const OWLinkLineReader& reader) {
    OWLinkHeard heard;
    if (!reader.Done()) return heard;
    if (!reader.HasLine()) {
        heard.refusal = reader.Refusal();
        return heard;
    }
    // The address profile's own reader, whole line: what it refuses goes no further.
    OWAddressReading reading = OWAddress::Parse(reader.Line());
    if (!reading.ok) {
        heard.refusal = reading.reason;
        return heard;
    }
    heard.ok = true;
    heard.reading = std::move(reading);
    heard.line = reader.Line();
    return heard;
}

std::string AnswerLine(const OWLinkHeard& heard, bool taken) {
    if (heard.ok) return taken ? std::string(Accepted) + "\n" : std::string(RefusedPrefix) + OWLinkRefusal::NoReceiver + "\n";
    if (heard.refusal.empty()) return "";
    return std::string(RefusedPrefix) + heard.refusal + "\n";
}

std::optional<std::string> ReadAnswer(std::string_view bytes) {
    const std::string_view head = bytes.substr(0, std::min(bytes.size(), MaxAnswerBytes));
    const size_t newline = head.find('\n');
    if (newline == std::string_view::npos) return std::nullopt;
    std::string_view answer = head.substr(0, newline);
    while (!answer.empty() && answer.back() == '\r') answer.remove_suffix(1);
    return std::string(answer);
}

}  // namespace OWLink
}  // namespace OnlyWorlds
