#pragma once
#include <JuceHeader.h>
#include <cmath>

//==============================================================================
// ReviChip 77 - header-only model of the SN76477 "Complex Sound Generator",
// written from the TI datasheet (see SPEC.md sections 3-6). No third-party
// emulation code is used.
//
// Signal representation: the three sources are UNIPOLAR logic-level signals
// (0..1) up to and including the mixer and the envelope, exactly as on the
// chip. The mixer is a logical AND (a product of the selected unipolar
// sources), NOT a summing mixer. The output stage keeps that unipolar
// logic-level signal (0..1, scaled by the envelope level, the note level
// and the master gain), exactly like the chip's own output pin: a low
// logic level is true silence, which is what makes the AND gating and
// the closed-gate silence in SPEC section 11 hold. (A 2*x-1 bipolar
// mapping would put every low period on the negative rail instead.)
//
// Chip quirks kept on purpose (SPEC 3.5 / 3.6):
//  - Mixer Only envelope mode: the Decay control has NO effect; the output
//    stops when the gate closes.
//  - One-Shot mode: a new trigger is ignored until the current one-shot
//    period has elapsed, even if the note was released earlier.
//  - VCO / VCO Alternating envelope modes: the attack re-ramps on each
//    (or every other) VCO positive edge, decay starts on each falling edge.
namespace rch7
{

// Mixer selections, in APVTS choice order (datasheet truth table, SPEC 3.4).
enum MixerMode
{
    mixerVCO = 0,        // C B A = 0 0 0
    mixerSLF,            // 0 0 1
    mixerNoise,          // 0 1 0
    mixerVCOAndNoise,    // 0 1 1
    mixerSLFAndNoise,    // 1 0 0
    mixerAll,            // 1 0 1  SLF AND VCO AND Noise
    mixerSLFAndVCO,      // 1 1 0
    mixerMute            // 1 1 1  Inhibit
};

// Envelope selections, in APVTS choice order (datasheet pins 1 / 28).
enum EnvelopeMode
{
    envVCO = 0,          // 0 0
    envMixerOnly,        // 0 1
    envOneShot,          // 1 0
    envVCOAlternating    // 1 1
};

inline juce::StringArray mixerNames()
{
    return { "VCO", "SLF", "Noise", "VCO AND Noise", "SLF AND Noise",
             "SLF AND VCO AND Noise", "SLF AND VCO", "Mute" };
}

inline juce::StringArray envelopeNames()
{
    return { "VCO", "Mixer Only", "One-Shot", "VCO Alternating" };
}

// Modulation wheel (CC1) destinations, in APVTS choice order (v1.1.0,
// user request 2026-12-12). The wheel only ever ADDS to the knob /
// preset setting: at wheel 0 the sound is exactly the preset sound.
enum ModWheelDestination
{
    mwOff = 0,
    mwSlfRate,       // SLF rate x1 .. x16 (log), clamped to 8 kHz
    mwSlfDepth,      // sweep depth raised towards 100 % (see processSample)
    mwDuty,          // duty pulled from its setting towards 10 %
    mwNoiseFilter    // noise filter cutoff opened towards 18 kHz (log)
};

inline juce::StringArray modWheelDestinationNames()
{
    return { "Off", "SLF Rate", "SLF Depth", "VCO Duty", "Noise Filter" };
}

//==============================================================================
// One-pole low-pass for the noise path. Exposed separately so the test
// harness can measure its -3 dB point directly with sine waves.
struct OnePoleLowPass
{
    void setSampleRate (double sr) noexcept { sampleRate = sr > 0.0 ? sr : 44100.0; updateCoeff(); }
    void setCutoff (double hz) noexcept { cutoff = juce::jlimit (10.0, 40000.0, hz); updateCoeff(); }
    double getCutoff() const noexcept { return cutoff; }
    void reset (double v = 0.0) noexcept { state = v; }

    double process (double x) noexcept
    {
        state += coeff * (x - state);
        if (std::abs (state) < 1.0e-20) state = 0.0; // denormal flush
        return state;
    }

private:
    void updateCoeff() noexcept
    {
        coeff = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * cutoff / sampleRate);
    }
    double sampleRate = 44100.0, cutoff = 4000.0, coeff = 0.5, state = 0.0;
};

