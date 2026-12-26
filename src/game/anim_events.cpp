// The events of an animation (a punch lands, a gun fires, a foot comes down), each sent once whatever the frame rate.
//
// 0x7BCC0 looks at an animation after each step of time and sends what lies between its last frame and its new one, in
// whole frames of 30 a second. Its first step has no last frame, so it sends what lies up to the new one. The game takes
// "the new frame is not past the old one" for an animation that has started over, and then sends the rest of it: at more
// than 30 pictures a second the first step ends within the frame it began in, so every event of the animation went out
// at once, and again when its time came. A blow did its damage twice and the Mag-Rail fired twice.
#include <bit>

#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::R16;
using kernel::R32;

constexpr uint32_t kOwner = 0x30;        // -> 8 past what the events are sent to
constexpr uint32_t kEventCount = 0xA8;
constexpr uint32_t kEvents = 0xAC;       // -> {short frame, short id, 8 bytes of arguments} each
constexpr uint32_t kStarted = 0xB4;      // byte: a step has been looked at
constexpr uint32_t kEventSize = 12;
constexpr uint16_t kSoundEvent = 0xC811;  // goes to the owner by its first argument as well
constexpr uint32_t kSetSound = 0x83FE0, kGetSound = 0x83FF0;
constexpr uint32_t kSend = 0x28, kSendSound = 0x2C;  // the owner's virtual functions

// 0x7BA60 (this = the animation; first frame, last frame, time, all floats; ret 12) sends the events of a span of frames
X86_EXTERN_FUNC(__imp__sub_0007BA60);
X86_FUNC(sub_0007BA60) {
    const uint32_t self = ctx.ecx;
    const int first = int(std::bit_cast<float>(R32(ctx.esp + 4)));
    const int last = int(std::bit_cast<float>(R32(ctx.esp + 8)));
    if (base[self + kStarted] || first < last) return __imp__sub_0007BA60(ctx, base);
    auto call = [&](uint32_t object, uint32_t fn, std::initializer_list<uint32_t> args) {
        ctx.ecx = object;
        return kernel::CallGuest(ctx, fn, args);
    };
    // an event may change the animation: everything is read anew, as the game does
    for (uint32_t i = 0; i < R32(self + kEventCount); i++) {
        const uint32_t event = R32(self + kEvents) + i * kEventSize;
        if (int(R16(event)) > last) continue;
        auto owner = [&] { const uint32_t o = R32(self + kOwner); return o ? o - 8 : 0; };
        if (R16(event + 2) == kSoundEvent) {
            call(self, kSetSound, {R16(event + 4)});
            const uint32_t to = owner();
            call(to, R32(R32(to) + kSendSound), {call(self, kGetSound, {})});
        }
        const uint32_t to = owner();
        call(to, R32(R32(to) + kSend), {R32(self + kEvents) + i * kEventSize});
    }
    ctx.ecx = self;
    kernel::Return(ctx, 0, 3);
}
