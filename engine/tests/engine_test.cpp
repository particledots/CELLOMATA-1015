// The engine's own tests: no JUCE, no host. The build workflow runs them on every push.

#include "cello/Engine.h"
#include "cello/Scales.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace cello;

static long long checks = 0, failures = 0;
#define CHECK(cond, ...)                                                                   \
    do {                                                                                   \
        ++checks;                                                                          \
        if (! (cond)) {                                                                    \
            if (++failures <= 40) { std::printf ("FAIL line %d: %s   ", __LINE__, #cond);  \
                                    std::printf (__VA_ARGS__); std::printf ("\n"); }       \
        }                                                                                  \
    } while (0)

// ------------------------------------------------------------------------------------------------ a stand-in host

struct Ev { long long at; char kind; int channel, number, value; };      // kind: n note, c CC, p passed message
static bool operator== (const Ev& a, const Ev& b) { return a.at == b.at && a.kind == b.kind && a.channel == b.channel && a.number == b.number && a.value == b.value; }

struct Recorder final : Sink
{
    std::vector<Ev> all;
    long long base = 0;
    int size = 0, lastOffset = 0, badOrder = 0, badOffset = 0;
    void look (int o) { badOffset += o < 0 || (size > 0 && o >= size) ? 1 : 0; }
    void note (int o, int ch, int n, int v) override { look (o); badOrder += o < lastOffset ? 1 : 0; lastOffset = o; all.push_back ({ base + o, 'n', ch, n, v }); }
    void cc (int o, int ch, int n, int v) override   { look (o); all.push_back ({ base + o, 'c', ch, n, v }); }
    void pass (int i) override                       { all.push_back ({ base + lastOffset, 'p', 0, i, 0 }); }
};

struct KeyAt { double q; bool on; int note; int nudge = 0; int channel = 0; };     // a key at a place in the song (nudge: samples of rounding)

struct Host
{
    Engine e;
    Settings s;
    Recorder r;
    double sr = 48000.0, bpm = 120.0, ppq = 0.0;
    int beats = 4, unit = 4;
    bool playing = true, looping = false;
    double loopStart = 0.0, loopEnd = 0.0;
    std::uint16_t flips = 0;
    long long sample = 0;

    explicit Host (double rate = 48000.0) : sr (rate) { e.prepare (rate); }
    double qps() const { return bpm / 60.0 / sr; }

    void block (int n, const std::vector<InputEvent>& ev = {})
    {
        Block b;
        b.playing = playing; b.havePosition = true; b.looping = looping; b.ppq = ppq; b.bpm = bpm; b.sampleRate = sr;
        b.loopStart = loopStart; b.loopEnd = loopEnd; b.beats = beats; b.beatUnit = unit; b.numSamples = n;
        r.base = sample; r.size = n; r.lastOffset = 0;
        e.process (s, b, ev.data(), (int) ev.size(), flips, r);
        flips = 0;
        sample += n;
        if (playing) ppq += n * qps();
        if (playing && looping && ppq >= loopEnd - 1.0e-9) ppq = loopStart + (ppq - loopEnd);
    }
    // Plays up to a place in the song. sizes: how big each block is.
    void playTo (double q, const std::function<int()>& sizes, const std::vector<KeyAt>& keys = {})
    {
        while (ppq < q - 1.0e-9)
        {
            int n = sizes();
            n = std::min (n, std::max (1, (int) std::llround ((q - ppq) / qps())));
            std::vector<InputEvent> ev;
            for (const auto& k : keys)
            {
                const long long o = std::llround ((k.q - ppq) / qps()) + k.nudge;
                if (o >= 0 && o < n) ev.push_back ({ (int) o, k.on ? InputEvent::noteOn : InputEvent::noteOff, (std::uint8_t) k.channel, (std::uint8_t) k.note });
            }
            std::stable_sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
            block (n, ev);
        }
    }
    void stop() { playing = false; block (64); }
};

static std::function<int()> fixed (int n) { return [n] { return n; }; }
static std::function<int()> mixed (unsigned seed)
{
    auto g = std::make_shared<std::mt19937> (seed);
    return [g] { static const int sizes[] = { 1, 7, 16, 32, 64, 100, 128, 256, 333, 512, 1024, 2048 }; return sizes[(*g)() % 12]; };
}

struct NoteEv { double q; int ch, pitch, vel; };
static std::vector<NoteEv> notesOf (const Host& h, double startQ, long long startSample = 0)
{
    std::vector<NoteEv> v;
    for (const auto& e : h.r.all) if (e.kind == 'n') v.push_back ({ startQ + (double) (e.at - startSample) * h.qps(), e.channel, e.number, e.value });
    return v;
}
// The same notes at the same places in the song (to within two samples)?
static bool sameNotes (const std::vector<NoteEv>& a, const std::vector<NoteEv>& b, double tol, const char* what)
{
    if (a.size() != b.size()) { std::printf ("   %s: %d against %d note messages\n", what, (int) a.size(), (int) b.size()); return false; }
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs (a[i].q - b[i].q) > tol || a[i].ch != b[i].ch || a[i].pitch != b[i].pitch || a[i].vel != b[i].vel)
        {
            std::printf ("   %s: message %d: %.5f %d/%d against %.5f %d/%d\n", what, (int) i, a[i].q, a[i].pitch, a[i].vel, b[i].q, b[i].pitch, b[i].vel);
            return false;
        }
    return true;
}
static int leftOn (const std::vector<Ev>& all)
{
    std::map<std::pair<int, int>, bool> on;
    for (const auto& e : all) if (e.kind == 'n') on[{ e.channel, e.number }] = e.value > 0;
    int n = 0;
    for (auto& k : on) n += k.second ? 1 : 0;
    return n;
}

