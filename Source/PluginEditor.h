#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Preset menu trigger - a plain juce::Button, NOT a ComboBox.
// Why: re-selecting the currently shown preset must re-apply
// it, but a stock ComboBox never fires onChange for an
// unchanged id (setSelectedId suppresses the notification).
// ReviDrum V v1.2.1 first worked around that by overriding
// ComboBox::showPopup() to show the editor's own PopupMenu -
// which introduced a worse bug: every route to a ComboBox
// menu funnels through ComboBox::showPopupIfNotActive(),
// which latches the private menuActive flag and only calls
// showPopup() while it is false; only the STOCK showPopup
// clears the latch (finished callback -> hidePopup()), so the
// override left menuActive true forever and the menu opened
// exactly once. Corrected in ReviDrum V v1.2.2: the trigger is
// a button carrying NO popup state - every click fires
// onClick, the editor shows its own PopupMenu (which reports
// EVERY chosen id, including the current preset, and 0 on
// dismiss), and the processor half (requestPresetReapply())
// makes the re-apply land. Keep the two halves together, and
// do not "simplify" this back into a ComboBox.
class PresetMenuButton final : public juce::Button
{
public:
    PresetMenuButton() : juce::Button ({}) {}
    void setDisplayedText (const juce::String& newText)
    {
        if (displayedText == newText) return;
        displayedText = newText; repaint();
    }
    juce::String getDisplayedText() const { return displayedText; }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff2f3b46));
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (juce::Colour (0xff9aa4ac));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);
        const float arrowW = 26.0f;
        g.setColour (highlighted || down ? juce::Colour (0xff4da3ff) : juce::Colour (0xff8e8e96));
        juce::Path arrow;
        const float cx = bounds.getRight() - arrowW * 0.5f, cy = bounds.getCentreY();
        arrow.addTriangle (cx - 5.0f, cy - 3.0f, cx + 5.0f, cy - 3.0f, cx, cy + 4.0f);
        g.fillPath (arrow);
        g.setColour (juce::Colours::whitesmoke);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (displayedText, getLocalBounds().withWidth ((int) (bounds.getWidth() - arrowW - 4)).reduced (8, 0),
                    juce::Justification::centredLeft, true);
    }
private:
    juce::String displayedText;
};

class ReviChip77AudioProcessorEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReviChip77AudioProcessorEditor (ReviChip77AudioProcessor& processor);
    ~ReviChip77AudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
    // Preset menu path (plain-button trigger; see PresetMenuButton).
    // Public with a presenter test hook so headless tests can drive
    // the exact open/select/dismiss sequence.
    void applyPresetMenuChoice (int itemId);
    void openPresetMenu();
    void handlePresetMenuResult (int result);
    int getPresetMenuOpenCount() const noexcept { return presetMenuOpenCount; }
    juce::String getDisplayedPresetText() const { return presetBox.getDisplayedText(); }
    using PresetMenuPresenter = std::function<void (juce::PopupMenu, std::function<void (int)>)>;
    void setPresetMenuPresenter (PresetMenuPresenter presenter) { presetMenuPresenter = std::move (presenter); }

private:
    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label, const juce::String& name);
    void setupSegmented (juce::TextButton* buttons, int count, const char* const* names, int radioGroup);
    void setChoiceParam (const char* parameterID, int index);
    int getChoiceParam (const char* parameterID);
    void updateSegmentedButtons();
    int currentPresetMenuId();
    void rebuildPresetMenu();
    void refreshPresetSelectionDisplay();
    void saveUserPresetFlow();
    void deleteUserPresetFlow();
    void updateABButtons();

    ReviChip77AudioProcessor& audioProcessor;

    juce::Label titleLabel, presetLabel, versionLabel;
    juce::Label lampLabel, sectionLabels[6];
    juce::Component lamp;
    bool lampActive = false;
    juce::TextButton triggerButton { "Trigger" }, panicButton { "PANIC" };
    PresetMenuButton presetBox;
    int displayedPresetId = 0;
    int presetMenuOpenCount = 0;
    PresetMenuPresenter presetMenuPresenter;
    juce::TextButton abButtonA { "A" }, abCopyButton, abButtonB { "B" };
    juce::ToggleButton droneToggle { "Drone" }, velocityToggle { "Velocity to Level" };

    juce::TextButton pitchButtons[2], controlButtons[2];
    juce::Label pitchSourceLabel, vcoControlLabel, mixerLabel, envLabel, masterLabel, infoLabels[2];
    juce::Label modWheelLabel;
    juce::ComboBox modWheelBox;

    struct SliderWithLabel { juce::Slider slider; juce::Label label; };
    SliderWithLabel freqSlider, dutySlider, slfRateSlider, slfDepthSlider,
                    noiseClockSlider, noiseFilterSlider,
                    attackSlider, decaySlider, oneShotSlider;
    juce::Slider masterSlider;

    juce::ComboBox mixerBox, envBox;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> freqAtt, dutyAtt, slfRateAtt, slfDepthAtt,
        noiseClockAtt, noiseFilterAtt, attackAtt, decayAtt, oneShotAtt, masterAtt;
    std::unique_ptr<ComboBoxAttachment> mixerAtt, envAtt, modWheelAtt;
    std::unique_ptr<ButtonAttachment> droneAtt, velocityAtt;

    juce::StringArray userPresetNames;
    juce::String currentUserPresetName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviChip77AudioProcessorEditor)
};
