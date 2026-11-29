// Acid-303 2.x: the native front end around the same voice as 1.x (vst/engine.cpp driving src/lemus).
//
// Signal flow: MIDI, at its sample position -> the engine's note rules (accent, slide) -> the circuit model (mono) ->
// both outputs. Parameters -> the engine's controls, between blocks and at the position of a controller change.
//
// Threads: the engine and its voices belong to the audio thread. parameterChanged() (any thread) only settles the value
// and sets a pending bit; process() hands pending values to the engine. prepare() and reset() run while the host is not
// processing (reset() also on the audio thread, after a state load). No locks and no worker thread.
//
// Compatibility with 1.0.2 (docs/PLAN-2.0.md): same name, uid and parameter order (vst/params.lock); its projects load
// (a "key=value;..." text chunk, read here before the framework sees it); CC 20-35 and NRPN as its wrapper took them;
// a Q-Link or data-wheel tick moves a switch one position.
#include "mpc_plugin.h"

#include "../vst/engine.cpp" // the engine, in this unit: Inst and midi() (build.sh compiles src/*.cpp)

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <strings.h>

#ifndef AC_NAME
#define AC_NAME "Acid-303"
#endif
#ifndef AC_UID
#define AC_UID 'A', '3', '0', '3' // released identity: never change. The beta build passes its own (build.sh).
#endif
#define AC_FOURCC(...) MPC_FOURCC(__VA_ARGS__)

static_assert(NPARAMS <= 64, "one pending bit per parameter");

namespace {

constexpr int kVersion = 2000; // 2.0.0
constexpr int kChunkFrames = 128;
constexpr int kReportFrames = 1024; // controller changes reach the screen at most this often
constexpr int kReleasedParams = 24; // 1.0.x's parameters; what follows them is new in 2.0

mpc::PluginInfo makeInfo()
{
    mpc::PluginInfo i;
    i.name = AC_NAME;
    i.vendor = "sd88me";
    i.uniqueId = AC_FOURCC(AC_UID);
    i.version = kVersion;
    i.isInstrument = true;
    i.numInputs = 0;
    i.numOutputs = 2;
    return i;
}

} // namespace

class Acid303Plugin : public mpc::Plugin
{
public:
    Acid303Plugin() : mpc::Plugin(makeInfo())
    {
        for (int i = 0; i < NPARAMS; ++i)
        {
            const param_t& p = PARAMS[i];
            if (p.nopts)
            {
                const int def = (int)std::lround(p.def * (p.nopts - 1));
                addParam(mpc::choiceParam(p.key, p.name, std::vector<std::string>(p.opts, p.opts + p.nopts), def));
                position_[i].store(def);
            }
            else
            {
                // value text as 1.0.2: no decimals on a wide range (TUNE, in cents), one on the 0-10 knobs
                const int decimals = p.max - p.min > 20 ? 0 : 1;
                addParam(mpc::floatParam(p.key, p.name, p.min, p.max, p.min + p.def * (p.max - p.min), p.unit, decimals));
            }
            lastPos_[i].store(-1.0f);
        }
        engine_ = new Inst(); // prepares both voices (0.6 s of warm-up each)
        pending_.store(allBits());
    }

    ~Acid303Plugin() override { delete engine_; }

    void prepare(double sampleRate, int) override { engine_->setHostRate((int)std::lround(sampleRate)); }

    // On resume and after a state load: no note is left hanging. The circuit keeps its state (restarting it takes the
    // whole warm-up).
    void reset() override
    {
        engine_->allNotesOff();
        engine_->portamento = false;
        engine_->sendLines();
    }

    // ---- audio ---------------------------------------------------------------------------------------------------------
    void process(mpc::ProcessContext& ctx) override
    {
        float* left = ctx.outputs[0];
        float* right = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        applyPending();
        int frame = 0, next = 0;
        while (frame < ctx.numFrames)
        {
            while (next < ctx.numMidiEvents && ctx.midi[next].sampleOffset <= frame) handleMidi(ctx.midi[next++]);
            applyPending(); // controller changes take effect where they sit in the block
            int end = ctx.numFrames;
            if (next < ctx.numMidiEvents) end = std::min(std::max(ctx.midi[next].sampleOffset, frame + 1), ctx.numFrames);
            while (frame < end)
            {
                const int n = std::min(end - frame, kChunkFrames);
                engine_->renderMono(left + frame, n);
                frame += n;
            }
        }
        if (right) std::memcpy(right, left, sizeof(float) * (size_t)ctx.numFrames);
        reportControllers(ctx.numFrames);
    }