// ------------------------------------------------------------------------------------------------ 1. the cells

static void testGrid()
{
    // What feeds each cell, as traced from the drawing in the build guide (page 4). Cells A..P in reading order.
    static const char* const drawing[16] = { "BE", "ABCF", "BCDG", "CH", "AEFI", "BEFGJ", "CFGHK", "DGHL",
                                             "EIJM", "FIJKN", "GJKLO", "HKLP", "IN", "JMNO", "KNOP", "LO" };
    for (int i = 0; i < 16; ++i)
    {
        int m = 0;
        for (const char* c = drawing[i]; *c != 0; ++c) m |= 1 << (*c - 'A');
        CHECK (m == inputsOf (i), "cell %d is wired as drawn", i + 1);
    }
    const Stepper st;
    for (int order = 0; order < 2; ++order)
    {
        int wrong = 0;
        for (unsigned x = 0; x < 65536; ++x)
            for (unsigned seeds = 0; seeds < 16; ++seeds)
                wrong += st.step ((std::uint16_t) x, seeds, order) != stepSlowly ((std::uint16_t) x, seeds, order) ? 1 : 0;
        CHECK (wrong == 0, "order %d: the table agrees with the cell-by-cell rule for all 65536 grids and 16 seed sets (%d wrong)", order, wrong);
        checks += 65536 * 16;
    }
    int longest = 0;
    for (unsigned x = 0; x < 65536; ++x)
    {
        std::uint16_t a = (std::uint16_t) x;
        int n = 0;
        while (st.step (a, 0, orderTogether) != a && n < 100) { a = st.step (a, 0, orderTogether); ++n; }
        longest = std::max (longest, n);
    }
    CHECK (longest == 6, "Together: every start is still within 6 steps (%d)", longest);
    std::vector<int> length (65536, 0);
    int full = 0, still = 0;
    for (unsigned x = 0; x < 65536; ++x)
    {
        std::uint16_t a = (std::uint16_t) x;
        for (int i = 0; i < 40; ++i) a = st.step (a, 0, orderRipple);
        if (length[a] == 0)
        {
            std::uint16_t b = a; int n = 0;
            do { b = st.step (b, 0, orderRipple); ++n; } while (b != a);
            do { b = st.step (b, 0, orderRipple); length[b] = n; } while (b != a);
        }
        full += length[a] == 2047 ? 1 : 0;
        still += length[a] == 1 ? 1 : 0;
    }
    CHECK (full == 65504 && still == 32, "Ripple: %d starts run 2047 steps, %d come to rest", full, still);
    for (int k = 0; k < 4; ++k)
        CHECK (st.step (0, 1u << k, orderRipple) != 0 && st.step (0, 1u << k, orderTogether) == (1 << kCornerCell[k]), "seed %d wakes an empty grid at its corner", k + 1);

    double sum = 0.0;
    for (int i = 0; i < 8; ++i) sum += valueOf ((std::uint16_t) (1 << i), valueTop);
    CHECK (std::fabs (sum - 1.0) < 1e-12 && valueOf (0xFFFF, valueWhole) > 1.0 - 1e-12 && valueOf (0, valueWhole) < 1e-12, "the values run from 0 to 1");
    CHECK (std::fabs (valueOf (1 << 5, valueTop) - 0.3327) < 0.0005 && std::fabs (valueOf (1 << 9, valueBottom) - 0.3327) < 0.0005
           && valueOf (0xFF00, valueTop) < 1e-12 && std::fabs (valueOf (0x00FF, valueWhole) - 0.5) < 1e-12, "the weights are the build guide's");
}

static void testNotesOfScale()
{
    CHECK (scales::kNumScales == 28 && std::string (scales::kScales[17].name) == "Minor Pentatonic", "28 scales, Minor Pentatonic is number 17");
    static const int first[6] = { 48, 51, 53, 55, 58, 60 };
    for (int i = 0; i < 6; ++i) CHECK (pitchOf (i, 17, 0, 2) == first[i], "C minor pentatonic from C2, step %d: %d", i, pitchOf (i, 17, 0, 2));
    for (int sc = 0; sc < 28; ++sc) for (int k = 0; k < 12; ++k) for (int o = 0; o <= 6; ++o) for (int d = 0; d <= kMaxNoteStep; ++d)
    {
        const int p = pitchOf (d, sc, k, o);
        bool in = false;
        for (int j = 0; j < scales::kScales[sc].count; ++j) in = in || (p - k + 120) % 12 == scales::kScales[sc].notes[(size_t) j];
        CHECK (in && p >= 0 && p <= 127, "scale %d key %d octave %d step %d: note %d", sc, k, o, d, p);
    }
}

