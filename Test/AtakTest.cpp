#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
#include <random>

using Proc = std::unique_ptr<AtakProcessor>;
constexpr double kSr = 48000.0;

static void setParam (AtakProcessor& p, const char* id, float real)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (real));
}
static void setParam (AtakProcessor& p, const juce::String& id, float real) { setParam (p, id.toRawUTF8(), real); }

static Proc make (int bs = 512)
{
    auto p = std::make_unique<AtakProcessor>();
    p->prepareToPlay (kSr, bs);
    return p;
}

// feeds gen(t) to both channels, returns channel 0 of the output
static std::vector<float> run (AtakProcessor& p, int total, const std::function<float (long)>& gen, int bs = 512, long t0 = 0)
{
    std::vector<float> out;
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    long t = t0;
    for (int done = 0; done < total; done += bs)
    {
        const int n = juce::jmin (bs, total - done);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i, ++t) { const float v = gen (t); buf.setSample (0, i, v); buf.setSample (1, i, v); }
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i) out.push_back (buf.getSample (0, i));
    }
    return out;
}

static double rms (const std::vector<float>& v, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b && i < v.size(); ++i) s += (double) v[i] * v[i];
    return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}
static double db (double x) { return 20.0 * std::log10 (juce::jmax (x, 1.0e-9)); }
static float sine (long t, float amp, double hz) { return amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) t / kSr); }

static int fails = 0;
static void check (bool ok, const juce::String& what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8()); if (! ok) ++fails; }

// level of a steady tone through the plugin, in dB relative to the input
static double toneGain (AtakProcessor& p, double hz)
{
    const auto out = run (p, 72000, [hz] (long t) { return sine (t, 0.5f, hz); });
    return db (rms (out, 48000, 72000)) - db (0.5 / std::sqrt (2.0));
}

// a decaying 2.5 kHz burst every 0.7 s, like a drum hit in the mid band (1300 Hz - 6 kHz)
static float burst (long t)
{
    const double s = (double) (t % 33600) / kSr;
    return t < 9600 ? 0.0f : 0.6f * (float) (std::exp (-s * 12.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 2500.0 * s));
}
static std::pair<double, double> burstWindows (AtakProcessor& p)
{
    const auto out = run (p, 96000, burst);
    const size_t on = 33600 + 9600 * 0 + 0;                       // second burst starts at 33600 (the first needs the detector to settle)
    return { rms (out, on + 96, on + 1200), rms (out, on + 12000, on + 16800) };   // attack window (2-25 ms), tail (250-350 ms)
}

