#include "TuneProcessor.h"
#include "TuneEditor.h"

namespace tune
{
    const FloatDef kFloatDefs[kNumFloatParams] =
    {
        { "speed",     "Retune Speed", 0.0f, 400.0f,  25.0f, 0.5f, " ms" },
        { "amount",    "Amount",       0.0f, 100.0f, 100.0f, 1.0f, " %" },
        { "vibrato",   "Keep Vibrato", 0.0f, 100.0f, 100.0f, 1.0f, " %" },
        { "tolerance", "Tolerance",    0.0f,  50.0f,   8.0f, 1.0f, " ct" },
        { "ref",       "Tuning (A4)",415.0f, 466.0f, 440.0f, 1.0f, " Hz" },
        { "mix",       "Mix",          0.0f, 100.0f, 100.0f, 1.0f, " %" },
        { "outGain",   "Output Gain", -24.0f,  12.0f,   0.0f, 1.0f, " dB" },
    };

    const char* const kKeyNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const char* const kScaleNames[7] = { "Chromatic", "Major", "Minor", "Harmonic Minor", "Pentatonic Major", "Pentatonic Minor", "Blues" };
    const int kScaleMasks[7] =
    {
        0xFFF,
        (1 << 0) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 9) | (1 << 11),
        (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 10),
        (1 << 0) | (1 << 2) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 8) | (1 << 11),
        (1 << 0) | (1 << 2) | (1 << 4) | (1 << 7) | (1 << 9),
        (1 << 0) | (1 << 3) | (1 << 5) | (1 << 7) | (1 << 10),
        (1 << 0) | (1 << 3) | (1 << 5) | (1 << 6) | (1 << 7) | (1 << 10),
    };

    static Preset P (const char* name, std::vector<std::pair<juce::String, float>> v) { return { name, std::move (v) }; }

    const std::vector<Preset>& factoryPresets()
    {
        static const std::vector<Preset> presets =
        {
            P ("Default", {}),
            P ("Natural",     { {"speed",90},  {"amount",75},  {"vibrato",100}, {"tolerance",15} }),
            P ("Subtle",      { {"speed",150}, {"amount",55},  {"vibrato",100}, {"tolerance",20} }),
            P ("Rock Gentle", { {"speed",120}, {"amount",85},  {"vibrato",100}, {"tolerance",12} }),
            P ("Modern Pop",  { {"speed",25},  {"amount",100}, {"vibrato",100}, {"tolerance",8} }),
            P ("Tight",       { {"speed",8},   {"amount",100}, {"vibrato",70},  {"tolerance",0} }),
            P ("Hard Tune",   { {"speed",0},   {"amount",100}, {"vibrato",0},   {"tolerance",0} }),
        };
        return presets;
    }

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        for (int i = 0; i < kNumFloatParams; ++i)
        {
            const auto& d = kFloatDefs[i];
            auto attrs = juce::AudioParameterFloatAttributes()
                .withLabel (juce::String (d.label).trim())
                .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); });
            layout.add (std::make_unique<juce::AudioParameterFloat> (
                juce::ParameterID { d.id, 1 }, d.name,
                juce::NormalisableRange<float> (d.minV, d.maxV, 0.0f, d.skew), d.def, attrs));
        }
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "key", 1 }, "Key",
                    juce::StringArray (kKeyNames, 12), 0));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "scale", 1 }, "Scale",
                    juce::StringArray (kScaleNames, 7), 0));
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "bypass", 1 }, "Bypass", false));
        return layout;
    }
}

//==============================================================================
void TuneProcessor::Biquad::makeLowPass (double srate, float f, float q) noexcept
{
    f = juce::jlimit (5.0f, (float) (srate * 0.45), f);
    const float w = juce::MathConstants<float>::twoPi * f / (float) srate;
    const float c = std::cos (w), s = std::sin (w), al = s / (2.0f * q);
    const float a0 = 1 + al;
    b0 = (1 - c) * 0.5f / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}

TuneProcessor::TuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TUNE", tune::createLayout())
{
    for (int i = 0; i < tune::kNumFloatParams; ++i)
        params[(size_t) i] = apvts.getRawParameterValue (tune::kFloatDefs[i].id);
    keyParam = apvts.getRawParameterValue ("key");
    scaleParam = apvts.getRawParameterValue ("scale");
    bypassRaw = apvts.getRawParameterValue ("bypass");
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
}