// ------------------------------------------------------------------------------------------------ 2. the same place plays the same notes

static Settings randomSettings (std::mt19937& g)
{
    Settings s;
    s.step = (int) (g() % kNumSteps); s.order = (int) (g() % 4 == 0); s.restart = (int) (g() % kNumRestarts); s.autoSeed = (int) (g() % kNumAutoSeeds);
    s.variation = 1 + (int) (g() % 99); s.startCells = (std::uint16_t) g(); s.newNotes = 1 + (int) (g() % 16); s.scale = (int) (g() % 28);
    s.key = (int) (g() % 12); s.octave = (int) (g() % 7); s.noteMode = (int) (g() % 2); s.lengthPercent = 5 + (int) (g() % 96);
    s.cellsOn = (std::uint16_t) (g() | g()); s.velocity = 1 + (int) (g() % 127); s.keys = (int) (g() % 3);
    for (auto& n : s.noteStep) n = (int) (g() % 48);
    return s;
}

static void testSamePlace()
{
    std::mt19937 g (1);
    int compared = 0, messages = 0;
    for (int round = 0; round < 260; ++round)
    {
        const Settings s = randomSettings (g);
        const int beats = round % 3 == 0 ? 7 : (round % 3 == 1 ? 4 : 6), unit = round % 3 == 1 ? 4 : 8;
        const double bpm = 60.0 + (double) (g() % 140);
        const double start = round % 5 == 0 ? -8.0 : 0.0, end = 40.0;
        auto play = [&] (double from, double rate, std::function<int()> sizes)
        {
            Host h (rate);
            h.s = s; h.bpm = bpm; h.beats = beats; h.unit = unit; h.ppq = from;
            h.playTo (end, sizes);
            CHECK (h.r.badOrder == 0 && h.r.badOffset == 0, "notes in order and inside the block");
            auto v = notesOf (h, from);
            while (! v.empty() && v.back().q > end - 0.05) v.pop_back();      // the test's own end falls on a step
            h.stop();
            CHECK (leftOn (h.r.all) == 0, "nothing left on after Stop");
            return v;
        };
        const auto ref = play (start, 48000.0, fixed (512));
        messages += (int) ref.size();
        const double tol = 2.5 * bpm / 60.0 / 44100.0;
        CHECK (sameNotes (ref, play (start, 48000.0, fixed (32)), tol, "blocks of 32"), "round %d", round);
        CHECK (sameNotes (ref, play (start, 48000.0, mixed ((unsigned) round)), tol, "mixed blocks"), "round %d", round);
        CHECK (sameNotes (ref, play (start, 44100.0, fixed (1024)), tol, "44.1 kHz"), "round %d", round);
        CHECK (sameNotes (ref, play (start, 96000.0, fixed (256)), tol, "96 kHz"), "round %d", round);
        // From anywhere: whatever sounds at the place the playback starts, then exactly the same messages.
        for (int k = 0; k < 3; ++k)
        {
            const double from = k == 0 ? (double) (g() % 30) : (double) (g() % 30000) / 1000.0;
            const auto v = play (from, 48000.0, mixed ((unsigned) round + 99));
            std::multiset<int> soundingRef, soundingNow;
            size_t i = 0, j = 0;
            const double edge = from + 0.021;                 // a start just before a step waits for the step
            for (; i < ref.size() && ref[i].q < edge; ++i) { if (ref[i].vel > 0) soundingRef.insert (ref[i].pitch); else { auto it = soundingRef.find (ref[i].pitch); if (it != soundingRef.end()) soundingRef.erase (it); } }
            for (; j < v.size() && v[j].q < edge; ++j)     { if (v[j].vel > 0) soundingNow.insert (v[j].pitch);   else { auto it = soundingNow.find (v[j].pitch); if (it != soundingNow.end()) soundingNow.erase (it); } }
            if (s.noteMode == noteEveryStep)                  // a note already under way is not struck again halfway
            {
                std::vector<NoteEv> a, b;
                for (; i < ref.size(); ++i) if (ref[i].vel > 0) a.push_back (ref[i]);
                for (; j < v.size(); ++j) if (v[j].vel > 0) b.push_back (v[j]);
                CHECK (sameNotes (a, b, tol, "started elsewhere, Every step"), "round %d from %.3f", round, from);
            }
            else
            {
                std::set<int> x (soundingRef.begin(), soundingRef.end()), y (soundingNow.begin(), soundingNow.end());
                CHECK (x == y, "round %d from %.3f: the same notes are sounding (%d, %d)", round, from, (int) x.size(), (int) y.size());
                CHECK (sameNotes ({ ref.begin() + (long) i, ref.end() }, { v.begin() + (long) j, v.end() }, tol, "started elsewhere, Held"), "round %d from %.3f", round, from);
            }
            ++compared;
        }
    }
    std::printf ("same place, same notes: 260 random settings, %d starts from elsewhere, %d note messages\n", compared, messages);
}

