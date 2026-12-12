#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
// Skew that puts the geometric centre of [min, max] at normalised 0.5,
// i.e. a true log mapping.
float logSkew (float min, float max)
{
    const double mid = std::sqrt ((double) min * (double) max);
    return (float) (std::log (0.5) / std::log ((mid - min) / ((double) max - min)));
}

juce::NormalisableRange<float> logRange (float min, float max, float interval = 0.0f)
{
    return juce::NormalisableRange<float> (min, max, interval, logSkew (min, max));
}

juce::AudioParameterFloatAttributes hzAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("Hz")
        .withStringFromValueFunction ([] (float v, int)
        {
            if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " kHz";
            if (v >= 100.0f)  return juce::String ((int) std::lround (v)) + " Hz";
            return juce::String (v, 2) + " Hz";
        });
}

juce::AudioParameterFloatAttributes secAttributes()
{
    return juce::AudioParameterFloatAttributes().withLabel ("s")
        .withStringFromValueFunction ([] (float v, int)
        {
            if (v < 1.0f) return juce::String ((int) std::lround (v * 1000.0f)) + " ms";
            return juce::String (v, 2) + " s";
        });
}
} // namespace

const juce::StringArray& ReviChip77AudioProcessor::factoryPresetNames()
{
    static const juce::StringArray names { "Init", "Steam Train", "Prop Plane", "Race Car",
        "Crash", "Siren", "Space War", "Phasor Gun", "Gunshot", "Explosion", "Bird Chirp",
        "Musical Organ", "Train Whistle", "UFO Sweep" };
    return names;
}

ReviChip77AudioProcessor::ReviChip77AudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
}

ReviChip77AudioProcessor::~ReviChip77AudioProcessor()
{
    cancelPendingUpdate(); // AsyncUpdater: no callback after destruction
}

juce::AudioProcessorValueTreeState::ParameterLayout ReviChip77AudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = juce::AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " %"; });

    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { pitchSourceParameterID, 1 },
        "Pitch Source", juce::StringArray { "MIDI", "Free" }, 0));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { freeFreqParameterID, 1 },
        "VCO Freq", logRange (20.0f, 8000.0f, 0.01f), 440.0f, hzAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { dutyParameterID, 1 },
        "VCO Duty", juce::NormalisableRange<float> (10.0f, 90.0f, 0.1f), 50.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { vcoControlParameterID, 1 },
        "VCO Control", juce::StringArray { "External", "SLF" }, 0));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { slfDepthParameterID, 1 },
        "SLF Depth", juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 100.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { slfRateParameterID, 1 },
        "SLF Rate", logRange (0.05f, 8000.0f, 0.001f), 2.0f, hzAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { noiseClockParameterID, 1 },
        "Noise Clock", logRange (200.0f, 50000.0f, 1.0f), 8000.0f, hzAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { noiseFilterParameterID, 1 },
        "Noise Filter", logRange (100.0f, 18000.0f, 1.0f), 4000.0f, hzAttributes()));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { mixerParameterID, 1 },
        "Mixer", rch7::mixerNames(), 0));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { envSelectParameterID, 1 },
        "Envelope Select", rch7::envelopeNames(), 1));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { attackParameterID, 1 },
        "Attack", logRange (0.001f, 10.0f, 0.0001f), 0.005f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { decayParameterID, 1 },
        "Decay", logRange (0.001f, 10.0f, 0.0001f), 0.3f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { oneShotParameterID, 1 },
        "One-Shot Time", logRange (0.01f, 10.0f, 0.001f), 0.5f, secAttributes()));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { droneParameterID, 1 }, "Drone", false));
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { velocityParameterID, 1 }, "Velocity to Level", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { masterParameterID, 1 },
        "Master", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; })));
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { presetParameterID, 1 },
        "Preset", factoryPresetNames(), 0));
    // v1.1.0: modulation wheel destination (append-only). Default
    // SLF Rate; factory presets carry their own destination.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { modWheelDestParameterID, 1 },
        "Mod Wheel Destination", rch7::modWheelDestinationNames(), rch7::mwSlfRate));
    return layout;
}

