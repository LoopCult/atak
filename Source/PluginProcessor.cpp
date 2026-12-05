#include "PluginProcessor.h"
#include "PluginEditor.h"

const char* AtakProcessor::bandId (int b)
{
    static const char* ids[numBands] = { "lo", "lm", "md", "hi" };
    return ids[b];
}

juce::AudioProcessorValueTreeState::ParameterLayout AtakProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto hz = [] (float lo, float hi) { return NormalisableRange<float> (lo, hi, 1.0f, 0.4f); };
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "xo1", 1 }, "Crossover 1", hz (30.0f, 1000.0f), 130.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "xo2", 1 }, "Crossover 2", hz (100.0f, 8000.0f), 1300.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "xo3", 1 }, "Crossover 3", hz (500.0f, 18000.0f), 6000.0f, AudioParameterFloatAttributes().withLabel ("Hz")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "slope", 1 }, "Slope", StringArray { "24", "12", "6" }, 0));

    static const char* names[numBands] = { "Low", "Low-mid", "Mid", "High" };
    for (int b = 0; b < numBands; ++b)
    {
        const String id = bandId (b), n = names[b];
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "t_" + id, 1 }, n + " transient", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mk_" + id, 1 }, n + " makeup", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "mu_" + id, 1 }, n + " mute", false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "so_" + id, 1 }, n + " solo", false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "by_" + id, 1 }, n + " bypass", false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "ag_" + id, 1 }, n + " auto gain", false));
    }
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "t_master", 1 }, "Master transient", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "delta", 1 }, "Delta", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "clip", 1 }, "Clip", false));
    return l;
}

AtakProcessor::AtakProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int b = 0; b < numBands; ++b)
    {
        const juce::String id = bandId (b);
        band[b].pAmt  = apvts.getRawParameterValue ("t_" + id);
        band[b].pMake = apvts.getRawParameterValue ("mk_" + id);
        band[b].pMute = apvts.getRawParameterValue ("mu_" + id);
        band[b].pSolo = apvts.getRawParameterValue ("so_" + id);
        band[b].pByp  = apvts.getRawParameterValue ("by_" + id);
        band[b].pAuto = apvts.getRawParameterValue ("ag_" + id);
    }
    pXo[0] = apvts.getRawParameterValue ("xo1");
    pXo[1] = apvts.getRawParameterValue ("xo2");
    pXo[2] = apvts.getRawParameterValue ("xo3");
    pSlope = apvts.getRawParameterValue ("slope");
    pMix = apvts.getRawParameterValue ("mix");
    pOut = apvts.getRawParameterValue ("out");
    pDelta = apvts.getRawParameterValue ("delta");
    pBypass = apvts.getRawParameterValue ("bypass");
    pMaster = apvts.getRawParameterValue ("t_master");
    pClip = apvts.getRawParameterValue ("clip");
}

void AtakProcessor::resetAllToDefaults()
{
    for (auto* prm : getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (prm))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
}

bool AtakProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void AtakProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    static const double k[numBands] = { 3.0, 2.0, 1.0, 0.7 };       // slower detectors in the low bands
    for (int b = 0; b < numBands; ++b)
    {
        band[b].aFast = 1.0 - std::exp (-1.0 / (0.0015 * k[b] * sr));
        band[b].aSlow = 1.0 - std::exp (-1.0 / (0.020 * k[b] * sr));
        band[b].fast = band[b].slow = 0.0;
        band[b].gainDb = 0.0f;
        band[b].make = std::pow (10.0f, band[b].pMake->load() / 20.0f);
        band[b].gate = 1.0f;
        band[b].bypass = band[b].pByp->load() > 0.5f ? 1.0f : 0.0f;
        band[b].colPre = band[b].colPost = 0.0f;
        band[b].eIn = band[b].eOut = 0.0;
        band[b].autoLin = 1.0f;
    }
    for (int i = 0; i < 3; ++i) { fSm[i] = pXo[i]->load(); fApplied[i] = 0.0; xo[i].reset(); }
    slopeApplied = -1;
    updateCrossovers (true);
    mixSm = pMix->load() / 100.0f;
    outSm = std::pow (10.0f, pOut->load() / 20.0f);
    deltaSm = pDelta->load() > 0.5f ? 1.0f : 0.0f;
    activeSm = pBypass->load() > 0.5f ? 0.0f : 1.0f;
    clipSm = pClip->load() > 0.5f ? 1.0f : 0.0f;
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    os->initProcessing (64);
    osRunning = false;
    latency = juce::jlimit (0, 7, juce::roundToInt (os->getLatencyInSamples()));
    setLatencySamples (latency);
    std::fill (&dlyMix[0][0], &dlyMix[0][0] + 16, 0.0f);
    std::fill (&dlyIn[0][0], &dlyIn[0][0] + 16, 0.0f);
    dlyPos = 0;
    colLen = juce::jmax (16, juce::roundToInt (sr * 0.006));
    colCount = 0;
}

