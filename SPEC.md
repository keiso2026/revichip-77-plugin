# ReviChip 77 - Specification v0.1 (draft)

Status: APPROVED by the user on 2026-12-07 ("proceed with the
recommended contents"), with all 6 decision points in section 9
approved as recommended. v1.0.0 source implementation is
COMPLETE (2026-12-07): Linux local build (VST3 + Standalone)
succeeds and every DSP test in section 11 passes (61 checks;
see PROGRESS.md for measured values). The preset re-selection
fix was folded in on 2026-12-12 (67 checks total), and the
v1.0.0 Mac build succeeded the same day on the user's
instruction (GitHub keiso2026/revichip-77-plugin, Actions
Run #1; see PROGRESS.md).
Date: 2026-12-07
Basis: Texas Instruments SN76477 datasheet (Complex Sound Generator)
and its published typical-application circuits. Behavioural model
written from the datasheet; no third-party emulation code is copied.

## 1. Purpose and position

- An instrument plugin (VSTi) modelling the TI SN76477 "Complex
  Sound Generator" (1978), the single-chip sound source used for
  arcade sound effects (shots, explosions, sirens, UFO sweeps).
- The real chip is NOT a melody PSG like the SN76489 (that is a
  separate, future project). It is a one-shot / gated effects
  synthesizer on one chip: a VCO, a super-low-frequency oscillator
  (SLF), a noise generator with its own filter, a logic mixer, an
  envelope generator with attack / decay, a one-shot timer and an
  output amplifier, all programmed on the real hardware by
  external resistors, capacitors and logic pins.
- This plugin turns those external parts and pins into knobs and
  switches, and adds the minimum MIDI handling needed to play it
  from a DAW: MIDI notes set the VCO pitch and act as the chip's
  system-enable / one-shot trigger.
- This is a behavioural / character model based on the datasheet,
  NOT a measured clone of one specific arcade board. Boards differ
  in their external parts, so the datasheet application sounds are
  starting points, not board-exact reproductions.

## 2. Basic information
- Name (proposed): ReviChip 77
- Series: new chip-synth series, standalone. Sits alongside
  TrialSynth / Simple FM Synth / Simple Additive Synth, but is a
  chip model, not a general-purpose synth.
- Type: Monophonic gated / one-shot effects synthesizer
  (instrument plugin). One chip = one voice.
- Vendor: keiso (internal metadata only. GUI shows the plugin
  name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RCH7
  (proposed; does not clash with RC76 / RC2A / RCDS / RV24 /
  RVRM / RVQR / RV48 / RVMT / SPlt / Smex / Haas / SFMS / SADS /
  Trgn / Trsy / RTAP)
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not re-queue
  the same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or
  later, fixed in both CMakeLists.txt (before project()) and the
  workflow; verified with vtool after the build. An
  empty/unparseable vtool result counts as unverified, not passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID (proposed): com.keiso.revichip77
- Repository (proposed): keiso2026/revichip-77-plugin (Public,
  needed for free GitHub Actions builds)
- Version display: small version label in the bottom-right corner
  of the GUI, taken from the project version definition
  (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README licence
  section, same as all other keiso plugins)
- The product name and GUI do NOT use "Texas Instruments" or "TI".
  "SN76477" appears only in this internal specification and in
  documentation describing what is modelled.

## 3. The chip, block by block (what is modelled)

Formulas below are the datasheet's own (f in Hz, t in seconds,
R in ohms, C in farads). The plugin exposes musical ranges
(section 5) instead of raw R/C values in v1.0; an R/C display
mode is a future candidate (section 9).

### 3.1 SLF oscillator (datasheet section 1)
- Normally 0.1 Hz to 30 Hz, will operate up to about 20 kHz.
  Frequency set by external R/C: f = 0.64 / (RSLF x CSLF).
- Two outputs: a 50 % duty square wave, fed to the mixer, and a
  triangle wave, fed to the VCO control when VCO Select is high.
  Both are modelled; the triangle is the chip's built-in siren /
  sweep source.

### 3.2 VCO (datasheet section 2)
- Square / pulse output. Its minimum frequency is set by external
  R/C: fmin = 0.64 / (RVCO x CVCO), and the control voltage sweeps
  it over an internal range of approximately 10:1.
- Control source is selected by the VCO Select pin: low = external
  control voltage (pin 16, 0 to about 2.35 V; higher voltage =
  LOWER frequency; above 2.35 V the VCO saturates and the output
  stage saturates with it), high = the SLF triangle.
- The Pitch Control pin varies the duty cycle of the VCO output
  (about 50 % with the pin left high; narrower pulses are
  attainable). Modelled as a Duty knob, default 50 %.
- In this plugin the "external control voltage" is supplied by
  the MIDI note (or the free-running Freq knob), and the 10:1
  sweep range is what the SLF depth works within (section 5).

### 3.3 Noise clock, generator and filter (datasheet sections 3-4)
- The noise generator is a pseudo-random shift register clocked
  by an internal noise clock (rate set by an external resistor,
  nominal 47 kohm; an external clock input also exists on the
  chip and is NOT modelled in v1.0).
- Its output passes through a variable-bandwidth low-pass noise
  filter whose -3 dB point is set by external R/C:
  f = 1.28 / (RNF x CNF). Modelled as a one-pole low-pass with a
  Cutoff knob; no resonance (the chip has none).
- The shift-register sequence is deterministic from a fixed seed,
  so presets and tests are reproducible. It is NOT a fresh random
  number per sample.

### 3.4 Mixer (datasheet section 5) - LOGIC, not a summing mixer
- The mixer performs a logical AND on the selected generator
  outputs. Combined sounds GATE each other; they do not add.
  This is the single most important character trait of the chip
  and is kept in v1.0 (decision point 4).
- Mixer Select pins C / B / A (pins 27 / 25 / 26) truth table:

  | C | B | A | Mixer output |
  |---|---|---|--------------|
  | 0 | 0 | 0 | VCO |
  | 0 | 0 | 1 | SLF |
  | 0 | 1 | 0 | Noise |
  | 0 | 1 | 1 | VCO AND Noise |
  | 1 | 0 | 0 | SLF AND Noise |
  | 1 | 0 | 1 | SLF AND VCO AND Noise |
  | 1 | 1 | 0 | SLF AND VCO |
  | 1 | 1 | 1 | Inhibit (no output) |

- The GUI presents this as one 8-position Mixer selector with the
  names above, not as three raw pin switches. "Inhibit" is kept
  as a real position (it is the chip's mute), labelled Mute.

### 3.5 System enable and one-shot (datasheet sections 6-7)
- System Inhibit (pin 9): high = output inhibited, low = enabled.
  Its high-to-low transition triggers the one-shot. In the plugin,
  a MIDI note-on is that transition; note-off is returning high.
- One-shot duration is set by external R/C:
  t = 0.8 x ROS x COS, maximum about 10 seconds. The one-shot
  does not make sound itself; it is an envelope source (3.6).
- Chip-faithful quirk kept in v1.0 (decision point 6): if the
  one-shot is cut short, its internal timing must still run out
  before it can be triggered again. In plugin terms, in One-Shot
  envelope mode a new note-on is ignored until the current
  one-shot period has elapsed (the decay tail may still be
  sounding; see 3.6). A GUI lamp shows the one-shot is active.

### 3.6 Envelope select, attack and decay (datasheet sections 8-9)
- Envelope Select pins 1 / 28 choose what gates the mixer output:

  | Pin 1 | Pin 28 | Envelope selected | Attack ramp starts on |
  |-------|--------|-------------------|-----------------------|
  | 0 | 0 | VCO | each positive edge of the VCO |
  | 0 | 1 | Mixer Only | system enable (note-on) |
  | 1 | 0 | One-Shot | system enable (note-on) |
  | 1 | 1 | VCO Alternating | every other positive edge of the VCO |

- "Mixer Only" passes the mixer output continuously while
  enabled, shaped only by the attack ramp. "VCO" gates the mixer
  output with the VCO square wave itself (the VCO is then both a
  sound source and the gate). "VCO Alternating" passes only every
  other VCO pulse.
- Attack time = RA x CA/D and Decay time = RD x CA/D (one shared
  timing capacitor on the chip; the plugin simply exposes Attack
  and Decay knobs in seconds).
- Chip-faithful quirks kept in v1.0:
  - In Mixer Only mode the Decay control has NO effect
    (datasheet states this explicitly).
  - In VCO / VCO Alternating modes the attack re-ramps on each
    (or every other) VCO positive edge, and decay is triggered
    by each high-to-low transition of the envelope, prolonging
    each pulse at a decaying level.
  - In One-Shot mode the sound is enabled only for the one-shot
    duration; attack starts at the trigger, decay starts when
    the one-shot ends.

### 3.7 Output amplifier (datasheet section 10)
- Modelled as a plain Master gain. The chip's output is limited
  to about 2.5 V peak-to-peak before clipping; the plugin keeps a
  simple 0 dBFS ceiling instead of modelling the amplifier's
  saturation in v1.0.

## 4. What is NOT modelled
- The external noise clock input (pin 3) and the external audio
  input through the feedback pin (pin 12). The latter would make
  this an effect plugin; it is a future candidate (section 9).
- The datasheet's multiplexer trick (switching the mixer select
  lines above 20 kHz so two sounds seem simultaneous). Future
  candidate (section 9); v1.0's mixer is the plain logic mixer.
- Power-supply / regulator behaviour, pin-level voltages, and
  component tolerance / unit-to-unit variation.
- Analog imperfections of the VCO and SLF beyond the stated
  waveforms (square / pulse and triangle): no drift, no jitter
  in v1.0.
- Polyphony. One chip is one voice (decision point 2).

## 5. Signal flow / DSP

```
MIDI note-on/off, Trigger button, Drone switch
  -> gate / one-shot logic (system enable)
SLF (square -> mixer, triangle -> VCO control)
VCO (pulse, freq from MIDI note or Freq knob, swept by SLF
     triangle within about a 10:1 range when SLF control is on)
Noise (deterministic shift register -> 1-pole low-pass)
  -> LOGIC MIXER (AND of selected sources, section 3.4)
  -> ENVELOPE (selected source, section 3.6, with Attack / Decay)
  -> Master gain -> stereo out (same signal both channels)
```

- Monophonic, last-note priority. While a note is held in a gated
  envelope mode, changing the note changes the VCO pitch without
  re-triggering the attack (the chip has no separate retrigger
  input; the enable line is what triggers).
- Sources are handled as logic-level (unipolar) signals through
  the mixer and envelope, and converted to a bipolar audio signal
  at the output stage, as on the chip.
- No oversampling in v1.0 (proposed): the chip's own output is a
  band-limited-by-its-era logic waveform, and the characteristic
  aliasing-free claim is not made; if the DAW check finds the
  pulse edges harsh in a bad way, a gentle one-pole output
  softening is the v1.1 candidate, not oversampling. The noise
  filter and envelope run at audio rate.
- All parameters smoothed over a few ms where a zipper or click
  would otherwise occur (Freq, Duty, SLF Rate, Noise Clock,
  Noise Filter, Master). Mixer / Envelope mode switches change
  at the next gate edge where the chip would also change state,
  otherwise immediately with a short (about 5 ms) crossfade.
- Sample rates 44.1 kHz to 192 kHz. Denormal protection included.
  Silence (no gate, no one-shot running) produces digital silence
  apart from nothing: the noise generator never leaks through a
  closed gate, matching the chip's inhibited state.
- Pitch bend: +/-2 semitones, applied to the MIDI-note pitch
  (proposed; the chip has no pitch bend, this is a playability
  addition and is labelled as such in the README).
- No portamento and no velocity sensitivity by default in v1.0
  (decision points 3 and 5). CC120 / CC123 (all sound off /
  all notes off) and a GUI PANIC button stop everything,
  including a running one-shot.

## 6. Parameters (automatable unless noted)

| Parameter | Range | Default | Notes |
|---|---|---|---|
| VCO Pitch Source | MIDI / Free | MIDI | Free = the Freq knob alone, for fixed effects tones and Drone use |
| VCO Freq (Free) | 20 Hz - 8 kHz, log | 440 Hz | Used in Free mode; in MIDI mode it is a +/- offset of 0 (not exposed separately) |
| VCO Duty | 10 - 90 % | 50 % | Chip Pitch Control pin. Applies to constant tones; also colours FM sweeps |
| VCO Control | External / SLF | External | Chip VCO Select pin. External = MIDI / Free pitch. SLF = triangle sweeps the VCO |
| SLF Depth | 0 - 100 % | 100 % | Convenience control (the chip feeds the triangle at full depth). 100 % = up to about the chip's 10:1 sweep. Active only when VCO Control = SLF |
| SLF Rate | 0.05 Hz - 8 kHz, log | 2 Hz | Extended beyond the chip's normal 0.1-30 Hz so the SLF square can also serve as an audio-rate mixer source (decision point 5) |
| Noise Clock | 200 Hz - 50 kHz, log | 8 kHz | Internal noise clock rate (chip noise clock resistor) |
| Noise Filter | 100 Hz - 18 kHz, log | 4 kHz | One-pole low-pass, -3 dB point as in the datasheet formula |
| Mixer | 8 positions (section 3.4) | VCO | Includes Mute (Inhibit) |
| Envelope Select | VCO / Mixer Only / One-Shot / VCO Alt | Mixer Only | Section 3.6 |
| Attack | 0.001 - 10 s, log | 0.005 s | No effect retrigger behaviour differs per envelope mode (3.6) |
| Decay | 0.001 - 10 s, log | 0.3 s | No effect in Mixer Only mode (chip quirk) |
| One-Shot Time | 0.01 - 10 s, log | 0.5 s | Used only in One-Shot envelope mode |
| Drone | OFF / ON | OFF | Holds the system enabled without a MIDI note (standalone / sound-design use). Note-on still re-triggers the one-shot |
| Velocity to Level | OFF / ON | OFF | Decision point 5. OFF = chip behaviour |
| Master | -24 to +12 dB | 0 dB | Output amplifier gain |
| Trigger | button (not automatable) | - | Fires the gate / one-shot once from the GUI |
| PANIC | button (not automatable) | - | Stops gate, one-shot and envelope immediately |

## 7. Presets (10 or more from v1.0 - standing user rule)

Factory presets, applied only on selection. Values are starting
points to be fixed at implementation. Presets 2-13 are named
after the SN76477 datasheet's own typical-application circuits
(figures 7-14); they are inspired by those circuits' intent, NOT
measured reproductions of a specific board.

1. Init - VCO only, Mixer Only envelope, plain gated tone
2. Steam Train - Noise + SLF gating, slow attack
3. Prop Plane - VCO with SLF sweep, low rate
4. Race Car - VCO, SLF control, rising sweep character
5. Crash - Noise burst into a Race-Car-like tone (one-shot)
6. Siren - SLF triangle sweeping the VCO, Mixer Only
7. Space War - VCO AND Noise, fast SLF sweep
8. Phasor Gun - fast downward-style sweep, One-Shot
9. Gunshot - Noise, One-Shot, very short, fast decay
10. Explosion - Noise, One-Shot, long decay, low filter
11. Bird Chirp - VCO, SLF control at chirp rate, short gates
12. Musical Organ - VCO, Mixer Only, steady tone, Duty off 50 %
13. Train Whistle - VCO + SLF vibrato-like slow sweep over a
    noise bed (SLF AND VCO AND Noise at low rate)
14. UFO Sweep - slow wide SLF sweep of the VCO, long attack

Plus the standard features (standing user rule, 2026-12-03):
- User presets: save current settings under a user-given name,
  shown in the same preset menu below a separator as
  "User: <name>", with save / delete. Stored as one JSON file per
  preset in the user's application data folder under
  keiso/ReviChip 77/User Presets. No file IO on the audio thread.
- A/B comparison: two snapshots A and B, edits auto-kept in the
  selected side, one-button toggle, A->B copy button (label ">",
  width 28 px, per the ReviComp 2A v1.0.1 fix), contents stored
  in the plugin state so they survive DAW project save/load.

## 8. GUI (draft)

```
        ReviChip 77                 [ Trigger ] [ PANIC ]
        Preset [________ v]   [A] [>] [B]      Drone [ ]

        VCO                        SLF
        Pitch [ MIDI | Free ]      Rate   ( 2.0 Hz )
        Freq  ( 440 Hz )           Control [ Ext | SLF ]
        Duty  ( 50 % )             Depth  ( 100 % )

        NOISE                      MIXER
        Clock ( 8 kHz )            [ VCO            v ]
        Filter( 4 kHz )

        ENVELOPE                   OUTPUT
        Select[ Mixer Only v ]     Master ( 0 dB )
        Attack( 5 ms )             One-shot lamp ( )
        Decay ( 300 ms )
        One-Shot Time ( 0.5 s )
                                            v1.0.0
```

- Title: "ReviChip 77" only (no developer name).
- Mixer and Envelope Select are dropdown / segmented selectors
  showing the resulting function names (VCO AND Noise etc.),
  not raw pin numbers; the pin truth tables live in the README.
- The one-shot active lamp is a plain indicator, not a control.
- Window size to be fixed at implementation and verified
  arithmetically so nothing overflows (FM Synth lesson).
  Draft target: about 760 x 500.

## 9. Decision points for the user (with recommendations)

1. Name and code: "ReviChip 77" / RCH7?
   ★ Recommended: YES. "Revi" matches the other series, "Chip"
   is generic, "77" points at the modelled chip without using a
   company name, and RCH7 does not clash with existing codes.
2. Monophonic, one chip = one voice?
   ★ Recommended: YES for v1.0. The real chip is a single voice;
   polyphony would mean stacking several chip models, which is
   a different (and legitimate) v1.1 question once the single
   voice is verified. MIDI handling is last-note priority.
3. Pitch handling: Pitch Source MIDI / Free, pitch bend +/-2
   semitones, NO portamento in v1.0?
   ★ Recommended: YES. MIDI notes are the plugin's substitute
   for the chip's external control voltage; Free covers fixed
   effects tones and Drone use. Portamento has no chip
   counterpart (the control voltage moves as fast as it is
   driven) and can be judged after the DAW check.
4. Mixer: chip-faithful LOGIC (AND) mixer only, no summing mode?
   ★ Recommended: YES for v1.0. The AND gating IS the SN76477
   sound; a summing mixer would make it a generic 3-source
   synth. A "Sum" convenience mode is a v1.1 candidate.
5. Playability additions kept minimal and defaulted to chip
   behaviour: SLF Rate extended to 8 kHz (default use stays in
   the chip's 0.1-30 Hz), Velocity to Level default OFF,
   SLF Depth default 100 % (= chip full depth)?
   ★ Recommended: YES. Each addition is one knob or switch, is
   labelled as an addition in the README, and at its default
   the plugin behaves as the chip does.
6. One-shot retrigger: chip-faithful (a new trigger is ignored
   until the current one-shot period has elapsed)?
   ★ Recommended: YES. It is audible behaviour on real hardware
   (rapid re-fires do not restart an explosion), the lamp shows
   why a trigger was ignored, and PANIC always stops it. A
   free-retrigger mode is a v1.1 candidate if it feels wrong in
   the DAW.

Approving this spec as-is means approving the ★ recommendations
above. Any point can be changed individually.

## 10. Out of scope / future candidates
- SN76489 plugin: a different chip (3 square voices + noise,
  melody PSG). Separate project, already noted by the user
  (2026-12-04) for a later consultation; nothing is shared with
  this specification except the build pipeline.
- Polyphonic version (multiple chip voices) - see decision 2.
- Multiplex mode: the datasheet's own trick of switching mixer
  selections above 20 kHz so gated sources appear simultaneous
  with controllable balance.
- Effect version using the chip's external input (feedback pin),
  letting the envelope / mixer logic process live audio.
- R/C value display mode: showing each knob also as the
  equivalent external resistor / capacitor value from the
  datasheet formulas, for users who want to compare against
  real circuits or application notes.
- Summing mixer mode, free-retrigger one-shot mode, output
  softening - all v1.1 candidates gated on the DAW check.

## 11. Verification before delivery
- Linux local build first (VST3 / Standalone) as a code check only.
- DSP tests against the datasheet behaviour (tolerances are part
  of the spec, not loosened later):
  - VCO pitch: MIDI A4 in External control reads 440 Hz within
    +/-0.5 %; Duty 50 % gives a square wave (odd harmonics
    dominant), Duty 25 % measurably thins the spectrum.
  - SLF control: with Depth 100 % the VCO sweep spans close to
    the chip's approximately 10:1 range; Depth 0 % leaves the
    pitch steady.
  - SLF outputs: square to the mixer at the set rate; at an
    audio-rate setting the SLF-only mixer output is a square
    tone at that rate.
  - Noise: deterministic sequence (two fresh instances produce
    identical output for identical settings); Noise Filter
    cutoff measures near the set -3 dB point within +/-20 %.
  - Mixer truth table: all 8 selections verified at logic level,
    including AND gating (VCO AND Noise is silent while either
    source is low) and Mute producing silence.
  - Envelope select: all 4 modes verified - Mixer Only passes
    continuously and ignores Decay; One-Shot ends at the set
    duration within +/-10 %; VCO mode gates at the VCO rate;
    VCO Alternating passes every other pulse only.
  - Attack / Decay: a 0.1 s setting reaches its ramp target
    within +/-20 % of the expected time in One-Shot mode.
  - One-shot: a trigger during the active period does NOT
    restart it (chip quirk); a trigger after it does; PANIC
    silences a running one-shot within one buffer.
  - MIDI: last-note priority, note-off ends gated modes, held
    note changes pitch without re-firing the attack, CC120 /
    CC123 silence everything.
  - State: all parameters, A/B snapshots and the selected preset
    behaviour survive a save / load round trip; user presets
    save / list / delete.
  - No NaN / divergence at parameter extremes (SLF 8 kHz,
    Noise Clock 50 kHz, Attack / Decay at minimum together).
- GUI layout budget verified arithmetically before the Mac build.
- Mac build on GitHub Actions; vtool minos reported separately
  for Intel and Apple Silicon. An empty result is reported as
  unverified, not passed.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do not
  call the plugin finished before that confirmation. The most
  useful DAW check is whether the classic one-shot effects
  (Gunshot / Explosion / Phasor Gun) fire and end as expected
  from short MIDI notes.

## 12. Confirmed / standing rules applied in this draft
1. Datasheet-first modelling: the chip's logic (mixer truth
   table, envelope select, one-shot and decay quirks) is kept
   even where a generic synth would behave differently; every
   deliberate addition (MIDI pitch, pitch bend, Drone, SLF Depth,
   extended SLF range, velocity switch) is labelled as an
   addition and defaults to chip behaviour.
2. Standard features from the start: 10+ factory presets, user
   presets, A/B comparison with A->B copy (">" label, 28 px),
   PANIC, small version display from the project definition,
   GUI shows the plugin name only.
3. Build does NOT start on this draft alone; source
   implementation starts only after the user approves the
   specification contents. The Mac build (including any GitHub
   upload) still waits for a separate instruction, following
   the pattern of ReviComp 2A / DS and ReviMeter.

## 13. v1.1.0 additions (user requests, 2026-12-12)

Approved by the user on 2026-12-12 ("おすすめのまま進めて" for the
mod wheel design, plus the program change / CC / Master requests
in the same message). The user confirmed the v1.0.1 preset-stop
fix in the DAW before asking for these.

### 13.1 Modulation wheel (CC1), selectable destination
- New append-only parameter "Mod Wheel Destination"
  (modWheelDest): Off / SLF Rate / SLF Depth / VCO Duty /
  Noise Filter. Default SLF Rate.
- Common principle: at wheel 0 the sound is exactly the
  preset / knob sound; raising the wheel only adds on top.
  The wheel position is a performance control: never saved in
  presets or state, 0 at startup / state load, smoothed over
  ~25 ms against zipper noise.
- Mappings (wheel w = 0..1):
  - SLF Rate: rate x 16^w (log), clamped to the 8 kHz
    parameter ceiling.
  - SLF Depth: effective sweep depth = base + w x (100 - base)
    in %, where base is the Depth knob in SLF VCO-control mode
    and 0 in External mode. So in SLF mode the depth is raised
    towards 100 % (no effect at Depth 100 %, by design), and in
    External mode the wheel brings the SLF triangle sweep in
    from nothing (vibrato-like use on Init / Musical Organ).
  - VCO Duty: duty pulled from its setting towards 10 %.
  - Noise Filter: cutoff opened from its setting towards
    18 kHz in the log domain.
- Factory presets carry a default destination: Init /
  Musical Organ / Train Whistle = SLF Depth; Crash / Gunshot /
  Explosion = Noise Filter; all others = SLF Rate. The
  destination is included in user presets and A/B snapshots;
  pre-v1.1.0 user presets without one load with SLF Rate.
- GUI: "Mod Wheel" selector in the SLF cell's spare space.

### 13.2 MIDI program change + CC mapping
- PC 0-13 = factory presets in menu order; PC 14+ = user
  presets in menu (name-sorted) order. Adding/deleting a user
  preset renumbers later ones (README notes this).
  Out-of-range PCs are ignored; bank select is ignored.
  A PC behaves exactly like a menu selection (v1.0.1 voice
  stop, Drone resume, GUI display follows). Threading: the
  audio thread only records the program number; the change is
  applied on the message thread via AsyncUpdater (user-preset
  loading reads files), same pattern as ReviDrum V.
- CCs write the actual parameters (GUI knobs follow; log
  parameters mapped in the log domain): CC7 Master
  (-24..+12 dB linear), CC20 SLF Rate, CC21 SLF Depth,
  CC22 VCO Duty, CC23 Noise Clock, CC24 One-Shot Time,
  CC25 VCO Freq (Free), CC26 Mixer Select (value/16),
  CC27 Envelope Select (value/32), CC28 Drone (64+ = ON),
  CC72 Decay, CC73 Attack, CC74 Noise Filter. Full table in
  the README.
- CC64 sustain pedal: while held, the gate stays open after
  the last note-off; releasing the pedal closes it. One-Shot
  mode is unchanged (a running one-shot ends on schedule).
  PANIC / CC120 / CC123 also clear the pedal state so the
  gate cannot be re-held by a stuck pedal.
- CC120 / CC123 panic behaviour unchanged.

### 13.3 Master excluded from presets; -16 dB output trim
- Master is removed from factory preset application, user
  preset save/load and A/B snapshots (user request: preset
  changes kept resetting the level they had set, and A/B
  comparison should not mix in a volume difference). Old
  user preset files / A/B data containing a Master value have
  it ignored on load. Master is still saved/restored in the
  DAW project state.
- The output stage carries a fixed -16 dB trim on top of
  Master (user request: the raw output was too hot and they
  ran the DAW input at -16 dB). Master range unchanged
  (-24..+12 dB); Master 0 dB peaks at about 0.158 (-16 dBFS).