static void testCycleAndJumps()
{
    std::mt19937 g (2);
    for (int round = 0; round < 80; ++round)
    {
        Settings s = randomSettings (g);
        const double a = (double) (g() % 8), len = 1.0 + (double) (g() % 12) * 0.5;
        Host h;
        h.s = s; h.looping = true; h.loopStart = a; h.loopEnd = a + len; h.ppq = a;
        const auto sizes = mixed ((unsigned) round);
        // four times round, by samples
        const long long lap = std::llround (len / h.qps());
        while (h.sample < lap * 4) h.block ((int) std::min ((long long) sizes(), lap * 4 - h.sample));
        std::vector<Ev> laps[4];
        for (auto e : h.r.all) if (e.kind == 'n' && e.value > 0) { const int k = (int) std::min (3LL, e.at / lap); e.at -= k * lap; laps[k].push_back (e); }
        for (int k = 1; k < 4; ++k)
        {
            bool same = laps[k].size() == laps[0].size();
            for (size_t i = 0; same && i < laps[0].size(); ++i) same = std::llabs (laps[k][i].at - laps[0][i].at) <= 2 && laps[k][i].number == laps[0][i].number;
            CHECK (same, "round %d: time round %d plays the same notes (%d, %d)", round, k + 1, (int) laps[0].size(), (int) laps[k].size());
        }
        h.stop();
        CHECK (leftOn (h.r.all) == 0, "cycle: nothing left on");

        // a jump: as if started there
        Host j; j.s = s; j.playTo (3.3, fixed (256));
        const double to = (double) (g() % 20);
        j.ppq = to; const long long from = j.sample; const size_t mark = j.r.all.size();
        j.playTo (to + 8.0, fixed (256));
        Host k; k.s = s; k.ppq = to; k.playTo (to + 8.0, fixed (256));
        std::vector<Ev> x, y;
        for (size_t i = mark; i < j.r.all.size(); ++i) { auto e = j.r.all[i]; e.at -= from; if (e.kind == 'n' && e.value > 0) x.push_back (e); }
        for (auto& e : k.r.all) if (e.kind == 'n' && e.value > 0) y.push_back (e);
        CHECK (x == y, "round %d: a jump plays what a start there plays (%d, %d)", round, (int) x.size(), (int) y.size());
        j.stop();
        CHECK (leftOn (j.r.all) == 0, "jump: nothing left on");
    }
}

static void testTempoRamp()
{
    // The tempo sweeps while playing: every step exactly once.
    Host h; h.s.step = step16; h.s.restart = restartOff; h.s.noteMode = noteEveryStep;
    const auto sizes = mixed (5);
    while (h.ppq < 64.0) { h.bpm = 120.0 + 70.0 * std::sin (h.ppq * 0.7); h.block (sizes()); }
    CHECK (h.e.stepsPlayed() == 256 || h.e.stepsPlayed() == 257, "tempo changes: %u steps in 16 bars of 1/16", h.e.stepsPlayed());
    h.stop();
    CHECK (leftOn (h.r.all) == 0, "tempo changes: nothing left on");
}

// ------------------------------------------------------------------------------------------------ 3. seeds and clicks

