# ReviChip 77 - Progress

## v1.0.0 source implementation (2026-12-07)

Status: COMPLETE. Specification approved by the user on
2026-12-07 with all 6 decision points as recommended
("おすすめのまま進めて"). Linux local build succeeds (VST3 +
Standalone). All 61 DSP / state checks pass (test.log).
The user instructed the Mac build on 2026-12-12; see the
2026-12-12 entry at the end of this file. DAW check by the user
is pending.

### What was built
- CMakeLists.txt: JUCE 8.0.10 via FetchContent, vendor keiso,
  manufacturer Keis / plugin code RCH7, formats VST3 / AU /
  Standalone, IS_SYNTH TRUE, NEEDS_MIDI_INPUT TRUE, AU main type
  kAudioUnitType_MusicDevice, VST3 categories Instrument Synth,
  CMAKE_OSX_DEPLOYMENT_TARGET 10.13 set BEFORE project(),
  bundle ID com.keiso.revichip77.
- Source/ChipDSP.h: header-only SN76477 model written from the
  datasheet (no third-party emulation code):
  - SLF oscillator: square to the mixer, triangle to the VCO
    control; rate 0.05 Hz - 8 kHz (log).
  - VCO: pulse with duty 10-90 %, pitch from MIDI notes
    (pitch bend +/-2 semitones) or the Free knob (20 Hz - 8 kHz);
    VCO Control External / SLF, SLF Depth 0-100 % sweeping up to
    a measured 10.00:1 at depth 100 %.
  - Noise: deterministic 17-bit LFSR (x^17 + x^14 + 1, fixed
    seed 0x1ACE1) clocked at 200 Hz - 50 kHz, through a one-pole
    low-pass (100 Hz - 18 kHz).
  - Logic mixer: all 8 datasheet selections as an AND (product
    of unipolar logic-level sources), including Mute / Inhibit.
  - Envelope select: VCO / Mixer Only / One-Shot / VCO
    Alternating, with the chip quirks (Decay inert in Mixer
    Only; attack re-ramps per VCO edge in VCO modes; one-shot
    0.01-10 s cannot be retriggered until its period elapses).
  - Monophonic last-note priority; legato pitch changes do not
    re-fire the attack; Drone; GUI Trigger (one-shot fire, or a
    0.3 s gate pulse in gated modes); PANIC and CC120 / CC123
    stop everything including a running one-shot; Velocity to
    Level default OFF; parameter smoothing (~5 ms, log domain
    for rates/frequencies); denormal protection; 44.1-192 kHz;
    stereo out (same signal both channels).
- Source/PluginProcessor.*: APVTS parameters for all SPEC
  section 6 controls plus the preset selector; sample-accurate
  MIDI event handling inside the block; 14 factory presets
  applied only on selection.
- Source/ParameterSnapshot.h: A/B snapshots persisted in the
  DAW state as JSON; user presets as JSON files under
  keiso/ReviChip 77/User Presets, shown as "User: <name>" with
  save / delete (same pattern as ReviComp 2A).
- Source/PluginEditor.*: 760 x 500. Title "ReviChip 77" only,
  small version label bottom-right from the project version,
  A/B buttons with the ">" copy button at 28 px, one-shot lamp,
  Trigger / PANIC, Drone and Velocity toggles, segmented
  Pitch (MIDI/Free) and Control (External/SLF) selectors.
  Layout budget verified arithmetically (see the comment at the
  top of PluginEditor.cpp: vertical 464 <= 468 px, every row
  checked) and by the UI capture below.
- Test/TestMain.cpp: headless test harness (61 checks).
- Test/SnapshotMain.cpp: UI capture harness (see below).
- .github/workflows/build-mac.yml: Mac build workflow (copied
  from ReviComp 2A, renamed). NOT run.
- README.md (with the copy-pasteable xattr install section using
  the real "ReviChip 77.vst3" / "ReviChip 77.component" paths),
  LICENSE (AGPLv3 full text).

### Measured test values (48 kHz, test.log)
- VCO pitch: 440.03 Hz at A4 (DSP) and 440.02 Hz through the
  processor's MIDI path (tolerance +/-0.5 %).
- Duty: high fraction 0.500 at 50 %, 0.250 at 25 %;
  H2/H1 = 0.000 at 50 %, 0.707 at 25 % (spectrum thins).
- SLF sweep: frequency ratio 10.00 at Depth 100 %, 1.000 at
  Depth 0 %. SLF as mixer source: 220.00 Hz at a 220 Hz setting.