void ReviChip77AudioProcessor::setParameterValue (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

namespace
{
// Parameters captured in A/B snapshots and user presets. Master is
// deliberately NOT in this list (v1.1.0, user request 2026-12-12):
// preset changes must not reset the output level the user set, and
// A/B comparison must not mix in a volume difference. Snapshots /
// user preset files written by older versions may still contain a
// "master" entry; applyParameterSnapshot() only reads the IDs
// below, so it is ignored on load. Master is still saved/restored
// as part of the DAW project state (the whole APVTS tree).
const char* const snapIDs[] = {
    ReviChip77AudioProcessor::pitchSourceParameterID, ReviChip77AudioProcessor::freeFreqParameterID,
    ReviChip77AudioProcessor::dutyParameterID, ReviChip77AudioProcessor::vcoControlParameterID,
    ReviChip77AudioProcessor::slfDepthParameterID, ReviChip77AudioProcessor::slfRateParameterID,
    ReviChip77AudioProcessor::noiseClockParameterID, ReviChip77AudioProcessor::noiseFilterParameterID,
    ReviChip77AudioProcessor::mixerParameterID, ReviChip77AudioProcessor::envSelectParameterID,
    ReviChip77AudioProcessor::attackParameterID, ReviChip77AudioProcessor::decayParameterID,
    ReviChip77AudioProcessor::oneShotParameterID, ReviChip77AudioProcessor::droneParameterID,
    ReviChip77AudioProcessor::velocityParameterID,
    ReviChip77AudioProcessor::modWheelDestParameterID
};
} // namespace

rch7::ParameterSnapshot ReviChip77AudioProcessor::captureParameterSnapshot()
{
    rch7::ParameterSnapshot s; s.initialised = true;
    for (auto* id : snapIDs)
        if (auto* r = apvts.getRawParameterValue (id))
            s.values[id] = r->load();
    return s;
}

void ReviChip77AudioProcessor::applyParameterSnapshot (const rch7::ParameterSnapshot& s)
{
    if (! s.initialised) return;
    for (auto* id : snapIDs)
    {
        auto it = s.values.find (id);
        if (it != s.values.end())
            setParameterValue (id, it->second);
    }
    // Snapshots / user presets from before v1.1.0 have no mod wheel
    // destination: fall back to the default (SLF Rate) instead of
    // keeping whatever happens to be selected.
    if (s.values.find (modWheelDestParameterID) == s.values.end())
        setParameterValue (modWheelDestParameterID, (float) rch7::mwSlfRate);
}

void ReviChip77AudioProcessor::setActiveABSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeABSlot) return;
    auto cur = captureParameterSnapshot();
    (activeABSlot == 0 ? abSlotA : abSlotB) = cur;
    activeABSlot = slot;
    auto& incoming = (slot == 0 ? abSlotA : abSlotB);
    if (! incoming.initialised) incoming = cur;
    else applyParameterSnapshot (incoming);
}

void ReviChip77AudioProcessor::copyABSlotAToB()
{
    if (activeABSlot == 0 || ! abSlotA.initialised)
        abSlotA = captureParameterSnapshot();
    abSlotB = abSlotA;
}

bool ReviChip77AudioProcessor::saveUserPreset (const juce::String& n)
{
    if (! rch7::saveUserPreset (n, captureParameterSnapshot()))
        return false;
    currentUserPresetName = rch7::sanitiseUserPresetName (n);
    return true;
}

bool ReviChip77AudioProcessor::loadUserPreset (const juce::String& n)
{
    rch7::ParameterSnapshot s;
    if (! rch7::loadUserPreset (n, s)) return false;
    const bool wasDrone = apvts.getRawParameterValue (droneParameterID)->load() > 0.5f;
    applyParameterSnapshot (s);
    const bool newDrone = apvts.getRawParameterValue (droneParameterID)->load() > 0.5f;
    // Drone is a performance state preserved across preset changes:
    // if it was on, it stays on and the gate re-fires with the new
    // preset after the stop fade (see ChipVoice::stopForPresetChange).
    if (wasDrone && ! newDrone)
        setParameterValue (droneParameterID, 1.0f);
    requestPresetVoiceStop (wasDrone || newDrone);
    currentUserPresetName = rch7::sanitiseUserPresetName (n);
    return true;
}