//==============================================================================
struct ChipParams
{
    int   pitchSource = 0;        // 0 = MIDI, 1 = Free
    float freeFreq = 440.0f;      // Hz (Free mode)
    float duty = 50.0f;           // % (10..90)
    int   vcoControl = 0;         // 0 = External, 1 = SLF
    float slfDepth = 100.0f;      // % (0..100)
    float slfRate = 2.0f;         // Hz
    float noiseClock = 8000.0f;   // Hz
    float noiseFilter = 4000.0f;  // Hz
    int   mixer = mixerVCO;
    int   envSelect = envMixerOnly;
    float attack = 0.005f;        // s
    float decay = 0.3f;           // s
    float oneShotTime = 0.5f;     // s
    bool  drone = false;
    bool  velocityToLevel = false;
    float masterDb = 0.0f;
    int   modWheelDest = mwSlfRate; // ModWheelDestination (v1.1.0)
    // Fixed output trim (v1.1.0, user request 2026-12-12): the raw
    // unipolar logic-level output was too hot (the user ran the DAW
    // input at -16 dB), so the output stage carries a permanent
    // -16 dB offset on top of Master. Master 0 dB therefore peaks
    // at about 0.158. A field (not a constant) so tests can render
    // the pre-v1.1.0 unity reference with 0.
    float outputTrimDb = -16.0f;
};