bool TuneProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void TuneProcessor::resetEngine()
{
    for (auto& b : inBuf) std::fill (b.begin(), b.end(), 0.0f);
    for (auto& b : accBuf) std::fill (b.begin(), b.end(), 0.0f);
    std::fill (monoBuf.begin(), monoBuf.end(), 0.0f);
    std::fill (wsumBuf.begin(), wsumBuf.end(), 0.0f);
    std::fill (decBuf.begin(), decBuf.end(), 0.0f);
    std::fill (hist.begin(), hist.end(), Entry());
    histLast = -1;
    marks.clear();
    dlp1 = {}; dlp2 = {};
    dlp1.makeLowPass (sr, 3000.0f, 0.5412f);
    dlp2.makeLowPass (sr, 3000.0f, 1.3066f);
    decPhase = 0; n = 0; decCount = 0;
    sNext = 2.0 * Tmax;
    voicedState = false; vRun = uRun = 0; lastF0 = lastMidi = center = off = 0; target = -1; medCount = 0;
    uiDetected = uiCorrected = uiTarget = -1.0f;
}

void TuneProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    decN = juce::jmax (1, (int) std::lround (sr / 12000.0));
    fsD = sr / decN;
    tauMin = juce::jmax (2, (int) std::floor (fsD / 1000.0));
    tauMax = (int) std::ceil (fsD / 80.0);
    W = tauMax + 32;
    hopHost = 32 * decN;
    L = (int) std::lround (0.042 * sr);
    Tu = (int) std::lround (0.005 * sr);
    Tmax = (int) std::lround (0.016 * sr);
    Tmin = juce::jmax (4, (int) std::lround (sr / 1100.0));
    lagHops = (int) std::lround (0.5 * (W + tauMax) * decN / hopHost);

    for (auto& b : inBuf) b.assign ((size_t) kRing, 0.0f);
    for (auto& b : accBuf) b.assign ((size_t) kRing, 0.0f);
    monoBuf.assign ((size_t) kRing, 0.0f);
    wsumBuf.assign ((size_t) kRing, 0.0f);
    decBuf.assign ((size_t) kDecRing, 0.0f);
    hist.assign ((size_t) kHistRing, Entry());
    yinX.assign ((size_t) (W + tauMax + 8), 0.0f);
    yinD.assign ((size_t) (tauMax + 8), 0.0f);
    yinC.assign ((size_t) (tauMax + 8), 0.0f);
    scratch.assign (16384, 0.0f);
    hann.resize (4096);
    for (int i = 0; i < 4096; ++i)
        hann[(size_t) i] = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 4096.0f));

    smoothMix[0].reset (sr, 0.03);  smoothMix[0].setCurrentAndTargetValue (readParam (tune::pMix) * 0.01f);
    smoothGain[0].reset (sr, 0.03); smoothGain[0].setCurrentAndTargetValue (std::pow (10.0f, readParam (tune::pOutGain) * 0.05f));

    resetEngine();
    setLatencySamples (L);
}

//==============================================================================
TuneProcessor::Entry TuneProcessor::histAt (int64_t t) const
{
    if (histLast < 0) return {};
    int64_t idx = t < 0 ? 0 : t / hopHost;
    if (idx > histLast) idx = histLast;
    if (histLast - idx >= kHistRing) idx = histLast - kHistRing + 1;
    return hist[(size_t) (idx & (kHistRing - 1))];
}

int64_t TuneProcessor::snapPeak (int64_t centre, int hw) const
{
    const int64_t lo = juce::jmax<int64_t> (0, centre - hw), hi = juce::jmin<int64_t> (n - 1, centre + hw);
    if (hi < lo) return centre;
    int64_t best = centre; float bv = -1.0f;
    for (int64_t i = lo; i <= hi; ++i)
    {
        const float v = std::abs (monoBuf[(size_t) (i & kMask)]);
        if (v > bv) { bv = v; best = i; }
    }
    return best;
}

