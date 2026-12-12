// UI snapshot harness for ReviChip 77 (harness only, not shipped).
// Instantiates the processor, creates its editor (peerless - no
// native window), lets the message loop run so layout/timers settle,
// then renders the editor to a PNG via createComponentSnapshot and
// juce::PNGImageFormat. Run under xvfb-run so JUCE GUI/font init has
// a display. Same method as ReviComp DS (2026-12-04).
#define JUCE_MODAL_LOOPS_PERMITTED 1
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include <cstdio>
#include <memory>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::File outFile = argc > 1 ? juce::File (juce::String (argv[1]))
                                        : juce::File ("/home/hatch/workspace/vst-revichip-77/ui-capture.png");

    int result = 1;
    {
        ReviChip77AudioProcessor proc;
        proc.prepareToPlay (48000.0, 512);

        // No native peer / window on purpose (see ReviComp DS note:
        // a DocumentWindow under Xvfb died with an X BadAtom error).
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        if (editor == nullptr)
        {
            std::printf ("FAIL: createEditor returned null\n");
            return 1;
        }
        editor->setSize (760, 500);

        juce::MessageManager::getInstance()->runDispatchLoopUntil (800);
        editor->resized();
        editor->repaint();

        auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
        std::printf ("snapshot image: %d x %d\n", image.getWidth(), image.getHeight());

        if (image.isValid() && image.getWidth() > 0 && image.getHeight() > 0)
        {
            outFile.deleteFile();
            juce::PNGImageFormat png;
            juce::FileOutputStream stream (outFile);
            if (stream.openedOk())
            {
                stream.setPosition (0);
                stream.truncate();
                png.writeImageToStream (image, stream);
                stream.flush();
                std::printf ("wrote %s (%lld bytes)\n", outFile.getFullPathName().toRawUTF8(),
                             outFile.getSize());
                result = (outFile.getSize() > 0) ? 0 : 1;
            }
            else
            {
                std::printf ("FAIL: could not open output file\n");
            }
        }
        else
        {
            std::printf ("FAIL: invalid snapshot image\n");
        }

        editor.reset();
    }
    return result;
}