static int snapshot (const juce::File& file, int width)
{
    auto p = make();
    setParam (*p, "t_lo", -12.0f); setParam (*p, "t_lm", 16.8f); setParam (*p, "t_md", 13.2f); setParam (*p, "t_hi", -7.2f);
    setParam (*p, "mk_hi", 2.4f);
    // PARAMS="t_lo=6,t_md=-4,mk_hi=1" overrides any parameters (release screenshots with sensible settings)
    if (const char* pr = std::getenv ("PARAMS"))
        for (auto& kv : juce::StringArray::fromTokens (juce::String (pr), ",", ""))
            if (kv.contains ("=")) setParam (*p, kv.upToFirstOccurrenceOf ("=", false, false).trim(), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
    if (std::getenv ("BADXO")) { setParam (*p, "xo1", 309.0f); setParam (*p, "xo2", 2408.0f); setParam (*p, "xo3", 500.0f); }      // out-of-order crossovers: the window must show what really works
    // a simple drum loop: kick, snare, hats, at 120 bpm
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> noise (-1.0f, 1.0f);
    auto drums = [&rng, &noise] (long t)
    {
        const double sec = (double) t / kSr, beat = std::fmod (sec, 0.5), bar = std::fmod (sec, 2.0);
        double v = 0.8 * std::exp (-beat * 14.0) * std::sin (2.0 * juce::MathConstants<double>::pi * (45.0 + 90.0 * std::exp (-beat * 30.0)) * beat);
        const double sn = std::fmod (sec + 0.5, 1.0);
        v += 0.35 * std::exp (-sn * 18.0) * noise (rng) + 0.3 * std::exp (-sn * 25.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 190.0 * sn);
        const double hh = std::fmod (sec, 0.25);
        v += 0.12 * std::exp (-hh * 60.0) * noise (rng);
        (void) bar;
        return (float) v;
    };
    // LOOP=file.wav (and START=seconds) plays a real loop instead of the synthetic drums (release screenshots)
    std::vector<float> loop;
    if (const char* lp = std::getenv ("LOOP"))
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (juce::File (lp)) })
        {
            juce::AudioBuffer<float> in (2, (int) r->lengthInSamples);
            r->read (&in, 0, (int) r->lengthInSamples, 0, true, true);
            loop.resize ((size_t) in.getNumSamples());
            for (int i = 0; i < in.getNumSamples(); ++i)
                loop[(size_t) i] = 0.5f * (in.getSample (0, i) + in.getSample (r->numChannels > 1 ? 1 : 0, i));
        }
    }
    if (! loop.empty())
    {
        const long start = std::getenv ("START") ? (long) (juce::String (std::getenv ("START")).getDoubleValue() * kSr) : 0;
        run (*p, 48000 * 2, [&] (long t) { return loop[(size_t) ((start + t) % (long) loop.size())]; });
    }
    else
        run (*p, 48000 * 2, drums);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
    ed->setVisible (true);
    if (width > 0) ed->setSize (width, juce::roundToInt ((float) width * 520.0f / 860.0f));
    static_cast<AtakEditor*> (ed.get())->refreshForTest();
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
    juce::FileOutputStream os (file);
    os.setPosition (0); os.truncate();
    const bool ok = os.openedOk() && juce::PNGImageFormat().writeImageToStream (img, os);
    std::printf ("snapshot %s: %s (%d x %d)\n", file.getFullPathName().toRawUTF8(), ok ? "written" : "FAILED", img.getWidth(), img.getHeight());
    ed.reset();
    return ok ? 0 : 1;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String (argv[1]) == "--snapshot")
        return snapshot (juce::File (argv[2]), argc > 3 ? juce::String (argv[3]).getIntValue() : 0);

    static const char* slopeName[3] = { "24", "12", "6" };

    // 1. flat: with every transient at 0 the four bands add up to the input at all frequencies (also exactly at the crossovers)
    for (int s = 0; s < 3; ++s)
    {
        double worst = 0.0;
        for (double f : { 40.0, 80.0, 130.0, 250.0, 700.0, 1300.0, 2500.0, 6000.0, 9000.0, 14000.0 })
        {
            auto p = make();
            setParam (*p, "slope", (float) s);
            worst = juce::jmax (worst, std::abs (toneGain (*p, f)));
        }
        check (worst < 0.3, juce::String ("slope ") + slopeName[s] + ": the bands add up flat (worst " + juce::String (worst, 2) + " dB)");
    }

    // 2. no comb when mixing: mix 50% equals the plain signal, and delta is silent with no shaping
    for (int s = 0; s < 3; ++s)
    {
        double worst = 0.0;
        for (double f : { 130.0, 1300.0, 6000.0 })
        {
            auto p = make();
            setParam (*p, "slope", (float) s); setParam (*p, "mix", 50.0f);
            worst = juce::jmax (worst, std::abs (toneGain (*p, f)));
        }
        check (worst < 0.3, juce::String ("slope ") + slopeName[s] + ": mix 50% has no comb at the crossovers (worst " + juce::String (worst, 2) + " dB)");

        auto q = make();
        setParam (*q, "slope", (float) s); setParam (*q, "delta", 1.0f);
        check (toneGain (*q, 1300.0) < -50.0, juce::String ("slope ") + slopeName[s] + ": delta is silent when nothing is shaped");
    }

    // 3. slope 6 is an exact split: the output is the input
    {
        auto p = make();
        setParam (*p, "slope", 2.0f);
        std::mt19937 rng (3); std::uniform_real_distribution<float> n (-0.5f, 0.5f);
        std::vector<float> in (48000);
        for (auto& v : in) v = n (rng);
        const auto out = run (*p, 48000, [&in] (long t) { return in[(size_t) t]; });
        const int lat = p->getLatencySamples();
        float err = 0.0f;
        for (size_t i = 4800; i < out.size(); ++i) err = juce::jmax (err, std::abs (out[i] - in[i - (size_t) lat]));
        check (err < 1.0e-3f, "slope 6: output equals the (delayed) input (error " + juce::String (err, 6) + ")");
    }

    // 4. transient shaping on a mid-band hit: boost raises the attack, cut lowers it, the tail stays
    {
        auto base = make();
        const auto ref = burstWindows (*base);
        auto up = make();   setParam (*up, "t_md", 12.0f);
        auto down = make(); setParam (*down, "t_md", -12.0f);
        const auto u = burstWindows (*up), d = burstWindows (*down);
        const double upA = db (u.first / ref.first), upT = db (u.second / ref.second);
        const double dnA = db (d.first / ref.first), dnT = db (d.second / ref.second);
        check (upA > 3.0 && std::abs (upT) < 1.0, "+12 dB: attack " + juce::String (upA, 1) + " dB, tail " + juce::String (upT, 1) + " dB");
        check (dnA < -3.0 && std::abs (dnT) < 1.0, "-12 dB: attack " + juce::String (dnA, 1) + " dB, tail " + juce::String (dnT, 1) + " dB");

        auto byp = make(); setParam (*byp, "t_md", 24.0f); setParam (*byp, "by_md", 1.0f);
        const auto b = burstWindows (*byp);
        check (std::abs (db (b.first / ref.first)) < 0.5, "band bypass skips the shaping");

        auto other = make(); setParam (*other, "t_lo", 12.0f); setParam (*other, "t_hi", 12.0f);
        const auto o = burstWindows (*other);
        check (std::abs (db (o.first / ref.first)) < 0.5, "shaping in other bands leaves the mid hit alone (" + juce::String (db (o.first / ref.first), 2) + " dB)");
    }

    // 4b. the master transient adds to every band
    {
        auto base = make();
        const auto ref = burstWindows (*base);
        auto a = make(); setParam (*a, "t_md", 12.0f);
        auto b = make(); setParam (*b, "t_md", 6.0f); setParam (*b, "t_master", 6.0f);
        auto c = make(); setParam (*c, "t_md", 6.0f); setParam (*c, "t_master", -6.0f);
        const double da = db (burstWindows (*a).first / ref.first), dbb = db (burstWindows (*b).first / ref.first), dc = db (burstWindows (*c).first / ref.first);
        check (std::abs (da - dbb) < 0.6, "master +6 on top of band +6 acts like band +12 (" + juce::String (dbb, 1) + " vs " + juce::String (da, 1) + " dB)");
        check (std::abs (dc) < 0.6, "master -6 cancels band +6 (" + juce::String (dc, 1) + " dB)");
    }

    // 4b. crossovers keep their order: the labels and chips show the values that really work
    {
        auto p = make(); setParam (*p, "xo1", 500.0f); setParam (*p, "xo2", 300.0f); setParam (*p, "xo3", 500.0f);
        double f[3]; p->effectiveCrossovers (f);
        const bool ordered = f[0] == 500.0 && std::abs (f[1] - 650.0) < 0.5 && std::abs (f[2] - 845.0) < 0.5;
        check (ordered, "crossovers out of order are pushed up: " + juce::String (f[0], 0) + " / " + juce::String (f[1], 0) + " / " + juce::String (f[2], 0) + " Hz");
    }

    // 5. mute and solo
    {
        auto m = make(); setParam (*m, "mu_lo", 1.0f);
        check (toneGain (*m, 60.0) < -16.0, "mute low removes the 60 Hz tone");
        auto m2 = make(); setParam (*m2, "mu_lo", 1.0f);
        check (std::abs (toneGain (*m2, 1000.0)) < 0.3, "mute low leaves 1 kHz alone");
        auto s1 = make(); setParam (*s1, "so_md", 1.0f);
        check (std::abs (toneGain (*s1, 2800.0)) < 1.5, "solo mid keeps the middle of the band");
        auto s2 = make(); setParam (*s2, "so_md", 1.0f);
        check (toneGain (*s2, 60.0) < -30.0, "solo mid removes 60 Hz");
        auto s3 = make(); setParam (*s3, "so_md", 1.0f);
        check (toneGain (*s3, 14000.0) < -24.0, "solo mid removes 14 kHz");
    }

    // 6. makeup and output gain
    {
        auto p = make(); setParam (*p, "mk_md", 6.0f);
        check (std::abs (toneGain (*p, 2800.0) - 6.0) < 1.0, "makeup +6 dB on the mid band");
        auto q = make(); setParam (*q, "out", -6.0f);
        check (std::abs (toneGain (*q, 1000.0) + 6.0) < 0.3, "output -6 dB");
    }

    // 6b. auto gain keeps the loudness of a shaped band
    {
        auto loud = [] (AtakProcessor& p)
        {
            const auto out = run (p, 192000, burst);
            return db (rms (out, 96000, 192000));
        };
        auto ref = make();
        const double r0 = loud (*ref);
        auto boosted = make(); setParam (*boosted, "t_md", 12.0f);
        auto leveled = make();  setParam (*leveled, "t_md", 12.0f); setParam (*leveled, "ag_md", 1.0f);
        const double plain = loud (*boosted) - r0, auto_ = loud (*leveled) - r0;
        check (std::abs (auto_) < std::abs (plain) && std::abs (auto_) < 1.0, "auto gain: shaping changes the loudness by " + juce::String (plain, 1) + " dB, with auto by " + juce::String (auto_, 1) + " dB");
        auto quiet = make(); setParam (*quiet, "ag_md", 1.0f);
        check (std::abs (loud (*quiet) - r0) < 0.2, "auto gain does nothing when nothing is shaped");
    }

    // 7. global bypass is the plain input
    {
        auto p = make();
        setParam (*p, "t_md", 24.0f); setParam (*p, "mk_lo", 12.0f); setParam (*p, "bypass", 1.0f);
        std::mt19937 rng (5); std::uniform_real_distribution<float> n (-0.5f, 0.5f);
        std::vector<float> in (96000);
        for (auto& v : in) v = n (rng);
        const auto out = run (*p, 96000, [&in] (long t) { return in[(size_t) t]; });
        const int lat = p->getLatencySamples();
        float err = 0.0f;
        for (size_t i = 48000; i < out.size(); ++i) err = juce::jmax (err, std::abs (out[i] - in[i - (size_t) lat]));
        check (err < 1.0e-4f, "bypass passes the (delayed) input untouched");
    }

    // 7b. the clipper: off by default, holds the output at 0 dBFS, leaves quiet signals alone, reports its small delay, aliases less than a plain clip
    {
        auto off = make();
        const auto o0 = run (*off, 48000, [] (long t) { return sine (t, 2.0f, 1000.0); });
        float pkOff = 0.0f; for (size_t i = 4800; i < o0.size(); ++i) pkOff = juce::jmax (pkOff, std::abs (o0[i]));
        check (pkOff > 1.9f, "clip is off by default (peak " + juce::String (pkOff, 2) + ")");

        auto on = make(); setParam (*on, "clip", 1.0f);
        const auto o1 = run (*on, 48000, [] (long t) { return sine (t, 2.0f, 1000.0); });
        float pkOn = 0.0f; for (size_t i = 4800; i < o1.size(); ++i) pkOn = juce::jmax (pkOn, std::abs (o1[i]));
        check (pkOn <= 1.0f && pkOn > 0.93f, "clip holds the output at 0 dBFS (peak " + juce::String (pkOn, 4) + ")");
        check (on->getLatencySamples() >= 1 && on->getLatencySamples() <= 5, "clip delay is small and reported (" + juce::String (on->getLatencySamples()) + " samples)");

        double worstQuiet = 0.0;
        for (double f : { 100.0, 1000.0, 5000.0, 9000.0, 14000.0 })
        {
            auto quiet = make(); setParam (*quiet, "clip", 1.0f);
            worstQuiet = juce::jmax (worstQuiet, std::abs (toneGain (*quiet, f)));
        }
        check (worstQuiet < 0.2, "clip leaves a quiet signal alone (worst " + juce::String (worstQuiet, 2) + " dB)");

        // aliasing: a 3.7 kHz sine at 2.0 clipped hard; its 9th harmonic (33.3 kHz) folds to 14.7 kHz and the 7th (25.9 kHz) to 22.1 kHz
        auto level = [] (const std::vector<float>& v, double hz)
        {
            double re = 0.0, im = 0.0; const size_t a = 4800, n = v.size() - a;
            for (size_t i = 0; i < n; ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * (double) i / (double) n);
                re += w * v[a + i] * std::cos (2.0 * juce::MathConstants<double>::pi * hz * (double) i / kSr);
                im += w * v[a + i] * std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) i / kSr);
            }
            return db (2.0 * std::sqrt (re * re + im * im) / (double) n);
        };
        auto q = make(); setParam (*q, "clip", 1.0f);
        const auto ours = run (*q, 48000, [] (long t) { return sine (t, 2.0f, 3700.0); });
        std::vector<float> naive (ours.size());
        for (size_t i = 0; i < naive.size(); ++i) naive[i] = juce::jlimit (-0.944f, 0.944f, sine ((long) i, 2.0f, 3700.0));
        const double aN = juce::jmax (level (naive, 14700.0), level (naive, 22100.0)), aO = juce::jmax (level (ours, 14700.0), level (ours, 22100.0));
        check (aO < aN - 6.0, "clip aliasing: plain clip " + juce::String (aN, 1) + " dB, ours " + juce::String (aO, 1) + " dB");

        auto sw = make();
        juce::AudioBuffer<float> buf (2, 128); juce::MidiBuffer midi; float worst = 0.0f, prev = 0.0f; long tt = 0;
        for (int b = 0; b < 400; ++b)
        {
            setParam (*sw, "clip", (float) ((b / 7) % 2));
            for (int i = 0; i < 128; ++i, ++tt) { const float v = sine (tt, 0.9f, 220.0) + sine (tt, 0.4f, 1700.0); buf.setSample (0, i, v); buf.setSample (1, i, v); }
            sw->processBlock (buf, midi);
            for (int i = 0; i < 128; ++i) { if (b > 20) worst = juce::jmax (worst, std::abs (buf.getSample (0, i) - prev)); prev = buf.getSample (0, i); }
        }
        check (worst < 0.4f, "switching the clip on and off does not click (largest step " + juce::String (worst, 3) + ")");
    }

    // 8. robustness: extreme settings, a crossover swept while playing, block sizes, mono
    {
        auto p = make();
        for (const char* id : { "t_lo", "t_lm", "t_md", "t_hi" }) setParam (*p, id, 24.0f);
        setParam (*p, "xo1", 1000.0f); setParam (*p, "xo2", 100.0f); setParam (*p, "xo3", 500.0f);   // out of order on purpose
        std::mt19937 rng (9); std::uniform_real_distribution<float> n (-0.8f, 0.8f);
        const auto out = run (*p, 96000, [&] (long) { return n (rng); });
        bool finite = true; float pk = 0.0f;
        for (float v : out) { finite = finite && std::isfinite (v); pk = juce::jmax (pk, std::abs (v)); }
        check (finite && pk < 60.0f, "extreme settings stay finite (peak " + juce::String (pk, 1) + ")");

        auto q = make();
        juce::AudioBuffer<float> buf (2, 128); juce::MidiBuffer midi;
        float worstStep = 0.0f, prev = 0.0f; long t = 0;
        for (int b = 0; b < 600; ++b)
        {
            setParam (*q, "xo1", 60.0f + 500.0f * (float) (b % 100) / 100.0f);
            setParam (*q, "xo3", 1500.0f + 8000.0f * (float) (b % 80) / 80.0f);
            for (int i = 0; i < 128; ++i, ++t) { const float v = sine (t, 0.4f, 220.0) + sine (t, 0.2f, 1700.0); buf.setSample (0, i, v); buf.setSample (1, i, v); }
            q->processBlock (buf, midi);
            for (int i = 0; i < 128; ++i) { if (b > 30) worstStep = juce::jmax (worstStep, std::abs (buf.getSample (0, i) - prev)); prev = buf.getSample (0, i); }
        }
        check (worstStep < 0.5f, "sweeping the crossovers does not click (largest step " + juce::String (worstStep, 3) + ")");

        auto a = make (512), c = make (256);
        setParam (*a, "t_md", 8.0f); setParam (*c, "t_md", 8.0f);
        const auto o1 = run (*a, 48000, burst, 512), o2 = run (*c, 48000, burst, 1024);
        float d = 0.0f; for (size_t i = 0; i < o1.size(); ++i) d = juce::jmax (d, std::abs (o1[i] - o2[i]));
        check (d < 1.0e-3f, "block sizes do not change the sound");

        auto mono = std::make_unique<AtakProcessor>();
        mono->setPlayConfigDetails (1, 1, kSr, 512);
        mono->prepareToPlay (kSr, 512);
        juce::AudioBuffer<float> mb (1, 512);
        for (int i = 0; i < 512; ++i) mb.setSample (0, i, sine (i, 0.3f, 300.0));
        mono->processBlock (mb, midi);
        check (std::isfinite (mb.getSample (0, 300)), "mono layout works");
    }

    // 8b. Init puts every parameter back to its default
    {
        auto p = make();
        for (const char* id : { "t_lo", "t_lm", "t_md", "t_hi", "t_master", "mk_md", "out" }) setParam (*p, id, 7.0f);
        setParam (*p, "xo1", 400.0f); setParam (*p, "xo2", 2000.0f); setParam (*p, "xo3", 9000.0f); setParam (*p, "slope", 2.0f);
        setParam (*p, "mix", 30.0f); setParam (*p, "clip", 1.0f); setParam (*p, "delta", 1.0f); setParam (*p, "bypass", 1.0f);
        setParam (*p, "mu_lo", 1.0f); setParam (*p, "so_hi", 1.0f); setParam (*p, "by_lm", 1.0f); setParam (*p, "ag_md", 1.0f);
        p->resetAllToDefaults();
        auto v = [&p] (const char* id) { return (double) p->apvts.getRawParameterValue (id)->load(); };
        const bool ok = std::abs (v ("t_lo")) < 0.05 && std::abs (v ("t_lm")) < 0.05 && std::abs (v ("t_md")) < 0.05 && std::abs (v ("t_hi")) < 0.05 && std::abs (v ("t_master")) < 0.05 && std::abs (v ("mk_md")) < 0.05
                     && std::abs (v ("out")) < 0.05 && std::abs (v ("xo1") - 130.0) < 0.6 && std::abs (v ("xo2") - 1300.0) < 6.0 && std::abs (v ("xo3") - 6000.0) < 30.0
                     && std::abs (v ("slope")) < 0.05 && std::abs (v ("mix") - 100.0) < 0.5 && std::abs (v ("clip")) < 0.05 && std::abs (v ("delta")) < 0.05 && std::abs (v ("bypass")) < 0.05
                     && std::abs (v ("mu_lo")) < 0.05 && std::abs (v ("so_hi")) < 0.05 && std::abs (v ("by_lm")) < 0.05 && std::abs (v ("ag_md")) < 0.05;
        check (ok, "Init resets every parameter to its default");
    }

    // 9. the editor builds and draws
    {
        auto p = make();
        run (*p, 48000, burst);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        ed->setVisible (true);
        bool ok = true;
        for (int s = 0; s < 3; ++s)
        {
            setParam (*p, "slope", (float) s);
            static_cast<AtakEditor*> (ed.get())->refreshForTest();
            ok = ok && ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f).isValid();
        }
        check (ok, "editor renders for every slope");
    }

    std::printf (fails == 0 ? "ALL OK\n" : "FAILURES: %d\n", fails);
    return fails == 0 ? 0 : 1;
}