double TuneProcessor::trackMark (double prev, double Pf)
{
    // segue la forma d'onda: cerca, attorno a prev + Pf, il punto la cui forma assomiglia di piu' a quella attorno a prev.
    // Il risultato e' frazionario (interpolazione parabolica del picco di correlazione), altrimenti i punti
    // scivolerebbero rispetto alla forma d'onda e il passo dei grani verrebbe alterato.
    const int Pi = (int) std::lround (Pf);
    const int hw = juce::jmax (2, Pi / 8), half = juce::jmax (2, Pi / 4);
    const int64_t r = (int64_t) std::llround (prev);
    const int64_t lo = r + Pi - hw;
    int64_t hi = r + Pi + hw;
    hi = juce::jmin<int64_t> (hi, n - 2 - half);
    if (hi < lo + 2 || r - half < 0) return prev + Pf;                 // dati insufficienti: previsione pura

    const int len = 2 * half, span = (int) (hi - lo) + len;
    if (len + span > (int) scratch.size()) return prev + Pf;
    float* ref = scratch.data();
    float* cand = scratch.data() + len;
    for (int i = 0; i < len; ++i) ref[i] = monoBuf[(size_t) ((r - half + i) & kMask)];
    for (int i = 0; i < span; ++i) cand[i] = monoBuf[(size_t) ((lo - half + i) & kMask)];
    float er = 0.0f; for (int i = 0; i < len; ++i) er += ref[i] * ref[i];
    if (er < 1.0e-10f) return prev + Pf;

    const int cnt = (int) (hi - lo) + 1;
    int bi = 0; float bs = -2.0f;
    float sc[1024];
    if (cnt > 1024) return prev + Pf;
    for (int k = 0; k < cnt; ++k)
    {
        const float* x = cand + k;
        float dot = 0.0f, ec = 0.0f;
        for (int i = 0; i < len; ++i) { dot += ref[i] * x[i]; ec += x[i] * x[i]; }
        sc[k] = dot / std::sqrt (er * ec + 1.0e-12f);
        if (sc[k] > bs) { bs = sc[k]; bi = k; }
    }
    double cstar = (double) (lo + bi);
    if (bi > 0 && bi < cnt - 1)
    {
        const float s0 = sc[bi - 1], s1 = sc[bi], s2 = sc[bi + 1];
        const float den = s0 + s2 - 2.0f * s1;
        if (den < -1.0e-9f) cstar += juce::jlimit (-1.0f, 1.0f, 0.5f * (s0 - s2) / den);
    }
    return prev + (cstar - (double) r);
}

float TuneProcessor::refineLag (float tauDec) const
{
    const int c0 = (int) std::lround (tauDec * decN);
    const int lo = juce::jmax (2, c0 - decN - 1), hi = c0 + decN + 1;
    const int Wh = W * decN;
    if (n < (int64_t) Wh + hi + 2 || hi - lo + 1 > 64) return tauDec * (float) decN;

    float v[64];
    int bi = 0; float bv = 1.0e30f;
    for (int lag = lo; lag <= hi; ++lag)
    {
        float s = 0.0f;
        for (int i = 0; i < Wh; ++i)
        {
            const float a = monoBuf[(size_t) ((n - 1 - i) & kMask)];
            const float b = monoBuf[(size_t) ((n - 1 - i - lag) & kMask)];
            s += (a - b) * (a - b);
        }
        v[lag - lo] = s;
        if (s < bv) { bv = s; bi = lag - lo; }
    }
    float lagF = (float) (lo + bi);
    if (bi > 0 && bi < hi - lo)
    {
        const float s0 = v[bi - 1], s1 = v[bi], s2 = v[bi + 1];
        const float den = s0 + s2 - 2.0f * s1;
        if (den > 1.0e-12f) lagF += juce::jlimit (-1.0f, 1.0f, 0.5f * (s0 - s2) / den);
    }
    // se il raffinamento si allontana troppo dalla stima grossolana, ci si fida di quest'ultima
    if (std::abs (lagF - tauDec * (float) decN) > 0.08f * tauDec * (float) decN) return tauDec * (float) decN;
    return lagF;
}

