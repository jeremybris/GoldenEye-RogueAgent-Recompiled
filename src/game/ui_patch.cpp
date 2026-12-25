// Buttons added to the game's own menus: "Recomp Settings" and "Cheat Codes" to the pause menu's Options page and to
// Profile Options, "Quit Game" to the main menu. The pages are EA Apt movies (Flash, compiled) in .big archives on the disc. The archive is changed in memory as the
// game opens it: the new button, its scripts and its strings go behind the movie's own data, which the loader reaches by
// offset alone. The disc image is never written.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "core/host_file.h"
#include "core/log.h"
#include "game/ui_patch.h"
#include "kernel/kernel.h"

namespace {

// movie: +0x08 frame count, +0x0C frames of {item count, items}; an item is a pointer to {type, ...}
constexpr uint32_t kFrameCount = 0x08;
constexpr uint32_t kFrames = 0x0C;
// placed object, 0x40 bytes: flags, depth, character, matrix with x and y, name, clip events
constexpr uint32_t kPlaceObject = 3;
constexpr uint32_t kPlaceSize = 0x40;
constexpr uint32_t kFlags = 0x04;  // bit 0 changes the one at that depth, bit 2 has a matrix
constexpr uint32_t kDepth = 0x08;
constexpr uint32_t kY = 0x24;
constexpr uint32_t kName = 0x34;
constexpr uint32_t kEvents = 0x3C;  // {count, entries of {event, key, script}}
constexpr uint32_t kEventSize = 12;
constexpr uint32_t kLoadEvent = 0x200;

// script codes; a code's operands start at the next multiple of four
enum Op : uint8_t {
    kGetVar = 0x1C,
    kSetVar = 0x1D,
    kInitArray = 0x42,
    kSetMember = 0x4F,
    kZero = 0x59,
    kFalse = 0x74,
    kNull = 0x75,
    kGetUrl = 0x83,
    kFunction = 0x9B,
    kPushString = 0xA1,
    kPushByte = 0xB5,
    kEnd = 0x00,
};

enum Neighbour { kLeft, kRight, kUp, kDown, kNeighbours };

struct Button {
    const char* label;
    const char* command;  // the FSCommand a press sends
    float y;
};
struct Shift {  // what stands between two heights moves
    float from, to, by;
};
struct Page {
    const char* movie;    // archive without .big
    const char* model;    // the button the new ones are copies of
    const char* above;    // its neighbours, in the ring the cursor walks
    const char* below;
    float below_y;        // where the one below moves to, 0 to leave it
    const char* handler;  // the page's script for keys on a plain button
    std::vector<Button> buttons;  // from the top
    std::vector<Shift> shifts;    // to make room
};
const Page kPages[] = {
    {"pgPsOpt", "button7", "button6", "button7", 399.0f, "_global.safeButtonHandleKey",
     {{"Recomp Settings", kRecompCommand, 351.0f}, {"Cheat Codes", kCheatCommand, 375.0f}},
     {{280.0f, 312.0f, -9.0f}, {320.0f, 350.0f, -15.0f}}},  // the two sensitivities, which stand apart from the other rows
    {"pgProOp", "button6", "button6", "button1", 0.0f, "_global.buttonHandleKey",
     {{"Recomp Settings", kRecompCommand, 332.4f}, {"Cheat Codes", kCheatCommand, 360.6f}}},
    {"pgMnMnu", "button6", "button6", "button1", 0.0f, "_global.buttonHandleKey", {{"Quit Game", kQuitCommand, 356.3f}}},
};
const char* const kPress = "pressRecomp";
constexpr uint32_t kNewDepth = 200;  // the first one's, above every depth the pages use

std::string Name(size_t button) { return "buttonRecomp" + std::to_string(button); }

class Movie {
public:
    Movie(std::vector<uint8_t> apt, uint32_t main) : d(std::move(apt)), main_(main) {}

