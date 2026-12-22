// Songs made with 0.1.0 must sound the same: the engine of today, with the milestone 2 controls at their defaults (off), against a
// frozen copy of the 0.1.0 engine (frozen-0.1.0/, never edited). Both get the same random playing: every message that
// comes out (notes, CC, passed messages), its place and its order must be identical.

#include "cello/Engine.h"
#include "cello010/Engine.h"

#include <cstdio>
#include <random>
#include <vector>

struct Ev { int kind, offset, a, b, c; bool operator== (const Ev& o) const { return kind == o.kind && offset == o.offset && a == o.a && b == o.b && c == o.c; } };
template <typename Base> struct Rec final : Base
{
    std::vector<Ev> all;
    void cc (int o, int ch, int n, int v) override   { all.push_back ({ 0, o, ch, n, v }); }
    void note (int o, int ch, int n, int v) override { all.push_back ({ 1, o, ch, n, v }); }
    void pass (int i) override                       { all.push_back ({ 2, 0, i, 0, 0 }); }
};

// The controls of 0.1.0, for either engine.
template <typename S> void randomise (S& s, std::mt19937 g)
{
    s.step = (int) (g() % 12); s.order = (int) (g() % 4 == 0); s.restart = (int) (g() % 7); s.autoSeed = (int) (g() % 7); s.variation = 1 + (int) (g() % 99);
    for (auto& b : s.seedButton) b = g() % 5 == 0;
    s.keys = (int) (g() % 3); s.startCells = (std::uint16_t) g(); s.cellsOn = (std::uint16_t) (g() | g()); for (auto& n : s.noteStep) n = (int) (g() % 48);
    s.scale = (int) (g() % 28); s.key = (int) (g() % 12); s.octave = (int) (g() % 7); s.velocity = 1 + (int) (g() % 127); s.noteMode = (int) (g() % 2);
    s.lengthPercent = 5 + (int) (g() % 96); s.newNotes = 1 + (int) (g() % 16); s.noteChannel = 1 + (int) (g() % 16);
    for (auto& v : s.valueOn) v = g() % 4 != 0;
    s.ccChannel = 1 + (int) (g() % 16);
}

int main()
{
    std::mt19937 g (2026);
    long long messages = 0, blocks = 0;
    int different = 0;
    for (int round = 0; round < 400 && different == 0; ++round)
    {
        cello::Engine now;      Rec<cello::Sink> a;    cello::Settings sa;    cello::Block ba;
        cello010::Engine old;   Rec<cello010::Sink> b; cello010::Settings sb; cello010::Block bb;
        const double sr = round % 3 == 0 ? 44100.0 : 48000.0;
        now.prepare (sr); old.prepare (sr);
        double ppq = 0.0, bpm = 60.0 + (double) (g() % 180);
        bool playing = true;
        if (round > 0) { const auto k = std::mt19937 (g()); randomise (sa, k); randomise (sb, k); }          // round 0: the defaults
        for (int i = 0; i < 600; ++i)
        {
            const int n = g() % 30 == 0 ? (int) (g() % 3) : 1 + (int) (g() % 1200);
            if (round > 0)
            {
                if (g() % 25 == 0) { const auto k = std::mt19937 (g()); randomise (sa, k); randomise (sb, k); }
                if (g() % 50 == 0) playing = ! playing;
                if (g() % 50 == 0) ppq = (double) (g() % 90000) / 1000.0 - 10.0;
                if (g() % 40 == 0) bpm = 40.0 + (double) (g() % 200);
                if (g() % 90 == 0) { now.requestReset(); old.requestReset(); }
                if (g() % 90 == 0) { ba.looping = bb.looping = ! ba.looping; ba.loopStart = bb.loopStart = ppq - 0.5; ba.loopEnd = bb.loopEnd = ppq + 1.5; }
                if (g() % 60 == 0) { ba.beats = bb.beats = 3 + (int) (g() % 5); ba.beatUnit = bb.beatUnit = g() % 2 ? 4 : 8; }
            }
            std::vector<cello::InputEvent> ea; std::vector<cello010::InputEvent> eb;
            for (int k = 0, at = 0; round > 0 && k < (int) (g() % 3) && n > 0; ++k)
            {
                at += (int) (g() % (unsigned) (n - at));
                const int type = (int) (g() % 40 == 0 ? 2 : g() % 4 == 0 ? 3 : g() % 2);
                const auto ch = (std::uint8_t) (g() % 16), note = (std::uint8_t) (30 + g() % 60);
                ea.push_back ({ at, (cello::InputEvent::Type) type, ch, note }); eb.push_back ({ at, (cello010::InputEvent::Type) type, ch, note });
            }
            const auto flips = (std::uint16_t) (round > 0 && g() % 30 == 0 ? g() : 0);
            a.all.clear(); b.all.clear();
            if (round > 0 && g() % 80 == 0) { now.bypass (ea.data(), (int) ea.size(), a); old.bypass (eb.data(), (int) eb.size(), b); }
            else
            {
                ba.playing = bb.playing = playing; ba.havePosition = bb.havePosition = true; ba.ppq = bb.ppq = ppq; ba.bpm = bb.bpm = bpm;
                ba.sampleRate = bb.sampleRate = sr; ba.numSamples = bb.numSamples = n;
                now.process (sa, ba, ea.data(), (int) ea.size(), flips, a);
                old.process (sb, bb, eb.data(), (int) eb.size(), flips, b);
                if (playing) { ppq += n * bpm / 60.0 / sr; if (ba.looping && ppq >= ba.loopEnd && ppq < ba.loopEnd + 1.0) ppq -= ba.loopEnd - ba.loopStart; }
            }
            messages += (long long) b.all.size(); ++blocks;
            if (! (a.all == b.all) || now.cells() != old.cells() || now.sounding() != old.sounding())
            {
                std::printf ("FAIL: round %d block %d: 0.1.0 sent %d messages, today %d\n", round, i, (int) b.all.size(), (int) a.all.size());
                ++different; break;
            }
        }
    }
    if (different == 0) std::printf ("unchanged: %lld messages in %lld blocks identical to the frozen 0.1.0 engine\n", messages, blocks);
    return different == 0 && messages > 100000 ? 0 : 1;
}