- Noise: two fresh voices bit-identical; RMS 0.629.
  Filter: amplitude 0.995 at 100 Hz, 0.706 at the 1 kHz set
  cutoff (ideal 0.707), 0.107 at 10 kHz.
- Mixer: VCO / SLF tones RMS > 0.6; Noise RMS > 0.1;
  VCO AND Noise high fraction 0.298 (VCO alone ~0.5);
  SLF AND VCO high fraction 0.254 (expect ~0.25, measured with
  detuned 300 Hz / 217 Hz rates so the squares are not
  phase-locked); Mute = exact digital silence; AND detail:
  all 4,800 VCO-low samples in a VCO AND Noise render are
  exactly 0.
- Envelope: attack 0.1 s reaches 0.99 at 0.099 s; one-shot
  0.4 s sustain ends at 0.401 s; decay 0.1 s reaches 0.01 in
  +0.098 s. Mixer Only renders are bit-identical for Decay
  0.001 s vs 5 s and stop instantly at note-off. One-shot
  retrigger at 0.2 s into a 0.5 s period still ends at
  0.500 s; a trigger after the period fires; PANIC silences a
  running one-shot immediately.
- VCO envelope gating: 10 bursts in 1 s at a 10 Hz VCO;
  VCO Alternating: 5 bursts.
- MIDI: legato change keeps the envelope high and moves the
  pitch; releasing the top note returns to the held note;
  note-off and CC123 produce silence.
- Velocity: peak 1.000 with Velocity to Level OFF at velocity
  0.5; 0.500 with it ON.
- No NaN / overshoot at parameter extremes across all
  8 mixer x 4 envelope combinations.
- Factory presets apply (Explosion: Noise Filter 700 Hz +
  One-Shot + 1.5 s; Musical Organ: Duty 30 % + MIDI pitch);
  snapshot JSON round-trip, user preset save / list / delete,
  A/B slots and A->B copy (including state save/load) all pass.

### Interpretation note (honest deviation from a literal reading)
- SPEC section 5 says the unipolar logic signal is "converted
  to a bipolar audio signal at the output stage", while section
  11 requires VCO AND Noise to be "silent while either source
  is low". A 2*x-1 bipolar mapping would put every low period
  on the negative rail (full level, not silence), so the two
  cannot both hold literally. The implementation keeps the
  chip's own output behaviour - the unipolar logic-level signal
  (0..1 x envelope), like the SN76477 output pin - which makes
  the section 11 AND test hold exactly. This is also stated in
  the README.

### Local build environment note
- The Linux VM currently lacks the XRandR / Xinerama / Xcursor
  development headers, which made JUCE's juceaide sub-build fail
  out of the box. The local build was configured with
  -DJUCE_USE_XRANDR=0 -DJUCE_USE_XINERAMA=0 -DJUCE_USE_XCURSOR=0
  (configure-time flags only; the shipped CMakeLists.txt is
  unchanged and the Mac workflow does not use them). One build
  attempt was OOM-killed at -j4 (6 GB shared memory); -j1 works.

## UI capture (2026-12-07)
- ui-capture.png in this folder: 760 x 500 px PNG (56,382 bytes),
  taken with the user's standing method (same as ReviComp DS):
  Test/SnapshotMain.cpp creates the editor peerless under
  xvfb-run, pumps the message loop for 800 ms, renders via
  createComponentSnapshot + juce::PNGImageFormat.
- First capture caught a real bug: the Mixer and Envelope combo
  boxes rendered EMPTY because their items had never been added
  (a ComboBoxAttachment does not populate items). Fixed by
  adding the item lists in the editor constructor, rebuilt, and
  re-captured.
- Verified by opening the final PNG: title, preset box ("Init"),
  A / ">" / B buttons, Drone and Velocity to Level toggles,
  One-Shot lamp (dark), Trigger / PANIC, VCO Pitch (MIDI/Free)
  and Control (External/SLF) segmented buttons with the active
  side highlighted, all 9 knobs with labels and value boxes
  (440 Hz, 50 %, 2.00 Hz, 100 %, 8.00 kHz, 4.00 kHz, 5 ms,
  300 ms, 500 ms), Mixer combo ("VCO"), Env combo
  ("Mixer Only"), Master slider with "0.0 dB", and the "v1.0.0"
  version label - nothing overflows, overlaps or is clipped.
  Note: the lower halves of the SLF and NOISE cells have spare
  empty space, as per the layout budget (their sections simply
  have fewer controls).

## 2026-12-12 - Preset re-selection fix folded into the first build

