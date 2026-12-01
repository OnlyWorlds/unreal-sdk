// Sign in with OnlyWorlds (OWSignIn.h): PKCE, the two begins, the exchange, and the listener's pure half. The random
// source is the platform's cryptographic generator (BCryptGenRandom on Windows); the SHA-256 is this file's own, checked
// in the tests against a second implementation.

#include "OWSignIn.h"

#include "OWApiError.h"
#include "OWClient.h"
#include "OWJson.h"
#include "OWMessage.h"
#include "OWTransport.h"

#include <array>
#include <cstring>
#include <ctime>
#include <memory>
#include <utility>
#include <vector>

#if defined(_WIN32)
// The Windows headers only here, in the one file that asks the system's generator, with every warning of theirs off: the
// rest of the core includes none of them.
#if defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#pragma comment(lib, "bcrypt.lib")
#endif
#else
// Never std::random_device: the standard does not promise it is cryptographic. A platform added to the plugin's list
// adds its own generator here (getrandom, SecRandomCopyBytes).
#error "OWSignIn.cpp: no cryptographic random source for this platform"
#endif

namespace OnlyWorlds {

namespace {

namespace R = OWSignInReason;

// -- The platform's generator --------------------------------------------------------------------------------------------

bool SystemRandom(uint8_t* out, size_t size) {
    if (size > 0xFFFFFFFFu) return false;
    return BCryptGenRandom(nullptr, out, static_cast<ULONG>(size), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

// 32 bytes as base64url (43 characters), or absent when the source failed.
std::optional<std::string> Draw(const OWRandomSource& random) {
    std::array<uint8_t, 32> b{};
    bool ok = random ? random(b.data(), b.size()) : SystemRandom(b.data(), b.size());
    if (!ok) return std::nullopt;
    return OWSignIn::Base64Url(b.data(), b.size());
}

// -- SHA-256 (FIPS 180-4) ----------------------------------------------------------------------------------------------

uint32_t Rotr(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

std::array<uint8_t, 32> Sha256(std::string_view data) {
    static const uint32_t K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::vector<uint8_t> m(data.begin(), data.end());
    const uint64_t bits = static_cast<uint64_t>(data.size()) * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; --i) m.push_back(static_cast<uint8_t>(bits >> (8 * i)));
    for (size_t at = 0; at < m.size(); at += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (uint32_t(m[at + 4 * i]) << 24) | (uint32_t(m[at + 4 * i + 1]) << 16) |
                   (uint32_t(m[at + 4 * i + 2]) << 8) | uint32_t(m[at + 4 * i + 3]);
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
        for (int i = 0; i < 64; ++i) {
            uint32_t t1 = k + (Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            uint32_t t2 = (Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            k = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
    }
    std::array<uint8_t, 32> out{};
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 4; ++j) out[4 * i + j] = static_cast<uint8_t>(h[i] >> (24 - 8 * j));
    return out;
}

// -- URLs ------------------------------------------------------------------------------------------------------------

// As a browser's URLSearchParams writes a value: letters, digits and *-._ as they are, a space as '+', every other byte
// of the UTF-8 percent-encoded in capitals.
std::string FormEncode(std::string_view s) {
    static const char* const Hex = "0123456789ABCDEF";
    std::string out;
    for (char ch : s) {
        unsigned char c = static_cast<unsigned char>(ch);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '*' || c == '-' ||
            c == '.' || c == '_') {
            out.push_back(ch);
        } else if (c == ' ') {
            out.push_back('+');
        } else {
            out.push_back('%');
            out.push_back(Hex[c >> 4]);
            out.push_back(Hex[c & 15]);
        }
    }
    return out;
}

// RFC 3986's escaping of one path segment (the token id in the revoke's path), as OWClient escapes.
std::string Segment(std::string_view s) {
    static const char* const Hex = "0123456789ABCDEF";
    std::string out;
    for (char ch : s) {
        unsigned char c = static_cast<unsigned char>(ch);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(Hex[c >> 4]);
            out.push_back(Hex[c & 15]);
        }
    }
    return out;
}

int HexOf(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// As a browser's URLSearchParams reads a value: '+' a space, each %XX its byte (a '%' without two hex digits as it is).
std::string FormDecode(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size() && HexOf(s[i + 1]) >= 0 && HexOf(s[i + 2]) >= 0) {
            out.push_back(static_cast<char>(HexOf(s[i + 1]) * 16 + HexOf(s[i + 2])));
            i += 2;
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

// A query parameter's first value, form-decoded, or absent. The query runs from the first '?' to a '#'.
std::optional<std::string> QueryValue(std::string_view url, std::string_view name) {
    size_t q = url.find('?');
    if (q == std::string_view::npos) return std::nullopt;
    std::string_view query = url.substr(q + 1);
    size_t hash = query.find('#');
    if (hash != std::string_view::npos) query = query.substr(0, hash);
    while (true) {
        size_t amp = query.find('&');
        std::string_view pair = query.substr(0, amp);
        size_t eq = pair.find('=');
        std::string key = FormDecode(pair.substr(0, eq));
        if (key == name) return FormDecode(eq == std::string_view::npos ? std::string_view() : pair.substr(eq + 1));
        if (amp == std::string_view::npos) return std::nullopt;
        query = query.substr(amp + 1);
    }
}

std::string Lower(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

bool IsPort(std::string_view s) {
    if (s.empty() || s.size() > 5 || s[0] < '1' || s[0] > '9') return false;
    int n = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        n = n * 10 + (c - '0');
    }
    return n <= 65535;
}

bool IsScheme(std::string_view s) {
    if (s.empty() || s[0] < 'a' || s[0] > 'z') return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '.' || c == '-')) return false;
    return true;
}

const char* PathProblem(std::string_view path) {
    size_t at = 0;
    while (true) {
        size_t slash = path.find('/', at);
        std::string_view seg = path.substr(at, slash == std::string_view::npos ? std::string_view::npos : slash - at);
        if (seg == "." || seg == "..") return "carries a dot segment";
        if (slash == std::string_view::npos) return nullptr;
        at = slash + 1;
    }
}

// Why a return address is not one keel can match, or nullptr: the Unity SDK's RedirectProblem, its words.
const char* RedirectProblem(std::string_view uri) {
    if (uri.empty()) return "is empty";
    for (char c : uri)
        if (static_cast<unsigned char>(c) < 0x21 || static_cast<unsigned char>(c) > 0x7e)
            return "carries whitespace or a character outside printable ASCII";
    if (uri.find('*') != std::string_view::npos) return "carries a wildcard: a return address is exact";
    if (uri.find('#') != std::string_view::npos) return "carries a fragment";
    if (uri.find('?') != std::string_view::npos) return "carries a query: the code and state are the only query";
    size_t sep = uri.find("://");
    if (sep == std::string_view::npos) return "is not <scheme>://<path>";
    std::string_view scheme = uri.substr(0, sep);
    std::string_view rest = uri.substr(sep + 3);
    size_t slash = rest.find('/');
    std::string_view netloc = rest.substr(0, slash);
    std::string_view path = slash == std::string_view::npos ? std::string_view() : rest.substr(slash);
    if (scheme == "https") {
        if (netloc.find('@') != std::string_view::npos) return "carries userinfo";
        std::string_view host = netloc.substr(0, netloc.find(':'));
        if (host.empty() || host.find('[') != std::string_view::npos) return "has no plain host";
        if (Lower(host) != host) return "has an upper-case host";
        if (path.empty()) return "has no path";
        return PathProblem(path);
    }
    if (scheme == "http") {
        if (netloc.find('@') != std::string_view::npos) return "carries userinfo";
        if (Lower(netloc.substr(0, netloc.find(':'))) == "localhost")
            return "names localhost: a loopback return is the literal 127.0.0.1 or [::1]";
        if (netloc == "127.0.0.1" || netloc == "[::1]") return "names no port: a loopback return carries the port the app bound";
        std::string_view port;
        if (netloc.rfind("127.0.0.1:", 0) == 0) port = netloc.substr(10);
        else if (netloc.rfind("[::1]:", 0) == 0) port = netloc.substr(6);
        else return "is http on a host that is not a loopback literal (127.0.0.1 or [::1])";
        if (!IsPort(port)) return "carries a port that is not a whole number from 1 to 65535, written plainly";
        if (path.empty()) return "has no path";
        return PathProblem(path);
    }
    if (Lower(scheme) != scheme) return "has an upper-case scheme: a custom scheme is lower-case";
    if (!IsScheme(scheme)) return "has a scheme of characters a scheme may not hold";
    for (const char* refused : {"http", "https", "javascript", "data", "file"})
        if (scheme == refused) return "uses a scheme a return address may never use";
    if (rest.empty()) return "has no path after the scheme";
    if (rest.find('@') != std::string_view::npos) return "carries userinfo";
    return PathProblem(rest);
}

// An address's scheme (lower case), host with its port (lower case, a default port dropped) and path, up to its query.
struct Page {
    std::string scheme, host, path;
};

std::optional<Page> PageOf(std::string_view url) {
    size_t sep = url.find("://");
    if (sep == std::string_view::npos || sep == 0) return std::nullopt;
    Page p;
    p.scheme = Lower(url.substr(0, sep));
    std::string_view rest = url.substr(sep + 3);
    size_t end = rest.find_first_of("?#");
    if (end != std::string_view::npos) rest = rest.substr(0, end);
    size_t slash = rest.find('/');
    std::string_view host = rest.substr(0, slash);
    p.path = slash == std::string_view::npos ? std::string() : std::string(rest.substr(slash));
    if (p.scheme == "http" || p.scheme == "https") {
        p.host = Lower(host);
        const std::string dflt = p.scheme == "http" ? ":80" : ":443";
        if (p.host.size() > dflt.size() && p.host.compare(p.host.size() - dflt.size(), dflt.size(), dflt) == 0)
            p.host.resize(p.host.size() - dflt.size());
        if (p.path.empty()) p.path = "/";
    } else {
        p.host = std::string(host);
    }
    return p;
}

// The scheme, the host with its port, and the path, each exactly; a trailing slash tolerated on https alone (the Unity
// SDK's SamePage).
bool SamePage(std::string_view a, std::string_view b) {
    std::optional<Page> x = PageOf(a), y = PageOf(b);
    if (!x || !y || x->scheme != y->scheme || x->host != y->host) return false;
    if (x->scheme == "https") {
        auto trim = [](std::string p) {
            if (!p.empty() && p.back() == '/') p.pop_back();
            return p;
        };
        return trim(x->path) == trim(y->path);
    }
    return x->path == y->path;
}

// The site of an API root: its scheme and host ("https://www.onlyworlds.com" of ".../api/v2").
std::string SiteOf(const std::string& base_url) {
    std::string base = base_url.empty() ? std::string(OWClient::DefaultBaseUrl) : base_url;
    size_t sep = base.find("://");
    size_t start = sep == std::string::npos ? 0 : sep + 3;
    size_t end = base.find_first_of("/?#", start);
    return end == std::string::npos ? base : base.substr(0, end);
}

std::string ApiRoot(const std::string& base_url) {
    std::string base = base_url.empty() ? std::string(OWClient::DefaultBaseUrl) : base_url;
    while (!base.empty() && base.back() == '/') base.pop_back();
    return base;
}

OWSignInError Err(const char* reason, std::string message, int status = 0, std::string code = "",
                  std::string param = "") {
    OWSignInError e;
    e.reason = reason;
    e.message = std::move(message);
    e.status = status;
    e.code = std::move(code);
    e.param = std::move(param);
    return e;
}

OWSignInStart Refused(std::string why) {
    OWSignInStart s;
    s.error = Err(R::Failed, std::move(why));
    return s;
}

OWSignInStart Make(const std::string& client_id, const std::string& redirect_uri, const std::optional<std::string>& scope,
                   const std::string& base_url, const OWRandomSource& random, OWSignInPolicy policy) {
    std::optional<std::string> state = Draw(random);
    std::optional<std::string> verifier = state ? Draw(random) : std::nullopt;
    if (!state || !verifier) {
        return Refused("OnlyWorlds sign-in could not make a secure sign-in: the system's random source failed. Nothing "
                       "was opened or sent.");
    }
    OWSignInStart s;
    OWSignInBegun& b = s.value;
    b.state = *state;
    b.verifier = *verifier;
    b.client_id = client_id;
    b.redirect_uri = redirect_uri;
    b.scope = scope;
    b.policy = policy;
    b.pending = true;
    b.url = SiteOf(base_url) + "/signin/authorize?client_id=" + FormEncode(client_id) +
            "&redirect_uri=" + FormEncode(redirect_uri) + "&state=" + FormEncode(b.state) +
            "&code_challenge=" + FormEncode(OWSignIn::PkceChallenge(b.verifier)) + "&code_challenge_method=S256";
    if (scope) b.url += "&scope=" + FormEncode(*scope);
    return s;
}

bool Holds(const std::string& text, const std::string& secret) {
    return !secret.empty() && text.find(secret) != std::string::npos;
}

const OWJsonValue* Member(const OWJsonValue* object, std::string_view key) {
    return object && object->IsObject() ? object->Find(key) : nullptr;
}

std::optional<std::string> TextOf(const OWJsonValue* v) {
    if (!v || !v->IsString() || v->Text().empty()) return std::nullopt;
    return v->Text();
}

// The token's own revoke, sent and never read: DELETE /account/tokens/{id} with the token as its Bearer.
void Abandon(const std::shared_ptr<OWTransport>& transport, const std::string& root, const std::string& token,
             const std::string& token_id) {
    OWRequest r;
    r.method = "DELETE";
    r.url = root + "/account/tokens/" + Segment(token_id);
    r.headers.emplace_back("Authorization", "Bearer " + token);
    transport->Send(std::move(r), [](OWResponse) {});
}

// The exchange's answer read: the token, or why none. `code` and `verifier` never reach the error's words.
OWSignInReply ReadExchange(const OWResponse& res, const std::string& code, const std::string& verifier) {
    OWSignInReply out;
    if (res.status == 0 || !res.failure.empty()) {
        out.error = Err(R::Offline, "OnlyWorlds could not be reached: signing in needs a connection.");
        return out;
    }
    OWJsonParseResult parsed = OWJson::Parse(res.body);
    const OWJsonValue* answer = parsed.ok && parsed.value.IsObject() ? &parsed.value : nullptr;
    const OWJsonValue* err = Member(answer, "error");
    std::optional<std::string> said = TextOf(Member(err, "message"));
    std::string err_code = TextOf(Member(err, "code")).value_or("");
    std::string err_param = TextOf(Member(err, "param")).value_or("");
    std::optional<std::string> token = TextOf(Member(answer, "token"));
    auto secret = [&](const std::string& s) {
        return Holds(s, code) || Holds(s, verifier) || (token && Holds(s, *token)) || Holds(s, "ow_a_");
    };
    auto words = [&](const std::string& fallback) { return said && !secret(*said) ? *said : fallback; };
    if (secret(err_code)) err_code.clear();
    if (secret(err_param)) err_param.clear();

    if (res.status == 429) {
        out.error = Err(R::RateLimited, words("Too many sign-in attempts. Wait a while, then try again."), 429, err_code,
                        err_param);
        if (const std::string* after = res.Header("Retry-After"))
            out.error->retry_after = OWApiError::ParseRetryAfter(*after, static_cast<int64_t>(std::time(nullptr)));
        return out;
    }
    if (res.status == 400 && err_code == "invalid_grant") {
        out.error = Err(R::InvalidGrant,
                        words("The sign-in code could not be exchanged: it was used, expired, or made for another "
                              "tool. Start again."),
                        400, err_code, err_param);
        return out;
    }
    const OWJsonValue* account = Member(answer, "account");
    const OWJsonValue* account_id = Member(account, "id");
    if (!res.IsSuccess() || !token || !account_id || !account_id->IsString()) {
        out.error = Err(R::Failed, words("Signing in did not work (" + std::to_string(res.status) + ")."), res.status,
                        err_code, err_param);
        return out;
    }
    OWSignInResult& v = out.value;
    v.token = *token;
    v.token_id = TextOf(Member(answer, "token_id"));
    v.token_type = "bearer";
    v.expires_at = TextOf(Member(answer, "expires_at"));
    if (v.expires_at) {
        if (std::optional<OWTimeKey> at = OWMessage::TimeKey(Member(answer, "expires_at"))) v.expires_at_unix = at->seconds;
    }
    v.account.id = account_id->Text();
    const OWJsonValue* username = Member(account, "username");
    v.account.username = username && username->IsString() ? username->Text() : "";
    std::optional<std::string> scope = TextOf(Member(answer, "scope"));
    if (scope && *scope == OWSignIn::ReadScope) v.scope = *scope;
    return out;
}

// -- The listener's head -------------------------------------------------------------------------------------------------

std::string_view TrimSpace(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

std::string Page200(const char* words) {
    const std::string body = std::string("<!doctype html><html><head><meta charset=\"utf-8\"><title>OnlyWorlds</title>"
                                         "</head><body><p>") + words + "</p></body></html>";
    return "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " +
           std::to_string(body.size()) +
           "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n" + body;
}

}  // namespace

// -- The records' printed forms ----------------------------------------------------------------------------------------

std::string OWSignInBegun::ToString() const {
    return "OWSignInBegun(" + client_id + ", " + redirect_uri + (pending ? ", pending)" : ", spent)");
}

bool OWSignInResult::IsExpired(int64_t now_unix) const { return expires_at_unix && now_unix >= *expires_at_unix; }

std::string OWSignInResult::ToString() const {
    return "OWSignInResult(" + account.username + ", " + (expires_at ? "until " + *expires_at : std::string("no end")) +
           ")";
}

std::string OWSignInError::ToString() const { return "OnlyWorlds sign-in " + reason + ": " + message; }

// -- The calls ---------------------------------------------------------------------------------------------------------

namespace OWSignIn {

OWSignInStart Begin(const std::string& client_id, const std::string& redirect_uri,
                    const std::optional<std::string>& scope, const std::string& base_url, const OWRandomSource& random) {
    if (client_id.empty())
        return Refused("Begin needs a client id: the tool's id in onlyworlds.com's list of sign-in clients. Nothing was "
                       "sent.");
    if (scope && *scope != ReadScope)
        return Refused("Begin: scope is \"world:read\" or none, got " + OWJson::Quote(*scope) + ". Nothing was sent.");
    if (const char* why = RedirectProblem(redirect_uri)) {
        return Refused(std::string("Begin: the return address ") + why +
                       ". Pass the registered return address: https://<host>/<path>, or for a native app "
                       "http://127.0.0.1:<port>/<path> with the port it bound, or its own scheme, <scheme>://<path>. "
                       "Nothing was sent.");
    }
    return Make(client_id, redirect_uri, scope, base_url, random, OWSignInPolicy::Plain);
}

OWSignInStart BeginForGame(int port, const std::string& base_url, const OWRandomSource& random) {
    if (port < 1 || port > 65535)
        return Refused("BeginForGame: the port the listener bound, 1 to 65535; got " + std::to_string(port) +
                       ". Nothing was sent.");
    const std::string redirect = "http://127.0.0.1:" + std::to_string(port) + GamesReturnPath;
    return Make(GamesClientId, redirect, std::string(ReadScope), base_url, random, OWSignInPolicy::GamesReadOnly);
}

void Complete(OWSignInBegun& pending, const std::string& url, const OWJoinConfig& where, OWSignInHandler done) {
    auto fail = [&done](const char* reason, std::string message, std::string code = "") {
        OWSignInReply r;
        r.error = Err(reason, std::move(message), 0, std::move(code));
        done(std::move(r));
    };
    if (!where.transport)
        return fail(R::Failed, "Complete: a transport is required: the core has no HTTP of its own. Nothing was sent, "
                               "and the sign-in is still pending.");
    if (url.empty()) return fail(R::Failed, "Complete: the address the return reached is required. Nothing was sent.");
    if (!pending.pending || pending.state.empty() || pending.verifier.empty() || pending.redirect_uri.empty() ||
        pending.client_id.empty())
        return fail(R::StateMismatch, "No sign-in is pending here: start again from the sign-in button.");

    // A return without this sign-in's state leaves it pending. Once the state matches, it is spent whatever follows.
    std::optional<std::string> code = QueryValue(url, "code");
    if (QueryValue(url, "state") != pending.state)
        return fail(R::StateMismatch, "This page was not reached from the sign-in that was started here: start again.");
    pending.pending = false;
    if (!SamePage(url, pending.redirect_uri))
        return fail(R::StateMismatch, "This page is not the return address the sign-in was started with.");
    std::optional<std::string> returned = QueryValue(url, "error");
    if ((!code || code->empty()) && returned) {
        if (*returned == "access_denied")
            return fail(R::Cancelled, "The sign-in was cancelled on onlyworlds.com: nothing was shared.");
        return fail(R::Failed, "The sign-in came back without signing in.", *returned);
    }
    if (!code || code->empty())
        return fail(R::StateMismatch, "This page was not reached from the sign-in that was started here: start again.");

    const std::string root = ApiRoot(where.base_url);
    OWRequest request;
    request.method = "POST";
    request.url = root + "/auth/token";
    request.headers.emplace_back("Content-Type", "application/json");
    request.body = "{\"grant_type\":\"authorization_code\",\"code\":" + OWJson::Quote(*code) +
                   ",\"code_verifier\":" + OWJson::Quote(pending.verifier) +
                   ",\"client_id\":" + OWJson::Quote(pending.client_id) +
                   ",\"redirect_uri\":" + OWJson::Quote(pending.redirect_uri) + "}";

    auto answered = std::make_shared<bool>(false);
    std::shared_ptr<OWTransport> transport = where.transport;
    const bool games = pending.policy == OWSignInPolicy::GamesReadOnly;
    transport->Send(std::move(request), [answered, transport, root, games, code = *code, verifier = pending.verifier,
                                         done](OWResponse res) {
        if (*answered) return;
        *answered = true;
        OWSignInReply r = ReadExchange(res, code, verifier);
        if (r.Ok() && games && !r.value.scope) {
            // Not what the games' entry mints: the token is not handed out. Its own revoke is sent when keel named its
            // id, and nobody waits for it: the outcome is the same whatever it answers.
            const bool sent = r.value.token_id.has_value();
            if (sent) Abandon(transport, root, r.value.token, *r.value.token_id);
            OWSignInReply refused;
            refused.error = Err(R::NotReadOnly,
                                std::string("OnlyWorlds answered a sign-in that is not read-only. The game did not take "
                                            "it ") +
                                    (sent ? "and asked OnlyWorlds to end it."
                                          : "and could not end it: it can be ended on your account page."),
                                res.status);
            done(std::move(refused));
            return;
        }
        done(std::move(r));
    });
}

std::optional<size_t> HeadEnd(std::string_view bytes) {
    size_t at = bytes.find("\r\n\r\n");
    if (at == std::string_view::npos) return std::nullopt;
    return at + 4;
}

OWReturnVerdict ReadReturn(std::string_view head, int port, std::string_view path, std::string_view expected_state) {
    OWReturnVerdict none;
    if (expected_state.empty()) return none;
    size_t line_end = head.find("\r\n");
    if (line_end == std::string_view::npos) return none;
    std::string_view line = head.substr(0, line_end);
    // The request line: exactly "GET <target> HTTP/1.x", the target origin-form.
    if (line.rfind("GET ", 0) != 0) return none;
    std::string_view rest = line.substr(4);
    size_t space = rest.find(' ');
    if (space == std::string_view::npos) return none;
    std::string_view target = rest.substr(0, space);
    std::string_view version = rest.substr(space + 1);
    if (version != "HTTP/1.1" && version != "HTTP/1.0") return none;
    if (target.empty() || target[0] != '/') return none;
    size_t q = target.find('?');
    if (target.substr(0, q) != path) return none;

    // Exactly one Host, exactly 127.0.0.1:<port>.
    int hosts = 0;
    std::string host;
    size_t at = line_end + 2;
    while (at < head.size()) {
        size_t end = head.find("\r\n", at);
        if (end == std::string_view::npos) break;
        std::string_view field = head.substr(at, end - at);
        at = end + 2;
        if (field.empty()) break;
        size_t colon = field.find(':');
        if (colon == std::string_view::npos) return none;
        if (Lower(field.substr(0, colon)) == "host") {
            ++hosts;
            host = std::string(TrimSpace(field.substr(colon + 1)));
        }
    }
    if (hosts != 1 || host != "127.0.0.1:" + std::to_string(port)) return none;

    std::optional<std::string> state = QueryValue(target, "state");
    std::optional<std::string> code = QueryValue(target, "code");
    std::optional<std::string> error = QueryValue(target, "error");
    if (!state || *state != expected_state) return none;
    const bool has_code = code && !code->empty();
    if (!has_code && !error) return none;
    OWReturnVerdict v;
    v.right = true;
    v.cancelled = !has_code;
    v.url = "http://127.0.0.1:" + std::to_string(port) + std::string(target);
    return v;
}

std::string ReturnPage(bool cancelled) {
    return Page200(cancelled ? "Sign-in cancelled. Nothing was shared. You can close this tab."
                             : "Back to the game: you can close this tab.");
}

std::string NotFoundAnswer() {
    return "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
}

std::string PkceChallenge(std::string_view verifier) {
    std::array<uint8_t, 32> h = Sha256(verifier);
    return Base64Url(h.data(), h.size());
}

std::string Base64Url(const uint8_t* data, size_t size) {
    static const char* const A = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    size_t i = 0;
    for (; i + 2 < size; i += 3) {
        uint32_t n = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8) | data[i + 2];
        out.push_back(A[(n >> 18) & 63]);
        out.push_back(A[(n >> 12) & 63]);
        out.push_back(A[(n >> 6) & 63]);
        out.push_back(A[n & 63]);
    }
    if (size - i == 1) {
        uint32_t n = uint32_t(data[i]) << 16;
        out.push_back(A[(n >> 18) & 63]);
        out.push_back(A[(n >> 12) & 63]);
    } else if (size - i == 2) {
        uint32_t n = (uint32_t(data[i]) << 16) | (uint32_t(data[i + 1]) << 8);
        out.push_back(A[(n >> 18) & 63]);
        out.push_back(A[(n >> 12) & 63]);
        out.push_back(A[(n >> 6) & 63]);
    }
    return out;
}

}  // namespace OWSignIn
}  // namespace OnlyWorlds