//==============================================================================
class ChipVoice
{
public:
    void prepare (double sr) noexcept
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        noiseFilter.setSampleRate (sampleRate);
        reset();
    }

    void reset() noexcept
    {
        slfPhase = 0.0; vcoPhase = 0.0;
        lfsr = 0x1ACE1u; noiseClockPhase = 0.0; noiseBit = 0.0;
        noiseFilter.reset (0.0);
        heldNotes.clear();
        gateActive = false; noteLevel = 1.0f;
        envLevel = 0.0f; envPhase = EnvPhase::idle;
        oneShotRemaining = 0.0; triggerPulseRemaining = 0.0;
        presetFadeRemaining = 0.0; presetFadeTotal = 1.0; presetRestartDrone = false;
        prevVcoLogic = false; vcoPulseCount = 0; altPassPulse = false;
        pitchBendSemitones = 0.0; currentNote = 69; currentFreqHz = 440.0;
        smoothedFreq = 440.0; smoothedDuty = 0.5; smoothedSlfRate = 2.0;
        smoothedNoiseClock = 8000.0; smoothedNoiseFilter = 4000.0;
        smoothedSlfDepth = 1.0;
        smoothedMaster = std::pow (10.0, ((double) params.masterDb + params.outputTrimDb) / 20.0);
        modWheelTarget = 0.0; smoothedModWheel = 0.0;
        sustainPedal = false;
        effectiveSlfRate = params.slfRate; effectiveDuty = params.duty;
        effectiveNoiseFilter = params.noiseFilter; effectiveSweepDepth = 0.0;
    }

    // --- Gate control (message-side of the audio thread) --------------------
    // Note-on while the gate is already active (legato note change) changes
    // only the pitch: the chip has no separate retrigger input.
    void noteOn (int midiNote, float velocity) noexcept
    {
        // A fresh note during the preset-change fade completes the stop
        // first, so the new note sounds the new preset immediately and
        // is not erased by the fade-end reset.
        if (presetFadeRemaining > 0.0)
            finishPresetStop();
        // Remove any earlier occurrence so the stack stays last-note-first.
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), midiNote), heldNotes.end());
        heldNotes.push_back (midiNote);
        currentNote = midiNote;
        if (params.velocityToLevel)
            noteLevel = juce::jlimit (0.0f, 1.0f, velocity);
        else
            noteLevel = 1.0f;

        if (! gateActive)
        {
            gateActive = true;
            startGate();
        }
        else if (params.envSelect == envOneShot)
        {
            // A held-gate note change in One-Shot mode is a fresh trigger
            // attempt; startGate() itself enforces the retrigger block.
            startGate();
        }
    }

    void noteOff (int midiNote) noexcept
    {
        heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), midiNote), heldNotes.end());
        if (! heldNotes.empty())
        {
            currentNote = heldNotes.back();
            return;
        }
        // Sustain pedal (CC64, v1.1.0): while held, the gate stays
        // open after the last note-off; releasing the pedal closes
        // it (setSustainPedal). One-Shot mode is unaffected either
        // way: a running one-shot ends on its own schedule.
        if (! params.drone && ! sustainPedal)
            gateActive = false;
        // In One-Shot mode the running one-shot is NOT cut by note-off;
        // it ends when its own period elapses (see startGate()).
    }

    void setSustainPedal (bool down) noexcept
    {
        sustainPedal = down;
        if (! down && heldNotes.empty() && ! params.drone)
            gateActive = false;
    }
    bool isSustainPedalDown() const noexcept { return sustainPedal; }

    // Modulation wheel (CC1, v1.1.0). Performance control only: the
    // position is never saved in presets or state, and starts at 0.
    // Smoothed over ~25 ms in processSample() against zipper noise.
    void setModWheel (float value01) noexcept
    {
        modWheelTarget = juce::jlimit (0.0, 1.0, (double) value01);
    }
    void resetModWheel() noexcept { modWheelTarget = 0.0; smoothedModWheel = 0.0; }
    double getSmoothedModWheel() const noexcept { return smoothedModWheel; }
    // Effective (wheel-applied) values from the last rendered sample,
    // exposed for tests.
    double getEffectiveSlfRate() const noexcept { return effectiveSlfRate; }
    double getEffectiveDuty() const noexcept { return effectiveDuty; }
    double getEffectiveNoiseFilter() const noexcept { return effectiveNoiseFilter; }
    double getEffectiveSweepDepth() const noexcept { return effectiveSweepDepth; }

    void setDrone (bool shouldDrone) noexcept
    {
        const bool was = params.drone;
        params.drone = shouldDrone;
        if (shouldDrone && ! was && ! gateActive)
        {
            gateActive = true;
            startGate();
        }
        else if (! shouldDrone && was && heldNotes.empty() && ! sustainPedal)
        {
            gateActive = false;
        }
    }

    bool isDroneOn() const noexcept { return params.drone; }

    // GUI Trigger button: fires the one-shot in One-Shot mode; in gated
    // modes it pulses the gate for 0.3 s so sounds can be auditioned
    // without a keyboard (unless notes / drone already hold the gate).
    void trigger() noexcept
    {
        if (presetFadeRemaining > 0.0)
            finishPresetStop();
        if (params.envSelect == envOneShot)
        {
            startGate();
            return;
        }
        if (! gateActive)
        {
            gateActive = true;
            startGate();
            triggerPulseRemaining = 0.3;
        }
    }

    void panic() noexcept
    {
        heldNotes.clear();
        sustainPedal = false; // a stuck pedal must not re-hold the gate
        gateActive = false;
        oneShotRemaining = 0.0;
        triggerPulseRemaining = 0.0;
        envLevel = 0.0f;
        envPhase = EnvPhase::idle;
        presetFadeRemaining = 0.0;
        presetRestartDrone = false;
    }

    // Preset change while sounding (v1.0.1, user DAW report 2026-12-12):
    // applying a preset must not morph the sounding voice into the new
    // preset and leave it droning on. The voice is faded out over ~8 ms
    // (click prevention), then gate / one-shot latch / envelope / held
    // notes are reset, so the next note-on (or Trigger) starts the new
    // preset from the beginning. A physically held key stays silent
    // until it is re-struck; its later note-off is harmless. If the
    // voice is already silent the reset happens immediately (no fade
    // needed, and no brief blip from the new parameters). With
    // restartDrone the gate is re-fired after the fade so a droning
    // sound resumes with the new preset from its attack.
    void stopForPresetChange (bool restartDrone) noexcept
    {
        presetRestartDrone = restartDrone;
        if (envLevel <= 0.0f)
        {
            finishPresetStop();
            return;
        }
        presetFadeTotal = presetFadeRemaining = juce::jmax (1.0, 0.008 * sampleRate);
    }

    bool isPresetFadeActive() const noexcept { return presetFadeRemaining > 0.0; }

    void allNotesOff() noexcept { panic(); }

    void setPitchBend (int wheelValue) noexcept
    {
        pitchBendSemitones = ((double) wheelValue - 8192.0) / 8192.0 * 2.0; // +/-2 st
    }

    void setParams (const ChipParams& newParams) noexcept
    {
        const bool oldDrone = params.drone;
        params = newParams;
        if (newParams.drone && ! oldDrone && ! gateActive)
        {
            gateActive = true;
            startGate();
        }
        else if (! newParams.drone && oldDrone && heldNotes.empty() && ! sustainPedal)
        {
            gateActive = false;
        }
    }

    const ChipParams& getParams() const noexcept { return params; }
    bool isGateActive() const noexcept { return gateActive; }
    bool isOneShotActive() const noexcept { return oneShotRemaining > 0.0; }
    float getEnvelopeLevel() const noexcept { return envLevel; }
    double getCurrentVcoFreq() const noexcept { return currentFreqHz; }
    int getCurrentNote() const noexcept { return currentNote; }

    // --- Audio ---------------------------------------------------------------
    float processSample() noexcept
    {
        // Modulation wheel smoothing (~25 ms one-pole, v1.1.0).
        const double wheelSm = 1.0 - std::exp (-1.0 / (0.025 * sampleRate));
        smoothedModWheel += (modWheelTarget - smoothedModWheel) * wheelSm;
        const double wheel = smoothedModWheel;

        // Effective (wheel-applied) targets. At wheel 0 every target
        // equals the knob / preset value, so the preset sound is
        // unchanged; the wheel only adds on top.
        effectiveSlfRate = params.modWheelDest == mwSlfRate
            ? juce::jmin (8000.0, (double) params.slfRate * std::pow (16.0, wheel))
            : (double) params.slfRate;
        effectiveDuty = params.modWheelDest == mwDuty
            ? (double) params.duty + wheel * (10.0 - (double) params.duty)
            : (double) params.duty;
        effectiveNoiseFilter = params.modWheelDest == mwNoiseFilter
            ? std::exp (std::log ((double) params.noiseFilter)
                        + wheel * (std::log (18000.0) - std::log ((double) params.noiseFilter)))
            : (double) params.noiseFilter;
        // Sweep depth actually applied to the VCO. Base depth is the
        // Depth knob when VCO Control is SLF, and 0 when External
        // (no SLF routing). With the wheel routed to SLF Depth the
        // depth is raised from that base towards 100 %: in SLF mode
        // that is depth + wheel * (100 - depth) (no effect at depth
        // 100 %, by design), and in External mode the wheel brings
        // the SLF triangle in from nothing, for vibrato-like use.
        const double baseSweep = params.vcoControl == 1 ? (double) params.slfDepth / 100.0 : 0.0;
        effectiveSweepDepth = params.modWheelDest == mwSlfDepth
            ? baseSweep + wheel * (1.0 - baseSweep)
            : baseSweep;

        // Parameter smoothing (one-pole, ~5 ms; freq / rates in log domain).
        const double sm = 1.0 - std::exp (-1.0 / (0.005 * sampleRate));
        smoothedSlfRate     = smoothLog (smoothedSlfRate, effectiveSlfRate, sm);
        smoothedNoiseClock  = smoothLog (smoothedNoiseClock, params.noiseClock, sm);
        smoothedNoiseFilter = smoothLog (smoothedNoiseFilter, effectiveNoiseFilter, sm);
        smoothedDuty += (effectiveDuty / 100.0 - smoothedDuty) * sm;
        smoothedSlfDepth += (effectiveSweepDepth - smoothedSlfDepth) * sm;
        smoothedMaster += (std::pow (10.0, ((double) params.masterDb + params.outputTrimDb) / 20.0)
                           - smoothedMaster) * sm;

        // --- SLF: square to the mixer, triangle to the VCO control. ---
        slfPhase += smoothedSlfRate / sampleRate;
        if (slfPhase >= 1.0) slfPhase -= std::floor (slfPhase);
        const double slfLogic = slfPhase < 0.5 ? 1.0 : 0.0;
        const double slfTri = slfPhase < 0.5 ? (slfPhase * 4.0 - 1.0) : (3.0 - slfPhase * 4.0);

        // --- VCO pitch ---
        double baseFreq = params.pitchSource == 1
            ? (double) params.freeFreq
            : juce::MidiMessage::getMidiNoteInHertz (currentNote) * std::exp2 (pitchBendSemitones / 12.0);
        baseFreq = juce::jlimit (1.0, 20000.0, baseFreq);
        smoothedFreq = smoothLog (smoothedFreq, baseFreq, sm);

        double freq = smoothedFreq;
        // SLF triangle sweeps the VCO over up to about 10:1 at depth
        // 100 % (geometric centre on the base frequency: x/div
        // sqrt(10)). smoothedSlfDepth is the effective sweep depth:
        // 0 in External mode unless the mod wheel is routed to
        // SLF Depth and raised (v1.1.0).
        if (smoothedSlfDepth > 0.0)
            freq *= std::pow (10.0, 0.5 * smoothedSlfDepth * slfTri);
        freq = juce::jlimit (0.5, 40000.0, freq);
        currentFreqHz = freq;

        vcoPhase += freq / sampleRate;
        if (vcoPhase >= 1.0) vcoPhase -= std::floor (vcoPhase);
        const bool vcoHigh = vcoPhase < smoothedDuty;
        const double vcoLogic = vcoHigh ? 1.0 : 0.0;

        // --- Noise: deterministic LFSR clocked by the noise clock. ---
        noiseClockPhase += smoothedNoiseClock / sampleRate;
        while (noiseClockPhase >= 1.0)
        {
            noiseClockPhase -= 1.0;
            // 17-bit LFSR, polynomial x^17 + x^14 + 1, fixed seed.
            const unsigned feedback = ((lfsr >> 16) ^ (lfsr >> 13)) & 1u;
            lfsr = ((lfsr << 1) & 0x1FFFFu) | feedback;
            if (lfsr == 0) lfsr = 0x1ACE1u;
            noiseBit = (double) (lfsr & 1u);
        }
        noiseFilter.setCutoff (smoothedNoiseFilter);
        const double noiseFiltered = noiseFilter.process (noiseBit); // unipolar 0..1

        // --- Logic mixer (AND = product of the selected unipolar sources). ---
        double mix = 0.0;
        switch (params.mixer)
        {
            case mixerVCO:             mix = vcoLogic; break;
            case mixerSLF:             mix = slfLogic; break;
            case mixerNoise:           mix = noiseFiltered; break;
            case mixerVCOAndNoise:     mix = vcoLogic * noiseFiltered; break;
            case mixerSLFAndNoise:     mix = slfLogic * noiseFiltered; break;
            case mixerAll:             mix = slfLogic * vcoLogic * noiseFiltered; break;
            case mixerSLFAndVCO:       mix = slfLogic * vcoLogic; break;
            case mixerMute: default:   mix = 0.0; break;
        }

        updateEnvelope (vcoHigh);

        // --- Output stage: unipolar logic level x envelope x level x master. ---
        double out = mix * (double) envLevel * (double) noteLevel * smoothedMaster;
        if (presetFadeRemaining > 0.0)
        {
            out *= presetFadeRemaining / presetFadeTotal;
            if (--presetFadeRemaining <= 0.0)
                finishPresetStop();
        }
        out = juce::jlimit (-1.0, 1.0, out); // 0 dBFS ceiling (SPEC 3.7)
        if (std::abs (out) < 1.0e-20) out = 0.0;
        return (float) out;
    }