- The user instructed the Mac build on 2026-12-12 ("ビルドして").
  Before uploading, the two pending items below were folded into
  this first v1.0.0 build (version unchanged):
  1. Preset re-selection fix (registered 2026-12-10): the preset
     trigger is now a plain button (PresetMenuButton ->
     openPresetMenu() showing the editor's own PopupMenu) plus
     processor-side requestPresetReapply() honoured by the apply
     poll, matching the shared template / ReviDrum V v1.2.2. The
     ComboBox showPopup() override was NOT used.
  2. README Automator folder-action explanation (added locally
     2026-12-11) is included in the initial GitHub upload.
- Editor sequence tests added (Test/TestMain.cpp section 17,
  driven through the editor's open/result path with a fake
  presenter): open menu -> select Explosion applies it and the
  button shows "Explosion"; edit Noise Filter -> open -> menu
  ticks Explosion -> re-select Explosion restores 700 Hz;
  open -> dismiss (0) changes nothing; menu opens on every
  trigger (5 of 5, no latch).
- Local verification (2026-12-12): Linux build succeeds
  (VST3 + Standalone, -j1, XRandR/Xinerama/Xcursor disabled via
  configure-time flags only), all 67 tests pass (61 DSP/state +
  6 editor sequence), ui-capture.png re-taken (760 x 500,
  56,294 bytes) and visually checked: preset button shows
  "Init", no overflow / overlap / clipped labels.
- GitHub repository keiso2026/revichip-77-plugin (Public) was
  created and all 15 files uploaded to main on 2026-12-12.
- Mac build SUCCEEDED (2026-12-12): GitHub Actions Run #1
  (https://github.com/keiso2026/revichip-77-plugin/actions/runs/48902791452,
  macos-15-intel, 7m 42s total, all steps success including the
  test step and the vtool minos check). Artifact
  ReviChip77-macOS (12.5 MB) contains ReviChip 77.vst3 and
  ReviChip 77.component. vtool measured minimum macOS:
  VST3 / AU / Standalone all Intel 10.13 / Apple Silicon 11.0.
- This documentation update (README / SPEC / PROGRESS status)
  is committed after Run #1, so it triggers a further
  documentation-only run with identical source; that latest
  run's artifact is the one to download.
- DAW check by the user is still pending.

## 2026-12-12 - v1.0.1: preset change stops the sounding voice

- User DAW check of v1.0.0 (sound only, 2026-12-12): sound
  character very good; preset re-selection works. The user
  noted that retriggering during the One-Shot Decay release
  seems possible and explicitly said to leave it as is, so
  that behaviour is unchanged (and now covered by a test).
- Bug reported: switching to another preset while a sound was
  playing morphed the sounding voice into the new preset and
  could leave it droning on. The user asked for either a
  note-off state on preset change, or the sounding voice
  continuing until the next note-on. Implemented: note-off
  style stop.
- Fix: applying a preset (factory via applyPresetIfChanged(),
  user via loadUserPreset()) requests a voice stop
  (ChipVoice::stopForPresetChange): ~8 ms output fade, then
  gate / one-shot latch / envelope / held notes are reset, so
  the next note-on or Trigger starts the new preset from the
  beginning. A key held through the switch stays silent until
  re-struck; its note-off is harmless. If the voice is already
  silent the reset is immediate (no blip from the new
  parameters). A fresh note-on / Trigger during the fade
  completes the stop first and sounds immediately. Exception:
  Drone - if Drone was ON (or the loaded user preset has it
  ON), Drone stays ON across the change and the gate re-fires
  after the fade, so the drone resumes with the new preset
  from its attack. A/B switching and plain knob operation do
  not stop the voice (unchanged, tested).
- Version raised to 1.0.1 (CMake project VERSION, test /
  snapshot targets; GUI version label follows ProjectInfo).
- Tests: section 18 added to Test/TestMain.cpp (16 checks):
  (a) sounding -> factory preset switch -> exact silence from
  50 ms (measured RMS 0.000000), (e) key held through the
  switch stays silent, (b) note-off + fresh note-on sounds
  the new preset, (c) running Explosion one-shot stopped by
  switching to Gunshot and the next trigger fires immediately,
  (d) Drone resumes with the new preset (measured RMS 0.707
  from 200 ms) and the Drone parameter stays ON, user-preset
  load stops the voice, knob moves and A/B switching do not,
  One-Shot Decay-release retrigger still fires. All 83 tests
  pass (67 previous + 16 new), test.log.
- Local verification (2026-12-12): Linux build succeeds
  (VST3 + Standalone + test/snapshot harnesses, -j1,
  XRandR/Xinerama/Xcursor disabled via configure-time flags
  only; shipped CMakeLists apart from the version and the Mac
  workflow unchanged), all 83 tests pass, ui-capture.png
  re-taken (760 x 500, 56,231 bytes) and visually checked:
  version label reads v1.0.1, no overflow / overlap / clipped
  labels.
- GitHub upload and Mac build follow from this state (parent
  agent, browser route); DAW check of v1.0.1 pending.

## 2026-12-12 - v1.1.0: mod wheel, program change + CC, Master / output level

- User confirmed the v1.0.1 preset-stop fix in the DAW, then
  requested (2026-12-12): (1) modulation wheel support with a
  selectable destination (approved the recommended design:
  SLF Rate as the main destination, since most factory presets
  already sit at SLF Depth 100 % and a depth-scaling wheel
  would break their sound at wheel 0); (2) MIDI program change
  for factory AND user presets, plus CC mapping for parameters
  where it makes sense; (3) Master excluded from presets (it
  kept resetting to 0 dB on preset change while the user ran
  the DAW input at -16 dB) and the output lowered by a fixed
  16 dB at Master 0 dB.
- Implemented (SPEC section 13 has the full design):
  - Mod wheel (CC1): new append-only parameter modWheelDest
    (Off / SLF Rate / SLF Depth / VCO Duty / Noise Filter,
    default SLF Rate), GUI selector in the SLF cell. Wheel 0 =
    preset sound unchanged; SLF Rate x1-x16 log clamped 8 kHz;
    SLF Depth raised towards 100 % from the base depth (Depth
    knob in SLF control mode, 0 in External mode, so the wheel
    brings the sweep in for vibrato-like use); Duty pulled
    towards 10 %; Noise Filter opened towards 18 kHz log.
    Wheel smoothed ~25 ms, position never saved, reset on
    state load. Per-preset destinations: Init / Musical Organ /
    Train Whistle = SLF Depth, Crash / Gunshot / Explosion =
    Noise Filter, rest = SLF Rate. Destination saved in user
    presets / A/B; pre-v1.1.0 user presets load with SLF Rate.
  - Program change: PC 0-13 factory, PC 14+ user presets in
    menu order (renumbering on add/delete documented in the
    README), out-of-range ignored, bank select ignored. Audio
    thread records only; applied on the message thread via
    AsyncUpdater (same pattern as ReviDrum V), behaving exactly
    like a menu selection (voice stop, Drone resume). The
    processor now owns the shown user-preset name and the
    editor polls it, so the GUI display follows PCs.
  - CC mapping (README table): CC1 wheel, CC7 Master,
    CC20-28 / CC72-74 parameter CCs writing the real APVTS
    parameters (log mapping for log parameters), CC64 sustain
    pedal holding the gate (One-Shot unchanged; PANIC clears
    the pedal state), CC120/123 unchanged.
  - Master removed from factory preset application, user
    preset save/load and A/B snapshots (old files' Master
    values ignored on load); DAW state still saves/restores
    it. Fixed -16 dB output trim on top of Master; range
    unchanged.
- Tests: sections 19-21 added (46 checks), 129 total, all pass
  (test.log). Measured: SLF Rate wheel 10.00 -> 160.00 Hz;
  SLF Depth (depth 25 %) sweep ratio 1.78 -> 10.00, External
  1.000 -> 10.00; Duty high fraction 0.500 -> 0.100; Noise
  Filter 700 Hz -> 18 kHz (noise RMS 0.529 -> 0.696); wheel
  smoothing 0.00083 after 1 sample, 0.982 after 0.1 s; PC
  factory / user / out-of-range / sounding-stop / GUI display
  ("UFO Sweep"); CC endpoints + log midpoint (CC20 at 64 =
  20.97 Hz); CC64 gate hold/release and One-Shot schedule;
  Master preserved across factory / user / A/B / old-file
  loads and restored from DAW state; output RMS ratio
  -16.000 dB vs the unity reference, peak 0.1585 at Master
  0 dB (also through the processor). Existing DSP tests render
  at the unity reference via ChipParams.outputTrimDb = 0;
  processor-level level thresholds were adjusted for the trim.
- Local verification (2026-12-12): Linux build succeeds
  (VST3 + Standalone + test/snapshot harnesses, -j1, XRandR /
  Xinerama / Xcursor disabled via configure-time flags only),
  all 129 tests pass, ui-capture.png re-taken (760 x 500,
  59,342 bytes) and visually checked: "Mod Wheel" selector
  showing "SLF Rate" in the SLF cell, version label v1.1.0,
  no overflow / overlap / clipped labels.
- GitHub upload and Mac build follow from this state (parent
  agent, browser route); DAW check of v1.1.0 pending.
