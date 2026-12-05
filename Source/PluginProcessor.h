#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Dsp.h"
#include "AtakData.h"

class AtakProcessor : public juce::AudioProcessor
{
public:
    AtakProcessor();

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Atak"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static constexpr int numBands = 4;                     // low, low-mid, mid, high
    static constexpr double xoGap = 1.3;                   // every crossover stays at least this far above the one below
    // the crossovers as they really work: raw values pushed up so they keep their order
    void effectiveCrossovers (double out[3]) const;
    static const char* bandId (int b);
    void resetAllToDefaults();                             // the Init button: every parameter back to its default
    // hard clip at +-1 with first-order antiderivative anti-aliasing (no delay, and untouched below the ceiling)
    static float clipAdaa (float x, float xp);                     // "lo", "lm", "md", "hi"

    float takeMeter (int i) { return data.meter[i].exchange (0.0f, std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState apvts;
    atak::AtakData data;
    std::atomic<int> editorWidth { 860 };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateCrossovers (bool force);

    struct Band
    {
        std::atomic<float> *pAmt, *pMake, *pMute, *pSolo, *pByp, *pAuto;
        double fast = 0.0, slow = 0.0;       // two envelope followers on the band signal
        float gainDb = 0.0f;                 // smoothed transient gain
        float make = 1.0f, gate = 1.0f, bypass = 0.0f;
        float colPre = 0.0f, colPost = 0.0f;
        double aFast = 0.0, aSlow = 0.0;
        double eIn = 0.0, eOut = 0.0;        // slow energy of the band before and after the shaping (for the auto gain)
        float autoLin = 1.0f;
    };

    Band band[numBands];
    std::atomic<float> *pXo[3], *pSlope, *pMix, *pOut, *pDelta, *pBypass, *pMaster, *pClip;

    atak::Xo xo[3];
    double sr = 48000.0;
    double fSm[3] = { 130.0, 1300.0, 6000.0 };
    double fApplied[3] = { 0.0, 0.0, 0.0 };
    int slopeApplied = -1;
    float mixSm = 1.0f, outSm = 1.0f, deltaSm = 0.0f, activeSm = 1.0f, clipSm = 0.0f;
    // the clipper: 2x oversampled, so it hardly aliases; its small delay is reported and everything else is delayed to match
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    bool osRunning = false;
    int latency = 0;
    float dlyMix[2][8] {}, dlyIn[2][8] {};
    int dlyPos = 0;
    int colLen = 288, colCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AtakProcessor)
};