void AtakProcessor::effectiveCrossovers (double out[3]) const
{
    for (int i = 0; i < 3; ++i) out[i] = pXo[i]->load();
    for (int i = 1; i < 3; ++i) out[i] = juce::jmax (out[i], out[i - 1] * xoGap);
}

void AtakProcessor::updateCrossovers (bool force)
{
    const int slope = juce::jlimit (0, 2, juce::roundToInt (pSlope->load()));
    // the crossovers keep their order, and stay below Nyquist
    double target[3];
    effectiveCrossovers (target);
    for (auto& t : target) t = juce::jmin (t, 0.42 * sr);

    for (int i = 0; i < 3; ++i)
    {
        fSm[i] = force ? target[i] : fSm[i] + 0.12 * (target[i] - fSm[i]);        // glide, so a dragged crossover does not zipper
        if (force || slope != slopeApplied || std::abs (fSm[i] / fApplied[i] - 1.0) > 0.002)
        {
            xo[i].setup (fSm[i], slope, sr);
            fApplied[i] = fSm[i];
        }
    }
    slopeApplied = slope;
}

void AtakProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buf.getNumSamples();
    const int chans = juce::jmin (2, buf.getNumChannels());
    if (n == 0 || chans == 0) return;

    float* chL = buf.getWritePointer (0);
    float* chR = chans > 1 ? buf.getWritePointer (1) : nullptr;

    float inPk[2] = { 0.0f, 0.0f };
    for (int i = 0; i < n; ++i)
    {
        inPk[0] = juce::jmax (inPk[0], std::abs (chL[i]));
        if (chR != nullptr) inPk[1] = juce::jmax (inPk[1], std::abs (chR[i]));
    }
    inPk[1] = chR != nullptr ? inPk[1] : inPk[0];

    bool anySolo = false;
    for (auto& b : band) anySolo = anySolo || b.pSolo->load() > 0.5f;
    float amt[numBands], makeT[numBands], gateT[numBands], bypT[numBands];
    for (int b = 0; b < numBands; ++b)
    {
        amt[b] = juce::jlimit (-24.0f, 24.0f, band[b].pAmt->load() + pMaster->load());     // the master transient adds to every band
        makeT[b] = std::pow (10.0f, band[b].pMake->load() / 20.0f);
        const bool muted = band[b].pMute->load() > 0.5f || (anySolo && band[b].pSolo->load() < 0.5f);
        gateT[b] = muted ? 0.0f : 1.0f;
        bypT[b] = band[b].pByp->load() > 0.5f ? 1.0f : 0.0f;
    }
    const float mixT = pMix->load() / 100.0f, outT = std::pow (10.0f, pOut->load() / 20.0f);
    const float clipT = pClip->load() > 0.5f ? 1.0f : 0.0f;
    const float deltaT = pDelta->load() > 0.5f ? 1.0f : 0.0f, activeT = pBypass->load() > 0.5f ? 0.0f : 1.0f;

    bool autoOn[numBands];
    for (int b = 0; b < numBands; ++b) autoOn[b] = band[b].pAuto->load() > 0.5f;
    const double aE = 1.0 - std::exp (-1.0 / (0.4 * sr));                     // energy tracker for the auto gain, 0.4 s
    const float sm = (float) (1.0 - std::exp (-1.0 / (0.010 * sr)));       // 10 ms glide for the switches and gains
    const float gAtt = (float) (1.0 - std::exp (-1.0 / (0.0004 * sr))), gRel = (float) (1.0 - std::exp (-1.0 / (0.020 * sr)));

    for (int start = 0; start < n; start += 64)
    {
        updateCrossovers (false);
        const int len = juce::jmin (64, n - start);
        float mixedBuf[2][64], inBuf[2][64], activeBuf[64];

        // auto gain: bring the shaped band back to the loudness it had before, within +-12 dB
        float autoTarget[numBands];
        for (int b = 0; b < numBands; ++b)
        {
            autoTarget[b] = 1.0f;
            if (autoOn[b] && band[b].eIn > 1.0e-9 && band[b].eOut > 1.0e-10)
                autoTarget[b] = std::pow (10.0f, juce::jlimit (-24.0f, 24.0f, (float) (10.0 * std::log10 (band[b].eIn / band[b].eOut))) / 20.0f);
        }

        for (int i = start; i < start + len; ++i)
        {
            const float inL = chL[i], inR = chR != nullptr ? chR[i] : inL;
            const float in[2] = { inL, inR };

            float bandIn[numBands][2], dry[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                float lo3, hi3, lo2, hi2, lo1, hi1;
                xo[2].split (ch, in[ch], lo3, hi3);
                xo[1].split (ch, lo3, lo2, hi2);
                xo[0].split (ch, lo2, lo1, hi1);
                bandIn[0][ch] = lo1;                                              // low
                bandIn[1][ch] = hi1;                                              // low-mid
                bandIn[2][ch] = xo[0].comp (0, ch, hi2);                          // mid, aligned with crossover 1
                bandIn[3][ch] = xo[1].comp (0, ch, xo[0].comp (1, ch, hi3));      // high, aligned with crossovers 1 and 2
                dry[ch] = xo[2].comp (0, ch, xo[1].comp (2, ch, xo[0].comp (2, ch, in[ch])));   // the same alignment for the dry path
            }

            float wet[2] = { 0.0f, 0.0f };
            for (int b = 0; b < numBands; ++b)
            {
                auto& bd = band[b];
                const float x0 = bandIn[b][0], x1 = bandIn[b][1];
                const double level = 0.5 * ((double) std::abs (x0) + (double) std::abs (x1));
                bd.fast += bd.aFast * (level - bd.fast);
                bd.slow += bd.aSlow * (level - bd.slow);

                // attack detector: how far the fast follower runs ahead of the slow one, in dB
                float target = 0.0f;
                if (bd.slow > 1.0e-4)
                {
                    const float ratioDb = 20.0f * std::log10 ((float) ((bd.fast + 1.0e-9) / (bd.slow + 1.0e-9)));
                    float a = juce::jlimit (0.0f, 1.0f, (ratioDb - 1.0f) / 8.0f);
                    a = a * a * (3.0f - 2.0f * a);
                    target = amt[b] * a;
                }
                bd.gainDb += (std::abs (target) > std::abs (bd.gainDb) ? gAtt : gRel) * (target - bd.gainDb);

                bd.make += sm * (makeT[b] - bd.make);
                bd.gate += sm * (gateT[b] - bd.gate);
                bd.bypass += sm * (bypT[b] - bd.bypass);
                const float g = std::pow (10.0f, bd.gainDb / 20.0f);
                const float shape = g + (1.0f - g) * bd.bypass;                  // a bypassed band skips the shaping and the makeup
                const float mk = bd.make + (1.0f - bd.make) * bd.bypass;
                bd.autoLin += sm * (autoTarget[b] - bd.autoLin);
                const float au = bd.autoLin + (1.0f - bd.autoLin) * bd.bypass;
                bd.eIn += aE * (0.5 * ((double) x0 * x0 + (double) x1 * x1) - bd.eIn);
                bd.eOut += aE * (0.5 * ((double) x0 * x0 + (double) x1 * x1) * (double) shape * (double) shape - bd.eOut);
                const float gain = shape * mk * au;

                wet[0] += x0 * gain * bd.gate;
                wet[1] += x1 * gain * bd.gate;

                bd.colPre = juce::jmax (bd.colPre, std::abs (x0), std::abs (x1));
                bd.colPost = juce::jmax (bd.colPost, std::abs (x0) * gain, std::abs (x1) * gain);
            }

            mixSm += sm * (mixT - mixSm);
            outSm += sm * (outT - outSm);
            deltaSm += sm * (deltaT - deltaSm);
            activeSm += sm * (activeT - activeSm);
            activeBuf[i - start] = activeSm;

            for (int ch = 0; ch < 2; ++ch)
            {
                const float blend = dry[ch] * (1.0f - mixSm) + wet[ch] * mixSm;
                const float diff = wet[ch] - dry[ch];
                mixedBuf[ch][i - start] = (blend + (diff - blend) * deltaSm) * outSm;
                inBuf[ch][i - start] = in[ch];
            }

            if (++colCount >= colLen)
            {
                colCount = 0;
                const uint32_t w = data.write.load (std::memory_order_relaxed);
                for (int b = 0; b < numBands; ++b)
                {
                    data.hist[b][0][w % atak::numHist].store (band[b].colPre, std::memory_order_relaxed);
                    data.hist[b][1][w % atak::numHist].store (band[b].colPost, std::memory_order_relaxed);
                    band[b].colPre = band[b].colPost = 0.0f;
                }
                data.write.store (w + 1, std::memory_order_release);
            }
        }

        // the last stage: the clipper (2x oversampled), then the bypass blend. The unclipped path and the input are delayed by the
        // same few samples, so switching the clipper or the bypass never combs.
        {
            float clip[2][64];
            for (int ch = 0; ch < 2; ++ch)
                for (int k = 0; k < len; ++k) clip[ch][k] = mixedBuf[ch][k];
            const bool clipActive = clipT > 0.5f || clipSm > 0.001f;
            if (clipActive)
            {
                if (! osRunning) { os->reset(); osRunning = true; }
                float* ptrs[2] = { clip[0], clip[1] };
                juce::dsp::AudioBlock<float> blk (ptrs, 2, (size_t) len);
                auto up = os->processSamplesUp (blk);
                constexpr float ceiling = 0.944f;          // -0.5 dBFS: the reconstructed peak lands just under 0 dBFS, a final clamp keeps it there
                for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
                {
                    float* x = up.getChannelPointer (ch);
                    for (size_t j = 0; j < up.getNumSamples(); ++j) x[j] = juce::jlimit (-ceiling, ceiling, x[j]);
                }
                os->processSamplesDown (blk);
            }
            else
                osRunning = false;

            for (int k = 0; k < len; ++k)
            {
                clipSm += sm * (clipT - clipSm);
                for (int ch = 0; ch < 2; ++ch)
                {
                    dlyMix[ch][dlyPos] = mixedBuf[ch][k];
                    dlyIn[ch][dlyPos] = inBuf[ch][k];
                    const int rp = (dlyPos - latency) & 7;
                    const float mD = dlyMix[ch][rp], iD = dlyIn[ch][rp];
                    const float c = clipActive ? juce::jlimit (-1.0f, 1.0f, clip[ch][k]) : mD;
                    const float processed = mD + (c - mD) * clipSm;
                    const float y = iD + (processed - iD) * activeBuf[k];
                    if (ch == 0) chL[start + k] = y;
                    else if (chR != nullptr) chR[start + k] = y;
                }
                dlyPos = (dlyPos + 1) & 7;
            }
        }
    }

    float outPk[2] = { 0.0f, 0.0f };
    for (int i = 0; i < n; ++i)
    {
        outPk[0] = juce::jmax (outPk[0], std::abs (chL[i]));
        if (chR != nullptr) outPk[1] = juce::jmax (outPk[1], std::abs (chR[i]));
    }
    outPk[1] = chR != nullptr ? outPk[1] : outPk[0];
    auto raise = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    for (int c = 0; c < 2; ++c) { raise (data.meter[c], inPk[c]); raise (data.meter[2 + c], outPk[c]); }
}

juce::AudioProcessorEditor* AtakProcessor::createEditor() { return new AtakEditor (*this); }

void AtakProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiWidth", editorWidth.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void AtakProcessor::setStateInformation (const void* d, int size)
{
    if (auto xml = getXmlFromBinary (d, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (state.isValid())
        {
            apvts.replaceState (state);
            if (state.hasProperty ("uiWidth"))
                editorWidth = (int) state.getProperty ("uiWidth");
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AtakProcessor(); }
