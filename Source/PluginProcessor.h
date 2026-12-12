#pragma once
#include <JuceHeader.h>
#include "ParameterSnapshot.h"
#include "ChipDSP.h"

// v1.1.0 (user request, 2026-12-12): also inherits
// juce::AsyncUpdater so MIDI program changes received on the audio
// thread can be applied on the message thread (user-preset loading
// reads files; see applyPendingProgramChange in the .cpp). Same
// pattern as ReviDrum V.
class ReviChip77AudioProcessor final : public juce::AudioProcessor,
                                       public juce::AsyncUpdater
{
public:
    ReviChip77AudioProcessor();
    ~ReviChip77AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    // Editor hooks (message thread -> audio thread via atomics / DSP flags).
    void requestTrigger() { triggerRequested.store (true); }
    void requestPanic() { panicRequested.store (true); }
    bool isOneShotActive() const { return oneShotActive.load(); }
    rch7::ChipVoice& getVoiceForTest() { return voice; }

    rch7::ParameterSnapshot captureParameterSnapshot();
    void applyParameterSnapshot (const rch7::ParameterSnapshot& snapshot);
    int getActiveABSlot() const { return activeABSlot; }
    void setActiveABSlot (int slot);
    void copyABSlotAToB();
    const rch7::ParameterSnapshot& getABSlot (int slot) const { return slot == 1 ? abSlotB : abSlotA; }
    juce::StringArray getUserPresetNames() const { return rch7::listUserPresetNames(); }
    bool userPresetExists (const juce::String& name) const { return rch7::userPresetExists (name); }
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name)
    {
        const bool ok = rch7::deleteUserPreset (name);
        if (ok && currentUserPresetName == rch7::sanitiseUserPresetName (name))
            currentUserPresetName.clear();
        return ok;
    }
    // Editor preset-menu re-selection (2026-12-10 corrected pattern):
    // choosing the already-current factory preset changes no parameter
    // value, so applyPresetIfChanged() would never re-apply it. The
    // editor calls this after setting the preset parameter; the next
    // processBlock applies that preset once more.
    void requestPresetReapply (int index) { pendingPresetReapply.store (index); }
    // Applies a program change recorded by processBlock. Called by
    // handleAsyncUpdate() on the message thread; the test harness
    // calls it directly to perform the same deferred step.
    // PC 0..13 = factory presets, PC 14.. = user presets in menu
    // (name-sorted) order, out-of-range PCs are ignored.
    void applyPendingProgramChange();
    // Name of the user preset currently shown in the GUI (empty =
    // a factory preset is shown). Owned by the processor (message
    // thread) so program changes can update the display too; the
    // editor polls it on its timer.
    juce::String getCurrentUserPresetName() const { return currentUserPresetName; }
    void clearCurrentUserPresetName() { currentUserPresetName.clear(); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    static constexpr const char* pitchSourceParameterID = "pitchSource";
    static constexpr const char* freeFreqParameterID    = "freeFreq";
    static constexpr const char* dutyParameterID        = "duty";
    static constexpr const char* vcoControlParameterID  = "vcoControl";
    static constexpr const char* slfDepthParameterID    = "slfDepth";
    static constexpr const char* slfRateParameterID     = "slfRate";
    static constexpr const char* noiseClockParameterID  = "noiseClock";
    static constexpr const char* noiseFilterParameterID = "noiseFilter";
    static constexpr const char* mixerParameterID       = "mixer";
    static constexpr const char* envSelectParameterID   = "envSelect";
    static constexpr const char* attackParameterID      = "attack";
    static constexpr const char* decayParameterID       = "decay";
    static constexpr const char* oneShotParameterID     = "oneShotTime";
    static constexpr const char* droneParameterID       = "drone";
    static constexpr const char* velocityParameterID    = "velocityToLevel";
    static constexpr const char* masterParameterID      = "master";
    static constexpr const char* presetParameterID      = "preset";
    // v1.1.0 append-only addition; existing IDs never change.
    static constexpr const char* modWheelDestParameterID = "modWheelDest";

    static const juce::StringArray& factoryPresetNames();

private:
    void handleAsyncUpdate() override { applyPendingProgramChange(); }
    void applyPresetIfChanged();
    // v1.0.1: applying a preset (factory or user) stops the sounding
    // voice with a short fade instead of morphing it into the new
    // preset. Requested via atomics because user-preset loading happens
    // on the message thread; consumed in processBlock. A/B switching
    // deliberately does NOT request this.
    void requestPresetVoiceStop (bool restartDrone)
    {
        presetRestartDrone.store (restartDrone);
        presetStopRequested.store (true);
    }
    void setParameterValue (const char* parameterID, float plainValue);
    void handleController (int cc, int value); // audio thread, see .cpp
    rch7::ChipParams readChipParams();

    juce::AudioProcessorValueTreeState apvts;
    rch7::ChipVoice voice;
    double currentSampleRate = 44100.0;
    int lastPreset = -1;
    std::atomic<int> pendingPresetReapply { -1 };
    std::atomic<bool> triggerRequested { false }, panicRequested { false };
    std::atomic<bool> presetStopRequested { false }, presetRestartDrone { false };
    std::atomic<bool> oneShotActive { false };
    std::atomic<int> pendingProgram { -1 };
    std::atomic<bool> modWheelResetRequested { false };
    juce::String currentUserPresetName; // message thread only

    rch7::ParameterSnapshot abSlotA, abSlotB;
    int activeABSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviChip77AudioProcessor)
};