static void testSeeds()
{
    Settings s; s.autoSeed = autoOff; s.startCells = 0; s.restart = restartOff; s.newNotes = 16;
    // Nothing without a seed.
    { Host h; h.s = s; h.playTo (16.0, fixed (512)); int n = 0; for (auto& e : h.r.all) n += e.kind == 'n'; CHECK (n == 0, "an empty grid stays silent without a seed (%d)", n); }
    // Every key wakes its corner: C, E, G# the first; C#, F, A the second; D, F#, A# the third; D#, G, B the fourth.
    for (int note = 0; note < 128; ++note)
    {
        Host h; h.s = s; h.s.order = orderTogether;
        h.playTo (1.5 - 1e-6 + 0.01, fixed (64), { { 0.8, true, note }, { 0.9, false, note } });
        const Stepper st;
        std::uint16_t want = st.step (0, 1u << (note % 4), orderTogether);     // counts at 1.0
        want = st.step (want, 0, orderTogether);                               // and one step on, at 1.5
        CHECK (h.e.cells() == want, "key %d wakes corner %d (%04x, wanted %04x)", note, note % 4 + 1, h.e.cells(), want);
    }
    CHECK (60 % 4 == 0 && 64 % 4 == 0 && 68 % 4 == 0, "C, E and G# are corner 1");
    // Keys exactly on a step, with the host rounding them one sample either way, at any block size: always the same.
    for (int noteLen = 1; noteLen <= 4; ++noteLen)
    {
        std::vector<std::uint16_t> want;
        for (int variant = 0; variant < 9; ++variant)
        {
            std::vector<KeyAt> keys;
            for (int i = 0; i < 12; ++i)
            {
                keys.push_back ({ 1.0 + i * 1.5, true, 60 + i, variant % 3 - 1 });
                keys.push_back ({ 1.0 + i * 1.5 + 0.5 * noteLen, false, 60 + i, (variant + 1) % 3 - 1 });
            }
            Host h; h.s = s;
            std::vector<std::uint16_t> got;
            const auto sizes = variant < 3 ? fixed (512) : (variant < 6 ? fixed (32) : mixed ((unsigned) variant));
            for (double q = 0.25; q < 24.0; q += 0.5) { h.playTo (q, sizes, keys); got.push_back (h.e.cells()); }
            if (variant == 0) want = got;
            CHECK (got == want, "keys on the grid, %d steps long, rounding variant %d: the same grids", noteLen, variant);
        }
    }
    // Held keys flip their corner on every step; a key counts once per step however many are down.
    {
        const Stepper st;
        Host h; h.s = s; std::uint16_t x = 0;
        h.playTo (0.25, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 60 }, { 0, InputEvent::noteOn, 3, 64 } });
        for (int i = 1; i < 40; ++i) { h.playTo (i * 0.5 + 0.1, fixed (64)); x = st.step (x, 1, orderRipple); CHECK (h.e.cells() == x, "a held key seeds on every step (%d)", i); }
        h.block (64, { { 0, InputEvent::noteOff, 0, 60 }, { 0, InputEvent::noteOff, 3, 64 } });
        h.playTo (20.1, fixed (64)); x = st.step (x, 0, orderRipple); CHECK (h.e.cells() == x, "and stops when let go");
    }
    // The four buttons do the same.
    for (int k = 0; k < 4; ++k)
    {
        const Stepper st;
        Host h; h.s = s; h.playTo (0.2, fixed (128)); h.s.seedButton[k] = true; h.playTo (0.3, fixed (128)); h.s.seedButton[k] = false; h.playTo (0.75, fixed (128));
        CHECK (h.e.cells() == st.step (0, 1u << k, orderRipple), "a short press of button %d seeds the next step", k + 1);
        h.s.seedButton[k] = true; h.playTo (2.75, fixed (128));
        std::uint16_t x = st.step (0, 1u << k, orderRipple); for (int i = 0; i < 4; ++i) x = st.step (x, 1u << k, orderRipple);
        CHECK (h.e.cells() == x, "a held button seeds every step");
    }
    // Clicks: change the running grid at once, last until the restart, and are heard at once.
    {
        Host h; h.s = s; h.s.restart = restart1; h.s.startCells = 0x0020;
        Host ref; ref.s = h.s;
        h.playTo (1.1, fixed (256)); ref.playTo (1.1, fixed (256));
        const auto before = h.e.cells(); const size_t mark = h.r.all.size();
        h.flips = 0x8001; h.block (256); ref.block (256);
        CHECK (h.e.cells() == (before ^ 0x8001), "a click flips cells at once");
        int now = 0; for (size_t i = mark; i < h.r.all.size(); ++i) now += h.r.all[i].kind == 'n';
        CHECK (now >= 1, "and is heard at once");
        h.playTo (2.1, fixed (256)); ref.playTo (2.1, fixed (256));
        CHECK (h.e.cells() != ref.e.cells(), "a click changes what follows");
        h.playTo (4.1, fixed (256)); ref.playTo (4.1, fixed (256));
        CHECK (h.e.cells() == ref.e.cells() && h.e.cells() == 0x0020, "until the restart");
        h.stop(); CHECK (leftOn (h.r.all) == 0, "clicks: nothing left on");
    }
    // Every automatic seed is one corner, all four come up, and Variation changes them.
    int used[4] = {}, differ = 0;
    for (int i = 0; i < 4000; ++i) { ++used[Engine::autoCorner (1, i)]; differ += Engine::autoCorner (1, i) != Engine::autoCorner (2, i); }
    for (int k = 0; k < 4; ++k) CHECK (used[k] > 850 && used[k] < 1150, "automatic seeds use corner %d %d times in 4000", k + 1, used[k]);
    CHECK (differ > 2800, "another Variation, other seeds");
}

static void testPassing()
{
    auto run = [] (int mode, std::vector<InputEvent> ev) { Host h; h.s.keys = mode; h.playTo (0.1, fixed (64)); h.r.all.clear(); h.block (512, ev); std::vector<int> p; for (auto& e : h.r.all) if (e.kind == 'p') p.push_back (e.number); return p; };
    const std::vector<InputEvent> ev { { 0, InputEvent::other, 0, 0 }, { 10, InputEvent::noteOn, 0, 100 }, { 20, InputEvent::other, 4, 0 }, { 30, InputEvent::noteOff, 0, 100 }, { 40, InputEvent::other, 0, 0 } };
    CHECK ((run (keysSeed, ev) == std::vector<int> { 0, 2, 4 }), "Seed a corner: keys stop here, everything else passes in order");
    CHECK ((run (keysSeedAndPass, ev) == std::vector<int> { 0, 1, 2, 3, 4 }), "Seed, and pass through: everything passes in order");
    CHECK ((run (keysPass, ev) == std::vector<int> { 0, 1, 2, 3, 4 }), "Pass through only: everything passes in order");
    { Host h; Host r; h.s.keys = keysPass; r.s = h.s; h.playTo (0.1, fixed (64)); r.playTo (0.1, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 100 } }); r.block (64); h.playTo (3.9, fixed (64)); r.playTo (3.9, fixed (64)); CHECK (h.e.cells() == r.e.cells(), "Pass through only: keys do not seed"); }
    // The mode changes while a key is down: its release follows its strike.
    {
        Host h; h.s.keys = keysSeedAndPass; h.playTo (0.1, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 100 } }); h.s.keys = keysSeed; h.r.all.clear();
        h.block (64, { { 0, InputEvent::noteOff, 0, 100 } }); int p = 0; for (auto& e : h.r.all) p += e.kind == 'p'; CHECK (p == 1, "a key passed on is released even after the mode changes");
        h.s.keys = keysSeed; h.block (64, { { 0, InputEvent::noteOn, 0, 100 } }); h.s.keys = keysPass; h.r.all.clear();
    }
    // A key held on the pitch of a sounding cell is not cut off by the cell.
    {
        Host h; h.s.keys = keysPass; h.s.newNotes = 16; for (auto& n : h.s.noteStep) n = 0; h.s.noteMode = noteEveryStep;
        h.playTo (0.1, fixed (64)); h.block (64, { { 0, InputEvent::noteOn, 0, 48 } }); h.r.all.clear(); h.playing = false; h.block (64);
        int offs = 0; for (auto& e : h.r.all) offs += e.kind == 'n' && e.value == 0; CHECK (offs == 0, "a held key keeps its note when the cell on it ends");
    }
}

