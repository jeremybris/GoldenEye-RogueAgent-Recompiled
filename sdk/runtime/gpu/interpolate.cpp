#include "gpu/interpolate.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/diag.h"
#include "core/log.h"
#include "gpu/shaders.h"
#include "kernel/kernel.h"

namespace gpu {

namespace {

// an instruction's fields, as shaders.cpp reads them
struct Fields {
    const uint32_t* t;
    uint32_t f(int word, int bit, int len) const { return (t[word] >> bit) & ((1u << len) - 1); }
};
constexpr uint32_t kTemporary = 1, kConstant = 3;  // an operand's kind
constexpr uint32_t kArl = 13;
constexpr uint32_t kPosition = 12;  // oPos read back as a temporary
constexpr uint32_t kPaletteLooked = 12;  // registers of a palette that tell one figure from another

// the operands a MAC opcode reads, a bit each for A, B and C
uint32_t MacOperands(uint32_t op) {
    switch (op) {
        case 0: return 0;
        case 1: case kArl: return 1;
        case 3: return 5;
        case 4: return 7;
        default: return 3;
    }
}

// the components an operand's swizzle reads, bits as in a write mask: x 8, y 4, z 2, w 1
uint32_t Reads(const Fields& k, int operand) {
    constexpr struct { int word, bit; } kLast[3] = {{1, 0}, {2, 17}, {2, 2}};  // the swizzle's w, the others above it
    uint32_t mask = 0;
    for (int i = 0; i < 4; i++) mask |= 8u >> k.f(kLast[operand].word, kLast[operand].bit + i * 2, 2);
    return mask;
}

float Dot3(const std::array<float, 4>& a, const std::array<float, 4>& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

bool Finite(const std::array<float, 4>& r) {
    return std::isfinite(r[0]) && std::isfinite(r[1]) && std::isfinite(r[2]) && std::isfinite(r[3]);
}

// The value turned over (a texture scrolled round to its start) or was set to something else, rather than moved
bool Steps(const std::array<float, 4>& a, const std::array<float, 4>& b) {
    for (size_t i = 0; i < 4; i++) {
        if (std::fabs(a[i] - b[i]) > 0.4f * std::max({1.0f, std::fabs(a[i]), std::fabs(b[i])})) return true;
    }
    return false;
}

using Matrix = std::array<double, 16>;

bool Invert(const Matrix& m, Matrix& out) {
    double a[4][8] = {};
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) a[r][c] = m[size_t(r * 4 + c)];
        a[r][4 + r] = 1;
    }
    for (int c = 0; c < 4; c++) {
        int best = c;
        for (int r = c + 1; r < 4; r++) {
            if (std::fabs(a[r][c]) > std::fabs(a[best][c])) best = r;
        }
        if (std::fabs(a[best][c]) < 1e-12) return false;
        std::swap(a[c], a[best]);
        const double by = 1 / a[c][c];
        for (double& v : a[c]) v *= by;
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            const double f = a[r][c];
            for (int k = 0; k < 8; k++) a[r][k] -= f * a[c][k];
        }
    }
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) out[size_t(r * 4 + c)] = a[r][4 + c];
    }
    return true;
}

Matrix Times(const Matrix& a, const Matrix& b) {
    Matrix m{};
    for (size_t r = 0; r < 4; r++) {
        for (size_t c = 0; c < 4; c++) {
            for (size_t k = 0; k < 4; k++) m[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
        }
    }
    return m;
}

uint32_t DataOf(uint32_t header) { return header ? kernel::R32(header + 4) : 0; }

}  // namespace

