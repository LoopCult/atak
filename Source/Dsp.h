#pragma once
#include <cmath>
#include <algorithm>

// Small filter toolbox for the four-band split. All filters run in double precision, because the low
// crossover at 30-125 Hz needs it.
namespace atak
{
constexpr double kPi = 3.14159265358979323846;

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0; }

    inline float process (float x)
    {
        const double y = b0 * (double) x + z1;
        z1 = b1 * (double) x - a1 * y + z2;
        z2 = b2 * (double) x - a2 * y;
        return (float) y;
    }

    // H(s) = (n2 s^2 + n1 s + n0) / (d2 s^2 + d1 s + d0) with s normalised to the corner frequency, bilinear transform
    void setAnalog (double n2, double n1, double n0, double d2, double d1, double d0, double fc, double sr)
    {
        fc = std::min (fc, 0.45 * sr);
        const double c = 1.0 / std::tan (kPi * fc / sr), c2 = c * c;
        const double N0 = n2 * c2 + n1 * c + n0, N1 = 2.0 * (n0 - n2 * c2), N2 = n2 * c2 - n1 * c + n0;
        const double D0 = d2 * c2 + d1 * c + d0, D1 = 2.0 * (d0 - d2 * c2), D2 = d2 * c2 - d1 * c + d0;
        b0 = N0 / D0; b1 = N1 / D0; b2 = N2 / D0; a1 = D1 / D0; a2 = D2 / D0;
    }

    // first order, written out directly (the generic form would put a pole on z = -1)
    void setFirstOrder (bool highpass, double fc, double sr)
    {
        fc = std::min (fc, 0.45 * sr);
        const double K = std::tan (kPi * fc / sr), n = 1.0 / (1.0 + K);
        b0 = highpass ? n : K * n;
        b1 = highpass ? -n : K * n;
        b2 = 0.0;
        a1 = (K - 1.0) * n;
        a2 = 0.0;
    }
};

// One crossover. Slope 0 = 24 dB/oct (Linkwitz-Riley 4), 1 = 12 dB/oct (LR2, high side inverted), 2 = 6 dB/oct.
// lo + hi always add up to the input run through the allpass-like function comp(), which is how the other
// bands and the dry path are phase-aligned with it.
struct Xo
{
    int stages = 2;
    double hpSign = 1.0;
    bool useComp = true;
    Biquad lp[2][2], hp[2][2];       // [channel][stage]
    Biquad tf[3][2];                 // [use][channel]: three independent places where comp() is needed

    void setup (double fc, int slope, double sr)
    {
        const double r2 = std::sqrt (2.0);
        for (int ch = 0; ch < 2; ++ch)
        {
            if (slope == 0)
            {
                stages = 2; hpSign = 1.0; useComp = true;
                for (int st = 0; st < 2; ++st)
                {
                    lp[ch][st].setAnalog (0, 0, 1, 1, r2, 1, fc, sr);
                    hp[ch][st].setAnalog (1, 0, 0, 1, r2, 1, fc, sr);
                }
                for (auto& t : tf) t[ch].setAnalog (1, -r2, 1, 1, r2, 1, fc, sr);
            }
            else if (slope == 1)
            {
                stages = 1; hpSign = -1.0; useComp = true;
                lp[ch][0].setAnalog (0, 0, 1, 1, 2, 1, fc, sr);
                hp[ch][0].setAnalog (1, 0, 0, 1, 2, 1, fc, sr);
                for (auto& t : tf) t[ch].setAnalog (-1, 0, 1, 1, 2, 1, fc, sr);
            }
            else
            {
                stages = 1; hpSign = 1.0; useComp = false;
                lp[ch][0].setFirstOrder (false, fc, sr);
                hp[ch][0].setFirstOrder (true, fc, sr);
            }
        }
    }

    void reset()
    {
        for (auto& c : lp) for (auto& b : c) b.reset();
        for (auto& c : hp) for (auto& b : c) b.reset();
        for (auto& u : tf) for (auto& b : u) b.reset();
    }

    inline void split (int ch, float x, float& lo, float& hi)
    {
        float l = x, h = x;
        for (int st = 0; st < stages; ++st) { l = lp[ch][st].process (l); h = hp[ch][st].process (h); }
        lo = l;
        hi = (float) hpSign * h;
    }

    inline float comp (int use, int ch, float x) { return useComp ? tf[use][ch].process (x) : x; }
};
}