void TuneProcessor::analyse()
{
    Entry e;
    float conf = 0.0f, f0 = 0.0f;
    const int need = W + tauMax;

    if (decCount >= need)
    {
        const int64_t start = decCount - need;
        double energy = 0.0;
        for (int i = 0; i < need; ++i)
        {
            const float s = decBuf[(size_t) ((start + i) & (kDecRing - 1))];
            yinX[(size_t) i] = s;
            if (i >= tauMax) energy += (double) s * s;
        }
        const double rmsDb = 10.0 * std::log10 (energy / W + 1.0e-12);

        if (rmsDb > -52.0)
        {
            const float* x = yinX.data();
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                float sum = 0.0f;
                const float* b = x + tau;
                for (int j = 0; j < W; ++j) { const float d = x[j] - b[j]; sum += d * d; }
                yinD[(size_t) tau] = sum;
            }
            float run = 0.0f;
            yinC[0] = 1.0f;
            for (int tau = 1; tau <= tauMax; ++tau)
            {
                run += yinD[(size_t) tau];
                yinC[(size_t) tau] = run > 0.0f ? yinD[(size_t) tau] * (float) tau / run : 1.0f;
            }

            int tau = -1;
            for (int t = tauMin; t < tauMax; ++t)
                if (yinC[(size_t) t] < 0.15f)
                {
                    while (t + 1 < tauMax && yinC[(size_t) (t + 1)] < yinC[(size_t) t]) ++t;
                    tau = t; break;
                }
            if (tau < 0)
            {
                float bv = 1.0e9f;
                for (int t = tauMin; t < tauMax; ++t) if (yinC[(size_t) t] < bv) { bv = yinC[(size_t) t]; tau = t; }
            }
            if (tau > 0)
            {
                conf = 1.0f - yinC[(size_t) tau];
                float tauF = (float) tau;
                if (tau > 1 && tau < tauMax - 1)
                {
                    const float s0 = yinC[(size_t) (tau - 1)], s1 = yinC[(size_t) tau], s2 = yinC[(size_t) (tau + 1)];
                    const float den = s0 + s2 - 2.0f * s1;
                    if (std::abs (den) > 1.0e-9f) tauF += juce::jlimit (-1.0f, 1.0f, 0.5f * (s0 - s2) / den);
                }
                const float lagHost = refineLag (tauF);
                f0 = (float) sr / lagHost;
            }
        }
    }

    // ---- stato di voce
    const bool candidate = conf > 0.72f && f0 > 80.0f && f0 < 1000.0f;
    if (candidate) { ++vRun; uRun = 0; } else { ++uRun; vRun = 0; }
    bool onset = false;
    if (! voicedState && vRun >= 2) { voicedState = true; onset = true; }
    else if (voicedState && uRun >= 3) { voicedState = false; }

    const float ref = readParam (tune::pRef);
    const float hopSec = (float) hopHost / (float) sr;

    if (voicedState)
    {
        float midi;
        if (candidate)
        {
            const float raw = 69.0f + 12.0f * std::log2 (f0 / ref);
            medBuf[(size_t) (medCount % 3)] = raw; ++medCount;
            const int cnt = juce::jmin (3, medCount);
            float tmp[3] = { medBuf[0], medBuf[1], medBuf[2] };
            std::sort (tmp, tmp + cnt);
            midi = tmp[cnt / 2];
            lastF0 = f0; lastMidi = midi;
        }
        else { midi = lastMidi; f0 = lastF0; }

        if (onset) { center = midi; off = 0.0f; target = -1; medCount = candidate ? juce::jmin (medCount, 3) : 0; }
        center += (midi - center) * (1.0f - std::exp (-hopSec / 0.12f));

        const int key = (int) keyParam->load(), scale = (int) scaleParam->load();
        int best = -1; float bd = 1.0e9f;
        const int c0 = (int) std::floor (center);
        for (int k = c0 - 3; k <= c0 + 4; ++k)
            if (tune::noteAllowed (k, key, scale)) { const float d = std::abs ((float) k - center); if (d < bd) { bd = d; best = k; } }
        if (best >= 0)
        {
            const bool keep = target >= 0 && tune::noteAllowed (target, key, scale)
                              && std::abs (center - (float) target) < bd + 0.25f && std::abs (center - (float) target) < 1.6f;
            if (! keep) target = best;
        }

        const float amount = readParam (tune::pAmount) * 0.01f;
        const float vib = readParam (tune::pVibrato) * 0.01f;
        const float tol = readParam (tune::pTolerance) * 0.01f;
        const float speedMs = readParam (tune::pSpeed);

        float err = target >= 0 ? (float) target - center : 0.0f;
        const float errEff = err < 0 ? -juce::jmax (0.0f, -err - tol) : juce::jmax (0.0f, err - tol);
        const float offTarget = juce::jlimit (-7.0f, 7.0f, amount * (errEff + (vib - 1.0f) * (midi - center)));
        const float k = speedMs < 1.0f ? 1.0f : 1.0f - std::exp (-hopSec / (speedMs * 0.001f));
        off += (offTarget - off) * k;

        e.voiced = true; e.f0 = f0; e.midi = midi; e.shift = off; e.target = (float) target;
        e.outF0 = ref * std::pow (2.0f, (midi + off - 69.0f) / 12.0f);   // altezza di uscita: stabile, non segue il tremolio della stima
        uiDetected = midi; uiCorrected = midi + off; uiTarget = (float) target;
    }
    else
    {
        off = 0.0f; target = -1; medCount = 0;
        uiDetected = uiCorrected = uiTarget = -1.0f;
    }

    const int64_t idx = n / hopHost - lagHops;
    if (idx >= 0) { hist[(size_t) (idx & (kHistRing - 1))] = e; histLast = idx; }
}

