// Offline host test of the front end + engine under ASan/UBSan (tests/run.sh). A fake VST2 host drives the plugin in real time:
// identity and the frozen parameter order, banks and stepping, value / choice / display / macro / tile / wave parameters, the
// parameter-0 nudge, CC and NRPN, program change, RANDOM, favourites with the naming keyboard, state round trips (also before
// the ROMs are in), bad chunks, an expansion board when one is there. Sound checks need the real wave chips. Prints OK, or the
// failed checks and exits 1.
#include "mpc_vst2_abi.h"
#include "params_gen.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

extern "C" AEffect* VSTPluginMain(audioMasterCallback);
extern "C" void jade_dbg_tick(AEffect*);
extern "C" int jade_dbg_ready(AEffect*);
extern "C" int jade_dbg_engine(AEffect*, const char*, char*, int);
extern "C" void jade_dbg_engine_set(AEffect*, const char*, const char*);

static int g_fail = 0;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { return op == audioMasterVersion ? 2400 : 0; }

#define CHECK(c, ...) do { if (c) { std::printf("  ok   "); } else { std::printf("  FAIL "); g_fail++; } std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static int idx(const char* key)
{
    for (int i = 0; i < kNumParams; i++) if (!std::strcmp(g_pspecs[i].key, key)) return i;
    std::printf("no param %s\n", key); std::exit(2);
}
static float norm(int i, float plain) { const PSpec& s = g_pspecs[i]; return s.max > s.min ? (plain - s.min) / (s.max - s.min) : 0.f; }
static float plainOf(AEffect* e, int i) { const PSpec& s = g_pspecs[i]; return s.min + e->getParameter(e, i) * (s.max - s.min); }
static void set(AEffect* e, const char* k, float plain) { const int i = idx(k); e->setParameter(e, i, norm(i, plain)); }
static void tap(AEffect* e, const char* k) { set(e, k, 1); }
static std::string eng(AEffect* e, const char* k) { char b[256]; jade_dbg_engine(e, k, b, sizeof b); return b; }
static int engi(AEffect* e, const char* k) { return std::atoi(eng(e, k).c_str()); }
static std::string disp(AEffect* e, int i) { char b[128] = {0}; e->dispatcher(e, effGetParamDisplay, i, 0, b, 0); return b; }

static double g_rms;
static void run(AEffect* e, int blocks, const std::vector<std::vector<uint8_t>>& midi = {})
{
    float L[128], R[128], *out[2] = {L, R};
    double acc = 0; long n = 0;
    for (int b = 0; b < blocks; b++)
    {
        if (b == 0 && !midi.empty())
        {
            std::vector<VstMidiEvent> ev(midi.size());
            std::vector<char> buf(sizeof(VstEvents) + sizeof(VstEvent*) * midi.size());
            VstEvents* evs = reinterpret_cast<VstEvents*>(buf.data());
            evs->numEvents = (VstInt32)midi.size();
            for (size_t k = 0; k < midi.size(); k++)
            {
                std::memset(&ev[k], 0, sizeof ev[k]);
                ev[k].type = kVstMidiType; ev[k].byteSize = sizeof(VstMidiEvent);
                for (size_t j = 0; j < 3 && j < midi[k].size(); j++) ev[k].midiData[j] = (char)midi[k][j];
                evs->events[k] = reinterpret_cast<VstEvent*>(&ev[k]);
            }
            e->dispatcher(e, effProcessEvents, 0, 0, evs, 0);
        }
        e->processReplacing(e, nullptr, out, 128);
        for (int i = 0; i < 128; i++) { acc += (double)L[i] * L[i] + (double)R[i] * R[i]; n += 2; }
        std::this_thread::sleep_for(std::chrono::microseconds(2900));
    }
    g_rms = n ? std::sqrt(acc / n) : 0;
}
static void settle(AEffect* e, int blocks = 40) { run(e, blocks); jade_dbg_tick(e); jade_dbg_tick(e); }

static AEffect* open(const char* what)
{
    AEffect* e = VSTPluginMain(host);
    e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, 44100.f);
    e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0);
    e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    std::printf("%s: opened\n", what);
    return e;
}
static void close(AEffect* e) { e->dispatcher(e, effClose, 0, 0, nullptr, 0); }
static bool waitReady(AEffect* e)
{
    for (int t = 0; t < 600 && !jade_dbg_ready(e); t++) run(e, 34);
    settle(e, 200);
    return jade_dbg_ready(e);
}
static std::vector<uint8_t> chunk(AEffect* e)
{
    void* p = nullptr;
    const VstIntPtr n = e->dispatcher(e, effGetChunk, 0, 0, &p, 0);
    return n > 0 && p ? std::vector<uint8_t>((uint8_t*)p, (uint8_t*)p + n) : std::vector<uint8_t>();
}
static void load(AEffect* e, std::vector<uint8_t> c) { e->dispatcher(e, effSetChunk, 0, (VstIntPtr)c.size(), c.data(), 0); }