// from the last instruction back, what the position still depends on
const Interpolator::Program* Interpolator::ProgramOf(const VertexShader& vs) {
    uint64_t key = Hash(vs.program.data(), vs.program.size() * 4);
    auto& p = programs_[key];
    if (p) return p.get();
    p = std::make_unique<Program>();
    size_t end = 0;
    while (end + 4 <= vs.program.size()) {
        end += 4;
        if (vs.program[end - 1] & 1) break;  // last instruction
    }
    // by component: the lighting keeps its own values beside the position's in one register
    std::array<uint32_t, 16> live{};
    live[kPosition] = 0xF;
    bool a0 = false;
    for (size_t at = end; at >= 4; at -= 4) {
        Fields k{&vs.program[at - 4]};
        const uint32_t mac = k.f(1, 21, 4), ilu = k.f(1, 25, 3), r = k.f(3, 20, 4);
        const uint32_t mac_mask = k.f(3, 24, 4), ilu_mask = k.f(3, 16, 4), out_mask = k.f(3, 12, 4);
        const uint32_t ilu_reg = mac ? 1 : r;
        const bool to_position = out_mask && k.f(3, 11, 1) && (k.f(3, 3, 8) & 0xF) == 0;
        const bool out_ilu = k.f(3, 2, 1) == 1;
        const bool mac_temp = mac && mac != kArl && mac_mask && !(ilu && r == 1);
        const bool ilu_temp = ilu && ilu_mask;
        bool mac_used = (mac_temp && (live[r] & mac_mask)) || (mac == kArl && a0);
        bool ilu_used = ilu_temp && (live[ilu_reg] & ilu_mask);
        if (to_position && (live[kPosition] & out_mask)) (out_ilu ? ilu_used : mac_used) = true;
        if (mac_temp) live[r] &= ~mac_mask;
        if (ilu_temp) live[ilu_reg] &= ~ilu_mask;
        if (to_position) live[kPosition] &= ~out_mask;
        if (mac == kArl && mac_used) a0 = false;
        const uint32_t kind[3] = {k.f(2, 26, 2), k.f(2, 11, 2), k.f(3, 28, 2)};
        const uint32_t reg[3] = {k.f(2, 28, 4), k.f(2, 13, 4), k.f(2, 0, 2) << 2 | k.f(3, 30, 2)};
        const uint32_t read = MacOperands(mac) | (ilu ? 4u : 0u);
        const bool dots = mac == 6 || mac == 7;  // DPH, DP4
        const uint32_t used = (mac_used ? MacOperands(mac) : 0) | (ilu_used ? 4u : 0u);
        for (int i = 0; i < 3; i++) {
            if (!(read >> i & 1)) continue;
            const bool position = used >> i & 1;
            if (kind[i] == kTemporary && position && reg[i] <= kPosition) live[reg[i]] |= Reads(k, i);
            if (kind[i] != kConstant) continue;
            const uint32_t c = std::min(k.f(1, 13, 8), 191u);
            if (!k.f(3, 1, 1)) {
                (position ? p->direct : p->other)[c] = true;
                if (position && dots && i < 2) p->dotted[c] = true;
                if (mac == kArl && i == 0) p->index[c] = true;
            } else if (position) {
                p->palette = p->relative ? std::min(p->palette, c) : c;
                p->relative = true;
                a0 = true;
            }
        }
    }
    for (uint32_t c = 0; c + 4 <= 192 && p->matrix < 0; c++) {
        if (p->dotted[c] && p->dotted[c + 1] && p->dotted[c + 2] && p->dotted[c + 3]) p->matrix = int(c);
    }
    return p.get();
}

// how far apart two draws' positions put the same vertices, in no unit: for choosing among copies of one mesh
float Interpolator::Distance(const Item& a, const Item& b) {
    float d = 0;
    auto add = [&](const float* x, const float* y, size_t n) {
        for (size_t i = 0; i < n; i++) d += (x[i] - y[i]) * (x[i] - y[i]);
    };
    if (!a.program) {
        for (size_t i : {size_t(0), size_t(1), kTransforms.size() - 1}) add(a.transforms[i].data(), b.transforms[i].data(), 16);
        return d;
    }
    for (size_t r = 0; r < 192; r++) {
        const bool bone = a.program->relative && r >= a.program->palette && r < a.program->palette + kPaletteLooked;
        if (a.program->direct[r] || bone) add(a.vsc[r].data(), b.vsc[r].data(), 4);
    }
    return d;
}

// turned by more than 60 degrees: another view, not a movement
bool Interpolator::Jumps(const Item& a, const Item& b) {
    auto turned = [](const Register& x, const Register& y) {
        const float n = Dot3(x, x) * Dot3(y, y);
        return n > 1e-12f && Dot3(x, y) < 0.5f * std::sqrt(n);
    };
    if (a.program) {
        for (size_t r = 0; r < 192; r++) {
            if (a.program->direct[r] && turned(a.vsc[r], b.vsc[r])) return true;
        }
        return false;
    }
    for (size_t i : {size_t(0), kTransforms.size() - 1}) {
        for (size_t row = 0; row < 3; row++) {
            Register x, y;
            std::memcpy(&x, &a.transforms[i][row * 4], sizeof(x));
            std::memcpy(&y, &b.transforms[i][row * 4], sizeof(y));
            if (turned(x, y)) return true;
        }
    }
    return false;
}