// ------------------------------------------------------------------------------------------------ 4. notes

static void testNotes()
{
    // First load: Play at bar 1 makes notes at once, and goes on making them.
    {
        Host h; h.playTo (256.0, fixed (512));
        const auto v = notesOf (h, 0.0);
        CHECK (! v.empty() && v[0].vel == 96 && v[0].ch == 1 && v[0].q < 1e-6, "the defaults play a note on the first beat");
        std::vector<int> perBar (64, 0); std::set<int> pitches; int ons = 0;
        for (auto& n : v) if (n.vel > 0) { ++perBar[(size_t) std::min (63, (int) (n.q / 4.0 + 1e-6))]; pitches.insert (n.pitch); ++ons; }
        CHECK (*std::min_element (perBar.begin(), perBar.end()) >= 8, "at least 8 notes in every one of 64 bars (fewest %d)", *std::min_element (perBar.begin(), perBar.end()));
        CHECK (pitches.size() == 16, "all 16 cells are heard (%d)", (int) pitches.size());
        std::printf ("defaults: %.1f notes a bar, all 16 cells heard in 64 bars\n", ons / 64.0);
        // The four-bar phrases begin alike and do not all go on alike.
        std::set<std::string> phrases;
        for (int p = 0; p < 16; ++p) { std::string t; for (auto& n : v) if (n.vel > 0 && n.q >= p * 16.0 - 1e-6 && n.q < p * 16.0 + 16.0 - 1e-6) t += std::to_string (n.pitch) + " "; phrases.insert (t); }
        CHECK (phrases.size() >= 14, "the automatic seeds make the phrases differ (%d of 16)", (int) phrases.size());
    }
    // New notes: never more than asked for. Held: a cell sounds only while it is alive.
    std::mt19937 g (3);
    for (int round = 0; round < 60; ++round)
    {
        Settings s = randomSettings (g); s.keys = keysSeed; s.newNotes = 1 + round % 16;
        for (int i = 0; i < 16; ++i) s.noteStep[i] = i;
        s.scale = 27; s.octave = 2;                             // chromatic: one pitch per cell
        Host h; h.s = s;
        int bad = 0; unsigned steps = 0; size_t mark = 0;
        while (h.ppq < 32.0)
        {
            h.block (64);
            std::map<long long, int> at; for (size_t i = mark; i < h.r.all.size(); ++i) if (h.r.all[i].kind == 'n' && h.r.all[i].value > 0) ++at[h.r.all[i].at];
            for (auto& a : at) bad += a.second > s.newNotes;
            mark = h.r.all.size(); steps = h.e.stepsPlayed();
            if ((h.e.sounding() & ~h.e.cells()) != 0 || (h.e.sounding() & ~s.cellsOn) != 0) ++bad;
        }
        CHECK (bad == 0 && steps > 0, "round %d: at most %d new notes a step, only living cells that are on sound (%d bad)", round, s.newNotes, bad);
    }
    // Every step: the length.
    for (int len : { 5, 50, 100 })
    {
        Host h; h.s.noteMode = noteEveryStep; h.s.lengthPercent = len; h.s.newNotes = 16; h.s.scale = 27;
        h.playTo (16.0, mixed (9));
        std::map<int, long long> on; int bad = 0, n = 0; const double want = 12000.0 * len / 100.0;
        for (auto& e : h.r.all) if (e.kind == 'n') { if (e.value > 0) on[e.number] = e.at; else if (on.count (e.number)) { ++n; bad += std::fabs ((double) (e.at - on[e.number]) - want) > 1.5; } }
        CHECK (n > 100 && bad == 0, "Every step, Length %d %%: %d notes, %d of another length", len, n, bad);
    }
    // Settings changed under held notes: each keeps its pitch and channel until it ends; muting ends it at once.
    {
        Host h; h.s.newNotes = 16; h.playTo (4.1, fixed (64));
        const auto was = h.e.sounding(); CHECK (was != 0, "something sounds");
        h.r.all.clear(); h.s.key = 5; h.s.scale = 0; h.s.octave = 4; h.s.noteChannel = 9; h.s.velocity = 3; for (auto& n : h.s.noteStep) n = 7; h.block (64);
        int n = 0; for (auto& e : h.r.all) n += e.kind == 'n'; CHECK (n == 0 && h.e.sounding() == was, "changing the notes does not touch what sounds (%d)", n);
        h.s.cellsOn = 0; h.block (64); n = 0; for (auto& e : h.r.all) n += e.kind == 'n' && e.value == 0 && e.channel == 1; int c = 0; for (int i = 0; i < 16; ++i) c += (was >> i) & 1;
        CHECK (n == c && h.e.sounding() == 0, "switching cells off ends their notes at once, on their own channel (%d of %d)", n, c);
    }
}