//==============================================================================
void TuneProcessor::prepareMarks (int64_t sPos, int T0)
{
    if (marks.empty() || marks.back() < (double) (sPos - 2 * T0) || marks.back() > (double) (sPos + 4 * T0))
    {
        marks.clear();
        marks.push_back ((double) snapPeak (sPos, T0 / 2));
    }
    while (marks.back() < (double) sPos + T0 * 0.5)
    {
        const Entry e2 = histAt ((int64_t) marks.back());
        const double P = e2.voiced && e2.f0 > 0 ? sr / (double) e2.f0 : (double) T0;
        marks.push_back (trackMark (marks.back(), juce::jlimit ((double) Tmin, sr / 70.0, P)));
    }
    while (marks.size() > 2 && marks[1] < (double) (sPos - 2 * T0)) marks.erase (marks.begin());
}

void TuneProcessor::placeGrain()
{
    const int64_t sPos = (int64_t) std::llround (sNext);
    const Entry e = histAt (sPos);
    const bool voiced = e.voiced && e.f0 > 0.0f;

    int T0; double step, a;
    if (voiced)
    {
        const double period = sr / (double) e.f0;
        T0 = juce::jlimit (Tmin, (int) (sr / 70.0), (int) std::lround (period));
        // il passo di sintesi segue l'altezza CORRETTA (stabile), non la stima grezza (che trema)
        step = e.outF0 > 0.0f ? juce::jmax (1.0, sr / (double) e.outF0) : period;
        prepareMarks (sPos, T0);
        int bi = 0; double bd = 1.0e18;
        for (size_t i = 0; i < marks.size(); ++i)
        {
            const double d = std::abs (marks[i] - sNext);
            if (d < bd) { bd = d; bi = (int) i; }
        }
        a = marks[(size_t) bi];
    }
    else
    {
        T0 = Tu; step = Tu; a = (double) sPos; marks.clear();
    }

    // Il campione di uscita (sPos - T0 + j) corrisponde all'istante di ingresso  a + (o - sNext).
    const double base = a - (sNext - (double) sPos) - (double) T0;
    const int N = 2 * T0;
    const float* in0 = inBuf[0].data();
    const float* in1 = inBuf[1].data();
    auto cubic = [] (const float* buf, int64_t i0, float t) noexcept
    {
        const float y0 = buf[(size_t) ((i0 - 1) & kMask)], y1 = buf[(size_t) (i0 & kMask)];
        const float y2 = buf[(size_t) ((i0 + 1) & kMask)], y3 = buf[(size_t) ((i0 + 2) & kMask)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    };
    for (int j = 0; j < N; ++j)
    {
        const float w = hann[(size_t) juce::jmin (4095, (int) (((float) j + 0.5f) * 4096.0f / (float) N))];
        const size_t o = (size_t) ((sPos - T0 + j) & kMask);
        const double u = base + (double) j;
        const int64_t i0 = (int64_t) std::floor (u);
        const float t = (float) (u - (double) i0);
        accBuf[0][o] += w * cubic (in0, i0, t);
        accBuf[1][o] += w * cubic (in1, i0, t);
        wsumBuf[o] += w;
    }
    sNext += step;
}

void TuneProcessor::synthesise()
{
    const double limit = (double) (n - 1) - (double) L + (double) Tmax;
    int guard = 0;
    while (sNext <= limit && guard++ < 256) placeGrain();
}

//==============================================================================
namespace
{
    inline float softLimit (float x) noexcept
    {
        constexpr float t = 0.9f;
        const float a = std::abs (x);
        if (a <= t) return x;
        const float o = t + (1.0f - t) * std::tanh ((a - t) / (1.0f - t));
        return x < 0 ? -o : o;
    }
}

void TuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int ns = buffer.getNumSamples();
    const int nch = juce::jmin (2, buffer.getNumChannels());
    if (nch < 1 || ns < 1 || inBuf[0].empty()) return;

    const bool byp = bypassRaw->load() > 0.5f;
    smoothMix[0].setTargetValue (readParam (tune::pMix) * 0.01f);
    smoothGain[0].setTargetValue (std::pow (10.0f, readParam (tune::pOutGain) * 0.05f));

    float* p0 = buffer.getWritePointer (0);
    float* p1 = nch > 1 ? buffer.getWritePointer (1) : nullptr;

    for (int i = 0; i < ns; ++i)
    {
        const float x0 = p0[i], x1 = p1 ? p1[i] : x0;
        const size_t idx = (size_t) (n & kMask);
        inBuf[0][idx] = x0; inBuf[1][idx] = x1;
        const float mono = 0.5f * (x0 + x1);
        monoBuf[idx] = mono;

        const float f = dlp2.process (dlp1.process (mono));
        ++n;
        if (++decPhase >= decN)
        {
            decPhase = 0;
            decBuf[(size_t) (decCount & (kDecRing - 1))] = f;
            ++decCount;
            if ((decCount & 31) == 0) { analyse(); synthesise(); }
        }

        const int64_t m = n - 1 - L;
        float w0 = 0, w1 = 0, d0 = 0, d1 = 0;
        if (m >= 0)
        {
            const size_t k = (size_t) (m & kMask);
            const float ws = juce::jmax (wsumBuf[k], 0.3f);
            w0 = accBuf[0][k] / ws; w1 = accBuf[1][k] / ws;
            accBuf[0][k] = accBuf[1][k] = 0.0f; wsumBuf[k] = 0.0f;
            d0 = inBuf[0][k]; d1 = inBuf[1][k];
        }

        const float mix = byp ? 0.0f : smoothMix[0].getNextValue();
        if (byp) smoothMix[0].getNextValue();
        const float gain = smoothGain[0].getNextValue();
        float o0 = (d0 * (1.0f - mix) + w0 * mix) * gain;
        float o1 = (d1 * (1.0f - mix) + w1 * mix) * gain;
        if (! (std::abs (o0) < 8.0f)) o0 = 0.0f;
        if (! (std::abs (o1) < 8.0f)) o1 = 0.0f;

        if (p1) { p0[i] = softLimit (o0); p1[i] = softLimit (o1); }
        else    { p0[i] = softLimit (0.5f * (o0 + o1)); }
    }
}

//==============================================================================
juce::AudioProcessorEditor* TuneProcessor::createEditor() { return new TuneEditor (*this); }
int TuneProcessor::getNumPrograms() { return (int) tune::factoryPresets().size(); }

const juce::String TuneProcessor::getProgramName (int index)
{
    const auto& p = tune::factoryPresets();
    return juce::isPositiveAndBelow (index, (int) p.size()) ? juce::String (p[(size_t) index].name) : juce::String();
}

void TuneProcessor::applyPreset (int index)
{
    const auto& presets = tune::factoryPresets();
    index = juce::jlimit (0, (int) presets.size() - 1, index);
    for (int i = 0; i < tune::kNumFloatParams; ++i)
        if (auto* p = apvts.getParameter (tune::kFloatDefs[i].id))
            p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& kv : presets[(size_t) index].values)
        if (auto* p = apvts.getParameter (kv.first))
            p->setValueNotifyingHost (p->convertTo0to1 (kv.second));
    currentProgram = index;
    currentPresetName = presets[(size_t) index].name;
}

void TuneProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", currentPresetName, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void TuneProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentPresetName = tree.getProperty ("presetName", "Default").toString();
            apvts.replaceState (tree);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TuneProcessor(); }
