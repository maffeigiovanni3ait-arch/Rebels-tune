#include "TuneProcessor.h"
#include <juce_dsp/juce_dsp.h>
#include <chrono>
#include <fstream>
#include <iostream>
#include <functional>

//------------------------------------------------------------------ utilita'
static float rmsOf (const float* x, int n) { double s = 0; for (int i = 0; i < n; ++i) s += x[i] * x[i]; return (float) std::sqrt (s / juce::jmax (1, n)); }
static float dbOf (float x) { return 20.0f * std::log10 (x + 1e-9f); }
static double centsBetween (double f, double ref) { return 1200.0 * std::log2 (f / ref); }

// voce sintetica: armoniche con due "formanti" fisse (700 Hz e 1800 Hz) + un filo di rumore
static void makeVoice (std::vector<float>& out, int n, double sr, std::function<double (double)> f0Of, float level, std::function<float (double)> envOf = {})
{
    out.assign ((size_t) n, 0.0f);
    juce::Random rnd (99);
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, f0 = f0Of (t);
        ph += f0 / sr; ph -= std::floor (ph);
        double s = 0.0;
        for (int k = 1; k * f0 < 5000.0 && k < 60; ++k)
        {
            const double f = k * f0;
            const double a = (1.0 / std::pow (k, 1.2)) * (1.0 + 2.5 * std::exp (-std::pow ((f - 700.0) / 250.0, 2.0)) + 1.5 * std::exp (-std::pow ((f - 1800.0) / 350.0, 2.0)));
            s += a * std::sin (juce::MathConstants<double>::twoPi * k * ph);
        }
        const float env = envOf ? envOf (t) : 1.0f;
        out[(size_t) i] = level * env * ((float) (s * 0.22) + 0.002f * (rnd.nextFloat() * 2 - 1));
    }
}

// stima di altezza indipendente (autocorrelazione normalizzata + interpolazione parabolica)
static double estPitch (const float* x, int N, double sr, double fmin, double fmax, double* confOut = nullptr)
{
    const int lagMin = (int) std::floor (sr / fmax) - 1, lagMax = (int) std::ceil (sr / fmin) + 1;
    const int M = N - lagMax - 2;
    if (M < 256) return 0.0;
    std::vector<double> r ((size_t) lagMax + 2, 0.0);
    double e0 = 0; for (int i = 0; i < M; ++i) e0 += (double) x[i] * x[i];
    if (e0 < 1e-9) return 0.0;
    for (int lag = lagMin; lag <= lagMax + 1; ++lag)
    {
        double s = 0, e1 = 0;
        for (int i = 0; i < M; ++i) { s += (double) x[i] * x[i + lag]; e1 += (double) x[i + lag] * x[i + lag]; }
        r[(size_t) lag] = s / std::sqrt (e0 * e1 + 1e-18);
    }
    double gm = 0; for (int lag = lagMin; lag <= lagMax; ++lag) gm = juce::jmax (gm, r[(size_t) lag]);
    int best = -1;
    for (int lag = lagMin + 1; lag <= lagMax; ++lag)
        if (r[(size_t) lag] >= 0.9 * gm && r[(size_t) lag] >= r[(size_t) lag - 1] && r[(size_t) lag] >= r[(size_t) lag + 1]) { best = lag; break; }
    if (best < 0) return 0.0;
    const double a = r[(size_t) best - 1], b = r[(size_t) best], c = r[(size_t) best + 1];
    const double den = a + c - 2 * b;
    const double lagF = best + (std::abs (den) > 1e-12 ? 0.5 * (a - c) / den : 0.0);
    if (confOut) *confOut = b;
    return sr / lagF;
}

static std::vector<float> run (TuneProcessor& p, const std::vector<float>& in, int block, int channels = 1)
{
    const int total = (int) in.size();
    juce::AudioBuffer<float> buf (channels, total);
    for (int c = 0; c < channels; ++c) std::copy (in.begin(), in.end(), buf.getWritePointer (c));
    juce::MidiBuffer mb;
    for (int pos = 0; pos < total; pos += block)
    {
        juce::AudioBuffer<float> blk (buf.getArrayOfWritePointers(), channels, pos, juce::jmin (block, total - pos));
        p.processBlock (blk, mb);
    }
    return std::vector<float> (buf.getReadPointer (0), buf.getReadPointer (0) + total);
}

