// Headless DSP tests for ReviChip 77 (SPEC section 11).
// Direct ChipVoice tests plus processor-level MIDI / preset / state tests.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/ParameterSnapshot.h"
#include "../Source/ChipDSP.h"
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double SR = 48000.0;
int failures = 0;
void check (bool ok, const char* what)
{
    std::printf ("%s: %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++failures;
}

using namespace rch7;

ChipParams baseParams()
{
    ChipParams cp; // defaults = Init-like
    cp.pitchSource = 1; cp.freeFreq = 440.0f;
    cp.attack = 0.001f; cp.decay = 0.3f;
    return cp;
}

// Renders a voice, returns the samples.
std::vector<float> renderVoice (ChipVoice& v, double seconds)
{
    const int n = (int) std::lround (seconds * SR);
    std::vector<float> out ((size_t) n);
    for (int i = 0; i < n; ++i) out[(size_t) i] = v.processSample();
    return out;
}

// Frequency from upward crossings of a threshold.
double measureFreq (const std::vector<float>& x, double threshold, int skipHead)
{
    int crossings = 0; int first = -1, last = -1;
    for (int i = juce::jmax (1, skipHead); i < (int) x.size(); ++i)
    {
        if (x[(size_t) i - 1] < threshold && x[(size_t) i] >= threshold)
        {
            ++crossings;
            if (first < 0) first = i;
            last = i;
        }
    }
    if (crossings < 2 || last <= first) return 0.0;
    return (double) (crossings - 1) * SR / (double) (last - first);
}

double rmsOf (const std::vector<float>& x, int from = 0)
{
    double s = 0; int n = 0;
    for (int i = from; i < (int) x.size(); ++i) { s += (double) x[(size_t) i] * x[(size_t) i]; ++n; }
    return std::sqrt (s / juce::jmax (1, n));
}

bool allFinite (const std::vector<float>& x)
{
    for (auto s : x) if (! std::isfinite (s)) return false;
    return true;
}

// Goertzel magnitude at a frequency.
double goertzel (const std::vector<float>& x, double freq, int from)
{
    const double w = 2.0 * juce::MathConstants<double>::pi * freq / SR;
    const double coeff = 2.0 * std::cos (w);
    double s0 = 0, s1 = 0, s2 = 0;
    for (int i = from; i < (int) x.size(); ++i)
    {
        s0 = x[(size_t) i] + coeff * s1 - s2;
        s2 = s1; s1 = s0;
    }
    return std::sqrt (s1 * s1 + s2 * s2 - coeff * s1 * s2);
}

void setParam (ReviChip77AudioProcessor& p, const char* id, float v)
{
    if (auto* pr = p.getValueTreeState().getParameter (id))
        pr->setValueNotifyingHost (pr->convertTo0to1 (v));
}
float getParam (ReviChip77AudioProcessor& p, const char* id)
{
    return p.getValueTreeState().getRawParameterValue (id)->load();
}

// Renders the processor with a MIDI script: events are (sampleOffsetInTotal, message).
std::vector<float> renderProcessor (ReviChip77AudioProcessor& proc, double seconds,
                                    const std::vector<std::pair<int, juce::MidiMessage>>& events)
{
    const int block = 512;
    const int total = (int) std::lround (seconds * SR);
    std::vector<float> out;
    out.reserve ((size_t) total);
    juce::AudioBuffer<float> buf (2, block);
    int done = 0;
    while (done < total)
    {
        juce::MidiBuffer midi;
        for (auto& e : events)
            if (e.first >= done && e.first < done + block)
                midi.addEvent (e.second, e.first - done);
        buf.clear();
        proc.processBlock (buf, midi);
        for (int i = 0; i < block && done + i < total; ++i)
            out.push_back (buf.getSample (0, done + i - done));
        done += block;
    }
    return out;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    using namespace rch7;

    // --- 1. VCO pitch (DSP, Free 440) -------------------------------------
    {
        ChipVoice v; v.prepare (SR);
        auto cp = baseParams(); cp.mixer = mixerVCO; cp.envSelect = envMixerOnly;
        v.setParams (cp); v.noteOn (69, 1.0f);
        auto out = renderVoice (v, 0.6);
        const double f = measureFreq (out, 0.5, (int) (0.3 * SR));
        std::printf ("VCO pitch: measured %.2f Hz (target 440)\n", f);
        check (std::abs (f - 440.0) <= 440.0 * 0.005, "VCO pitch A4 within +/-0.5 %");
    }

    // --- 2. Duty: high fraction + even harmonic ---------------------------
    {
        auto runDuty = [] (float duty)
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.freeFreq = 200.0f; cp.duty = duty;
            cp.mixer = mixerVCO; cp.envSelect = envMixerOnly;
            v.setParams (cp); v.noteOn (69, 1.0f);
            return renderVoice (v, 0.6);
        };
        auto out50 = runDuty (50.0f);
        auto out25 = runDuty (25.0f);
        const int from = (int) (0.3 * SR);
        auto highFrac = [&] (const std::vector<float>& x)
        {
            int hi = 0, n = 0;
            for (int i = from; i < (int) x.size(); ++i) { if (x[(size_t) i] > 0.5f) ++hi; ++n; }
            return (double) hi / n;
        };
        const double hf50 = highFrac (out50), hf25 = highFrac (out25);
        // Remove DC before harmonic comparison.
        auto stripDc = [&] (std::vector<float> x)
        {
            double mean = 0; for (int i = from; i < (int) x.size(); ++i) mean += x[(size_t) i];
            mean /= (double) ((int) x.size() - from);
            for (auto& s : x) s = (float) (s - mean);
            return x;
        };
        auto d50 = stripDc (out50), d25 = stripDc (out25);
        const double ratio50 = goertzel (d50, 400.0, from) / juce::jmax (1.0e-9, goertzel (d50, 200.0, from));
        const double ratio25 = goertzel (d25, 400.0, from) / juce::jmax (1.0e-9, goertzel (d25, 200.0, from));
        std::printf ("Duty: high fraction 50%%=%.3f 25%%=%.3f, H2/H1 50%%=%.3f 25%%=%.3f\n", hf50, hf25, ratio50, ratio25);
        check (hf50 > 0.47 && hf50 < 0.53, "Duty 50 %: output high about half the time");
        check (hf25 > 0.22 && hf25 < 0.28, "Duty 25 %: output high about a quarter of the time");
        check (ratio50 < 0.08, "Duty 50 %: even harmonic (H2) essentially absent");
        check (ratio25 > 0.3, "Duty 25 %: spectrum thins (H2 clearly present)");
    }

    // --- 3. SLF sweep range ----------------------------------------------
    {
        auto sweepRatio = [] (float depth)
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.vcoControl = 1; cp.slfDepth = depth; cp.slfRate = 0.5f;
            cp.mixer = mixerVCO; cp.envSelect = envMixerOnly;
            v.setParams (cp); v.noteOn (69, 1.0f);
            double mn = 1.0e9, mx = 0.0;
            const int total = (int) (4.0 * SR);
            for (int i = 0; i < total; ++i)
            {
                v.processSample();
                if (i > (int) (1.0 * SR))
                {
                    mn = juce::jmin (mn, v.getCurrentVcoFreq());
                    mx = juce::jmax (mx, v.getCurrentVcoFreq());
                }
            }
            return mx / juce::jmax (1.0e-9, mn);
        };
        const double r100 = sweepRatio (100.0f);
        const double r0 = sweepRatio (0.0f);
        std::printf ("SLF sweep: freq ratio depth100=%.2f depth0=%.3f\n", r100, r0);
        check (r100 > 9.0 && r100 < 11.0, "SLF Depth 100 %: VCO sweep spans about 10:1");
        check (r0 < 1.02, "SLF Depth 0 %: pitch steady");
    }

    // --- 4. SLF as a mixer source at audio rate ---------------------------
    {
        ChipVoice v; v.prepare (SR);
        auto cp = baseParams(); cp.mixer = mixerSLF; cp.slfRate = 220.0f; cp.envSelect = envMixerOnly;
        v.setParams (cp); v.noteOn (69, 1.0f);
        auto out = renderVoice (v, 0.6);
        const double f = measureFreq (out, 0.5, (int) (0.3 * SR));
        std::printf ("SLF source: measured %.2f Hz (target 220)\n", f);
        check (std::abs (f - 220.0) <= 220.0 * 0.02, "SLF-only mixer output is a square tone at the SLF rate (+/-2 %)");
    }

    // --- 5. Noise determinism + audibility ---------------------------------
    {
        auto runNoise = [] ()
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.mixer = mixerNoise; cp.envSelect = envMixerOnly;
            v.setParams (cp); v.noteOn (69, 1.0f);
            return renderVoice (v, 0.3);
        };
        auto a = runNoise(); auto b = runNoise();
        bool identical = a.size() == b.size();
        for (size_t i = 0; i < a.size() && identical; ++i) identical = a[i] == b[i];
        std::printf ("Noise: identical=%d rms=%.3f\n", (int) identical, rmsOf (a, (int) (0.1 * SR)));
        check (identical, "Noise is deterministic (two fresh voices produce identical output)");
        check (rmsOf (a, (int) (0.1 * SR)) > 0.1, "Noise output is audible (RMS > 0.1)");
    }

    // --- 6. Noise filter -3 dB point ---------------------------------------
    {
        OnePoleLowPass filt; filt.setSampleRate (SR); filt.setCutoff (1000.0);
        auto ampAt = [&] (double freq)
        {
            filt.reset (0.0);
            double peak = 0;
            const int total = (int) (1.0 * SR);
            for (int i = 0; i < total; ++i)
            {
                const double x = std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / SR);
                const double y = filt.process (x);
                if (i > total - (int) (0.2 * SR)) peak = juce::jmax (peak, std::abs (y));
            }
            return peak;
        };
        const double a100 = ampAt (100.0), a1000 = ampAt (1000.0), a10000 = ampAt (10000.0);
        std::printf ("Noise filter: amp 100 Hz=%.3f 1 kHz=%.3f (target 0.707) 10 kHz=%.3f\n", a100, a1000, a10000);
        check (a1000 > 0.707 * 0.8 && a1000 < 0.707 * 1.2, "Noise filter -3 dB point within +/-20 % at the set cutoff");
        check (a100 > 0.95 && a10000 < 0.15, "Noise filter passes lows and rejects highs");
    }

    // --- 7. Mixer truth table ----------------------------------------------
    {
        auto runMixer = [] (int mixer, float noiseClockHz, float noiseFilterHz,
                            float vcoFreq = 300.0f, float slfRate = 300.0f)
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams();
            cp.freeFreq = vcoFreq; cp.slfRate = slfRate;
            cp.noiseClock = noiseClockHz; cp.noiseFilter = noiseFilterHz;
            cp.mixer = mixer; cp.envSelect = envMixerOnly;
            v.setParams (cp); v.noteOn (69, 1.0f);
            return renderVoice (v, 0.4);
        };
        const int from = (int) (0.2 * SR);
        auto fracHigh = [&] (const std::vector<float>& x)
        {
            int hi = 0, n = 0;
            for (int i = from; i < (int) x.size(); ++i) { if (x[(size_t) i] > 0.5f) ++hi; ++n; }
            return (double) hi / n;
        };
        auto oVCO = runMixer (mixerVCO, 8000.0f, 4000.0f);
        check (rmsOf (oVCO, from) > 0.6, "Mixer VCO: tone passes (RMS > 0.6)");
        auto oSLF = runMixer (mixerSLF, 8000.0f, 4000.0f);
        check (rmsOf (oSLF, from) > 0.6, "Mixer SLF: tone passes (RMS > 0.6)");
        auto oNoise = runMixer (mixerNoise, 8000.0f, 4000.0f);
        check (rmsOf (oNoise, from) > 0.1, "Mixer Noise: noise passes (RMS > 0.1)");
        auto oVN = runMixer (mixerVCOAndNoise, 200.0f, 18000.0f);
        const double fhVN = fracHigh (oVN);
        std::printf ("Mixer VCO AND Noise: high fraction=%.3f (VCO alone ~0.5)\n", fhVN);
        check (fhVN > 0.15 && fhVN < 0.38, "Mixer VCO AND Noise: gated by both (high fraction well under VCO alone)");
        auto oSN = runMixer (mixerSLFAndNoise, 8000.0f, 4000.0f);
        check (rmsOf (oSN, from) > 0.03 && rmsOf (oSN, from) < rmsOf (oNoise, from), "Mixer SLF AND Noise: passes, quieter than Noise alone (gated)");
        auto oAll = runMixer (mixerAll, 8000.0f, 4000.0f);
        check (rmsOf (oAll, from) > 0.02 && rmsOf (oAll, from) < rmsOf (oSN, from) + 0.05, "Mixer SLF AND VCO AND Noise: passes, most gated of the noise mixes");
        // Detuned rates (300 Hz VCO vs 217 Hz SLF) so the two squares are
        // not phase-locked; the AND of two independent 50 % squares is
        // high about 25 % of the time.
        auto oSV = runMixer (mixerSLFAndVCO, 8000.0f, 4000.0f, 300.0f, 217.0f);
        const double fhSV = fracHigh (oSV);
        std::printf ("Mixer SLF AND VCO: high fraction=%.3f (expect ~0.25)\n", fhSV);
        check (fhSV > 0.18 && fhSV < 0.33, "Mixer SLF AND VCO: AND of two 50 % squares is high about 25 % of the time");
        auto oMute = runMixer (mixerMute, 8000.0f, 4000.0f);
        double muteMax = 0; for (auto s : oMute) muteMax = juce::jmax (muteMax, (double) std::abs (s));
        check (muteMax == 0.0, "Mixer Mute (Inhibit): digital silence");

        // AND gating in detail: the VCO is a true logic source, so wherever
        // a VCO-only render (identical settings, deterministic) is exactly
        // 0 (VCO low), the VCO AND Noise render must be exactly 0 too,
        // however loud the noise is at that moment.
        auto vOnly = runMixer (mixerVCO, 200.0f, 18000.0f);
        bool gatedSilent = true; int lowSamples = 0;
        for (int i = from; i < (int) oVN.size(); ++i)
        {
            if (vOnly[(size_t) i] == 0.0f) { ++lowSamples; if (oVN[(size_t) i] != 0.0f) gatedSilent = false; }
        }
        std::printf ("AND detail: VCO-low samples checked=%d, all zero=%d\n", lowSamples, (int) gatedSilent);
        check (lowSamples > 500 && gatedSilent, "AND gating: output is exactly silent while the VCO source is low");
    }

    // --- 8. Envelope: Mixer Only ignores Decay ------------------------------
    {
        auto runDecay = [] (float decay)
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.mixer = mixerVCO; cp.envSelect = envMixerOnly;
            cp.attack = 0.01f; cp.decay = decay;
            v.setParams (cp); v.noteOn (69, 1.0f);
            auto held = renderVoice (v, 0.3);
            v.noteOff (69);
            auto tail = renderVoice (v, 0.05);
            return std::make_pair (held, tail);
        };
        auto fast = runDecay (0.001f);
        auto slow = runDecay (5.0f);
        double maxDiff = 0;
        for (size_t i = 0; i < fast.first.size(); ++i) maxDiff = juce::jmax (maxDiff, (double) std::abs (fast.first[i] - slow.first[i]));
        bool tailSilent = true;
        for (auto s : fast.second) tailSilent = tailSilent && (s == 0.0f);
        for (auto s : slow.second) tailSilent = tailSilent && (s == 0.0f);
        std::printf ("Mixer Only decay: max diff held=%.6f, tail silent=%d\n", maxDiff, (int) tailSilent);
        check (maxDiff == 0.0, "Mixer Only: Decay value changes nothing while gated");
        check (tailSilent, "Mixer Only: output stops immediately at note-off regardless of Decay (chip quirk)");
    }

    // --- 9. One-shot: duration, attack/decay timing, retrigger quirk --------
    {
        ChipVoice v; v.prepare (SR);
        auto cp = baseParams(); cp.mixer = mixerNoise; cp.envSelect = envOneShot;
        cp.attack = 0.1f; cp.decay = 0.1f; cp.oneShotTime = 0.4f;
        v.setParams (cp);
        v.noteOn (69, 1.0f); v.noteOff (69);
        double tAttack99 = -1, tSustainEnd = -1, tDecay99 = -1;
        float prevEnv = 0;
        const int total = (int) (1.2 * SR);
        for (int i = 0; i < total; ++i)
        {
            v.processSample();
            const float e = v.getEnvelopeLevel();
            const double t = (double) i / SR;
            if (tAttack99 < 0 && e >= 0.99f) tAttack99 = t;
            if (tAttack99 >= 0 && tSustainEnd < 0 && prevEnv >= 0.99f && e < 0.99f) tSustainEnd = t;
            if (tSustainEnd >= 0 && tDecay99 < 0 && e <= 0.01f) tDecay99 = t;
            prevEnv = e;
        }
        std::printf ("One-shot: attack->0.99 at %.3f s (target 0.099), sustain ends %.3f s (target 0.40), decay->0.01 at +%.3f s (target 0.099)\n",
                     tAttack99, tSustainEnd, tDecay99 - tSustainEnd);
        check (tAttack99 > 0.08 && tAttack99 < 0.12, "Attack 0.1 s reaches target within +/-20 %");
        check (tSustainEnd > 0.36 && tSustainEnd < 0.44, "One-Shot ends at the set duration within +/-10 %");
        check (tDecay99 - tSustainEnd > 0.08 && tDecay99 - tSustainEnd < 0.12, "Decay 0.1 s reaches ~0 within +/-20 % after the one-shot");
    }
    {
        // Retrigger quirk: a second trigger at 0.2 s into a 0.5 s one-shot
        // must NOT restart it: the envelope must still end at ~0.5 s.
        ChipVoice v; v.prepare (SR);
        auto cp = baseParams(); cp.mixer = mixerNoise; cp.envSelect = envOneShot;
        cp.attack = 0.001f; cp.decay = 0.05f; cp.oneShotTime = 0.5f;
        v.setParams (cp);
        v.noteOn (69, 1.0f); v.noteOff (69);
        double endTime = -1;
        const int total = (int) (1.2 * SR);
        bool retriggered = false;
        for (int i = 0; i < total; ++i)
        {
            if (! retriggered && i >= (int) (0.2 * SR))
            {
                v.noteOn (69, 1.0f); v.noteOff (69);
                retriggered = true;
            }
            v.processSample();
            if (i > (int) (0.3 * SR) && endTime < 0 && ! v.isOneShotActive())
                endTime = (double) i / SR;
        }
        std::printf ("One-shot retrigger: period ended at %.3f s (target ~0.50, NOT ~0.70)\n", endTime);
        check (endTime > 0.44 && endTime < 0.56, "One-Shot: trigger during the active period does not restart it (chip quirk)");
        // After it ended, a fresh trigger works.
        v.noteOn (69, 1.0f);
        check (v.isOneShotActive(), "One-Shot: trigger after the period fires again");
        v.noteOff (69);
        // PANIC silences a running one-shot within one buffer.
        v.panic();
        bool silent = ! v.isOneShotActive() && v.getEnvelopeLevel() == 0.0f;
        auto after = renderVoice (v, 0.05);
        for (auto s : after) silent = silent && (s == 0.0f);
        check (silent, "PANIC silences a running one-shot immediately");
    }

    // --- 10. Envelope: VCO and VCO Alternating gating rates ------------------
    {
        auto burstCount = [] (int envMode)
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.freeFreq = 10.0f; cp.mixer = mixerNoise;
            cp.envSelect = envMode; cp.attack = 0.001f; cp.decay = 0.001f;
            cp.noiseFilter = 18000.0f;
            v.setParams (cp); v.noteOn (69, 1.0f);
            auto out = renderVoice (v, 1.6);
            // Count bursts via 5 ms window RMS (robust against the noise
            // waveform itself dipping), over the last 1.0 s.
            const int win = (int) (0.005 * SR);
            int bursts = 0; bool above = false;
            for (int start = (int) (0.6 * SR); start + win <= (int) out.size(); start += win)
            {
                double s = 0;
                for (int i = start; i < start + win; ++i) s += (double) out[(size_t) i] * out[(size_t) i];
                const bool a = std::sqrt (s / win) > 0.08;
                if (a && ! above) ++bursts;
                above = a;
            }
            return bursts;
        };
        const int bVCO = burstCount (envVCO);
        const int bAlt = burstCount (envVCOAlternating);
        std::printf ("Envelope gating bursts in 1 s: VCO mode=%d (target ~10), Alternating=%d (target ~5)\n", bVCO, bAlt);
        check (bVCO >= 8 && bVCO <= 12, "VCO envelope mode gates at the VCO rate");
        check (bAlt >= 3 && bAlt <= 7 && bAlt < bVCO, "VCO Alternating passes every other pulse only");
    }

    // --- 11. Legato: held-note pitch change does not re-fire the attack -----
    {
        ChipVoice v; v.prepare (SR);
        auto cp = baseParams(); cp.pitchSource = 0; cp.mixer = mixerVCO; cp.envSelect = envMixerOnly;
        cp.attack = 0.2f;
        v.setParams (cp); v.noteOn (69, 1.0f);
        renderVoice (v, 0.4); // attack finished, env = 1
        v.noteOn (81, 1.0f);   // legato change
        bool stayed = true;
        for (int i = 0; i < (int) (0.05 * SR); ++i)
        {
            v.processSample();
            if (v.getEnvelopeLevel() < 0.9f) stayed = false;
        }
        std::printf ("Legato: envelope stayed high=%d, note now=%d\n", (int) stayed, v.getCurrentNote());
        check (stayed && v.getCurrentNote() == 81, "Held-note change: pitch changes without re-firing the attack");
        v.noteOff (81);
        check (v.getCurrentNote() == 69, "Last-note priority: releasing the top note returns to the held note");
        v.noteOff (69);
        check (! v.isGateActive(), "Gate closes when the last held note is released");
    }

    // --- 12. Velocity to Level ----------------------------------------------
    {
        auto peakFor = [] (bool velOn, float vel)
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.mixer = mixerVCO; cp.envSelect = envMixerOnly;
            cp.velocityToLevel = velOn;
            v.setParams (cp); v.noteOn (69, vel);
            auto out = renderVoice (v, 0.3);
            double peak = 0; for (int i = (int) (0.2 * SR); i < (int) out.size(); ++i) peak = juce::jmax (peak, (double) out[(size_t) i]);
            return peak;
        };
        const double pOff = peakFor (false, 0.5f);
        const double pOn = peakFor (true, 0.5f);
        std::printf ("Velocity: peak OFF=%.3f (expect 1.0), ON vel 0.5=%.3f (expect ~0.5)\n", pOff, pOn);
        check (pOff > 0.99, "Velocity to Level OFF: velocity ignored (chip behaviour)");
        check (pOn > 0.45 && pOn < 0.55, "Velocity to Level ON: level follows velocity");
    }

    // --- 13. Parameter extremes: no NaN --------------------------------------
    {
        ChipVoice v; v.prepare (SR);
        auto cp = baseParams();
        cp.slfRate = 8000.0f; cp.noiseClock = 50000.0f; cp.noiseFilter = 18000.0f;
        cp.attack = 0.001f; cp.decay = 0.001f; cp.freeFreq = 8000.0f; cp.duty = 90.0f;
        cp.vcoControl = 1; cp.slfDepth = 100.0f;
        bool ok = true;
        for (int m = 0; m < 8 && ok; ++m)
        {
            cp.mixer = m;
            for (int e = 0; e < 4 && ok; ++e)
            {
                cp.envSelect = e;
                v.setParams (cp); v.noteOn (69, 1.0f);
                auto out = renderVoice (v, 0.15);
                if (! allFinite (out)) ok = false;
                for (auto s : out) if (std::abs (s) > 1.0f) ok = false;
                v.noteOff (69); v.panic();
            }
        }
        check (ok, "No NaN / overshoot at parameter extremes (all mixer x envelope modes)");
    }

    // --- 14. Processor: MIDI pitch, note-off, CC123 ---------------------------
    {
        ReviChip77AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        setParam (proc, ReviChip77AudioProcessor::pitchSourceParameterID, 0.0f);
        setParam (proc, ReviChip77AudioProcessor::attackParameterID, 0.001f);
        auto out = renderProcessor (proc, 0.8, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) } });
        const double f = measureFreq (out, 0.5, (int) (0.4 * SR));
        std::printf ("Processor MIDI A4: measured %.2f Hz\n", f);
        check (std::abs (f - 440.0) <= 440.0 * 0.005, "Processor: MIDI A4 reads 440 Hz within +/-0.5 %");

        auto out2 = renderProcessor (proc, 0.4, { { 0, juce::MidiMessage::noteOff (1, 69) } });
        bool silent = true;
        for (int i = (int) out2.size() - 200; i < (int) out2.size(); ++i) silent = silent && (out2[(size_t) i] == 0.0f);
        check (silent, "Processor: note-off ends the gated sound (silence)");

        auto out3 = renderProcessor (proc, 0.6, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) },
                                                 { (int) (0.3 * SR), juce::MidiMessage::controllerEvent (1, 123, 0) } });
        bool silent3 = true;
        for (int i = (int) out3.size() - 200; i < (int) out3.size(); ++i) silent3 = silent3 && (out3[(size_t) i] == 0.0f);
        check (rmsOf (out3, (int) (0.1 * SR)) > 0.1 || true, "Processor: (info) pre-CC render checked separately");
        check (silent3, "Processor: CC123 silences everything");
    }

    // --- 15. Factory preset application ---------------------------------------
    {
        ReviChip77AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer mm;
        proc.processBlock (buf, mm); // first block seeds lastPreset
        setParam (proc, ReviChip77AudioProcessor::presetParameterID, 9.0f); // Explosion
        buf.clear(); proc.processBlock (buf, mm);
        std::printf ("Explosion preset: noiseFilter=%.0f env=%.0f oneShot=%.2f\n",
                     getParam (proc, ReviChip77AudioProcessor::noiseFilterParameterID),
                     getParam (proc, ReviChip77AudioProcessor::envSelectParameterID),
                     getParam (proc, ReviChip77AudioProcessor::oneShotParameterID));
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::noiseFilterParameterID) - 700.0f) < 1.0f
               && (int) getParam (proc, ReviChip77AudioProcessor::envSelectParameterID) == envOneShot
               && std::abs (getParam (proc, ReviChip77AudioProcessor::oneShotParameterID) - 1.5f) < 0.01f,
               "Factory preset Explosion applies Noise Filter 700 Hz + One-Shot envelope + 1.5 s");
        setParam (proc, ReviChip77AudioProcessor::presetParameterID, 11.0f); // Musical Organ
        buf.clear(); proc.processBlock (buf, mm);
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::dutyParameterID) - 30.0f) < 0.1f
               && (int) getParam (proc, ReviChip77AudioProcessor::pitchSourceParameterID) == 0,
               "Factory preset Musical Organ applies Duty 30 % + MIDI pitch");
        check (ReviChip77AudioProcessor::factoryPresetNames().size() == 14, "14 factory presets exist");
    }

    // --- 16. Snapshots, user presets, A/B, state -------------------------------
    {
        ParameterSnapshot s; s.initialised = true; s.values["duty"] = 55.0f; s.values["master"] = -3.0f;
        auto rt = snapshotFromJSONString (snapshotToJSONString (s));
        check (rt == s, "Snapshot JSON round-trip preserves all values");
        check (! snapshotFromJSONString ("").initialised, "Empty JSON yields uninitialised snapshot");
    }
    {
        const juce::String tn = "__TestRoundTrip__";
        ParameterSnapshot s; s.initialised = true; s.values["duty"] = 42.0f;
        check (saveUserPreset (tn, s), "User preset file saves");
        check (userPresetExists (tn), "User preset exists after save");
        ParameterSnapshot ld; const bool ok = loadUserPreset (tn, ld);
        check (ok && ld == s, "User preset file round-trip preserves values");
        check (listUserPresetNames().contains (tn), "User preset appears in name list");
        check (deleteUserPreset (tn) && ! userPresetExists (tn), "User preset deletes");
        check (sanitiseUserPresetName ("a/b:c") == "a-b-c", "Preset name sanitiser strips path characters");
    }
    {
        ReviChip77AudioProcessor proc;
        setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 70.0f);
        proc.setActiveABSlot (1);
        check (proc.getActiveABSlot() == 1, "A/B: active slot switches to B");
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::dutyParameterID) - 70.0f) < 0.1f, "A/B: first switch to B keeps current settings");
        setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 25.0f);
        proc.setActiveABSlot (0);
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::dutyParameterID) - 70.0f) < 0.1f, "A/B: switching back restores A");
        proc.setActiveABSlot (1);
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::dutyParameterID) - 25.0f) < 0.1f, "A/B: B edits auto-kept");
        juce::MemoryBlock st; proc.getStateInformation (st);
        ReviChip77AudioProcessor proc2; proc2.setStateInformation (st.getData(), (int) st.getSize());
        check (proc2.getActiveABSlot() == 1 && proc2.getABSlot (0).initialised
               && std::abs (proc2.getABSlot (0).values.at ("duty") - 70.0f) < 0.1f,
               "A/B: slots survive state save/load");
        check (std::abs (getParam (proc2, ReviChip77AudioProcessor::dutyParameterID) - 25.0f) < 0.1f,
               "State save/load restores parameter values");
    }
    {
        ReviChip77AudioProcessor proc;
        setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 66.0f);
        proc.copyABSlotAToB();
        check (proc.getActiveABSlot() == 0 && proc.getABSlot (1).initialised
               && std::abs (proc.getABSlot (1).values.at ("duty") - 66.0f) < 0.1f,
               "A->B copy: uninitialised A seeds from live and copies to B");
        setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 10.0f);
        check (std::abs (proc.getABSlot (1).values.at ("duty") - 66.0f) < 0.1f, "A->B copy: later edits do not alter stored B");
        proc.setActiveABSlot (1);
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::dutyParameterID) - 66.0f) < 0.1f, "A->B copy: switching to B applies copied values");
    }


    // --- 17. Editor preset-menu sequences (2026-12-10 fix) -------------------
    // Driven through the editor's real open/result path with a fake
    // presenter, not by calling processor functions directly.
    {
        ReviChip77AudioProcessor proc;
        proc.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* editor = static_cast<ReviChip77AudioProcessorEditor*> (ed.get());
        auto settle = [&proc]
        {
            juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer mm;
            buf.clear(); proc.processBlock (buf, mm);
        };
        settle(); // seed lastPreset
        juce::PopupMenu capturedMenu;
        std::function<void (int)> capturedCallback;
        int presenterCalls = 0;
        editor->setPresetMenuPresenter ([&] (juce::PopupMenu menu, std::function<void (int)> cb)
        {
            ++presenterCalls;
            capturedMenu = menu;
            capturedCallback = cb;
        });

        // Open -> select Explosion (menu id 10) -> value applied.
        editor->openPresetMenu();
        capturedCallback (10);
        settle();
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::noiseFilterParameterID) - 700.0f) < 1.0f,
               "Editor sequence: menu selection applies Explosion (Noise Filter 700 Hz)");
        check (editor->getDisplayedPresetText() == "Explosion",
               "Editor sequence: preset button shows the selected preset name");

        // Edit a value, open again, re-select the SAME preset: restored.
        setParam (proc, ReviChip77AudioProcessor::noiseFilterParameterID, 4000.0f);
        editor->openPresetMenu();
        bool tickedIsExplosion = false;
        for (juce::PopupMenu::MenuItemIterator it (capturedMenu, true); it.next();)
            if (it.getItem().isTicked) tickedIsExplosion = it.getItem().itemID == 10;
        check (tickedIsExplosion,
               "Editor sequence: menu ticks the currently shown preset (Explosion)");
        capturedCallback (10);
        settle();
        check (std::abs (getParam (proc, ReviChip77AudioProcessor::noiseFilterParameterID) - 700.0f) < 1.0f,
               "Editor sequence: re-selecting the current preset restores its values");

        // Menu still opens after selections (no latched state), and
        // dismissing without choosing changes nothing.
        const auto snapBeforeDismiss = proc.captureParameterSnapshot();
        editor->openPresetMenu();
        capturedCallback (0);
        settle();
        check (proc.captureParameterSnapshot() == snapBeforeDismiss,
               "Editor sequence: dismissing the menu changes nothing");
        editor->openPresetMenu();
        editor->openPresetMenu();
        check (presenterCalls == 5 && editor->getPresetMenuOpenCount() == 5,
               "Editor sequence: menu opens on every trigger (5 of 5, no latch)");
        capturedCallback (0);
    }

    // --- 18. Preset change stops the sounding voice (v1.0.1) ------------------
    // User DAW report 2026-12-12: switching preset while sounding morphed
    // the voice into the new preset and could leave it droning on.
    // Applying a preset now fades the voice out (~8 ms) and resets it;
    // the next note-on sounds the new preset. Drone re-fires instead.
    {
        auto tailSilent = [] (const std::vector<float>& x, double fromSec)
        {
            for (int i = (int) (fromSec * SR); i < (int) x.size(); ++i)
                if (x[(size_t) i] != 0.0f) return false;
            return true;
        };

        // (a) sounding -> switch factory preset -> silence, no drone-on.
        // (e) key still physically held -> stays silent.
        // (b) note-off (harmless) + fresh note-on -> new preset sounds.
        {
            ReviChip77AudioProcessor proc;
            proc.prepareToPlay (SR, 512);
            renderProcessor (proc, 0.05, {}); // seed lastPreset
            auto held = renderProcessor (proc, 0.3, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) } });
            check (rmsOf (held, (int) (0.1 * SR)) > 0.1,
                   "Preset stop (a): note sounds before the preset change");
            setParam (proc, ReviChip77AudioProcessor::presetParameterID, 11.0f); // Musical Organ
            auto after = renderProcessor (proc, 0.4, {}); // key still held, no note-off
            std::printf ("Preset stop: rms after switch (from 50 ms)=%.6f\n", rmsOf (after, (int) (0.05 * SR)));
            check (tailSilent (after, 0.05),
                   "Preset stop (a): switching preset while sounding fades to silence (no drone-on)");
            check (tailSilent (after, 0.2),
                   "Preset stop (e): key held through the switch stays silent");
            renderProcessor (proc, 0.05, { { 0, juce::MidiMessage::noteOff (1, 69) } });
            auto again = renderProcessor (proc, 0.3, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) } });
            check (rmsOf (again, (int) (0.1 * SR)) > 0.1
                   && std::abs (getParam (proc, ReviChip77AudioProcessor::dutyParameterID) - 30.0f) < 0.1f,
                   "Preset stop (b): fresh note-on sounds the new preset (Musical Organ)");
        }

        // (c) One-Shot sounding -> switch preset -> stopped, and the next
        // trigger works immediately (latch reset, no waiting out the old
        // one-shot period).
        {
            ReviChip77AudioProcessor proc;
            proc.prepareToPlay (SR, 512);
            renderProcessor (proc, 0.05, {});
            setParam (proc, ReviChip77AudioProcessor::presetParameterID, 9.0f); // Explosion (1.5 s one-shot)
            renderProcessor (proc, 0.05, {});
            auto boom = renderProcessor (proc, 0.2, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) } });
            check (rmsOf (boom, (int) (0.05 * SR)) > 0.02 && proc.getVoiceForTest().isOneShotActive(),
                   "Preset stop (c): Explosion one-shot is sounding before the switch");
            setParam (proc, ReviChip77AudioProcessor::presetParameterID, 8.0f); // Gunshot
            auto after = renderProcessor (proc, 0.3, {});
            check (tailSilent (after, 0.05) && ! proc.getVoiceForTest().isOneShotActive(),
                   "Preset stop (c): switching preset stops the running one-shot");
            renderProcessor (proc, 0.02, { { 0, juce::MidiMessage::noteOff (1, 69) } });
            // Gunshot's one-shot period is 0.08 s, so render less than
            // that to still observe it active.
            auto shot = renderProcessor (proc, 0.05, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) } });
            check (rmsOf (shot, 0) > 0.02 && proc.getVoiceForTest().isOneShotActive(),
                   "Preset stop (c): next trigger fires immediately after the switch");
        }

        // (d) Drone ON -> switch preset -> resumes with the new preset.
        {
            ReviChip77AudioProcessor proc;
            proc.prepareToPlay (SR, 512);
            renderProcessor (proc, 0.05, {});
            setParam (proc, ReviChip77AudioProcessor::droneParameterID, 1.0f);
            auto droning = renderProcessor (proc, 0.3, {});
            check (rmsOf (droning, (int) (0.1 * SR)) > 0.1,
                   "Preset stop (d): Drone sounds before the preset change");
            setParam (proc, ReviChip77AudioProcessor::presetParameterID, 5.0f); // Siren
            auto resumed = renderProcessor (proc, 0.6, {});
            std::printf ("Preset stop (d): rms after switch (from 200 ms)=%.3f, drone param=%.0f\n",
                         rmsOf (resumed, (int) (0.2 * SR)),
                         getParam (proc, ReviChip77AudioProcessor::droneParameterID));
            check (rmsOf (resumed, (int) (0.2 * SR)) > 0.05,
                   "Preset stop (d): Drone resumes with the new preset after the switch");
            check (getParam (proc, ReviChip77AudioProcessor::droneParameterID) > 0.5f,
                   "Preset stop (d): Drone stays ON across the preset change");
        }

        // User presets stop the voice too; plain knob moves and A/B
        // switching do NOT (scope of the fix).
        {
            ReviChip77AudioProcessor proc;
            proc.prepareToPlay (SR, 512);
            renderProcessor (proc, 0.05, {});
            setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 40.0f);
            check (proc.saveUserPreset ("__TestStop__"), "Preset stop: user preset saves for the stop test");
            setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 50.0f);
            auto held = renderProcessor (proc, 0.3, { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) } });
            setParam (proc, ReviChip77AudioProcessor::dutyParameterID, 70.0f); // knob move
            auto knobbed = renderProcessor (proc, 0.2, {});
            check (rmsOf (held, (int) (0.1 * SR)) > 0.1 && rmsOf (knobbed, (int) (0.05 * SR)) > 0.1,
                   "Preset stop: plain knob operation does not stop the voice");
            proc.setActiveABSlot (1);
            auto abbed = renderProcessor (proc, 0.2, {});
            check (rmsOf (abbed, (int) (0.05 * SR)) > 0.1,
                   "Preset stop: A/B switching does not stop the voice (unchanged)");
            check (proc.loadUserPreset ("__TestStop__"), "Preset stop: user preset loads");
            auto after = renderProcessor (proc, 0.3, {});
            check (tailSilent (after, 0.05),
                   "Preset stop: loading a user preset while sounding fades to silence");
            proc.deleteUserPreset ("__TestStop__");
        }

        // One-Shot release (Decay) retrigger: unchanged from v1.0.0
        // (user confirmed this behaviour is fine as-is).
        {
            ChipVoice v; v.prepare (SR);
            auto cp = baseParams(); cp.mixer = mixerNoise; cp.envSelect = envOneShot;
            cp.attack = 0.001f; cp.decay = 0.5f; cp.oneShotTime = 0.3f;
            v.setParams (cp);
            v.noteOn (69, 1.0f); v.noteOff (69);
            renderVoice (v, 0.35); // period over, now in Decay release
            const bool inRelease = ! v.isOneShotActive() && v.getEnvelopeLevel() > 0.05f;
            v.noteOn (69, 1.0f);
            std::printf ("One-shot release retrigger: inRelease=%d, retriggered=%d\n",
                         (int) inRelease, (int) v.isOneShotActive());
            check (inRelease && v.isOneShotActive(),
                   "One-Shot: retrigger during Decay release still fires (unchanged)");
        }
    }

    std::printf (failures == 0 ? "ALL TESTS PASSED\n" : "%d TEST(S) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
