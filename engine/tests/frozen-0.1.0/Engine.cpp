// See include/cello/Engine.h.

#include "cello010/Engine.h"
#include "cello010/Scales.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace cello010
{
    namespace
    {
        constexpr double kTicks = (double) kTicksPerQuarter;

        Tick floorDiv (Tick a, Tick b)
        {
            const Tick q = a / b;
            return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
        }
        Tick ceilDiv (Tick a, Tick b) { return -floorDiv (-a, b); }
    }

    // ------------------------------------------------------------------------------------------------ the menus

    Tick stepTicks (int step, Tick bar)
    {
        constexpr Tick q = kTicksPerQuarter;
        switch (step)
        {
            case step4Bars: return bar * 4;
            case step2Bars: return bar * 2;
            case stepBar:   return bar;
            case step2:     return q * 2;
            case step2T:    return q * 4 / 3;
            case step4:     return q;
            case step4T:    return q * 2 / 3;
            case step8:     return q / 2;
            case step8T:    return q / 3;
            case step16:    return q / 4;
            case step16T:   return q / 6;
            case step32:    return q / 8;
            default:        return q / 2;
        }
    }
    Tick restartTicks (int restart, Tick bar)
    {
        return restart <= restartOff || restart >= kNumRestarts ? 0 : bar * ((Tick) 1 << (restart - restart1));
    }
    Tick autoTicks (int autoSeed, Tick bar)
    {
        switch (autoSeed)
        {
            case autoQuarter: return kTicksPerQuarter;
            case autoHalf:    return kTicksPerQuarter * 2;
            case autoBar:     return bar;
            case auto2Bars:   return bar * 2;
            case auto4Bars:   return bar * 4;
            case auto8Bars:   return bar * 8;
            default:          return 0;
        }
    }

    int pitchOf (int noteStep, int scale, int key, int octave)
    {
        const auto& s = scales::kScales[std::max (0, std::min (scales::kNumScales - 1, scale))];
        const int d = std::max (0, std::min (kMaxNoteStep, noteStep));
        int p = 24 + 12 * octave + key + 12 * (d / s.count) + s.notes[(std::size_t) (d % s.count)];
        while (p > 127) p -= 12;
        while (p < 0) p += 12;
        return p;
    }

    // ------------------------------------------------------------------------------------------------ the place in the song

    Engine::Clock Engine::clockFor (const Settings& s, Tick bar)
    {
        return { stepTicks (s.step, bar), restartTicks (s.restart, bar), autoTicks (s.autoSeed, bar), bar };
    }

    Engine::Stretch Engine::stretchAt (const Clock& c, Tick t)
    {
        if (c.restart > 0) return { floorDiv (t, c.restart) * c.restart, c.restart };
        if (t >= 0) return { 0, 0 };
        const Tick before = c.bar * 32;                       // before bar 1 (a count-in): stretches of 32 bars
        return { floorDiv (t, before) * before, before };
    }

    Tick Engine::nextStep (const Clock& c, Tick from)
    {
        const Stretch st = stretchAt (c, from);
        const Tick b = st.start + ceilDiv (from - st.start, c.step) * c.step;
        return st.length > 0 ? std::min (b, st.start + st.length) : b;
    }

    int Engine::autoCorner (int variation, Tick index)
    {
        std::uint64_t z = (std::uint64_t) index * 0x9E3779B97F4A7C15ull + (std::uint64_t) (std::uint32_t) variation * 0xD1B54A32D192ED03ull;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return (int) ((z ^ (z >> 31)) & 3u);
    }

    // The automatic seed that goes into the step at `at`: there is one if an automatic-seed line was crossed since the
    // step before it.
    unsigned Engine::autoSeedsAt (const Key& k, Tick at) const
    {
        if (k.c.autoSeed <= 0) return 0;
        const Tick index = floorDiv (at, k.c.autoSeed);
        return index * k.c.autoSeed > at - k.c.step ? 1u << autoCorner (k.variation, index) : 0u;
    }

    // At most `most` of these cells. Which come first goes round from step to step, so every cell gets its turn.
    std::uint16_t Engine::pick (std::uint16_t from, int most, Tick n)
    {
        if (most >= kCells) return from;
        const unsigned r = (unsigned) (n * 5) & 15u;
        unsigned v = ((unsigned) from >> r | (unsigned) from << (16u - r)) & 0xFFFFu, kept = 0;
        for (int i = 0; i < most && v != 0; ++i)
        {
            kept |= v & (0u - v);
            v &= v - 1u;
        }
        return (std::uint16_t) (kept << r | kept >> (16u - r));
    }

    // Step n of a stretch, from its start: the grid, and the cells whose note is held (for Held).
    void Engine::workOut (const Key& k, const Settings& s, Stretch st, Tick n, std::uint16_t& cellsOut, std::uint16_t& chosenOut) const
    {
        std::uint16_t x = k.start;
        std::uint16_t held = pick ((std::uint16_t) (x & s.cellsOn), s.newNotes, 0);
        const Tick every = k.c.autoSeed;
        Tick index = every > 0 ? floorDiv (st.start, every) : 0;
        Tick line = every > 0 ? (index + 1) * every : 0;      // the next automatic-seed line
        Tick at = st.start;
        for (Tick i = 1; i <= n; ++i)
        {
            at += k.c.step;
            unsigned seeds = 0;
            if (every > 0 && at >= line)
            {
                while (at >= line) { line += every; ++index; }
                seeds = 1u << autoCorner (k.variation, index);
            }
            const std::uint16_t y = stepper.step (x, seeds, k.order);
            held = (std::uint16_t) ((held & y) | pick ((std::uint16_t) (y & ~x & s.cellsOn), s.newNotes, i));
            x = y;
        }
        cellsOut = x;
        chosenOut = s.noteMode == noteHeld ? held : (std::uint16_t) 0;
    }

    std::uint16_t Engine::gridAt (const Settings& s, Tick bar, Tick at) const
    {
        const Key k { clockFor (s, bar), s.order, s.variation, s.startCells };
        const Stretch st = stretchAt (k.c, at);
        std::uint16_t x = 0, held = 0;
        workOut (k, s, st, floorDiv (at - st.start, k.c.step), x, held);
        return x;
    }

    // ------------------------------------------------------------------------------------------------ notes

    int Engine::offsetOf (double q, const Segment& g)
    {
        const double o = (double) g.offset + (q - g.from) / g.qps;
        if (! (o > (double) g.offset)) return std::min (g.offset, g.last);
        if (o >= (double) g.last) return g.last;
        return std::min (g.last, (int) std::lround (o));
    }

    void Engine::startNote (int cell, int offset, double off, const Settings& s, Sink& out)
    {
        endNote (cell, offset, out);
        auto& v = voices[(std::size_t) cell];
        const int channel = std::max (1, std::min (16, s.noteChannel));
        const int pitch = pitchOf (s.noteStep[cell], s.scale, s.key, s.octave);
        auto& count = voiceCount[channel][pitch];
        if (count > 0) out.note (offset, channel, pitch, 0);          // two cells on one note: strike it again
        ++count;
        v = { true, channel, pitch, off };
        out.note (offset, channel, pitch, std::max (1, std::min (127, s.velocity)));
    }

    void Engine::endNote (int cell, int offset, Sink& out)
    {
        auto& v = voices[(std::size_t) cell];
        if (! v.on) return;
        v.on = false;
        auto& count = voiceCount[v.channel][v.pitch];
        if (count > 0) --count;
        // Still wanted by another cell, or by a key passed on and held: its own end will come.
        if (count == 0 && ! passedOn[v.channel - 1][v.pitch]) out.note (offset, v.channel, v.pitch, 0);
    }

    void Engine::endAll (int offset, Sink& out)
    {
        for (int i = 0; i < kCells; ++i) endNote (i, offset, out);
        chosen = 0;
    }

    std::uint16_t Engine::sounding() const
    {
        unsigned m = 0;
        for (int i = 0; i < kCells; ++i) if (voices[(std::size_t) i].on) m |= 1u << i;
        return (std::uint16_t) m;
    }

    // ------------------------------------------------------------------------------------------------ seeds

    void Engine::queueSeed (double at, int id, bool down)
    {
        if (seedCount == kMaxSeedEvents)
        {
            applySeed (seedQueue[0]);
            std::move (seedQueue.begin() + 1, seedQueue.end(), seedQueue.begin());
            --seedCount;
        }
        seedQueue[(std::size_t) seedCount++] = { at, (std::uint8_t) id, down };
    }

    void Engine::applySeed (const SeedEvent& e)
    {
        const bool button = e.id >= 128;
        bool& down = button ? buttonDown[e.id - 128] : keyDown[e.id];
        const int corner = button ? e.id - 128 : e.id % kCorners;     // C, E, G#: 1; C#, F, A: 2; D, F#, A#: 3; D#, G, B: 4
        if (e.down) latched |= 1u << corner;
        if (e.down == down) return;
        down = e.down;
        cornerDown[corner] += e.down ? 1 : -1;
    }

    void Engine::forgetSeeds (bool keysToo)
    {
        for (int i = 0; i < seedCount; ++i) applySeed (seedQueue[(std::size_t) i]);
        seedCount = 0;
        latched = 0;
        if (! keysToo) return;
        for (auto& k : keyDown) k = false;
        for (int c = 0; c < kCorners; ++c) { cornerDown[c] = 0; buttonDown[c] = buttonSeen[c] = false; }
    }

    // ------------------------------------------------------------------------------------------------ a step

    void Engine::considerValues (int offset)
    {
        for (int i = 0; i < kNumValues; ++i)
            stream.consider (i, absSample + offset, offset, toFourteenBit (valueOf (grid, i)), false);
    }

    void Engine::playStep (const Settings& s, Tick at, int offset, Sink& out)
    {
        // Keys and buttons struck early enough for this step
        const double until = (double) at / kTicks - kSeedLead;
        int taken = 0;
        while (taken < seedCount && seedQueue[(std::size_t) taken].at < until) applySeed (seedQueue[(std::size_t) taken++]);
        if (taken > 0)
        {
            std::move (seedQueue.begin() + taken, seedQueue.begin() + seedCount, seedQueue.begin());
            seedCount -= taken;
        }
        unsigned seeds = latched;
        for (int c = 0; c < kCorners; ++c) if (cornerDown[c] > 0) seeds |= 1u << c;
        latched = 0;

        const Stretch st = stretchAt (key.c, at);
        const Tick n = (at - st.start) / key.c.step;
        std::uint16_t before = 0;
        if (n == 0)
        {
            grid = key.start;                                  // a restart: every note begins again
            chosen = 0;
            seeds = 0;
        }
        else
        {
            if (! keyValid || st.start != curStretch || n != curN + 1) workOut (key, s, st, n - 1, grid, chosen);
            before = grid;
            seeds |= autoSeedsAt (key, at);
            grid = stepper.step (before, seeds, key.order);
        }
        keyValid = true;
        curStretch = st.start;
        curN = n;
        seedsShown = seeds;
        stepShown = at;
        ++stepCount;

        if (s.noteMode == noteEveryStep)
        {
            const auto picked = pick ((std::uint16_t) (grid & s.cellsOn), s.newNotes, n);
            for (int i = 0; i < kCells; ++i) endNote (i, offset, out);
            chosen = 0;
            const Tick end = st.length > 0 ? std::min (at + key.c.step, st.start + st.length) : at + key.c.step;
            const double off = ((double) at + (double) (end - at) * s.lengthPercent / 100.0) / kTicks;
            for (int i = 0; i < kCells; ++i) if ((picked >> i) & 1) startNote (i, offset, off, s, out);
        }
        else
        {
            const auto stay = (std::uint16_t) (chosen & grid & s.cellsOn);
            const auto fresh = pick ((std::uint16_t) (grid & ~before & s.cellsOn), s.newNotes, n);
            chosen = (std::uint16_t) (stay | fresh);
            for (int i = 0; i < kCells; ++i)
            {
                const auto& v = voices[(std::size_t) i];
                if (v.on && (n == 0 || ! ((chosen >> i) & 1) || v.off >= 0.0)) endNote (i, offset, out);
            }
            for (int i = 0; i < kCells; ++i)
                if (((chosen >> i) & 1) && ! voices[(std::size_t) i].on) startNote (i, offset, -1.0, s, out);
        }
        considerValues (offset);
    }

    // Start, a jump, or the cycle coming round: the grid at this place. In Held the notes that would be sounding here
    // start now, unless the next step is about to arrive.
    void Engine::jumpTo (const Settings& s, double q, const Segment& g, Sink& out)
    {
        const double t = q * kTicks;
        const Tick next = nextStep (key.c, (Tick) std::ceil (t - kStartTolerance * kTicks));
        lastTick = next - 1;
        keyValid = false;
        chosen = 0;
        seedsShown = 0;
        if ((double) next <= t + kStartTolerance * kTicks) return;    // exactly on a step: it plays by itself

        const Tick here = (Tick) std::floor (t);
        const Stretch st = stretchAt (key.c, here);
        const Tick n = (here - st.start) / key.c.step;
        workOut (key, s, st, n, grid, chosen);
        keyValid = true;
        curStretch = st.start;
        curN = n;
        stepShown = st.start + n * key.c.step;
        ++stepCount;
        const int offset = offsetOf (q, g);
        if ((double) next - t >= (double) kChaseRoom)
            for (int i = 0; i < kCells; ++i)
                if ((chosen >> i) & 1) startNote (i, offset, -1.0, s, out);
        considerValues (offset);
    }

    // ------------------------------------------------------------------------------------------------ incoming messages

    void Engine::takeEvent (const InputEvent& e, int index, double q, bool seeds, int keysMode, Sink& out)
    {
        const int ch = e.channel & 15, note = e.note & 127;
        switch (e.type)
        {
            case InputEvent::noteOn:
                if (seeds && keysMode != keysPass) queueSeed (q, note, true);
                if (keysMode == keysSeed) return;
                passedOn[ch][note] = true;
                break;
            case InputEvent::noteOff:
                if (seeds) queueSeed (q, note, false);
                if (passedOn[ch][note]) passedOn[ch][note] = false;           // its note-on went on, so does this
                else if (keysMode == keysSeed || voiceCount[ch + 1][note] > 0) return;
                break;
            case InputEvent::allNotesOff:
                endAll (e.offset, out);
                forgetSeeds (true);
                for (auto& p : passedOn[ch]) p = false;
                break;
            case InputEvent::other: break;
        }
        out.pass (index);
    }

    // ------------------------------------------------------------------------------------------------ a stretch of a block

    void Engine::render (const Settings& s, const Segment& g, const InputEvent* events, int numEvents, int upTo, Sink& out)
    {
        for (int guard = 0; guard < 100000; ++guard)
        {
            const Tick from = std::max (lastTick + 1, (Tick) std::ceil ((g.from - kJumpTolerance) * kTicks));
            const Tick next = nextStep (key.c, from);
            const double stepAt = (double) next / kTicks;
            const bool haveStep = stepAt < g.to - 1.0e-9;

            int ending = -1;
            for (int i = 0; i < kCells; ++i)
            {
                const auto& v = voices[(std::size_t) i];
                if (v.on && v.off >= 0.0 && v.off < g.to - 1.0e-9 && (ending < 0 || v.off < voices[(std::size_t) ending].off)) ending = i;
            }
            const double endAt = ending >= 0 ? voices[(std::size_t) ending].off : 0.0;
            const bool endFirst = ending >= 0 && (! haveStep || endAt <= stepAt);
            const int stepOffset = haveStep ? offsetOf (std::max (stepAt, g.from), g) : INT_MAX;
            const int endOffset = ending >= 0 ? offsetOf (std::max (endAt, g.from), g) : INT_MAX;
            const bool haveEvent = eventIndex < numEvents && events[eventIndex].offset < upTo;

            if (haveEvent && events[eventIndex].offset <= std::min (stepOffset, endOffset))
            {
                const auto& e = events[eventIndex];
                takeEvent (e, eventIndex, g.from + (e.offset - g.offset) * g.qps, true, s.keys, out);
                ++eventIndex;
            }
            else if (endFirst) endNote (ending, endOffset, out);
            else if (haveStep)
            {
                playStep (s, next, stepOffset, out);
                lastTick = next;
            }
            else return;
        }
    }

    // ------------------------------------------------------------------------------------------------ a block

    Engine::Engine()
    {
        for (int i = 0; i < kNumValues; ++i) stream.setLane (i, kCoarseCc[i], kFineCc[i]);
        stream.prepare (rate);
    }

    void Engine::prepare (double sampleRate)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        stream.prepare (rate);
        resetPending = true;
    }

    void Engine::bypass (const InputEvent* events, int numEvents, Sink& out)
    {
        endAll (0, out);
        forgetSeeds (true);
        isRunning = false;
        resetPending = false;
        overshoot = -1.0;
        for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, 0.0, false, keysPass, out);
    }

    void Engine::process (const Settings& s, const Block& b, const InputEvent* events, int numEvents, std::uint16_t flips, Sink& out)
    {
        eventIndex = 0;
        if (b.numSamples <= 0)                                 // no room for a step; messages still go through
        {
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, expected, isRunning, s.keys, out);
            return;
        }

        // Switches that act at once
        for (int i = 0; i < kCells; ++i)
            if (! ((s.cellsOn >> i) & 1)) endNote (i, 0, out);
        chosen &= s.cellsOn;
        const int wantChannel = std::max (1, std::min (16, s.ccChannel));
        if (wantChannel != ccChannel)
        {
            stream.moveChannel (ccChannel, 0, out);
            ccChannel = wantChannel;
        }
        for (int i = 0; i < kNumValues; ++i) stream.setEnabled (i, s.valueOn[i], absSample, 0);

        const bool run = b.playing && b.havePosition && b.sampleRate > 0.0 && std::isfinite (b.ppq) && std::fabs (b.ppq) < 1.0e7;
        if (resetPending || (! run && isRunning))
        {
            endAll (0, out);
            forgetSeeds (true);
            isRunning = false;
            resetPending = false;
        }
        if (! run)
        {
            overshoot = -1.0;
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, 0.0, false, s.keys, out);
            stream.flush (ccChannel, out);
            absSample += b.numSamples;
            return;
        }

        const int unit = std::max (1, std::min (64, b.beatUnit)), beats = std::max (1, std::min (99, b.beats));
        const Tick bar = std::max ((Tick) 75, (Tick) kTicksPerQuarter * 4 * beats / unit);
        const Key now { clockFor (s, bar), s.order, s.variation, s.startCells };
        if (! (now == key)) { key = now; keyValid = false; }   // the next step is worked out afresh

        const double bpm = std::isfinite (b.bpm) && b.bpm > 0.0 ? std::min (b.bpm, 2000.0) : 120.0;
        const double qps = bpm / 60.0 / b.sampleRate;
        const int last = b.numSamples - 1;
        const bool loop = b.looping && std::isfinite (b.loopStart) && std::isfinite (b.loopEnd) && b.loopEnd > b.loopStart + kJumpTolerance;
        Segment g { b.ppq, b.ppq + b.numSamples * qps, qps, 0, last };

        if (! isRunning)
        {
            isRunning = true;
            stream.flush (ccChannel, out);                     // an output just switched off still sends its 0
            stream.forget();                                   // every value is sent afresh
            jumpTo (s, b.ppq, g, out);
        }
        else if (std::fabs (b.ppq - expected) > kJumpTolerance + std::fabs (qps - previousQps) * previousSamples)
        {
            const bool cameRound = loop && std::fabs (b.ppq - b.loopStart) <= kJumpTolerance && expected >= b.loopEnd - kJumpTolerance;
            const bool alreadyRound = loop && overshoot >= 0.0 && b.ppq >= b.loopStart - kJumpTolerance
                                      && b.ppq <= b.loopStart + overshoot + kJumpTolerance;
            if (! alreadyRound)                                // else: the last block already played past the cycle end
            {
                endAll (0, out);
                forgetSeeds (! cameRound);                     // a key held while the cycle comes round is still held
                jumpTo (s, cameRound ? std::min (b.ppq, b.loopStart) : b.ppq, g, out);
            }
        }
        previousQps = qps;
        previousSamples = b.numSamples;

        for (int c = 0; c < kCorners; ++c)
            if (s.seedButton[c] != buttonSeen[c])
            {
                buttonSeen[c] = s.seedButton[c];
                queueSeed (g.from, 128 + c, s.seedButton[c]);
            }

        // Cells clicked on the panel
        if (flips != 0)
        {
            grid ^= flips;
            for (int i = 0; i < kCells; ++i)
            {
                if (! ((flips >> i) & 1)) continue;
                const auto bit = (std::uint16_t) (1u << i);
                if ((grid & bit) == 0) { endNote (i, 0, out); chosen &= (std::uint16_t) ~bit; }
                else if ((s.cellsOn & bit) != 0)
                {
                    const bool held = s.noteMode == noteHeld;
                    if (held) chosen |= bit;
                    startNote (i, 0, held ? -1.0 : g.from + (double) key.c.step * s.lengthPercent / 100.0 / kTicks, s, out);
                }
            }
        }
        if (keyValid) considerValues (0);                      // whatever could not be sent yet; not before the first step

        // A block that runs over the cycle end continues from the cycle start (several times for a tiny cycle).
        bool wrapped = false;
        for (int turns = 0; loop && turns < 64 && g.from < b.loopEnd - 1.0e-9 && g.to > b.loopEnd + 1.0e-9; ++turns)
        {
            const double over = g.to - b.loopEnd;
            const int at = offsetOf (b.loopEnd, g);
            Segment before = g;
            before.to = b.loopEnd;
            render (s, before, events, numEvents, at, out);
            endAll (at, out);
            forgetSeeds (false);
            g = { b.loopStart, b.loopStart + over, qps, at, last };
            jumpTo (s, b.loopStart, g, out);
            wrapped = true;
        }
        render (s, g, events, numEvents, INT_MAX, out);
        expected = g.to;
        overshoot = wrapped ? g.to - b.loopStart : -1.0;
        stream.flush (ccChannel, out);
        absSample += b.numSamples;
    }
}