    bool Add(const Page& page) {
        uint32_t frame = 0;
        const uint32_t model = Find(page.model, frame);
        const uint32_t above = FindIn(frame, page.above);  // other frames may have buttons of the same names
        const uint32_t below = FindIn(frame, page.below);
        if (!model || !above || !below) return false;

        for (uint32_t i = 0; i < Get(frame); i++) {
            const uint32_t item = Get(Get(frame + 4) + 4 * i);
            if (Get(item) != kPlaceObject || size_t(item) + kPlaceSize > d.size() || !(Get(item + kFlags) & 4)) continue;
            const float y = GetFloat(item + kY);
            for (const Shift& shift : page.shifts)
                if (y > shift.from && y < shift.to) PutFloat(item + kY, y + shift.by);
        }

        // the neighbours' links to the new buttons, set after their own load scripts
        const size_t last = page.buttons.size() - 1;
        AddLoadEvent(above, LinkScript(kDown, Name(0)));
        AddLoadEvent(below, LinkScript(kUp, Name(last)));

        for (size_t b = 0; b <= last; b++) {
            const uint32_t name = String(Name(b).c_str());
            const uint32_t script = ButtonScript(page, b);
            Align();
            const uint32_t place = Copy(model, page, b);
            Put(place + kName, name);
            const uint32_t events = Size();
            Word(1);
            Word(events + 8);
            Word(kLoadEvent);
            Word(0);
            Word(script);
            Put(place + kEvents, events);
            Append(frame, place);
        }

        // the later frames fade the model in and out by changing it, and place it again as they do
        const uint32_t depth = Get(model + kDepth), below_depth = Get(below + kDepth);
        if (page.below_y != 0.0f) PutFloat(below + kY, page.below_y);
        const uint32_t frames = Get(main_ + kFrames);
        for (uint32_t f = 0; f < Get(main_ + kFrameCount) && f < 1000; f++) {
            const uint32_t at = frames + 8 * f, count = Get(at), items = Get(at + 4);
            for (uint32_t i = 0; i < count && i < 1000; i++) {
                const uint32_t item = Get(items + 4 * i);
                if (Get(item) != kPlaceObject || size_t(item) + kPlaceSize > d.size() || !(Get(item + kFlags) & 1)) continue;
                const uint32_t of = Get(item + kDepth);
                for (size_t b = 0; of == depth && b <= last; b++) Append(at, Copy(item, page, b));
                if (of == below_depth && page.below_y != 0.0f && Get(item + kFlags) & 4) PutFloat(item + kY, page.below_y);
            }
        }
        return true;
    }

    std::vector<uint8_t> d;

private:
    uint32_t Size() const { return uint32_t(d.size()); }
    uint32_t Get(uint32_t at) const {
        uint32_t v = 0;
        if (size_t(at) + 4 <= d.size()) std::memcpy(&v, &d[at], 4);
        return v;
    }
    void Put(uint32_t at, uint32_t v) { std::memcpy(&d[at], &v, 4); }
    float GetFloat(uint32_t at) const {
        float v;
        std::memcpy(&v, &d[at], 4);
        return v;
    }
    void PutFloat(uint32_t at, float v) { std::memcpy(&d[at], &v, 4); }
    void Byte(uint8_t v) { d.push_back(v); }
    void Word(uint32_t v) {
        d.resize(d.size() + 4);
        Put(Size() - 4, v);
    }
    void Align() {
        while (d.size() % 4) d.push_back(0);
    }
    uint32_t String(const char* s) {
        Align();
        const uint32_t at = Size();
        d.insert(d.end(), s, s + std::strlen(s) + 1);
        Align();
        return at;
    }
    bool NameIs(uint32_t at, const char* name) const {
        const size_t n = std::strlen(name) + 1;
        return at && at + n <= d.size() && !std::memcmp(&d[at], name, n);
    }