// close enough to be the same thing drawn from other memory, as particles are, and not another of its kind
bool Interpolator::Near(const Item& a, const Item& b) {
    if (!a.program) return Distance(a, b) < 0.05f;
    for (size_t r = 0; r < 192; r++) {
        if (!a.program->direct[r]) continue;
        for (size_t i = 0; i < 4; i++) {
            const float x = a.vsc[r][i], y = b.vsc[r][i];
            if (std::fabs(x - y) > 0.05f * (std::fabs(x) + std::fabs(y)) + 0.1f) return false;
        }
    }
    return true;
}

int Interpolator::Find(const std::unordered_multimap<uint64_t, uint32_t>& by, uint64_t key, const Item& item, bool near_only) {
    int best = -1;
    float least = 0;
    auto [first, end] = by.equal_range(key);
    for (auto it = first; it != end; ++it) {
        const uint32_t i = it->second;
        if (taken_[i] || last_[i].program != item.program) continue;
        if (near_only && !Near(last_[i], item)) continue;
        const float d = Distance(last_[i], item);
        if (best < 0 || d < least || (d == least && int(i) < best)) {
            best = int(i);
            least = d;
        }
    }
    return best;
}

void Interpolator::Add(const State& s, uint32_t prim, uint32_t start, uint32_t count, const uint8_t* indices) {
    Item& item = now_.emplace_back();
    const bool programmed = (s.vs_handle & 1) && s.vs;
    item.program = programmed ? ProgramOf(*s.vs) : nullptr;
    item.vsc = s.vsc;
    for (size_t i = 0; i < kTransforms.size(); i++) item.transforms[i] = s.transforms[kTransforms[i]];
    // headers are copies that move, so what they point at; the frame buffer's own address turns with each swap
    const uint32_t shared[] = {s.vs_handle, s.ps ? s.ps->handle : 0, prim, s.simple[kMBlendEnable / 4], s.simple[kMZFunc / 4],
                               s.simple[kMSrcBlend / 4], s.simple[kMDestBlend / 4], s.rt.format, s.rt.size,
                               DataOf(s.textures[0]), DataOf(s.textures[1]), s.streams[0].stride};
    item.loose = Hash(shared, sizeof(shared));
    uint32_t own[12] = {start, count, s.base_vertex, DataOf(s.streams[0].vb), s.streams[0].offset, DataOf(s.streams[1].vb),
                        DataOf(s.textures[2]), DataOf(s.textures[3])};
    if (indices) std::memcpy(&own[8], indices, std::min<size_t>(size_t(count) * 2, 16));
    item.strict = Hash(own, sizeof(own), item.loose);
    if (last_.empty()) return;
    int from = Find(strict_, item.strict, item, false);
    if (from < 0) from = Find(loose_, item.loose, item, true);
    if (from < 0) {
        item.from = Borrow(item);
        if (!item.from) {
            item.from = Follow(item);
            followed_ += item.from != nullptr;
        }
        if (item.from) paired_++;
        return;
    }
    taken_[size_t(from)] = true;
    paired_++;
    if (Jumps(last_[size_t(from)], item)) {
        jumped_++;
        return;
    }
    item.from = &last_[size_t(from)];
    Learn(item);
    Vote(item);
}

size_t Interpolator::ValueHash::operator()(const Value& v) const { return size_t(Hash(&v, sizeof(v))); }

void Interpolator::Learn(const Item& item) {
    if (!item.program) return;
    for (uint32_t r = 0; r < 192; r++) {
        if (item.program->direct[r]) were_.try_emplace(Value{r, item.vsc[r]}, item.from->vsc[r]);
    }
}

const Interpolator::Item* Interpolator::Borrow(const Item& item) {
    if (!item.program || item.program->relative) return nullptr;
    Item made = item;
    for (uint32_t r = 0; r < 192; r++) {
        if (!item.program->direct[r]) continue;
        auto it = were_.find(Value{r, item.vsc[r]});
        if (it == were_.end()) return nullptr;
        made.vsc[r] = it->second;
    }
    return &made_.emplace_back(made);
}

// the position's matrix in a program, if it makes a perspective: the picture's flat parts do not move with the camera
static bool Perspective(const std::array<std::array<float, 4>, 192>& vsc, int at, Matrix& out) {
    if (at < 0) return false;
    for (size_t i = 0; i < 16; i++) out[i] = vsc[size_t(at) + i / 4][i % 4];
    return out[12] != 0 || out[13] != 0 || out[14] != 0;
}

