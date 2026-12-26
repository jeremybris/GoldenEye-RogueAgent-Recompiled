#pragma once
// Pictures between two of the title's frames, for a title whose own clock ends at GameInfo::max_fps. Each draw is paired
// with the same draw of the frame before, and drawn again with its vertex constants part of the way between the two.
// Every picture has render targets of its own (g_view), so a pass that reads another reads its own picture's.
#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <unordered_map>
#include <vector>

#include "gpu/state.h"

namespace gpu {

constexpr uint32_t kMaxViews = 4;

// render thread: whose targets are drawn, read and shown: 0 the title's own frame, 1 up the pictures before it
inline uint32_t g_view = 0;
// render thread: pictures shown for each of the title's frames, its own one included; a change drops every target
inline uint32_t g_views = 1;

class Interpolator {
public:
    // the title's next draw, as it made it
    void Add(const State& s, uint32_t prim, uint32_t start, uint32_t count, const uint8_t* indices);
    size_t Count() const { return now_.size(); }
    // draw n part t of the way from the frame before to this one; Restore puts back what Blend changed
    void Blend(size_t n, float t, State& s) const;
    void Restore(size_t n, State& s) const;
    // the frame's draws are all in; false when it does not follow on from the one before (a cut)
    bool EndFrame();
    void Forget();

private:
    using Register = std::array<float, 4>;
    // which constants a program makes the position from
    struct Program {
        std::array<bool, 192> direct{};  // read by number, for the position
        std::array<bool, 192> other{};   // read by number, for anything else
        std::array<bool, 192> index{};   // loaded into a0: numbers of registers, with nothing halfway
        bool relative = false;           // through a0 for the position: a bone palette
        uint32_t palette = 0;            // its first register
        std::array<bool, 192> dotted{};  // rows of a matrix
        int matrix = -1;                 // the first of four such rows in a line, -1 for none
    };
    static constexpr std::array<uint32_t, 7> kTransforms = {2, 3, 16, 17, 18, 19, 256};  // view projection texture world
    struct Item {
        uint64_t strict = 0, loose = 0;
        const Program* program = nullptr;  // null: fixed function
        std::array<Register, 192> vsc;
        std::array<std::array<float, 16>, kTransforms.size()> transforms;
        const Item* from = nullptr;  // the same draw in the frame before, or what stands for it in made_
    };

    const Program* ProgramOf(const VertexShader& vs);
    static float Distance(const Item& a, const Item& b);
    static bool Jumps(const Item& a, const Item& b);
    static bool Near(const Item& a, const Item& b);
    void Learn(const Item& item);
    const Item* Borrow(const Item& item);
    void Vote(const Item& item);
    const Item* Follow(const Item& item);
    int Find(const std::unordered_multimap<uint64_t, uint32_t>& by, uint64_t key, const Item& item, bool near_only);

    std::unordered_map<uint64_t, std::unique_ptr<Program>> programs_;
    std::vector<Item> now_, last_;
    std::vector<bool> taken_;  // of last_
    std::unordered_multimap<uint64_t, uint32_t> strict_, loose_;  // last_ by key
    // the position's constants of this frame's paired draws, register and value, to what they were: a draw with no pair
    // that has the same matrix as one of them moved as it did (scenery comes in batches of what is in view)
    struct Value {
        uint32_t reg;
        Register now;
        bool operator==(const Value&) const = default;
    };
    struct ValueHash {
        size_t operator()(const Value& v) const;
    };
    std::unordered_map<Value, Register, ValueHash> were_;
    std::deque<Item> made_;
    // what took the position's matrix from this frame's to the last one's, by how many draws it did so for: most stand
    // still in the world, so the commonest is the camera's movement
    using Matrix = std::array<double, 16>;
    struct Move {
        Matrix by;
        uint32_t votes;
    };
    std::vector<Move> moves_;
    uint32_t paired_ = 0, jumped_ = 0, followed_ = 0;
};

}  // namespace gpu