    // ---- parameters ----------------------------------------------------------------------------------------------------
    void parameterChanged(int index, float) override
    {
        if (index < 0 || index >= NPARAMS) return;
        const param_t& p = PARAMS[index];
        float norm = getNormalised(index);
        if (!(norm >= 0.0f && norm <= 1.0f)) // not a number (a damaged chunk): the default
        {
            norm = p.def;
            values_[(size_t)index]->store(norm, std::memory_order_relaxed);
        }
        if (p.nopts) // a switch: settle on a position, which is also what the host reads back
        {
            const int top = p.nopts - 1;
            const float pos = norm * (float)top;
            const float landed = settle(pos, (float)position_[index].load(), lastPos_[index].load());
            const int at = std::min(std::max((int)std::lround(landed), 0), top);
            lastPos_[index].store(pos);
            position_[index].store(at);
            values_[(size_t)index]->store((float)at / (float)top, std::memory_order_relaxed);
        }
        pending_.fetch_or(1ull << index, std::memory_order_release);
    }

    // ---- state ---------------------------------------------------------------------------------------------------------
    // A project or preset saved by 1.0.x: "key=value;..." and a NUL, knobs in their own units, switches by their label.
    // Labels are read as labels, also "2" / "1" / "0" (1.0.2 itself took those for positions and swapped them). The
    // factory preset's chunk is empty and changes nothing. What 1.0.x did not have takes its default (the distortion
    // off), except the sub oscillator's knob, which takes what the old ON and HIGH / MID / LOW switches said.
    bool loadLegacy(const char* data, size_t size)
    {
        if (!data || !size) return false;
        const char* s = data;
        const char* const end = data + strnlen(data, size);
        if (s == end) return true;
        uint64_t found = 0;
        while (s < end)
        {
            const char* semi = static_cast<const char*>(std::memchr(s, ';', (size_t)(end - s)));
            if (!semi) break;
            const char* eq = static_cast<const char*>(std::memchr(s, '=', (size_t)(semi - s)));
            if (!eq) break;
            char key[64], value[64];
            if (copyField(key, s, eq) && copyField(value, eq + 1, semi))
            {
                const int i = loadField(key, value);
                if (i >= 0) found |= 1ull << i;
            }
            s = semi + 1;
        }
        if (!found) return false;
        for (int i = kReleasedParams; i < NPARAMS; ++i)
            if (!(found >> i & 1)) setNormalised(i, PARAMS[i].def);
        const int on = keyIndex("sub_osc"), level = keyIndex("sub_level"), knob = keyIndex("sub_volume");
        if ((found >> on & 1) && !(found >> knob & 1))
        {
            static const float kLevel[3] = {10.0f, 5.0f, 2.5f}; // HIGH, MID, LOW: the same three amplitudes
            const int at = (found >> level & 1) ? std::min(std::max((int)std::lround(get(level)), 0), 2) : 1;
            set(knob, std::lround(get(on)) == 1 ? kLevel[at] : 0.0f);
        }
        return true;
    }

#ifdef AC_TEST // offline test hooks (tests/host_test.cpp); absent from the plugin builds
    const Inst& dbgEngine() const { return *engine_; }
#endif

private:
    static uint64_t allBits() { return NPARAMS == 64 ? ~0ull : (1ull << NPARAMS) - 1; }

    // Where a switch lands, in positions (the 1.x wrapper's rule): a value on a position is a button, a preset or
    // automation; between positions it is a Q-Link, wheel or drag move, rounded the way it is moving.
    static float settle(float pos, float cur, float last)
    {
        if (std::fabs(pos - std::round(pos)) <= 0.001f) return std::round(pos);
        const float dir = (last >= 0 && std::fabs(pos - last) < 0.5f) ? pos - last : pos - cur;
        if (dir == 0) return std::round(cur);
        return dir > 0 ? std::ceil(pos - 0.001f) : std::floor(pos + 0.001f);
    }

    void applyPending()
    {
        const uint64_t bits = pending_.exchange(0, std::memory_order_acquire);
        if (!bits) return;
        for (int i = 0; i < NPARAMS; ++i)
            if (bits >> i & 1) engine_->vals[i] = get(i); // a knob in its units, a switch as its position
        engine_->apply();
    }

    // CC 20-35 (the 1.0.2 first tab's Q-Links) and NRPN n = parameter n, as the 1.x wrapper; everything else is the
    // engine's (notes, CC 65 slide, CC 120 / 123).
    void handleMidi(const mpc::MidiEvent& e)
    {
        if (e.size >= 3 && e.status() == 0xB0 && handleController(e.data[1] & 127, e.data[2] & 127)) return;
        midi(engine_, e.data, e.size);
    }