// ------------------------------------------------------------------------------------------------ 5. the values

static void testValues()
{
    Host h; h.s.step = step16;
    std::map<int, int> coarse, value;
    long long bad = 0, sent = 0;
    std::vector<Ev> before;
    while (h.ppq < 64.0)
    {
        const size_t mark = h.r.all.size();
        h.block (256);
        std::map<int, int> perBlock;
        for (size_t i = mark; i < h.r.all.size(); ++i)
        {
            const auto& e = h.r.all[i];
            if (e.kind != 'c') continue;
            ++sent;
            if (e.channel != 5) ++bad;
            for (int k = 0; k < 3; ++k) { if (e.number == kCoarseCc[k]) coarse[k] = e.value; if (e.number == kFineCc[k]) { value[k] = coarse[k] * 128 + e.value; ++perBlock[k]; } }
        }
        for (auto& p : perBlock) bad += p.second > 1;
        for (int k = 0; k < 3; ++k) bad += value[k] != toFourteenBit (valueOf (h.e.cells(), k));     // steps are far apart: always up to date
    }
    CHECK (bad == 0 && sent > 500, "the CC on channel 5 follow the three values exactly (%lld messages, %lld wrong)", sent, bad);
    while (valueOf (h.e.cells(), valueBottom) < 0.01) h.block (256);
    const size_t mark = h.r.all.size();
    h.stop(); for (int i = 0; i < 100; ++i) h.block (512);
    int cc = 0; for (size_t i = mark; i < h.r.all.size(); ++i) cc += h.r.all[i].kind == 'c'; CHECK (cc == 0, "Stop: the values stay where they are (%d)", cc);
    h.playing = true; h.s.valueOn[1] = false; h.r.all.clear(); h.block (256);
    bool zero = false, others = false; for (auto& e : h.r.all) { if (e.kind == 'c' && e.number == kFineCc[1]) zero = e.value == 0; if (e.kind == 'c' && e.number == kFineCc[0]) others = true; }
    CHECK (zero && others, "an output switched off sends 0 once; Play sends the others afresh");
    h.r.all.clear(); h.playTo (h.ppq + 8.0, fixed (256)); int off = 0; for (auto& e : h.r.all) off += e.kind == 'c' && (e.number == kFineCc[1] || e.number == kCoarseCc[1]); CHECK (off == 0, "and then nothing");
    h.s.ccChannel = 11; h.r.all.clear(); h.block (256); int old = 0, neu = 0; for (auto& e : h.r.all) if (e.kind == 'c') { if (e.channel == 5) { old += e.value != 0; } else neu += e.channel == 11; }
    CHECK (old == 0 && neu >= 2, "another channel: 0 on the old one, the values on the new one");
}

// ------------------------------------------------------------------------------------------------ 6. rough treatment