private:
    static double smoothLog (double current, double target, double coeff) noexcept
    {
        current = std::max (1.0e-6, current); target = std::max (1.0e-6, target);
        return std::exp (std::log (current) + (std::log (target) - std::log (current)) * coeff);
    }

    // Called on a gate activation edge (note-on from silence, drone on,
    // GUI trigger). Enforces the one-shot retrigger block.
    void startGate() noexcept
    {
        if (params.envSelect == envOneShot)
        {
            if (oneShotRemaining > 0.0)
                return; // chip quirk: cannot retrigger until the period elapses
            oneShotRemaining = (double) params.oneShotTime;
            envPhase = EnvPhase::attack;
        }
        else if (params.envSelect == envMixerOnly)
        {
            envPhase = EnvPhase::attack;
        }
        else // VCO / VCO Alternating: envelope follows the VCO edges from here
        {
            envPhase = EnvPhase::attack;
            vcoPulseCount = 0;
            altPassPulse = false;
        }
    }

    // End of a preset-change stop (see stopForPresetChange): full voice
    // reset, then optionally re-fire the gate for Drone.
    void finishPresetStop() noexcept
    {
        presetFadeRemaining = 0.0;
        heldNotes.clear();
        gateActive = false;
        oneShotRemaining = 0.0;
        triggerPulseRemaining = 0.0;
        envLevel = 0.0f;
        envPhase = EnvPhase::idle;
        if (presetRestartDrone && params.drone)
        {
            gateActive = true;
            startGate();
        }
        presetRestartDrone = false;
    }

    enum class EnvPhase { idle, attack, sustain, decay };

    void updateEnvelope (bool vcoHigh) noexcept
    {
        const double attackRate = 1.0 / (juce::jmax (0.001f, params.attack) * sampleRate);
        const double decayRate  = 1.0 / (juce::jmax (0.001f, params.decay) * sampleRate);

        // GUI trigger pulse auto-release (gated modes only).
        if (triggerPulseRemaining > 0.0)
        {
            triggerPulseRemaining -= 1.0 / sampleRate;
            if (triggerPulseRemaining <= 0.0 && heldNotes.empty() && ! params.drone && ! sustainPedal)
                gateActive = false;
        }

        switch (params.envSelect)
        {
            case envMixerOnly:
            {
                if (gateActive)
                {
                    envLevel = (float) juce::jmin (1.0, (double) envLevel + attackRate);
                    envPhase = envLevel >= 1.0f ? EnvPhase::sustain : EnvPhase::attack;
                }
                else
                {
                    // Decay has NO effect in Mixer Only mode (datasheet):
                    // closing the gate stops the output.
                    envLevel = 0.0f;
                    envPhase = EnvPhase::idle;
                }
                break;
            }

            case envOneShot:
            {
                if (oneShotRemaining > 0.0)
                {
                    oneShotRemaining -= 1.0 / sampleRate;
                    envLevel = (float) juce::jmin (1.0, (double) envLevel + attackRate);
                    envPhase = envLevel >= 1.0f ? EnvPhase::sustain : EnvPhase::attack;
                    if (oneShotRemaining <= 0.0)
                        envPhase = EnvPhase::decay;
                }
                else if (envPhase == EnvPhase::decay || envLevel > 0.0f)
                {
                    envLevel = (float) juce::jmax (0.0, (double) envLevel - decayRate);
                    if (envLevel <= 0.0f)
                        envPhase = EnvPhase::idle;
                }
                break;
            }

            case envVCO:
            case envVCOAlternating:
            {
                const bool rising = vcoHigh && ! prevVcoLogic;
                const bool falling = ! vcoHigh && prevVcoLogic;
                if (! gateActive && params.envSelect == envVCO)
                {
                    // Still follow edges silently so a later gate opens in phase;
                    // output stays closed because envLevel decays to zero below.
                }
                if (rising)
                {
                    if (params.envSelect == envVCOAlternating)
                    {
                        ++vcoPulseCount;
                        altPassPulse = (vcoPulseCount % 2) == 1; // pass 1st, 3rd, ...
                        envPhase = altPassPulse ? EnvPhase::attack : EnvPhase::decay;
                    }
                    else
                    {
                        envPhase = EnvPhase::attack;
                    }
                }
                if (falling)
                    envPhase = EnvPhase::decay;

                if (! gateActive)
                    envPhase = EnvPhase::decay;

                if (envPhase == EnvPhase::attack)
                    envLevel = (float) juce::jmin (1.0, (double) envLevel + attackRate);
                else if (envPhase == EnvPhase::decay)
                    envLevel = (float) juce::jmax (0.0, (double) envLevel - decayRate);
                break;
            }
        }
        prevVcoLogic = vcoHigh;
    }

    ChipParams params;
    double sampleRate = 44100.0;

    double slfPhase = 0.0, vcoPhase = 0.0;
    unsigned lfsr = 0x1ACE1u;
    double noiseClockPhase = 0.0, noiseBit = 0.0;
    OnePoleLowPass noiseFilter;

    std::vector<int> heldNotes;
    bool gateActive = false;
    float noteLevel = 1.0f;
    int currentNote = 69;
    double pitchBendSemitones = 0.0;

    float envLevel = 0.0f;
    EnvPhase envPhase = EnvPhase::idle;
    double oneShotRemaining = 0.0, triggerPulseRemaining = 0.0;
    double presetFadeRemaining = 0.0, presetFadeTotal = 1.0;
    bool presetRestartDrone = false;
    bool prevVcoLogic = false;
    long long vcoPulseCount = 0;
    bool altPassPulse = false;

    double currentFreqHz = 440.0;
    double smoothedFreq = 440.0, smoothedDuty = 0.5, smoothedSlfRate = 2.0;
    double smoothedNoiseClock = 8000.0, smoothedNoiseFilter = 4000.0;
    double smoothedSlfDepth = 1.0, smoothedMaster = 1.0;

    bool sustainPedal = false;
    double modWheelTarget = 0.0, smoothedModWheel = 0.0;
    double effectiveSlfRate = 2.0, effectiveDuty = 50.0;
    double effectiveNoiseFilter = 4000.0, effectiveSweepDepth = 0.0;
};

} // namespace rch7
