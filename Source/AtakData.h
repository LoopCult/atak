#pragma once
#include <atomic>
#include <cstdint>

// Shared between the audio thread (writes) and the editor (reads): a short history of what each band
// looked like before and after the shaping, one peak per column.
namespace atak
{
constexpr int numHist = 320;          // columns (about 1.9 s)

struct AtakData
{
    std::atomic<float> hist[4][2][numHist];     // [band][0 = before, 1 = after][column]
    std::atomic<uint32_t> write { 0 };
    std::atomic<float> meter[4];                // peak since last read: in L, in R, out L, out R

    AtakData()
    {
        for (auto& b : hist) for (auto& s : b) for (auto& v : s) v.store (0.0f);
        for (auto& m : meter) m.store (0.0f);
    }
};
}