static void testFuzz()
{
    std::mt19937 g (77);
    long long events = 0, notes = 0, left = 0;
    for (int round = 0; round < 300; ++round)
    {
        Host h; h.s = randomSettings (g); h.ppq = (double) (g() % 64) - 8.0;
        std::map<std::pair<int, int>, int> rx;                                  // what a synth has on: per channel and note
        std::map<std::pair<int, int>, bool> player;                             // keys down
        std::vector<InputEvent> ev;
        auto feed = [&]
        {
            for (const auto& e : h.r.all)
            {
                if (e.kind == 'n') { rx[{ e.channel, e.number }] = e.value > 0; ++notes; }
                if (e.kind == 'p')
                {
                    const auto& i = ev[(size_t) e.number];
                    if (i.type == InputEvent::noteOn) rx[{ i.channel + 1, i.note }] = 1;
                    if (i.type == InputEvent::noteOff) rx[{ i.channel + 1, i.note }] = 0;
                    if (i.type == InputEvent::allNotesOff) for (auto& k : rx) if (k.first.first == i.channel + 1) k.second = 0;
                }
            }
            h.r.all.clear();
        };
        for (int b = 0; b < 400; ++b)
        {
            const int n = (int) (g() % 10 == 0 ? g() % 3 : 1 + g() % 1500);
            ev.clear();
            std::vector<int> places;
            for (int k = (int) (g() % 4); k > 0 && n > 0; --k) places.push_back ((int) (g() % (unsigned) n));
            std::sort (places.begin(), places.end());
            for (int place : places)
            {
                const int ch = (int) (g() % 2), note = 40 + (int) (g() % 40); const bool down = player[{ ch, note }];
                InputEvent e { place, down ? InputEvent::noteOff : InputEvent::noteOn, (std::uint8_t) ch, (std::uint8_t) note };
                if (g() % 40 == 0) { e.type = InputEvent::allNotesOff; for (auto& p : player) if (p.first.first == ch) p.second = false; } else player[{ ch, note }] = ! down;
                ev.push_back (e); ++events;
            }
            if (g() % 12 == 0) { const auto keep = h.s; h.s = randomSettings (g); if (g() % 2) h.s.keys = keep.keys; for (int c = 0; c < 4; ++c) h.s.seedButton[c] = g() % 4 == 0; h.s.noteChannel = 1 + (int) (g() % 3); }
            if (g() % 15 == 0) h.flips = (std::uint16_t) g();
            if (g() % 30 == 0) h.playing = ! h.playing;
            if (g() % 40 == 0) h.ppq = (double) (g() % 64000) / 1000.0;
            if (g() % 50 == 0) { h.looping = ! h.looping; h.loopStart = std::floor (h.ppq); h.loopEnd = h.loopStart + (g() % 3 == 0 ? 0.05 : 2.0); }
            if (g() % 60 == 0) h.e.requestReset();
            if (g() % 70 == 0) h.e.prepare (h.sr);
            if (g() % 40 == 0) { h.r.lastOffset = 0; h.e.bypass (ev.data(), (int) ev.size(), h.r); feed(); CHECK (h.e.sounding() == 0, "bypass ends every cell"); }
            else { h.block (n, ev); feed(); }
        }
        // Let every key go, stop: nothing may be left on.
        ev.clear();
        for (auto& p : player) if (p.second) ev.push_back ({ 0, InputEvent::noteOff, (std::uint8_t) p.first.first, (std::uint8_t) p.first.second });
        h.playing = false; h.block (64, ev); feed();
        int stuck = 0; for (auto& k : rx) stuck += k.second;
        left += stuck;
        CHECK (stuck == 0 && h.e.sounding() == 0, "round %d: %d notes left on", round, stuck);
        CHECK (h.r.badOffset == 0 && h.r.badOrder == 0, "round %d: every message inside its block, in order", round);
    }
    std::printf ("stuck-note fuzz: 300 sessions, %lld keys, %lld note messages, %lld left on\n", events, notes, left);
}

// ------------------------------------------------------------------------------------------------ 7. the load

static void testCpu()
{
    using clk = std::chrono::steady_clock;
    // The busiest setting: 1/32 steps, every cell struck on every step, no restart, an automatic seed on every beat,
    // short blocks and a seed key on each.
    double worst = 0.0;
    for (int kind = 0; kind < 2; ++kind)
    {
        Host h;
        if (kind == 1) { h.s.step = step32; h.s.noteMode = noteEveryStep; h.s.newNotes = 16; h.s.restart = restartOff; h.s.autoSeed = autoQuarter; h.bpm = 240.0; }
        const std::vector<InputEvent> ev { { 0, InputEvent::noteOn, 0, 60 }, { 20, InputEvent::noteOff, 0, 60 } };
        const int n = kind == 1 ? 64 : 256;
        const double seconds = 120.0;
        const auto t0 = clk::now();
        for (long long i = 0; i < (long long) (seconds * h.sr / n); ++i) { h.block (n, kind == 1 ? ev : std::vector<InputEvent> {}); if (h.r.all.size() > 50000) h.r.all.clear(); }
        const double load = 100.0 * std::chrono::duration<double> (clk::now() - t0).count() / seconds;
        std::printf ("CPU: %s: %.4f %% of one core\n", kind == 1 ? "busiest settings, 64-sample blocks" : "defaults, 256-sample blocks", load);
        worst = std::max (worst, load);
    }
    CHECK (worst < 0.5, "the engine stays under 0.5 %% of one core (%.4f)", worst);
    // Starting far into a song without restarts: the whole way is worked out at once.
    Host h; h.s.step = step32; h.s.restart = restartOff; h.s.autoSeed = autoQuarter; h.ppq = 4.0 * 2000.0 + 0.3;
    const auto t0 = clk::now(); h.block (128);
    const double ms = 1000.0 * std::chrono::duration<double> (clk::now() - t0).count();
    std::printf ("CPU: starting at bar 2001 without restarts, 1/32 steps: %.3f ms once\n", ms);
    CHECK (ms < 2.0, "starting at bar 2001 takes %.3f ms", ms);
}

int main()
{
    testGrid();
    testNotesOfScale();
    testSamePlace();
    testCycleAndJumps();
    testTempoRamp();
    testSeeds();
    testPassing();
    testNotes();
    testValues();
    testFuzz();
    testCpu();
    if (failures == 0) std::printf ("engine tests: %lld checks passed\n", checks);
    else               std::printf ("engine tests: %lld of %lld checks FAILED\n", failures, checks);
    return failures == 0 ? 0 : 1;
}
