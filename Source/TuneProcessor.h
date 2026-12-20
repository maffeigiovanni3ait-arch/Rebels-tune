#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <vector>

namespace tune
{
    enum Param { pSpeed, pAmount, pVibrato, pTolerance, pRef, pMix, pOutGain, kNumFloatParams };

    struct FloatDef { const char* id; const char* name; float minV, maxV, def, skew; const char* label; };
    extern const FloatDef kFloatDefs[kNumFloatParams];
    extern const char* const kKeyNames[12];
    extern const char* const kScaleNames[7];
    extern const int kScaleMasks[7];

    struct Preset { const char* name; std::vector<std::pair<juce::String, float>> values; };
    const std::vector<Preset>& factoryPresets();
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    inline bool noteAllowed (int note, int key, int scale)
    {
        const int rel = ((note - key) % 12 + 12) % 12;
        return (kScaleMasks[scale] >> rel) & 1;
    }
}

//==============================================================================
// Intonazione in tempo reale: rilevamento YIN + spostamento di altezza PSOLA
// (i formanti restano al loro posto). Latenza fissa, riportata all'host.
class TuneProcessor : public juce::AudioProcessor
{
public:
    TuneProcessor();
    ~TuneProcessor() override = default;

    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "REBELS Tune"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override { applyPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    void applyPreset (int index);

    juce::AudioProcessorValueTreeState apvts;
    juce::String currentPresetName { "Default" };

    // per l'interfaccia (note MIDI con decimali; < 0 = nessuna voce)
    std::atomic<float> uiDetected { -1.0f }, uiCorrected { -1.0f }, uiTarget { -1.0f };

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() { z1 = z2 = 0; }
        float process (float x) noexcept { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void makeLowPass (double sr, float f, float q) noexcept;
    };

    struct Entry { float f0 = 0, outF0 = 0, midi = 0, shift = 0, target = -1; bool voiced = false; };

    static constexpr int kRing = 1 << 16;
    static constexpr int kMask = kRing - 1;
    static constexpr int kDecRing = 1 << 12;
    static constexpr int kHistRing = 1 << 13;

    void resetEngine();
    void analyse();                       // YIN + stato di correzione, una volta per "hop"
    void synthesise();                    // piazza i grani PSOLA fino al fronte consentito
    void placeGrain();
    Entry histAt (int64_t t) const;
    int64_t snapPeak (int64_t centre, int halfWidth) const;
    double trackMark (double prev, double Pf);
    void prepareMarks (int64_t sPos, int T0);
    float refineLag (float tauDec) const;
    float readParam (int i) const { return params[(size_t) i]->load(); }

    std::array<std::atomic<float>*, tune::kNumFloatParams> params {};
    std::atomic<float>* keyParam = nullptr;
    std::atomic<float>* scaleParam = nullptr;
    std::atomic<float>* bypassRaw = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;
    std::array<juce::SmoothedValue<float>, 2> smoothMix, smoothGain; // [0] usati
    int currentProgram = 0;

    // parametri dipendenti dal sample rate
    double sr = 44100.0;
    int decN = 4, tauMin = 12, tauMax = 160, W = 192, hopHost = 128, L = 1800, Tu = 220, Tmax = 800, Tmin = 40, lagHops = 3;
    double fsD = 11025.0;

    // anelli
    std::vector<float> inBuf[2], monoBuf, accBuf[2], wsumBuf, decBuf;
    std::vector<float> yinX, yinD, yinC;
    std::vector<float> hann, scratch;
    Biquad dlp1, dlp2;
    int decPhase = 0;
    int64_t n = 0;           // campioni scritti
    int64_t decCount = 0;
    double sNext = 0.0;      // prossima posizione di sintesi
    std::vector<Entry> hist;
    int64_t histLast = -1;
    std::vector<double> marks;

    // stato della correzione (al passo di analisi)
    bool voicedState = false;
    int vRun = 0, uRun = 0;
    float lastF0 = 0, lastMidi = 0, center = 0, off = 0;
    int target = -1;
    std::array<float, 3> medBuf {};
    int medCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TuneProcessor)
};