// The pitch of a held note at a host rate: its spectrum on a 10-cent grid, 100 Hz to about 3.2 kHz.
static std::vector<double> noteSpectrum(AEffect* e, float rate)
{
    e->dispatcher(e, effMainsChanged, 0, 0, nullptr, 0);
    e->dispatcher(e, effSetSampleRate, 0, 0, nullptr, rate);
    e->dispatcher(e, effSetBlockSize, 0, 128, nullptr, 0);
    e->dispatcher(e, effMainsChanged, 0, 1, nullptr, 0);
    run(e, 200);
    std::vector<float> x;
    float L[128], R[128], *out[2] = {L, R};
    VstMidiEvent on; std::memset(&on, 0, sizeof on);
    on.type = kVstMidiType; on.byteSize = sizeof on;
    on.midiData[0] = (char)0x90; on.midiData[1] = 69; on.midiData[2] = 100;
    VstEvents ev; std::memset(&ev, 0, sizeof ev); ev.numEvents = 1; ev.events[0] = reinterpret_cast<VstEvent*>(&on);
    e->dispatcher(e, effProcessEvents, 0, 0, &ev, 0);
    while (x.size() < (size_t)(rate * 0.6))
    {
        e->processReplacing(e, nullptr, out, 128);
        x.insert(x.end(), L, L + 128);
        std::this_thread::sleep_for(std::chrono::microseconds((int)(128e6 / rate)));
    }
    run(e, 400, {{0x80, 69, 0}});
    const size_t from = (size_t)(rate * 0.1), n = (size_t)(rate * 0.4);
    std::vector<double> s;
    for (int k = 0; k < 600; k++)
    {
        const double w = 2 * M_PI * 100.0 * std::pow(2.0, k / 120.0) / rate;
        double re = 0, im = 0;
        for (size_t i = 0; i < n; i++)
        {
            const double v = x[from + i] * (0.5 - 0.5 * std::cos(2 * M_PI * i / n));
            re += v * std::cos(w * i); im += v * std::sin(w * i);
        }
        s.push_back(std::sqrt(re * re + im * im) / n);
    }
    return s;
}
// How far b sits above a, in cents (the shift that lines the two spectra up best, within 3 semitones).
static int centsAbove(const std::vector<double>& a, const std::vector<double>& b)
{
    int best = 0; double bestScore = -1;
    for (int d = -30; d <= 30; d++)
    {
        double ab = 0, aa = 0, bb = 0;
        for (int k = 30; k < 570; k++) { ab += a[k] * b[k + d]; aa += a[k] * a[k]; bb += b[k + d] * b[k + d]; }
        const double score = aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0;
        if (score > bestScore) { bestScore = score; best = d; }
    }
    return best * 10;
}