//==============================================================================
// Factory presets (SPEC section 7). Applied only on selection. Every field
// is set, so switching presets is deterministic.
namespace
{
struct PresetDef
{
    int pitchSource; float freeFreq; float duty; int vcoControl; float slfDepth; float slfRate;
    float noiseClock; float noiseFilter; int mixer; int envSelect;
    float attack; float decay; float oneShot;
    int modWheelDest; // v1.1.0: per-preset wheel destination
};
using namespace rch7;
const PresetDef factoryPresets[14] = {
    // pitch, freq, duty, ctrl, depth, slf,   nclk,  nfilt, mixer,             env,          atk,   dec,  os,    wheel dest
    { 0, 440.0f, 50.0f, 0, 100.0f, 2.0f,   8000.0f, 4000.0f, mixerVCO,        envMixerOnly, 0.005f, 0.30f, 0.50f, mwSlfDepth }, // Init
    { 1, 110.0f, 50.0f, 0, 100.0f, 2.0f,   6000.0f, 1200.0f, mixerSLFAndNoise, envMixerOnly, 0.400f, 0.50f, 0.50f, mwSlfRate }, // Steam Train
    { 1,  90.0f, 50.0f, 1,  60.0f, 8.0f,   8000.0f, 4000.0f, mixerVCO,        envMixerOnly, 0.050f, 0.30f, 0.50f, mwSlfRate }, // Prop Plane
    { 1, 160.0f, 50.0f, 1, 100.0f, 0.4f,   8000.0f, 4000.0f, mixerVCO,        envMixerOnly, 0.010f, 0.30f, 0.50f, mwSlfRate }, // Race Car
    { 1, 120.0f, 50.0f, 1,  80.0f, 0.8f,   8000.0f, 2500.0f, mixerAll,        envOneShot,   0.002f, 1.00f, 1.20f, mwNoiseFilter }, // Crash
    { 1, 660.0f, 50.0f, 1, 100.0f, 0.6f,   8000.0f, 4000.0f, mixerVCO,        envMixerOnly, 0.020f, 0.30f, 0.50f, mwSlfRate }, // Siren
    { 1, 800.0f, 50.0f, 1, 100.0f, 12.0f,  8000.0f, 6000.0f, mixerVCOAndNoise, envMixerOnly, 0.005f, 0.30f, 0.50f, mwSlfRate }, // Space War
    { 1, 1200.0f, 50.0f, 1, 100.0f, 6.0f,  8000.0f, 4000.0f, mixerVCO,        envOneShot,   0.002f, 0.50f, 0.60f, mwSlfRate }, // Phasor Gun
    { 1, 440.0f, 50.0f, 0, 100.0f, 2.0f,  20000.0f, 5000.0f, mixerNoise,      envOneShot,   0.001f, 0.07f, 0.08f, mwNoiseFilter }, // Gunshot
    { 1, 440.0f, 50.0f, 0, 100.0f, 2.0f,   4000.0f,  700.0f, mixerNoise,      envOneShot,   0.003f, 2.00f, 1.50f, mwNoiseFilter }, // Explosion
    { 1, 2400.0f, 50.0f, 1, 70.0f, 12.0f,  8000.0f, 4000.0f, mixerSLFAndVCO,  envMixerOnly, 0.010f, 0.30f, 0.50f, mwSlfRate }, // Bird Chirp
    { 0, 440.0f, 30.0f, 0, 100.0f, 2.0f,   8000.0f, 4000.0f, mixerVCO,        envMixerOnly, 0.010f, 0.30f, 0.50f, mwSlfDepth }, // Musical Organ
    { 1, 620.0f, 50.0f, 1,  25.0f, 5.0f,   8000.0f, 3000.0f, mixerAll,        envMixerOnly, 0.150f, 0.30f, 0.50f, mwSlfDepth }, // Train Whistle
    { 1, 500.0f, 50.0f, 1, 100.0f, 0.25f,  8000.0f, 4000.0f, mixerVCO,        envMixerOnly, 0.800f, 0.30f, 0.50f, mwSlfRate }, // UFO Sweep
};
} // namespace

void ReviChip77AudioProcessor::applyPresetIfChanged()
{
    auto* presetParam = apvts.getRawParameterValue (presetParameterID);
    const int p = (int) presetParam->load();
    if (lastPreset < 0) { lastPreset = p; pendingPresetReapply.exchange (-1); return; }
    // Explicit re-apply of the current preset (editor menu re-selection).
    // A request for another index is stale and dropped; the change path
    // below still applies a changed preset exactly once.
    const bool reapply = pendingPresetReapply.exchange (-1) == p;
    if (p == lastPreset && ! reapply) return;
    lastPreset = p;
    const bool wasDrone = apvts.getRawParameterValue (droneParameterID)->load() > 0.5f;
    const auto& pr = factoryPresets[juce::jlimit (0, 13, p)];
    setParameterValue (pitchSourceParameterID, (float) pr.pitchSource);
    setParameterValue (freeFreqParameterID, pr.freeFreq);
    setParameterValue (dutyParameterID, pr.duty);
    setParameterValue (vcoControlParameterID, (float) pr.vcoControl);
    setParameterValue (slfDepthParameterID, pr.slfDepth);
    setParameterValue (slfRateParameterID, pr.slfRate);
    setParameterValue (noiseClockParameterID, pr.noiseClock);
    setParameterValue (noiseFilterParameterID, pr.noiseFilter);
    setParameterValue (mixerParameterID, (float) pr.mixer);
    setParameterValue (envSelectParameterID, (float) pr.envSelect);
    setParameterValue (attackParameterID, pr.attack);
    setParameterValue (decayParameterID, pr.decay);
    setParameterValue (oneShotParameterID, pr.oneShot);
    setParameterValue (droneParameterID, 0.0f);
    setParameterValue (velocityParameterID, 0.0f);
    setParameterValue (modWheelDestParameterID, (float) pr.modWheelDest);
    // Master is NOT touched (v1.1.0): preset changes keep the
    // output level the user set.
    // v1.0.1: stop the sounding voice (short fade) instead of morphing
    // it into the new preset. Drone, if it was on, is preserved across
    // the change and re-fires the gate with the new preset.
    if (wasDrone)
        setParameterValue (droneParameterID, 1.0f);
    requestPresetVoiceStop (wasDrone);
}

