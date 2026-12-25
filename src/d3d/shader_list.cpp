#include "d3d/shader_list.h"

#include "common/win32.h"

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "app/app.h"
#include "common/image.h"
#include "d3d/cas.h"
#include "d3d/motion.h"
#include "d3d/taa.h"
#include "gpu/compiler.h"
#include "gpu/shader_object.h"

namespace gpu {
namespace {

static_assert(sizeof(ListedPipeline) ==
                  24 + 2 * sizeof(ShaderOptions) + kListedKeyBytes + kListedLayouts * sizeof(FetchLayout),
              "written as bytes");
static_assert(sizeof(ListedVariant) == 16 + sizeof(ShaderOptions) + kListedLayouts * sizeof(FetchLayout),
              "written as bytes");

std::vector<char> ReadWhole(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// version.rc's copy of src/d3d's file
std::vector<char> BuiltIn(const wchar_t* name) {
    HRSRC res = FindResourceW(nullptr, name, MAKEINTRESOURCEW(10));
    HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
    const char* bytes = data ? static_cast<const char*>(LockResource(data)) : nullptr;
    return bytes ? std::vector<char>(bytes, bytes + SizeofResource(nullptr, res)) : std::vector<char>();
}

// a header of the magic and the entry size, then whole entries; a cut off one is dropped
template <typename T>
struct List {
    const wchar_t* resource;
    const char* file;
    uint32_t magic;
    std::vector<T> entries;  // the built in ones and the player's, each once; read before the recorder writes
    std::mutex lock;
    std::ofstream out;
    std::unordered_set<uint64_t> recorded;

    void Parse(const std::vector<char>& bytes) {
        const uint32_t header[2] = {magic, sizeof(T)};
        if (bytes.size() < sizeof(header) || std::memcmp(bytes.data(), header, sizeof(header)) != 0) return;
        size_t count = (bytes.size() - sizeof(header)) / sizeof(T);
        size_t at = entries.size();
        entries.resize(at + count);
        std::memcpy(entries.data() + at, bytes.data() + sizeof(header), count * sizeof(T));
    }

    void Load() {
        Parse(BuiltIn(resource));
        Parse(ReadWhole(app::ExeDir() / file));
        for (const T& e : entries) recorded.insert(Hash64(&e, sizeof(e)));
        std::unordered_set<uint64_t> seen;
        std::erase_if(entries, [&](const T& e) { return !seen.insert(Hash64(&e, sizeof(e))).second; });
    }

    // beside the exe across runs, copied over src/d3d's to ship it; the file starts again from entries
    void Record(const T& e) {
        std::lock_guard guard(lock);
        if (!out.is_open()) {
            const uint32_t header[2] = {magic, sizeof(T)};
            out.open(app::ExeDir() / file, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(header), sizeof(header));
            out.write(reinterpret_cast<const char*>(entries.data()), std::streamsize(entries.size() * sizeof(T)));
        }
        if (!recorded.insert(Hash64(&e, sizeof(e))).second) return;
        out.write(reinterpret_cast<const char*>(&e), sizeof(e));
        out.flush();
    }
};

// what the title created so far and which entries use each shader
struct Lists {
    List<ListedPipeline> pipelines{L"PIPELINE_LIST", "pipeline_list.bin", 0x4C504358};
    List<ListedVariant> variants{L"SHADER_LIST", "shader_list.bin", 0x32534358};
    std::unordered_map<uint64_t, const Shader*> shaders;  // by Shader::hash
    std::unordered_map<uint64_t, std::vector<size_t>> pipeline_uses;
    std::unordered_map<uint64_t, std::vector<size_t>> variant_uses;
    std::vector<bool> pipeline_queued;
    std::vector<bool> variant_queued;
    bool barycentrics = false;  // the device's, as a DXIL or SPIR-V renderer last found it
    PipelineMaker maker = nullptr;  // while Direct3D 12 draws
    bool started = false;

    Lists() {
        pipelines.Load();
        variants.Load();
        pipeline_queued.resize(pipelines.entries.size());
        variant_queued.resize(variants.entries.size());
        for (size_t i = 0; i < pipelines.entries.size(); i++) {
            const ListedPipeline& e = pipelines.entries[i];
            pipeline_uses[e.vs].push_back(i);
            if (e.ps) pipeline_uses[e.ps].push_back(i);
        }
        for (size_t i = 0; i < variants.entries.size(); i++) variant_uses[variants.entries[i].shader].push_back(i);
    }
};

std::mutex g_lock;
std::atomic<uint32_t> g_queued{0};
std::atomic<uint32_t> g_done{0};
std::atomic<bool> g_recording{false};
std::atomic<uint32_t> g_generation{0};  // a build queued for a renderer gone since is left out

Lists& St() {
    static Lists s;
    return s;
}

// a variant built once however many entries share it
struct Built {
    std::once_flag once;
    std::vector<uint8_t> code;  // DXIL only, the other targets' wait in their cache; empty when it failed
    bool moves = false;         // MayMove
};
std::mutex g_built_lock;
std::unordered_map<uint64_t, std::unique_ptr<Built>> g_built;

const wchar_t* Profile(ShaderTarget target, ShaderStage stage, const ShaderOptions& opt) {
    bool vertex = stage == ShaderStage::Vertex;
    if (target == ShaderTarget::Dxbc) return vertex ? L"vs_5_0" : L"ps_5_0";
    return vertex ? L"vs_6_0" : (opt.barycentrics ? L"ps_6_1" : L"ps_6_0");
}

// translated and compiled as the renderer's FindVariant does it, so the draw finds the code in the cache
const Built& BuildVariant(ShaderTarget target, const Shader& s, const ShaderOptions& opt, const FetchLayouts& layouts) {
    uint64_t key = Hash64(layouts.data(), layouts.size() * sizeof(FetchLayout),
                          Hash64(&opt, sizeof(opt), s.hash + uint64_t(target)));
    Built* b = nullptr;
    {
        std::lock_guard lock(g_built_lock);
        auto& slot = g_built[key];
        if (!slot) slot = std::make_unique<Built>();
        b = slot.get();
    }
    std::call_once(b->once, [&] {
        ShaderInfo info;
        std::string hlsl = TranslateShader(s.stage, s.code.data(), s.code.size(), opt, info, target, layouts);
        const wchar_t* profile = Profile(target, s.stage, opt);
        bool made = FindHlsl(hlsl, profile, b->code, target) || CompileHlsl(hlsl, profile, b->code, target);
        if (!made || target != ShaderTarget::Dxil) b->code.clear();
        b->moves = MayMove(s.stage, info);
    });
    return *b;
}

const Shader* Known(const Lists& st, uint64_t hash) {
    auto it = st.shaders.find(hash);
    return it == st.shaders.end() ? nullptr : it->second;
}

// recorded with none, built with the live device's
ShaderOptions LivePixel(ShaderOptions opt, bool barycentrics) {
    opt.barycentrics = barycentrics;
    return opt;
}

// the DXIL whatever draws, the pipeline only with a maker
void BuildPipeline(const ListedPipeline& e, const Shader& vs, const Shader* ps, bool barycentrics,
                   PipelineMaker maker) {
    FetchLayouts layouts(e.layouts, e.layouts + e.layout_count);
    const std::vector<uint8_t>& vs_code = BuildVariant(ShaderTarget::Dxil, vs, e.vs_opt, layouts).code;
    const std::vector<uint8_t>* ps_code = nullptr;
    if (ps) ps_code = &BuildVariant(ShaderTarget::Dxil, *ps, LivePixel(e.ps_opt, barycentrics), {}).code;
    bool built = !vs_code.empty() && (!ps_code || !ps_code->empty());
    if (built && maker) maker(e, vs_code, ps_code);
}

void QueuePipeline(Lists& st, size_t i) {
    const ListedPipeline& e = st.pipelines.entries[i];
    const Shader* vs = Known(st, e.vs);
    const Shader* ps = e.ps ? Known(st, e.ps) : nullptr;
    if (st.pipeline_queued[i] || !vs || (e.ps && !ps)) return;
    st.pipeline_queued[i] = true;
    g_queued++;
    Post([&e, vs, ps, barycentrics = st.barycentrics, maker = st.maker, generation = g_generation.load()] {
        // only for the Direct3D 12 renderer it was queued for
        PipelineMaker live = generation == g_generation ? maker : nullptr;
        if (!e.vs_opt.motion) BuildPipeline(e, *vs, ps, barycentrics, live);
        ListedPipeline temporal = e;
        if (!cod3::kMultiplayer && MakeTemporal(temporal)) BuildPipeline(temporal, *vs, ps, barycentrics, live);
        g_done++;
    });
}

void QueueVariant(Lists& st, size_t i) {
    const ListedVariant& e = st.variants.entries[i];
    const Shader* s = Known(st, e.shader);
    if (st.variant_queued[i] || !s) return;
    st.variant_queued[i] = true;
    g_queued++;
    ShaderTarget target = ShaderTarget(e.target);
    bool barycentrics = target != ShaderTarget::Dxbc && st.barycentrics;
    ShaderOptions opt = s->stage == ShaderStage::Pixel ? LivePixel(e.opt, barycentrics) : e.opt;
    FetchLayouts layouts(e.layouts, e.layouts + e.layout_count);
    Post([s, opt, layouts = std::move(layouts), target] {
        const Built& plain = BuildVariant(target, *s, opt, layouts);
        ShaderOptions moving = opt;
        moving.motion = true;
        if (!cod3::kMultiplayer && plain.moves) BuildVariant(target, *s, moving, layouts);
        g_done++;
    });
}

void QueueAll(Lists& st) {
    for (size_t i = 0; i < st.pipeline_queued.size(); i++) QueuePipeline(st, i);
    for (size_t i = 0; i < st.variant_queued.size(); i++) QueueVariant(st, i);
}

}  // namespace

void RecordLists() { g_recording = true; }

void RecordPipeline(const ListedPipeline& p) {
    if (!g_recording) return;
    ListedPipeline e = p;
    e.ps_opt.barycentrics = false;
    St().pipelines.Record(e);
}

void RecordVariant(ShaderTarget target, uint64_t shader, const ShaderOptions& opt, const FetchLayouts& layouts) {
    if (!g_recording || layouts.size() > kListedLayouts) return;
    ListedVariant e;
    e.shader = shader;
    e.target = uint8_t(target);
    e.layout_count = uint8_t(layouts.size());
    e.opt = opt;
    e.opt.barycentrics = false;
    std::copy(layouts.begin(), layouts.end(), e.layouts);
    St().variants.Record(e);
}

void SetBarycentrics(bool supported) {
    std::lock_guard lock(g_lock);
    St().barycentrics = supported;
}

void ListFor(PipelineMaker maker) {
    Lists& st = St();
    std::lock_guard lock(g_lock);
    st.maker = maker;
    g_generation++;
    if (!st.started || !maker) return;
    // its pipelines again, from the DXIL already in the cache
    std::fill(st.pipeline_queued.begin(), st.pipeline_queued.end(), false);
    for (size_t i = 0; i < st.pipeline_queued.size(); i++) QueuePipeline(st, i);
}

void QueueListed(const Shader& s) {
    Lists& st = St();
    std::lock_guard lock(g_lock);
    if (!st.shaders.try_emplace(s.hash, &s).second || !st.started) return;
    if (auto it = st.pipeline_uses.find(s.hash); it != st.pipeline_uses.end()) {
        for (size_t i : it->second) QueuePipeline(st, i);
    }
    if (auto it = st.variant_uses.find(s.hash); it != st.variant_uses.end()) {
        for (size_t i : it->second) QueueVariant(st, i);
    }
}

void StartListed() {
    Lists& st = St();
    std::lock_guard lock(g_lock);
    if (st.started) return;
    st.started = true;
    QueueAll(st);
}

ListedProgress Listed() { return {g_done.load(), g_queued.load()}; }
void CountQueued(uint32_t builds) { g_queued += builds; }
void CountDone() { g_done++; }

void QueueTemporalPasses(ShaderTarget target) {
    // multiplayer offers neither
    if (cod3::kMultiplayer) return;
    struct PassSource {
        const char* hlsl;
        const char* entry;
    };
    static constexpr PassSource kPasses[] = {{kMotionHlsl, "motion"}, {kTaaHlsl, "taa"}, {kCasHlsl, "cas"}};
    CountQueued(uint32_t(std::size(kPasses)));
    for (const PassSource& p : kPasses) {
        Post([&p, target] {
            // worded as the renderers' own, so they find the code in the cache
            bool dxbc = target == ShaderTarget::Dxbc;
            std::string vs = std::string("#define vs main\n") + p.hlsl;
            std::string ps = std::string("#define ") + p.entry + " main\n" + p.hlsl;
            std::vector<uint8_t> code;
            CompileHlsl(vs, dxbc ? L"vs_5_0" : L"vs_6_0", code, target);
            CompileHlsl(ps, dxbc ? L"ps_5_0" : L"ps_6_0", code, target);
            CountDone();
        });
    }
}

}  // namespace gpu
