// The European releases: one in English, Italian, Dutch and Swedish, one in Spanish. Both hold the same program, apart from
// the header's signature and certificate. It is the USA one's, built a day earlier:
// one function (0xACFE0) is 0x50 bytes shorter, so all code after it stands 0x50 lower and all
// data 0x60. The port's hooks and its config name USA addresses, so the program from the player's disc is moved to
// where the USA one has it before anything reads it, and every address in it is raised to match. The function itself
// stays the European one. Which places hold an address is in europe_sites.inc, from tools/release_sites.py.
#include "common/europe.h"

#include <cstring>

#include "app/app.h"
#include "core/log.h"
#include "xbe/xbe.h"

namespace {

constexpr struct {
    const char *sha1, *adapted;  // of the disc's default.xbe, and of what comes out, the same for everyone
} kReleases[] = {
    {"23f33f07f3b70ed84debeb9af137081f3f2261f3", "152bda0ab1b93512ba4e193f93140c8f42800e94"},  // En, It, Nl, Sv
    {"49eaf0afab35251e5f254bdf339be44baeaab6a6", "6702d2b57a0d093374cef6f3f00303833926896c"},  // Spain
};

constexpr uint32_t kText = 0x11000, kTextFile = 0x1000;  // .text in memory and in the file
constexpr uint32_t kTail = 0xAD200, kTextEnd = 0x38461C;  // in the European release: after the function, .text's end
constexpr uint32_t kCodeShift = 0x50, kDataShift = 0x60;
constexpr uint32_t kEntry = 0x128, kThunk = 0x158;  // header fields, each under a key

// base64 of the gaps between the places in the file, each a varint shifted left by one; bit 0 = relative to itself
constexpr char kSites[] =
#include "common/europe_sites.inc"
    ;

uint32_t Moved(uint32_t address) {
    if (address < kTail) return address;
    return address + (address < kTextEnd ? kCodeShift : kDataShift);
}

int Digit(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

}  // namespace

bool AdaptEurope(const std::string& sha1, std::vector<uint8_t>& xbe) {
    const char* adapted = nullptr;
    for (const auto& r : kReleases)
        if (sha1 == r.sha1) adapted = r.adapted;
    if (!adapted) return false;
    std::vector<uint8_t> d = xbe;
    auto get = [&](uint32_t at) {
        uint32_t v;
        std::memcpy(&v, &d[at], 4);
        return v;
    };
    auto put = [&](uint32_t at, uint32_t v) { std::memcpy(&d[at], &v, 4); };

    // the sections and where they stood, for addresses relative to themselves
    struct Span {
        uint32_t file, size, address;
    };
    std::vector<Span> spans;
    const uint32_t base = get(0x104), table = get(0x120) - base;
    for (uint32_t i = 0; i < get(0x11C); i++) {
        const uint32_t s = table + i * 56;
        spans.push_back({get(s + 12), get(s + 16), get(s + 4)});
    }

    constexpr uint32_t from = kTail - kText + kTextFile, size = kTextEnd - kTail;
    std::memmove(&d[from + kCodeShift], &d[from], size);
    std::memset(&d[from], 0xCC, kCodeShift);

    auto relative = [&](uint32_t at) {
        for (const Span& s : spans) {
            const bool text = s.address == kText;
            if (at < s.file || at >= s.file + s.size + (text ? kCodeShift : 0)) continue;
            const uint32_t was = s.address + at - s.file - (text && at >= from ? kCodeShift : 0);
            put(at, Moved(was + 4 + get(at)) - Moved(was) - 4);
            return;
        }
    };
    uint32_t bits = 0, held = 0, value = 0, shift = 0, at = 0;
    for (const char* c = kSites; *c && Digit(*c) >= 0; c++) {
        bits = bits << 6 | uint32_t(Digit(*c));
        held += 6;
        if (held < 8) continue;
        held -= 8;
        const uint32_t byte = bits >> held & 0xFF;
        value |= (byte & 0x7F) << shift;
        shift += 7;
        if (byte & 0x80) continue;
        at += value >> 1;
        if (size_t(at) + 4 > d.size()) return false;
        if (value & 1) relative(at);
        else put(at, Moved(get(at)));
        value = shift = 0;
    }

    put(kEntry, Moved(get(kEntry) ^ xbe::kRetailEntryKey) ^ xbe::kRetailEntryKey);
    put(kThunk, Moved(get(kThunk) ^ xbe::kRetailThunkKey) ^ xbe::kRetailThunkKey);

    if (const std::string made = app::Sha1(d); made != adapted) {
        LOGE("Game: this European release did not come out as it should, sha1 %s", made.c_str());
        return false;
    }
    xbe = std::move(d);
    return true;
}