// MIDI program change -> preset (v1.1.0, user request 2026-12-12).
// Threading route (same as ReviDrum V): processBlock (audio thread)
// ONLY writes the program number to the pendingProgram atomic and
// calls triggerAsyncUpdate(); the preset change itself happens
// here, on the message thread. Factory programs go through the
// preset parameter + requestPresetReapply(), exactly like the
// editor menu (so re-selecting the current preset re-applies it,
// and the v1.0.1 voice stop applies); user programs load through
// loadUserPreset() (same voice stop). The GUI display name is
// updated here / in loadUserPreset(), and the editor polls it.
// PC 0..13 = factory presets in menu order; PC 14.. = user
// presets in menu (name-sorted) order, so adding or deleting a
// user preset renumbers the ones after it (documented in the
// README). Out-of-range PCs are ignored. Bank select is ignored.
void ReviChip77AudioProcessor::applyPendingProgramChange()
{
    const int prog = pendingProgram.exchange (-1);
    const int numFactory = factoryPresetNames().size();
    if (prog < 0)
        return;
    if (prog < numFactory)
    {
        clearCurrentUserPresetName();
        setParameterValue (presetParameterID, (float) prog);
        requestPresetReapply (prog);
        return;
    }
    const auto userNames = getUserPresetNames();
    const int userIndex = prog - numFactory;
    if (userIndex < userNames.size())
        loadUserPreset (userNames[userIndex]);
    // else: out of range, ignore (display and sound unchanged).
}

rch7::ChipParams ReviChip77AudioProcessor::readChipParams()
{
    rch7::ChipParams cp;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    cp.pitchSource = (int) get (pitchSourceParameterID);
    cp.freeFreq = get (freeFreqParameterID);
    cp.duty = get (dutyParameterID);
    cp.vcoControl = (int) get (vcoControlParameterID);
    cp.slfDepth = get (slfDepthParameterID);
    cp.slfRate = get (slfRateParameterID);
    cp.noiseClock = get (noiseClockParameterID);
    cp.noiseFilter = get (noiseFilterParameterID);
    cp.mixer = (int) get (mixerParameterID);
    cp.envSelect = (int) get (envSelectParameterID);
    cp.attack = get (attackParameterID);
    cp.decay = get (decayParameterID);
    cp.oneShotTime = get (oneShotParameterID);
    cp.drone = get (droneParameterID) > 0.5f;
    cp.velocityToLevel = get (velocityParameterID) > 0.5f;
    cp.masterDb = get (masterParameterID);
    cp.modWheelDest = (int) get (modWheelDestParameterID);
    return cp;
}