    // an item of the model's as a new button's
    uint32_t Copy(uint32_t item, const Page& page, size_t button) {
        Align();
        const uint32_t at = Size();
        d.resize(d.size() + kPlaceSize);
        std::memcpy(&d[at], &d[item], kPlaceSize);
        Put(at + kDepth, kNewDepth + uint32_t(button));
        if (Get(at + kFlags) & 4) PutFloat(at + kY, page.buttons[button].y);
        return at;
    }

    // the frame's list of items, one longer
    void Append(uint32_t frame, uint32_t item) {
        const uint32_t count = Get(frame), items = Get(frame + 4), list = Size();
        for (uint32_t i = 0; i < count; i++) Word(Get(items + 4 * i));
        Word(item);
        Put(frame, count + 1);
        Put(frame + 4, list);
    }

    // a named object the frame places
    uint32_t FindIn(uint32_t frame, const char* name) const {
        const uint32_t count = Get(frame), items = Get(frame + 4);
        for (uint32_t i = 0; frame && i < count && i < 1000; i++) {
            const uint32_t item = Get(items + 4 * i);
            if (Get(item) != kPlaceObject || size_t(item) + kPlaceSize > d.size()) continue;
            if (NameIs(Get(item + kName), name) && Get(item + kEvents)) return item;
        }
        return 0;
    }

    // a named object as first placed, and the frame that places it
    uint32_t Find(const char* name, uint32_t& frame) const {
        const uint32_t frames = Get(main_ + kFrames);
        for (uint32_t f = 0; f < Get(main_ + kFrameCount) && f < 1000; f++) {
            frame = frames + 8 * f;
            if (const uint32_t item = FindIn(frame, name)) return item;
        }
        return 0;
    }

    void AddLoadEvent(uint32_t place, uint32_t script) {
        const uint32_t old = Get(place + kEvents), count = Get(old), entries = Get(old + 4);
        Align();
        const uint32_t events = Size();
        Word(count + 1);
        Word(events + 8);
        for (uint32_t i = 0; i < count * kEventSize; i += 4) Word(Get(entries + i));
        Word(kLoadEvent);
        Word(0);
        Word(script);
        Put(place + kEvents, events);
    }

    // Scripts. Strings go in first: a script is one unbroken run

    void Code(Op op, uint32_t a) {
        Byte(op);
        Align();
        Word(a);
    }

    // neighbor[side] = name
    uint32_t LinkScript(int side, const std::string& name) {
        const uint32_t neighbor = String("neighbor"), button = String(name.c_str());
        const uint32_t at = Size();
        Code(kPushString, neighbor);
        Byte(kGetVar);
        Byte(kPushByte);
        Byte(uint8_t(side));
        Code(kPushString, button);
        Byte(kSetMember);
        Byte(kEnd);
        Align();
        return at;
    }

    // the variables every button of these pages sets on load, and the function its press runs
    uint32_t ButtonScript(const Page& page, size_t button) {
        const Button& own = page.buttons[button];
        const std::string up = button ? Name(button - 1) : page.above;
        const std::string down = button + 1 < page.buttons.size() ? Name(button + 1) : page.below;
        const std::pair<uint32_t, uint32_t> texts[] = {
            {String("label"), String(own.label)},
            {String("strKeyHandler"), String(page.handler)},
            {String("strConfirm"), String(kPress)},
            {String("strChild"), String("null")},
            {String("strScrollHandler"), String("null")},
        };
        const uint32_t parameter = String("parameter"), neighbor = String("neighbor"), group = String("group");
        const uint32_t animate = String("confirmAnim"), press = String(kPress), empty = String("");
        const uint32_t command = String((std::string("FSCommand:") + own.command).c_str());
        const uint32_t sides[kNeighbours] = {0, 0, String(up.c_str()), String(down.c_str())};

        const uint32_t at = Size();
        for (const auto& [name, value] : texts) {
            Code(kPushString, name);
            Code(kPushString, value);
            Byte(kSetVar);
        }
        Code(kPushString, group);
        Byte(kNull);
        Byte(kSetVar);
        Code(kPushString, animate);  // the pressed look ends the page
        Byte(kFalse);
        Byte(kSetVar);
        for (uint32_t array : {parameter, neighbor}) {
            Code(kPushString, array);
            Byte(kZero);
            Byte(kInitArray);
            Byte(kSetVar);
        }
        for (int side = 0; side < kNeighbours; side++) {
            Code(kPushString, neighbor);
            Byte(kGetVar);
            Byte(kPushByte);
            Byte(uint8_t(side));
            if (sides[side]) Code(kPushString, sides[side]);
            else Byte(kNull);
            Byte(kSetMember);
        }
        // pressRecomp = function() { getURL("FSCommand:<command>", "") }
        Code(kPushString, press);
        Code(kFunction, empty);  // its name, parameters, size, and two words the loader fills
        Word(0);
        Word(empty);
        const uint32_t size = Size();
        Word(0);
        Word(0x98765432);
        Word(0x12345678);
        const uint32_t body = Size();
        Code(kGetUrl, command);
        Word(empty);
        Put(size, Size() - body);
        Byte(kSetVar);
        Byte(kEnd);
        Align();
        return at;
    }

