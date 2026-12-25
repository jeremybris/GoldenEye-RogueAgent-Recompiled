// Shaders and pipelines built off the render thread.
#pragma once
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3dcommon.h>
#include <wrl/client.h>
#else
#include "gpu/win_types.h"
#endif

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>

namespace gpu {

// longest a frame missing draws keeps the last whole frame on screen
constexpr auto kHoldMax = std::chrono::milliseconds(200);

// longest a frame waits for pipelines whose shaders are compiled: a driver mostly links them in a millisecond or two,
// and a wait inside the frame's own spare time shows no gap where a held frame does
constexpr auto kLinkWaitMax = std::chrono::milliseconds(8);

// runs job on a build thread
void PostBuild(std::function<void()> job);
// the same once no PostBuild job waits, on at most half of the build threads: what no draw has asked for yet, the
// lowest rank first
void PostAhead(std::function<void()> job, int rank);
// drops the jobs not started and waits for the running ones, before the renderer they reach goes
void DropBuilds();

// Shaders by source hash, any thread. Register keeps the source, Code compiles it the first time it is asked for.
class ShaderBuilds {
public:
    // null with the errors when it fails
    using Compiler = Microsoft::WRL::ComPtr<ID3DBlob> (*)(const std::string& src, const std::string& entry,
                                                          const std::string& profile, std::string& errors);
    #ifdef _WIN32
    explicit ShaderBuilds(Compiler compiler = CompileDxbc) : compiler_(compiler) {}
#else
    explicit ShaderBuilds(Compiler compiler) : compiler_(compiler) {}
#endif
    uint64_t Register(std::string src, const char* entry, const char* profile);
    ID3DBlob* Code(uint64_t hash);  // null when it does not compile, the errors logged once
    void Both(uint64_t first, uint64_t second, ID3DBlob*& a, ID3DBlob*& b);  // Code of two, side by side
    bool Ready(uint64_t hash);      // Code returns at once
    // compiled when the build threads have nothing better to do; source runs there too
    void Ahead(std::function<std::string()> source, const char* entry, const char* profile, int rank);
    bool Stored(uint64_t hash);     // Ready, from an earlier run when this one has not registered it

private:
    static Microsoft::WRL::ComPtr<ID3DBlob> CompileDxbc(const std::string& src, const std::string& entry,
                                                        const std::string& profile, std::string& errors);
    struct Shader;
    static bool FromStore(uint64_t hash, Shader& s);
    enum class State { Source, Compiling, Done };
    struct Shader {
        std::string text;
        std::string entry;
        std::string profile;
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        State state = State::Source;
    };
    Compiler compiler_;
    std::unordered_map<uint64_t, Shader> shaders_;
    std::mutex lock_;
    std::condition_variable done_;
};

}  // namespace gpu