// MIDI CC mapping (v1.1.0, user request 2026-12-12; table in the
// README). Parameter CCs write the actual APVTS parameter, so the
// GUI knobs follow; log-range parameters are mapped in the log
// domain. After a parameter change the voice parameters are
// refreshed immediately so the change is audible within the block.
void ReviChip77AudioProcessor::handleController (int cc, int value)
{
    const float t = (float) value / 127.0f;
    auto lin = [t] (float lo, float hi) { return lo + t * (hi - lo); };
    auto logMap = [t] (float lo, float hi)
    {
        return (float) ((double) lo * std::pow ((double) hi / (double) lo, (double) t));
    };

    const char* paramID = nullptr;
    float plain = 0.0f;
    switch (cc)
    {
        case 1:   voice.setModWheel (t); return;              // Mod wheel
        case 64:  voice.setSustainPedal (value >= 64); return; // Sustain pedal
        case 120: case 123: voice.allNotesOff(); return;       // PANIC (unchanged)
        case 7:   paramID = masterParameterID;      plain = lin (-24.0f, 12.0f); break;
        case 20:  paramID = slfRateParameterID;     plain = logMap (0.05f, 8000.0f); break;
        case 21:  paramID = slfDepthParameterID;    plain = lin (0.0f, 100.0f); break;
        case 22:  paramID = dutyParameterID;        plain = lin (10.0f, 90.0f); break;
        case 23:  paramID = noiseClockParameterID;  plain = logMap (200.0f, 50000.0f); break;
        case 24:  paramID = oneShotParameterID;     plain = logMap (0.01f, 10.0f); break;
        case 25:  paramID = freeFreqParameterID;    plain = logMap (20.0f, 8000.0f); break;
        case 26:  paramID = mixerParameterID;       plain = (float) juce::jmin (7, value / 16); break;
        case 27:  paramID = envSelectParameterID;   plain = (float) juce::jmin (3, value / 32); break;
        case 28:  paramID = droneParameterID;       plain = value >= 64 ? 1.0f : 0.0f; break;
        case 72:  paramID = decayParameterID;       plain = logMap (0.001f, 10.0f); break;
        case 73:  paramID = attackParameterID;      plain = logMap (0.001f, 10.0f); break;
        case 74:  paramID = noiseFilterParameterID; plain = logMap (100.0f, 18000.0f); break;
        default:  return; // everything else (incl. bank select) ignored
    }
    setParameterValue (paramID, plain);
    voice.setParams (readChipParams());
}

void ReviChip77AudioProcessor::prepareToPlay (double sr, int)
{
    currentSampleRate = sr;
    voice.prepare (sr);
    lastPreset = -1;
}

void ReviChip77AudioProcessor::releaseResources() {}

bool ReviChip77AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void ReviChip77AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    applyPresetIfChanged();
    voice.setParams (readChipParams());

    if (presetStopRequested.exchange (false))
        voice.stopForPresetChange (presetRestartDrone.load());
    if (modWheelResetRequested.exchange (false))
        voice.resetModWheel();
    if (panicRequested.exchange (false))
        voice.panic();
    if (triggerRequested.exchange (false))
        voice.trigger();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples == 0 || numChannels == 0) return;

    int pos = 0;
    auto renderRange = [&] (int from, int to)
    {
        for (int n = from; n < to; ++n)
        {
            const float s = voice.processSample();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.setSample (ch, n, s);
        }
    };

    for (const auto metadata : midiMessages)
    {
        const auto msg = metadata.getMessage();
        const int at = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (at > pos) { renderRange (pos, at); pos = at; }

        if (msg.isNoteOn())
            voice.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff())
            voice.noteOff (msg.getNoteNumber());
        else if (msg.isPitchWheel())
            voice.setPitchBend (msg.getPitchWheelValue());
        else if (msg.isProgramChange())
        {
            // Audio thread: record only (last one in the block
            // wins). Applied on the message thread; see
            // applyPendingProgramChange().
            pendingProgram.store (msg.getProgramChangeNumber());
            triggerAsyncUpdate();
        }
        else if (msg.isController())
            handleController (msg.getControllerNumber(), msg.getControllerValue());
    }
    renderRange (pos, numSamples);
    oneShotActive.store (voice.isOneShotActive());
}

juce::AudioProcessorEditor* ReviChip77AudioProcessor::createEditor()
{
    return new ReviChip77AudioProcessorEditor (*this);
}

void ReviChip77AudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto state = apvts.copyState(); state.isValid())
    {
        juce::ValueTree ab ("ABState");
        ab.setProperty ("activeSlot", activeABSlot, nullptr);
        ab.setProperty ("slotA", rch7::snapshotToJSONString (abSlotA), nullptr);
        ab.setProperty ("slotB", rch7::snapshotToJSONString (abSlotB), nullptr);
        state.addChild (ab, -1, nullptr);
        std::unique_ptr<juce::XmlElement> xml (state.createXml());
        copyXmlToBinary (*xml, dest);
    }
}

void ReviChip77AudioProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        auto ab = tree.getChildWithName ("ABState");
        abSlotA = {}; abSlotB = {}; activeABSlot = 0;
        if (ab.isValid())
        {
            abSlotA = rch7::snapshotFromJSONString (ab.getProperty ("slotA", "").toString());
            abSlotB = rch7::snapshotFromJSONString (ab.getProperty ("slotB", "").toString());
            activeABSlot = juce::jlimit (0, 1, (int) ab.getProperty ("activeSlot", 0));
        }
        apvts.replaceState (tree);
        lastPreset = -1;
        currentUserPresetName.clear();
        modWheelResetRequested.store (true); // wheel position is not saved
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReviChip77AudioProcessor();
}