void Interpolator::Vote(const Item& item) {
    Matrix now, was, inverse;
    if (!item.program || !Perspective(item.vsc, item.program->matrix, now) ||
        !Perspective(item.from->vsc, item.program->matrix, was) || !Invert(now, inverse)) {
        return;
    }
    const Matrix by = Times(was, inverse);
    for (Move& m : moves_) {
        bool same = true;
        for (size_t i = 0; i < 16 && same; i++) same = std::fabs(m.by[i] - by[i]) <= 0.01 * std::max(1.0, std::fabs(by[i]));
        if (same) {
            m.votes++;
            return;
        }
    }
    if (moves_.size() < 64) moves_.push_back({by, 1});
}

const Interpolator::Item* Interpolator::Follow(const Item& item) {
    Matrix now;
    if (!item.program || !Perspective(item.vsc, item.program->matrix, now)) return nullptr;
    const Move* best = nullptr;
    for (const Move& m : moves_) {
        if (!best || m.votes > best->votes) best = &m;
    }
    if (!best || best->votes < 3) return nullptr;
    const Matrix was = Times(best->by, now);
    Item& made = made_.emplace_back(item);
    for (size_t i = 0; i < 16; i++) made.vsc[size_t(item.program->matrix) + i / 4][i % 4] = float(was[i]);
    return &made;
}

void Interpolator::Blend(size_t n, float t, State& s) const {
    const Item& to = now_[n];
    if (!to.from) return;
    const Item& from = *to.from;
    if (!to.program) {
        for (size_t i = 0; i < kTransforms.size(); i++) {
            for (size_t j = 0; j < 16; j++) {
                s.transforms[kTransforms[i]][j] = from.transforms[i][j] + (to.transforms[i][j] - from.transforms[i][j]) * t;
            }
        }
        return;
    }
    const Program& p = *to.program;
    for (size_t r = 0; r < 192; r++) {
        const Register &a = from.vsc[r], &b = to.vsc[r];
        if (!std::memcmp(&a, &b, sizeof(a))) continue;
        if (p.index[r]) continue;
        // the position's constants belong together; any other stands alone and may step
        const bool position = p.direct[r] || (p.relative && !p.other[r]);
        if ((!position && Steps(a, b)) || !Finite(a) || !Finite(b)) continue;
        for (size_t i = 0; i < 4; i++) s.vsc[r][i] = a[i] + (b[i] - a[i]) * t;
    }
}

void Interpolator::Restore(size_t n, State& s) const {
    const Item& item = now_[n];
    if (!item.from) return;
    s.vsc = item.vsc;
    for (size_t i = 0; i < kTransforms.size(); i++) s.transforms[kTransforms[i]] = item.transforms[i];
}

bool Interpolator::EndFrame() {
    const bool follows = !last_.empty() && paired_ * 2 >= now_.size() && jumped_ * 4 <= paired_;
    if (diag::Perf()) {
        static uint32_t frames = 0, cuts = 0, draws = 0, paired = 0, jumped = 0, followed = 0;
        frames++;
        cuts += !follows;
        draws += uint32_t(now_.size());
        paired += paired_;
        jumped += jumped_;
        followed += followed_;
        if (frames == 60) {
            LOGI("perf: interpolation: %u draws a frame, %u moved with the camera, %u without a pair, %u turned too far, %u of 60 frames not followed",
                 draws / 60, followed / 60, (draws - paired) / 60, jumped / 60, cuts);
            frames = cuts = draws = paired = jumped = followed = 0;
        }
    }
    std::swap(now_, last_);
    now_.clear();
    taken_.assign(last_.size(), false);
    strict_.clear();
    loose_.clear();
    for (uint32_t i = 0; i < last_.size(); i++) {
        strict_.emplace(last_[i].strict, i);
        loose_.emplace(last_[i].loose, i);
    }
    were_.clear();
    made_.clear();
    moves_.clear();
    paired_ = jumped_ = followed_ = 0;
    return follows;
}

void Interpolator::Forget() {
    now_.clear();
    last_.clear();
    taken_.clear();
    strict_.clear();
    loose_.clear();
    were_.clear();
    made_.clear();
    moves_.clear();
    paired_ = jumped_ = followed_ = 0;
}

}  // namespace gpu