static void setP (TuneProcessor& p, const char* id, float plain)
{
    auto* q = p.apvts.getParameter (id);
    q->setValueNotifyingHost (q->convertTo0to1 (plain));
}
static void setHard (TuneProcessor& p)  { setP (p, "speed", 0); setP (p, "amount", 100); setP (p, "vibrato", 0); setP (p, "tolerance", 0); setP (p, "mix", 100); }

static void dumpF32 (const char* path, const std::vector<float>& v) { std::ofstream f (path, std::ios::binary); f.write ((const char*) v.data(), (std::streamsize) (v.size() * sizeof (float))); }
static double midiToHz (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    int failures = 0;
    auto check = [&] (bool ok, const juce::String& msg) { if (! ok) { ++failures; std::cout << "  FAIL: " << msg << std::endl; } };
    const double sr = 48000.0;

    {
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256);
        std::cout << "Latenza dichiarata: " << p.getLatencySamples() << " campioni = " << p.getLatencySamples() * 1000.0 / sr << " ms\n";
        check (p.getLatencySamples() > 0, "latenza non dichiarata");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 1) Note stabili stonate -> devono finire sulla nota giusta (cromatica, velocita' 0) ==\n";
    {
        double worst = 0, sum = 0; int cnt = 0;
        const double notes[]  = { 50, 53, 57, 60, 64, 67, 69, 72, 76, 81 };            // da D3 a A5 circa
        const double offs[]   = { -38, 33, -22, 41, -30, 18, 45, -45, 27, -12 };       // cent di errore
        for (int i = 0; i < 10; ++i)
        {
            const double targetHz = midiToHz (notes[i]);
            const double inHz = targetHz * std::pow (2.0, offs[i] / 1200.0);
            std::vector<float> in; makeVoice (in, (int) (sr * 1.6), sr, [&] (double) { return inHz; }, 0.5f);
            TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256); setHard (p);
            auto out = run (p, in, 256);
            const int a = (int) (sr * 1.0), N = 6144;                                   // finestra a regime
            const double f = estPitch (out.data() + a, N, sr, 60.0, 1300.0);
            const double fIn = estPitch (in.data() + a - p.getLatencySamples(), N, sr, 60.0, 1300.0);
            const double err = centsBetween (f, targetHz);
            std::cout << "  nota " << juce::String (notes[i]) << "  ingresso " << juce::String (centsBetween (fIn, targetHz), 1) << " ct  ->  uscita " << juce::String (err, 1) << " ct\n";
            worst = juce::jmax (worst, std::abs (err)); sum += std::abs (err); ++cnt;
        }
        std::cout << "  errore medio " << sum / cnt << " ct, massimo " << worst << " ct\n";
        check (worst < 6.0, "errore di intonazione troppo grande");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 2) Vibrato: con 'Keep Vibrato' 100% il vibrato resta, il centro viene corretto ==\n";
    {
        const double targetHz = 220.0;
        auto f0 = [&] (double t) { return targetHz * std::pow (2.0, (30.0 + 45.0 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * t)) / 1200.0); }; // +30 ct di centro, vibrato +/-45 ct
        std::vector<float> in; makeVoice (in, (int) (sr * 4.0), sr, f0, 0.5f);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256);
        setP (p, "speed", 60); setP (p, "amount", 100); setP (p, "vibrato", 100); setP (p, "tolerance", 0);
        auto out = run (p, in, 256);
        std::vector<double> tin, cin_, cout_;
        std::ofstream csv ("/home/claude/tune-vibrato.csv");
        for (int s = (int) (sr * 1.5); s + 4096 < (int) in.size(); s += 960)
        {
            const double fi = estPitch (in.data() + s - p.getLatencySamples(), 4096, sr, 60.0, 1000.0);
            const double fo = estPitch (out.data() + s, 4096, sr, 60.0, 1000.0);
            if (fi > 0 && fo > 0) { cin_.push_back (centsBetween (fi, targetHz)); cout_.push_back (centsBetween (fo, targetHz)); csv << (s + 2048) / sr << "," << cin_.back() << "," << cout_.back() << "\n"; }
        }
        auto stats = [] (const std::vector<double>& v, double& mean, double& amp) { mean = 0; for (double x : v) mean += x; mean /= (double) v.size(); double lo = 1e9, hi = -1e9; for (double x : v) { lo = juce::jmin (lo, x); hi = juce::jmax (hi, x); } amp = (hi - lo) * 0.5; };
        double mi, ai, mo, ao; stats (cin_, mi, ai); stats (cout_, mo, ao);
        std::cout << "  ingresso: centro " << mi << " ct, ampiezza vibrato " << ai << " ct\n  uscita:   centro " << mo << " ct, ampiezza vibrato " << ao << " ct\n";
        check (std::abs (mo) < 12.0, "centro non corretto");
        check (ao > 0.6 * ai, "vibrato perso");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 3) Glissando A3->A4 in Do maggiore, Hard Tune: l'uscita deve stare sulle note della scala ==\n";
    {
        auto f0 = [&] (double t) { return 220.0 * std::pow (2.0, juce::jlimit (0.0, 1.0, (t - 0.4) / 3.0)); };
        std::vector<float> in; makeVoice (in, (int) (sr * 4.2), sr, f0, 0.5f);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256); setHard (p);
        setP (p, "key", 0); setP (p, "scale", 1);
        auto out = run (p, in, 256);
        int good = 0, tot = 0;
        std::ofstream csv ("/home/claude/tune-glide.csv");
        for (int s = (int) (sr * 0.9); s + 4096 < (int) in.size(); s += 960)
        {
            const double fo = estPitch (out.data() + s, 4096, sr, 60.0, 1000.0);
            const double tc = (s + 2048 - p.getLatencySamples()) / sr;   // tempo dell'ingresso corrispondente
            const double fi = f0 (tc);
            if (fo <= 0) continue;
            const double m = 69.0 + 12.0 * std::log2 (fo / 440.0);
            double bestD = 99; for (int k = 40; k < 90; ++k) if (tune::noteAllowed (k, 0, 1)) bestD = juce::jmin (bestD, std::abs (m - k));
            csv << (s + 2048) / sr << "," << 69.0 + 12.0 * std::log2 (fi / 440.0) << "," << m << "\n";
            ++tot; if (bestD < 0.25) ++good;
        }
        std::cout << "  frame sulla scala (entro 25 ct): " << good << " su " << tot << "\n";
        check ((double) good / tot > 0.85, "troppi frame fuori scala");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 4) Formanti conservate (spostamento di circa 1.5 semitoni, formante fissa a 1800 Hz) ==\n";
    {
        // pentatonica maggiore di Do: F+50ct sta a 1.5 st da E... usiamo un'altezza a meta' tra E e G (distanza 1.5)
        const double inM = 65.5;                    // tra F e F# -> verso G(67) o E(64): 1.5 st da G e 1.5 da E
        std::vector<float> in; makeVoice (in, (int) (sr * 2.0), sr, [&] (double) { return midiToHz (inM); }, 0.5f);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256); setHard (p);
        setP (p, "key", 0); setP (p, "scale", 4);
        auto out = run (p, in, 256);
        auto bandFrac = [&] (const float* x, int N, double lo, double hi)
        {
            juce::dsp::FFT fft (13); std::vector<float> d ((size_t) 2 << 13, 0.0f);
            for (int i = 0; i < N && i < (1 << 13); ++i) d[(size_t) i] = x[i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N));
            fft.performFrequencyOnlyForwardTransform (d.data());
            double tot = 0, band = 0;
            for (int k = 1; k < (1 << 12); ++k) { const double f = k * sr / (1 << 13); const double e = (double) d[(size_t) k] * d[(size_t) k]; tot += e; if (f >= lo && f <= hi) band += e; }
            return band / tot;
        };
        const int a = (int) (sr * 1.2);
        const double fo = estPitch (out.data() + a, 6144, sr, 60, 1000);
        const double shiftSt = 12.0 * std::log2 (fo / midiToHz (inM));
        // riferimento: la stessa voce sintetica generata direttamente all'altezza di uscita (formanti ferme)
        std::vector<float> ideal; makeVoice (ideal, (int) (sr * 2.0), sr, [&] (double) { return fo; }, 0.5f);
        // riferimento "cattivo": la voce originale ricampionata (formanti che si spostano con l'altezza)
        std::vector<float> naive; makeVoice (naive, (int) (sr * 2.0), sr, [&] (double) { return midiToHz (inM); }, 0.5f);
        const double bi = bandFrac (in.data() + a - p.getLatencySamples(), 8192, 1500, 2200);
        const double bo = bandFrac (out.data() + a, 8192, 1500, 2200);
        const double bid = bandFrac (ideal.data() + a, 8192, 1500, 2200);
        std::cout << "  spostamento effettivo " << shiftSt << " st; energia banda 1.5-2.2 kHz (rel. totale): ingresso " << 10 * std::log10 (bi)
                  << " dB, uscita " << 10 * std::log10 (bo) << " dB, ideale a quell'altezza " << 10 * std::log10 (bid) << " dB\n";
        check (std::abs (std::abs (shiftSt) - 1.5) < 0.1, "spostamento non corretto");
        check (std::abs (10 * std::log10 (bo / bid)) < 3.0, "formanti spostate");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 5) Mix 0% = ingresso ritardato esattamente della latenza ==\n";
    {
        std::vector<float> in; makeVoice (in, 48000, sr, [] (double) { return 200.0; }, 0.4f);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 128); p.prepareToPlay (sr, 128);
        setP (p, "mix", 0);
        auto out = run (p, in, 128);
        const int Lat = p.getLatencySamples();
        float md = 0; for (int i = 24000; i < 40000; ++i) md = juce::jmax (md, std::abs (out[(size_t) (i + Lat)] - in[(size_t) i]));
        std::cout << "  differenza massima: " << md << "\n";
        check (md < 1e-4f, "dry non allineato");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 6) Voce a raffiche con pause: niente 'fantasmi' nei silenzi, livello coerente ==\n";
    {
        auto env = [] (double t) { const double ph = std::fmod (t, 0.5); return ph < 0.3 ? (float) std::min (1.0, ph / 0.02) * (float) std::min (1.0, (0.3 - ph) / 0.02) : 0.0f; };
        std::vector<float> in; makeVoice (in, (int) (sr * 6.0), sr, [] (double t) { return 180.0 * std::pow (2.0, (std::fmod (t, 0.5) * 6.0 - 1.0) / 12.0 + (std::floor (t / 0.5) * 0.3) / 12.0); }, 0.5f, env);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256);
        setP (p, "speed", 30);
        auto out = run (p, in, 256);
        const int Lat = p.getLatencySamples();
        double eIn = 0, eOut = 0, gap = 0; int gapN = 0; float pk = 0;
        for (int i = (int) sr; i < (int) in.size() - Lat; ++i)
        {
            const double t = i / sr, ph = std::fmod (t, 0.5);
            eIn += (double) in[(size_t) i] * in[(size_t) i];
            eOut += (double) out[(size_t) (i + Lat)] * out[(size_t) (i + Lat)];
            if (ph > 0.33 && ph < 0.47) { gap += (double) out[(size_t) (i + Lat)] * out[(size_t) (i + Lat)]; ++gapN; }
            pk = juce::jmax (pk, std::abs (out[(size_t) (i + Lat)]));
        }
        const double dIn = 10 * std::log10 (eIn), dOut = 10 * std::log10 (eOut);
        std::cout << "  energia ingresso/uscita: " << dIn << " / " << dOut << " dB (diff " << dOut - dIn << "), rumore nelle pause " << 10 * std::log10 (gap / gapN + 1e-20) << " dB, picco " << dbOf (pk) << " dBFS\n";
        check (std::abs (dOut - dIn) < 1.5, "livello non coerente");
        check (10 * std::log10 (gap / gapN + 1e-20) < -55.0, "rumore nelle pause");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 7) Rumore (non intonato): passa trasparente ==\n";
    {
        juce::Random rnd (5); std::vector<float> in ((size_t) sr * 2);
        for (auto& v : in) v = 0.2f * (rnd.nextFloat() * 2 - 1);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256);
        auto out = run (p, in, 256);
        const int Lat = p.getLatencySamples();
        const float ri = rmsOf (in.data() + 24000, 48000), ro = rmsOf (out.data() + 24000 + Lat, 48000);
        std::cout << "  RMS ingresso " << dbOf (ri) << " dB, uscita " << dbOf (ro) << " dB\n";
        check (std::abs (dbOf (ro) - dbOf (ri)) < 1.0f, "rumore alterato");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 8) Robustezza: blocchi, mono/stereo, sample rate, segnali estremi ==\n";
    for (double rate : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
        for (int bs : { 1, 7, 64, 33, 480, 4096 })
            for (int ch : { 1, 2 })
                for (int sig = 0; sig < 4; ++sig)
                {
                    const int total = (int) juce::jmin (rate, 40000.0);
                    std::vector<float> in;
                    juce::Random rnd (11);
                    if (sig == 0) makeVoice (in, total, rate, [] (double t) { return 150.0 * std::pow (2.0, t * 0.8); }, 0.7f);
                    else if (sig == 1) { in.resize ((size_t) total); for (auto& v : in) v = rnd.nextFloat() * 2 - 1; }
                    else if (sig == 2) { in.resize ((size_t) total); for (int i = 0; i < total; ++i) in[(size_t) i] = ((i / 60) % 2) ? 1.0f : -1.0f; }
                    else { in.assign ((size_t) total, 0.0f); in[10] = 1.0f; }
                    TuneProcessor p; p.setPlayConfigDetails (ch, ch, rate, bs); p.prepareToPlay (rate, bs);
                    setHard (p);
                    auto out = run (p, in, bs, ch);
                    bool ok = true; float pk = 0;
                    for (float v : out) { if (! std::isfinite (v)) ok = false; pk = juce::jmax (pk, std::abs (v)); }
                    if (! ok || pk > 1.0001f) check (false, juce::String ("rate ") + juce::String (rate) + " bs " + juce::String (bs) + " ch " + juce::String (ch) + " sig " + juce::String (sig));
                }
    std::cout << "  completato\n";

    //------------------------------------------------------------------
    std::cout << "\n== 9) Costo CPU (48 kHz mono, blocco 128, voce con vibrato) ==\n";
    {
        std::vector<float> in; makeVoice (in, (int) (sr * 10), sr, [] (double t) { return 220.0 * std::pow (2.0, (20 + 40 * std::sin (6.28 * 5.5 * t)) / 1200.0); }, 0.5f);
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 128); p.prepareToPlay (sr, 128);
        auto t0 = std::chrono::high_resolution_clock::now();
        run (p, in, 128);
        const double sec = std::chrono::duration<double> (std::chrono::high_resolution_clock::now() - t0).count();
        std::cout << "  10 s di audio in " << sec << " s -> CPU ~ " << sec * 10.0 << " % di un core\n";
        check (sec < 3.0, "troppo lento");
    }

    //------------------------------------------------------------------
    std::cout << "\n== 10) Stato e preset ==\n";
    {
        TuneProcessor a, b; a.applyPreset (6); setP (a, "key", 9); setP (a, "scale", 2);
        juce::MemoryBlock mbk; a.getStateInformation (mbk); b.setStateInformation (mbk.getData(), (int) mbk.getSize());
        std::cout << "  speed " << a.apvts.getRawParameterValue ("speed")->load() << " / " << b.apvts.getRawParameterValue ("speed")->load()
                  << ", key " << b.apvts.getRawParameterValue ("key")->load() << ", scale " << b.apvts.getRawParameterValue ("scale")->load() << "\n";
        check (std::abs (a.apvts.getRawParameterValue ("speed")->load() - b.apvts.getRawParameterValue ("speed")->load()) < 1e-3f, "stato non ripristinato");
        check ((int) b.apvts.getRawParameterValue ("key")->load() == 9 && (int) b.apvts.getRawParameterValue ("scale")->load() == 2, "tonalita' non ripristinata");
    }

    //------------------------------------------------------------------
    {   // schermata: alimento l'interfaccia con un andamento realistico
        TuneProcessor p; p.setPlayConfigDetails (1, 1, sr, 256); p.prepareToPlay (sr, 256);
        setP (p, "key", 0); setP (p, "scale", 1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        ed->setSize (900, 520);
        auto* te = dynamic_cast<juce::Timer*> (ed.get());
        for (int i = 0; i < 240; ++i)
        {
            const float t = (float) i / 30.0f;
            const float center = 57.0f + 2.0f * std::floor (t * 0.7f) * 1.0f;
            const float det = center + 0.35f + 0.4f * std::sin (6.28f * 5.5f * t) + 0.25f * std::sin (t * 1.3f);
            const bool voiced = std::fmod (t, 4.0f) < 3.4f;
            p.uiDetected = voiced ? det : -1.0f;
            p.uiCorrected = voiced ? std::round (center) + 0.4f * std::sin (6.28f * 5.5f * t) : -1.0f;
            p.uiTarget = voiced ? std::round (center) : -1.0f;
            te->timerCallback();
        }
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File f ("/home/claude/tune-ui.png"); f.deleteFile();
        juce::FileOutputStream fo (f);
        if (fo.openedOk()) juce::PNGImageFormat().writeImageToStream (img, fo);
    }

    std::cout << "\n" << (failures == 0 ? "TUTTI I TEST SUPERATI" : (juce::String (failures) + " TEST FALLITI")) << std::endl;
    return failures == 0 ? 0 : 1;
}
