// The 16 cells. Plain C++17, no dependencies.
//
// Cells are numbered 0..15 in reading order (the panel and the README say 1 to 16). A grid is a 16-bit number: bit i is
// set while cell i is alive.
//
// The wiring is the one drawn in the module's published build guide (page 4):
//   - the next state of a cell is the exclusive-or of the neighbours above, below, left and right. Beyond the edge there
//     is nothing (counts as off); the grid does not wrap round;
//   - the 12 cells that are not corners also count themselves (rule 150);
//   - the 4 corners do not (rule 90); they have a seed input instead, which flips their next state while it is on.
//
// Two orders of working it out, our own choice:
//   Together: every cell at the same instant. Every start settles to a still pattern within 6 steps.
//   Ripple:   one cell after another, in a fixed order, each seeing the cells already done in this step. Almost every
//             start then runs 2047 steps before it repeats.
//
// Both are linear (step (a ^ b) = step (a) ^ step (b)), so one step is three table look-ups.

#pragma once

#include <array>
#include <cstdint>

namespace cello010
{
    inline constexpr int kCells = 16;
    inline constexpr int kCorners = 4;
    inline constexpr int kCornerCell[kCorners] = { 0, 3, 12, 15 };      // seed 1, 2, 3, 4
    enum Order { orderRipple = 0, orderTogether = 1 };

    // The order the cells are worked out in (Ripple).
    inline constexpr int kRippleOrder[kCells] = { 1, 2, 6, 3, 5, 7, 9, 11, 15, 14, 13, 12, 10, 8, 4, 0 };

    // The cells whose states cell i counts.
    constexpr std::uint16_t inputsOf (int i)
    {
        const int r = i / 4, c = i % 4;
        int m = 0;
        if (r > 0) m |= 1 << (i - 4);
        if (r < 3) m |= 1 << (i + 4);
        if (c > 0) m |= 1 << (i - 1);
        if (c < 3) m |= 1 << (i + 1);
        const bool corner = (r == 0 || r == 3) && (c == 0 || c == 3);
        if (! corner) m |= 1 << i;
        return (std::uint16_t) m;
    }
    constexpr int oddParity (unsigned v)
    {
        v ^= v >> 8; v ^= v >> 4; v ^= v >> 2; v ^= v >> 1;
        return (int) (v & 1u);
    }
    // The corner's number (0..3) of a cell, or -1.
    constexpr int cornerOf (int cell)
    {
        for (int k = 0; k < kCorners; ++k) if (kCornerCell[k] == cell) return k;
        return -1;
    }

    // One step worked out cell by cell, as written above. seeds: bit k = seed input k is on.
    constexpr std::uint16_t stepSlowly (std::uint16_t x, unsigned seeds, int order)
    {
        std::uint16_t now = x;
        for (int j = 0; j < kCells; ++j)
        {
            const int i = order == orderTogether ? j : kRippleOrder[j];
            int v = oddParity ((order == orderTogether ? x : now) & inputsOf (i));
            const int k = cornerOf (i);
            if (k >= 0 && ((seeds >> k) & 1u) != 0) v ^= 1;
            now = (std::uint16_t) ((now & ~(1u << i)) | ((unsigned) v << i));
        }
        return now;
    }

    // The same, by table.
    class Stepper
    {
    public:
        Stepper()
        {
            for (int o = 0; o < 2; ++o)
            {
                for (unsigned v = 0; v < 256; ++v)
                {
                    low[o][v]  = stepSlowly ((std::uint16_t) v, 0, o);
                    high[o][v] = stepSlowly ((std::uint16_t) (v << 8), 0, o);
                }
                for (unsigned s = 0; s < 16; ++s) seed[o][s] = stepSlowly (0, s, o);
            }
        }
        std::uint16_t step (std::uint16_t x, unsigned seeds, int order) const
        {
            const int o = order == orderTogether ? 1 : 0;
            return (std::uint16_t) (low[o][x & 255u] ^ high[o][x >> 8] ^ seed[o][seeds & 15u]);
        }
    private:
        std::array<std::uint16_t, 256> low[2] {}, high[2] {};
        std::array<std::uint16_t, 16> seed[2] {};
    };

    // The three values, 0..1. The weights are the build guide's resistors: each cell's share of its half is 1 / its
    // resistor. "Whole grid" is the two halves in equal parts.
    inline constexpr int kNumValues = 3;
    enum Value { valueTop = 0, valueBottom = 1, valueWhole = 2 };
    inline constexpr double kResistor[kCells] =     // kilo-ohms
    {
        1000, 680, 470, 820,
         330, 100, 150, 220,
         220, 100, 150, 330,
        1000, 680, 470, 820
    };
    inline double halfValue (std::uint16_t x, int firstCell)
    {
        double on = 0.0, all = 0.0;
        for (int i = firstCell; i < firstCell + 8; ++i)
        {
            const double w = 1.0 / kResistor[i];
            all += w;
            if ((x >> i) & 1) on += w;
        }
        return on / all;
    }
    inline double valueOf (std::uint16_t x, int which)
    {
        if (which == valueTop)    return halfValue (x, 0);
        if (which == valueBottom) return halfValue (x, 8);
        return 0.5 * (halfValue (x, 0) + halfValue (x, 8));
    }
}