    uint32_t main_;
};

uint32_t Big(const uint8_t* p) { return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

// one page's archive: "BIGF", size, entry count and header size, then {offset, size, name}, big endian but the size
bool Patch(const Page& page, std::vector<uint8_t>& big) {
    if (big.size() < 16 || std::memcmp(big.data(), "BIGF", 4)) return false;
    const std::string apt_name = std::string(page.movie) + ".apt", const_name = std::string(page.movie) + ".const";
    size_t apt_entry = 0, const_entry = 0, p = 16;
    for (uint32_t i = 0; i < Big(&big[8]); i++) {
        const uint8_t* end = p + 8 < big.size() ? static_cast<const uint8_t*>(std::memchr(&big[p + 8], 0, big.size() - p - 8)) : nullptr;
        if (!end) return false;
        const char* name = reinterpret_cast<const char*>(&big[p + 8]);
        if (size_t(Big(&big[p])) + Big(&big[p + 4]) > big.size()) return false;
        if (!_stricmp(name, apt_name.c_str())) apt_entry = p;
        if (!_stricmp(name, const_name.c_str())) const_entry = p;
        p = size_t(end - big.data()) + 1;
    }
    if (!apt_entry || !const_entry || Big(&big[const_entry + 4]) < 0x20) return false;
    uint32_t main;  // where the movie starts in the .apt
    std::memcpy(&main, &big[Big(&big[const_entry]) + 0x14], 4);

    const uint32_t from = Big(&big[apt_entry]);
    Movie movie({big.begin() + from, big.begin() + from + Big(&big[apt_entry + 4])}, main);
    if (!movie.Add(page)) return false;

    // the longer movie at the archive's end, aligned as its files are
    while (big.size() % 0x80) big.push_back(0);
    const uint32_t entry[2] = {uint32_t(big.size()), uint32_t(movie.d.size())};
    big.insert(big.end(), movie.d.begin(), movie.d.end());
    while (big.size() % 0x80) big.push_back(0);
    for (int w = 0; w < 2; w++)
        for (int b = 0; b < 4; b++) big[apt_entry + 4 * w + b] = uint8_t(entry[w] >> (24 - 8 * b));
    const uint32_t size = uint32_t(big.size());
    std::memcpy(&big[4], &size, 4);
    return true;
}

template <int kPage>
bool PatchPage(std::vector<uint8_t>& big) {
    if (Patch(kPages[kPage], big)) return true;
    LOGW("%s.big is not the page known here: no %s on it", kPages[kPage].movie, kPages[kPage].buttons[0].label);
    return false;
}

}  // namespace

void InstallUiPatches() {
    kernel::PatchGameFile("pgPsOpt.big", PatchPage<0>);
    kernel::PatchGameFile("pgProOp.big", PatchPage<1>);
    kernel::PatchGameFile("pgMnMnu.big", PatchPage<2>);
}