int main()
{
    std::printf("== identity\n");
    AEffect* a = open("A");
    char name[64] = {0};
    a->dispatcher(a, effGetEffectName, 0, 0, name, 0);
    CHECK(a->uniqueID == (VstInt32)0x4a616465, "uid Jade (%08x)", (unsigned)a->uniqueID);
    CHECK(!std::strcmp(name, "Jade"), "name \"%s\"", name);
    CHECK(a->numParams == kNumParams, "%d params", a->numParams);
    {
        int bad = 0, n = 0;
        FILE* f = std::fopen("params.lock", "r");
        char line[128];
        while (f && std::fgets(line, sizeof line, f))
        {
            line[std::strcspn(line, "\r\n")] = 0;
            if (n >= kNumParams || std::strcmp(line, g_pspecs[n].key)) bad++;
            n++;
        }
        if (f) std::fclose(f);
        CHECK(!bad && n == kNumParams, "params.lock order (%d keys, %d differ)", n, bad);
    }
    // a save before the ROMs are in gives nothing to lose, and does not crash
    chunk(a);
    CHECK(waitReady(a), "engine ready (%s)", eng(a, "error").c_str());
    if (!jade_dbg_ready(a)) { std::printf("%d failed\n", g_fail); return 1; }

    std::printf("== banks and patches\n");
    CHECK(eng(a, "bank_name") == "Preset A", "starts in Preset A (\"%s\" / \"%s\")", eng(a, "bank_name").c_str(), eng(a, "patch_name").c_str());
    const int total = engi(a, "total_patches"), first = engi(a, "preset");
    CHECK(total >= 192, "%d patches", total);
    tap(a, "preset_next"); settle(a);
    CHECK(engi(a, "preset") == first + 1, "PATCH + (%d \"%s\")", engi(a, "preset"), eng(a, "patch_name").c_str());
    CHECK(disp(a, idx("patch_name")) == eng(a, "patch_name"), "patch name readout");
    tap(a, "next_bank"); settle(a);
    CHECK(eng(a, "bank_name") == "Preset B", "BANK + (\"%s\")", eng(a, "bank_name").c_str());
    tap(a, "bank_slot_1"); settle(a);
    CHECK(engi(a, "browse_bank_index") == 0 && eng(a, "bank_name") == "Preset B", "browsing a bank loads nothing");
    CHECK(plainOf(a, idx("bank_slot_1")) > 0.5f && plainOf(a, idx("bank_slot_3")) < 0.5f, "the browsed tile is lit");
    tap(a, "patch_slot_5"); settle(a);
    CHECK(eng(a, "bank_name") == "Internal" && engi(a, "preset") == 4, "tapping a patch tile loads it (%s %d)", eng(a, "bank_name").c_str(), engi(a, "preset"));
    CHECK(plainOf(a, idx("patch_slot_5")) > 0.5f, "its tile is lit");
    CHECK(!disp(a, idx("patch_slot_5")).empty(), "tile text \"%s\"", disp(a, idx("patch_slot_5")).c_str());
    for (int i = 0; i < 5; i++) { tap(a, "next_bank"); set(a, "next_bank", 0); settle(a, 10); }

    std::printf("== values\n");
    set(a, "preset", 64); settle(a, 200);
    const int lvl = idx("PatchLevel");
    set(a, "PatchLevel", 73); settle(a, 200);
    CHECK(engi(a, "PatchLevel") == 73 && std::lround(plainOf(a, lvl)) == 73, "PatchLevel 73");
    set(a, "ui_open", 3); set(a, "PatchReverbType", 4); settle(a, 200);
    CHECK(plainOf(a, idx("ui_open")) < 0.5f, "a pick from a pop-up list closes it");
    a->setParameter(a, lvl, norm(lvl, 73) + 0.002f); settle(a, 200);
    CHECK(engi(a, "PatchLevel") == 74, "a small turn moves one step (%d)", engi(a, "PatchLevel"));
    set(a, "PatchReverbType", 5); settle(a, 200);
    CHECK(engi(a, "PatchReverbType") == 5, "choice: reverb type");
    set(a, "ToneATvfCutoff", 40); settle(a, 200);
    CHECK(engi(a, "ToneATvfCutoff") == 40, "tone value");
    set(a, "ToneAPitchCoarse", 60); settle(a, 200);
    CHECK(disp(a, idx("ToneAPitchCoarse")) == "+12", "display text \"%s\"", disp(a, idx("ToneAPitchCoarse")).c_str());
    const int before = engi(a, "ToneATvfCutoff");
    set(a, "macro_cutoff", 20); settle(a, 200);
    CHECK(engi(a, "ToneATvfCutoff") < before, "macro cutoff moves the tone (%d -> %d)", before, engi(a, "ToneATvfCutoff"));
    set(a, "tone_sw_1", 1); settle(a, 200);
    CHECK((engi(a, "PatchLayerTone") & 2) != 0 || engi(a, "tone_sw_1") == 1, "tone B on");
    set(a, "ToneAWave", 300); settle(a, 200);
    CHECK(engi(a, "ToneAWave") <= 255, "wave number clamped (%d, %s)", engi(a, "ToneAWave"), eng(a, "wavename_0").c_str());

    std::printf("== parameter 0 and MIDI\n");
    set(a, "octave_transpose", 3); set(a, "octave_transpose", 0); run(a, 60); settle(a);
    CHECK(engi(a, "octave_transpose") == 0, "the host's parameter-0 nudge does nothing");
    set(a, "octave_transpose", 1); run(a, 60); settle(a);
    CHECK(engi(a, "octave_transpose") == 1, "OCTAVE applies once held");
    run(a, 200, {{0xB0, 28, 127}}); settle(a, 200);
    CHECK(engi(a, "PatchReverbLevel") == 100, "CC 28 -> reverb level (%d)", engi(a, "PatchReverbLevel"));
    const int n = idx("PatchPan");
    run(a, 200, {{0xB0, 99, (uint8_t)(n >> 7)}, {0xB0, 98, (uint8_t)(n & 127)}, {0xB0, 6, 0}}); settle(a, 200);
    CHECK(engi(a, "PatchPan") == 0, "NRPN sets a parameter (%d)", engi(a, "PatchPan"));
    run(a, 100, {{0xC0, 7}}); settle(a, 100);
    CHECK(engi(a, "preset") == 64 + 7, "program change picks a patch of the bank (%d)", engi(a, "preset"));
    const int fa = engi(a, "ToneATvfEnvTime1");
    set(a, "macro_f_attack", fa > 50 ? 5 : 95); settle(a, 200);
    CHECK(engi(a, "ToneATvfEnvTime1") != fa, "filter envelope macro moves the tone (%d -> %d)", fa, engi(a, "ToneATvfEnvTime1"));

    std::printf("== sound\n");
    set(a, "octave_transpose", 0); run(a, 60); settle(a);
    if (eng(a, "wavename_0").find("--") != std::string::npos) std::printf("       no wave ROMs: skipped\n");
    else
    {
        for (const int p : {64, 0, 128})   // Preset A, Internal, Preset B
        {
            set(a, "preset", (float)p); settle(a, 300);
            run(a, 300, {{0x90, 60, 100}, {0x90, 64, 100}, {0x90, 67, 100}});
            const double held = g_rms;
            CHECK(held > 0.003 && held < 0.7, "\"%s\" sounds (rms %.4f)", eng(a, "patch_name").c_str(), held);
            run(a, 50, {{0x80, 60, 0}, {0x80, 64, 0}, {0x80, 67, 0}});
            run(a, 1200); run(a, 200);
            CHECK(g_rms < held, "and dies away after the keys (rms %.5f)", g_rms);
        }
        run(a, 300, {{0x95, 60, 100}});
        CHECK(g_rms > 0.001, "a note on channel 6 plays (rms %.4f)", g_rms);
        run(a, 800, {{0x85, 60, 0}});
    }
    set(a, "preset", 71); settle(a, 200);

    std::printf("== RANDOM, favourites\n");
    const int was = engi(a, "preset");
    tap(a, "patch_random"); settle(a, 100);
    CHECK(engi(a, "preset") != was, "RANDOM (%d \"%s\")", engi(a, "preset"), eng(a, "patch_name").c_str());
    set(a, "PatchLevel", 55); settle(a, 100);
    const std::string favPatch = eng(a, "patch_name");
    tap(a, "fav_save"); settle(a);
    CHECK(plainOf(a, idx("kb_open")) > 0.5f, "+FAV opens the keyboard");
    for (int i = 0; i < 24; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(260)); tap(a, "kb_bksp"); settle(a, 4); }
    tap(a, "kb_z"); settle(a);
    std::this_thread::sleep_for(std::chrono::milliseconds(260));
    tap(a, "kb_save"); settle(a);
    char prog[64] = {0};
    a->dispatcher(a, effGetProgramNameIndexed, 1, 0, prog, 0);
    CHECK(!std::strcmp(prog, "1 Z"), "saved under the typed name (\"%s\")", prog);
    set(a, "preset", 0); settle(a, 200);
    a->dispatcher(a, effSetProgram, 0, 1, nullptr, 0); settle(a, 200);
    CHECK(eng(a, "patch_name") == favPatch && engi(a, "PatchLevel") == 55, "the PRESET list brings it back with its edit");
    tap(a, "fav_delete"); settle(a);
    a->dispatcher(a, effGetProgramNameIndexed, 1, 0, prog, 0);
    CHECK(!std::strcmp(prog, "1 --"), "-FAV (\"%s\")", prog);

    std::printf("== state\n");
    set(a, "preset", 130); settle(a, 200);
    set(a, "ToneATvfResonance", 77); set(a, "octave_transpose", -1); run(a, 60); settle(a, 200);
    const std::string pname = eng(a, "patch_name");
    const auto saved = chunk(a);
    CHECK(saved.size() > 900, "chunk %zu bytes", saved.size());
    AEffect* b = open("B");
    load(b, saved);                       // before B's ROMs are in
    const auto early = chunk(b);
    CHECK(early.size() > 900, "a save before the ROMs are loaded keeps the state (%zu)", early.size());
    CHECK(waitReady(b), "B ready");
    CHECK(eng(b, "patch_name") == pname && engi(b, "ToneATvfResonance") == 77 && engi(b, "octave_transpose") == -1 && engi(b, "preset") == 130,
          "restored: \"%s\" res %d oct %d preset %d", eng(b, "patch_name").c_str(), engi(b, "ToneATvfResonance"), engi(b, "octave_transpose"), engi(b, "preset"));
    load(b, {1, 2, 3, 4, 5, 6, 7, 8});
    load(b, {'M', 'P', 'C', 'P', 0xff, 0xff, 0xff, 0xff});
    load(b, std::vector<uint8_t>(saved.begin(), saved.begin() + saved.size() / 2));
    settle(b);
    CHECK(!eng(b, "patch_name").empty(), "bad chunks are survived");
    close(b);

    std::printf("== expansion board\n");
    int cardBank = -1;
    for (int i = 3; i < 64 && cardBank < 0; i++)
    {
        char v[16]; std::snprintf(v, sizeof v, "%d", i);
        jade_dbg_engine_set(a, "bank_select", v);
        if (engi(a, "bank_select") == i) cardBank = i;
    }
    if (cardBank < 0) std::printf("       none in the ROM folder: skipped\n");
    else
    {
        run(a, 700); settle(a, 200);
        CHECK(eng(a, "bank_name") == "Vintage Synth" || eng(a, "bank_name") == "JD80-01", "card bank named from its file (\"%s\")", eng(a, "bank_name").c_str());
        CHECK(!eng(a, "patch_name").empty(), "card bank \"%s\", patch \"%s\"", eng(a, "bank_name").c_str(), eng(a, "patch_name").c_str());
        set(a, "ToneAWaveSource", 2); settle(a, 200);
        CHECK(eng(a, "wavename_0").find("--") == std::string::npos, "card wave name \"%s\"", eng(a, "wavename_0").c_str());
        set(a, "ToneAWave", 0); settle(a, 100);
        tap(a, "wavepage_next_0"); tap(a, "wavetile_0_3"); settle(a, 100);
        CHECK(engi(a, "ToneAWave") == 26, "a wave tile sets the wave (%d)", engi(a, "ToneAWave"));
    }
    std::printf("== JD-800 library\n");
    int slBank = -1;
    for (int i = 3; i < 64 && slBank < 0; i++)
    {
        char v[16]; std::snprintf(v, sizeof v, "%d", i);
        jade_dbg_engine_set(a, "bank_select", v);
        if (engi(a, "bank_select") == i && eng(a, "bank_name") == "sl-jd80-01p") slBank = i;
    }
    if (slBank < 0) std::printf("       not in the ROM folder: skipped\n");
    else
    {
        run(a, 1500); settle(a, 200);
        int card = 0, heard = 0;
        const int base = engi(a, "preset");
        for (int i = 0; i < 64 && !heard; i++)
        {
            char v[16]; std::snprintf(v, sizeof v, "%d", base + i);
            jade_dbg_engine_set(a, "preset", v);
            for (int t = 0; t < 4; t++)
            {
                const std::string L(1, "ABCD"[t]);
                if (!(engi(a, "PatchLayerTone") & 1 << t) || engi(a, ("Tone" + L + "WaveSource").c_str()) != 1) continue;
                card++;
                const std::string w = eng(a, ("wavename_" + std::to_string(t)).c_str());
                CHECK(w.find("--") == std::string::npos, "\"%s\" tone %s plays card wave \"%s\"", eng(a, "patch_name").c_str(), L.c_str(), w.c_str());
                settle(a, 300);
                run(a, 300, {{0x90, 60, 100}});
                CHECK(g_rms > 0.001, "and sounds (rms %.4f)", g_rms);
                run(a, 200, {{0x80, 60, 0}});
                heard = 1;
                break;
            }
        }
        CHECK(card, "a patch of the disk uses its PCM card");
    }
    CHECK(engi(a, "underruns") < 50, "underruns %d", engi(a, "underruns"));

    std::printf("== another host rate (#1)\n");
    jade_dbg_engine_set(a, "preset", "0"); settle(a, 200);
    const std::vector<double> at441 = noteSpectrum(a, 44100.f);
    const double level441 = *std::max_element(at441.begin(), at441.end());
    if (level441 < 1e-5) std::printf("  -- no sound (no wave ROMs): pitch not checked\n");
    else
    {
        const int cents = centsAbove(at441, noteSpectrum(a, 48000.f));
        CHECK(std::abs(cents) <= 20, "\"%s\" at 48 kHz is %+d cents from 44.1 kHz", eng(a, "patch_name").c_str(), cents);
        const int back = centsAbove(at441, noteSpectrum(a, 44100.f));
        CHECK(std::abs(back) <= 20, "back at 44.1 kHz: %+d cents", back);
    }
    close(a);
    std::printf(g_fail ? "%d failed\n" : "OK\n", g_fail);
    return g_fail ? 1 : 0;
}