    bool handleController(int cc, int value)
    {
        const int mapped = (int)(sizeof kCc20 / sizeof kCc20[0]);
        if (cc >= 20 && cc < 20 + mapped) { setFromController(kCc20[cc - 20], value / 127.0f); return true; }
        if (cc == 99) { nrpn_ = (value << 7) | (nrpn_ >= 0 ? nrpn_ & 127 : 0); return true; }
        if (cc == 98) { nrpn_ = (nrpn_ >= 0 ? nrpn_ & ~127 : 0) | value; return true; }
        if (cc == 101 || cc == 100) { nrpn_ = -1; return false; } // an RPN: not ours
        if (nrpn_ >= 0 && nrpn_ < NPARAMS && cc == 6)
        {
            nrpnCoarse_ = value;
            setFromController(nrpn_, value / 127.0f);
            return true;
        }
        if (nrpn_ >= 0 && nrpn_ < NPARAMS && cc == 38)
        {
            setFromController(nrpn_, (nrpnCoarse_ * 128 + value) / 16383.0f);
            return true;
        }
        return false;
    }

    void setFromController(int index, float norm)
    {
        const int top = PARAMS[index].nopts - 1;
        if (top > 0) norm = std::round(norm * (float)top) / (float)top; // a switch takes the nearest position
        setNormalised(index, norm);
        report_ |= 1ull << index;
    }

    // As the 1.x wrapper: the host hears of controller changes from the audio thread, at most every kReportFrames.
    void reportControllers(int frames)
    {
        if ((reportWait_ -= frames) > 0) return;
        reportWait_ = 0;
        if (!report_) return;
        const uint64_t bits = report_;
        report_ = 0;
        reportWait_ = kReportFrames;
        for (int i = 0; i < NPARAMS; ++i)
            if (bits >> i & 1) notifyHostParameterChanged(i);
    }

    static bool copyField(char (&dst)[64], const char* from, const char* to)
    {
        const size_t n = (size_t)(to - from);
        if (n >= sizeof dst) return false;
        std::memcpy(dst, from, n);
        dst[n] = '\0';
        return true;
    }

    // The parameter the field set, or -1.
    int loadField(const char* key, const char* value)
    {
        const int i = keyIndex(key);
        if (i < 0) return -1;
        const param_t& p = PARAMS[i];
        if (p.nopts)
        {
            for (int o = 0; o < p.nopts; ++o)
                if (!strcasecmp(value, p.opts[o])) { set(i, (float)o); return i; }
            return -1;
        }
        char* rest = nullptr;
        const float v = std::strtof(value, &rest);
        if (rest == value || !std::isfinite(v)) return -1;
        set(i, std::min(std::max(v, p.min), p.max));
        return i;
    }

    Inst* engine_ = nullptr;
    std::atomic<uint64_t> pending_{0}; // parameters the engine has not taken yet
    std::atomic<int> position_[NPARAMS] = {};  // a switch's position, and
    std::atomic<float> lastPos_[NPARAMS] = {}; // where the host last put it (settle())
    // audio thread only
    int nrpn_ = -1, nrpnCoarse_ = 0;
    uint64_t report_ = 0;
    int reportWait_ = 0;
};

// The entry is MPC_PLUGIN_ENTRY's, with effSetChunk taken first: a chunk that is not the framework's ("MPCP") is a
// 1.0.x state.
namespace {
VstIntPtr acidDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt)
{
    if (opcode == effSetChunk && e->object && ptr && value > 0 && !(value >= 4 && std::memcmp(ptr, "MPCP", 4) == 0))
        return static_cast<Acid303Plugin*>(e->object)->loadLegacy(static_cast<const char*>(ptr), (size_t)value) ? 1 : 0;
    return mpc::detail::dispatcher(e, opcode, index, value, ptr, opt);
}
} // namespace

#ifdef AC_TEST
#define AC_PLUGIN(e) static_cast<Acid303Plugin*>((e)->object)->dbgEngine()
extern "C" MPC_EXPORT float ac_dbg_value(AEffect* e, int i) { return AC_PLUGIN(e).vals[i]; }
extern "C" MPC_EXPORT int ac_dbg_asleep(AEffect* e) { return AC_PLUGIN(e).asleep; }
extern "C" MPC_EXPORT int ac_dbg_rate(AEffect* e) { return AC_PLUGIN(e).hostRate; }
extern "C" MPC_EXPORT int ac_dbg_held(AEffect* e) { return AC_PLUGIN(e).nHeld; }
extern "C" MPC_EXPORT int ac_dbg_slide(AEffect* e) { return AC_PLUGIN(e).lines.slide; }
#endif

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr; // host is VST1 only
    AEffect* e = mpc::detail::createEffect(new Acid303Plugin(), host);
    if (e)
    {
        e->dispatcher = acidDispatcher;
        e->numPrograms = 0; // as 1.0.2 (the framework offers an empty "Default" program otherwise)
    }
    return e;
}
