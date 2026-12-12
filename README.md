# ReviChip 77

Monophonic gated / one-shot effects synthesizer by keiso, modelling
the SN76477 "Complex Sound Generator" chip (1978) from its
datasheet. The product name and GUI do not use any company name;
the chip is the behavioural model only.

- One chip = one voice: VCO (pulse, duty control), SLF oscillator
  (square to the mixer, triangle sweeping the VCO over up to about
  10:1), shift-register noise (deterministic, fixed seed) through
  a one-pole noise filter
- The mixer is the chip's LOGIC mixer: selected sources are ANDed
  (they gate each other), never summed. 8 selections including
  Mute (the chip's Inhibit)
- Envelope select: VCO / Mixer Only / One-Shot / VCO Alternating,
  with the chip's quirks kept - Decay has no effect in Mixer Only
  mode, and a one-shot cannot be retriggered until its period
  (0.01-10 s) has elapsed
- Output is the chip-style unipolar logic-level signal
  (0..1 x envelope): a low logic level is true silence
- MIDI notes act as the chip's external control voltage + system
  enable (last-note priority, legato pitch changes do not re-fire
  the attack); pitch bend +/-2 semitones; Free pitch mode and a
  Drone switch for keyboard-less sound design; GUI Trigger and
  PANIC buttons; CC120 / CC123 stop everything
- Playability additions (labelled, defaulting to chip behaviour):
  SLF Depth (100 % = chip full depth), SLF Rate extended to
  8 kHz, Velocity to Level (default OFF)
- Modulation wheel (CC1) with a selectable destination (Off /
  SLF Rate x1-x16 / SLF Depth / VCO Duty / Noise Filter); at
  wheel 0 the preset sound is unchanged, raising the wheel only
  adds on top. Each factory preset carries a sensible default
  destination. The wheel position itself is a performance
  control and is not saved in presets or project state
- MIDI program change selects presets (PC 0-13 factory,
  PC 14+ user presets in menu order) and the main parameters
  answer to CCs (see the MIDI table below); sustain pedal
  (CC64) holds the gate
- Master volume is NOT part of presets or A/B comparison:
  changing presets never resets the output level you set (it is
  still saved in the DAW project). The output stage has a fixed
  -16 dB trim, so Master at 0 dB peaks at about -16 dBFS
- 14 factory presets named after the datasheet's own application
  circuits (Steam Train, Race Car, Siren, Space War, Phasor Gun,
  Gunshot, Explosion, Bird Chirp, ...), user preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in
  the DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.1.0 source implementation complete on 2026-12-12
(modulation wheel with selectable destination, MIDI program
change + CC mapping, Master excluded from presets, fixed
-16 dB output trim; see Changelog). Linux local build and all
DSP tests pass; Mac build and DAW check of v1.1.0 are pending.
The previous v1.0.1 Mac build succeeded on 2026-12-12 (GitHub
Actions Run #5, artifact ReviChip77-macOS with VST3 + AU; vtool
minimum macOS Intel 10.13 / Apple Silicon 11.0 for all formats),
and the user confirmed its preset-switch fix in the DAW. See
SPEC.md and PROGRESS.md.

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動実行は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `ReviChip77-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `ReviChip 77.vst3`
   - `ReviChip 77.component`

### 3. Mac にインストールする

| ファイル | コピー先 |
|---|---|
| `ReviChip 77.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviChip 77.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

### 4. 隔離属性を外す（未署名ビルドのため必要）

そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviChip 77.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviChip 77.component"
```


#### 毎回コマンドを入力しなくて済む方法（Automator のフォルダアクション）

一度設定しておくと、プラグインをコピー先フォルダへ入れた時点で隔離属性が自動で外れるので、上のコマンドを毎回入力しなくて済みます。

1. Automator を起動し、新規書類で「フォルダアクション」を選びます
2. 画面上部で、対象フォルダに `~/Library/Audio/Plug-Ins/VST3` を指定します
3. 左側のライブラリから「シェルスクリプトを実行」を右側へドラッグします
4. シェルは `/bin/bash`、**入力の引き渡し方法は「引数として」に変更**します（「stdinへ」のままだとファイル名が渡らず、動きません）
5. スクリプト欄に次を貼り付けます

```sh
for f in "$@"
do
    case "$f" in
        *.vst3|*.component)
            xattr -dr com.apple.quarantine "$f"
            ;;
    esac
done
```

6. 名前を付けて保存します（例：`VST3検疫解除`）
7. AU（`.component`）も使う場合は、対象フォルダを `~/Library/Audio/Plug-Ins/Components` にした同じフォルダアクションをもう1つ作ります

注意：このフォルダへ入れた `.vst3` / `.component` は、出所を問わず自動で隔離属性が外れます。自分でビルドしたものや、信頼できる入手先のものだけを入れてください。DAW で認識されないときは、上のコマンドを手動で実行してください。

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. 楽器一覧に **ReviChip 77**（keiso 製）が表示されれば成功です
3. 短いMIDIノートで Gunshot／Explosion／Phasor Gun などのOne-Shotプリセットが鳴って自然に終わるか、Siren／UFO Sweep のスイープ感、PANICで即止まるかを確認してください

## MIDI

### Program change

| PC | Preset |
|---|---|
| 0-13 | Factory presets, in menu order (0 = Init, 1 = Steam Train, ..., 13 = UFO Sweep) |
| 14+ | User presets, in menu order (sorted by name): 14 = first user preset, 15 = second, ... |

Note: because user presets are numbered by their position in
the menu, adding or deleting a user preset renumbers the ones
after it. Out-of-range program numbers are ignored. Bank select
is not used. Changing preset by program change behaves exactly
like choosing it in the menu, including stopping a sounding
voice (Drone resumes with the new preset).

### Control change

| CC | Parameter | Mapping |
|---|---|---|
| 1 | Modulation wheel | Destination selectable in the GUI (Off / SLF Rate / SLF Depth / VCO Duty / Noise Filter) |
| 7 | Master | -24 to +12 dB, linear |
| 20 | SLF Rate | 0.05 Hz to 8 kHz, log |
| 21 | SLF Depth | 0 to 100 % |
| 22 | VCO Duty | 10 to 90 % |
| 23 | Noise Clock | 200 Hz to 50 kHz, log |
| 24 | One-Shot Time | 0.01 to 10 s, log |
| 25 | VCO Freq (Free) | 20 Hz to 8 kHz, log |
| 26 | Mixer Select | 8 steps (value / 16) |
| 27 | Envelope Select | 4 steps (value / 32) |
| 28 | Drone | 64+ = ON |
| 64 | Sustain pedal | Holds the gate after note-off until released (One-Shot mode unchanged) |
| 72 | Decay | 0.001 to 10 s, log |
| 73 | Attack | 0.001 to 10 s, log |
| 74 | Noise Filter | 100 Hz to 18 kHz, log |
| 120 / 123 | All sound off / all notes off | Stops everything, including a running one-shot |

Parameter CCs update the actual parameter values, so the GUI
knobs follow. Pitch bend is +/-2 semitones.

## Changelog

### v1.1.0 (2026-12-12)

- Modulation wheel (CC1) support with a selectable destination
  (user request): Off / SLF Rate (x1-x16, log, clamped at
  8 kHz) / SLF Depth (raised towards 100 %; in External VCO
  control mode the wheel brings the SLF sweep in from nothing,
  for vibrato-like use) / VCO Duty (pulled towards 10 %) /
  Noise Filter (opened towards 18 kHz, log). At wheel 0 the
  preset sound is exactly unchanged. Each factory preset sets
  its own default destination (e.g. Siren / UFO Sweep = SLF
  Rate, Explosion / Gunshot = Noise Filter, Init / Musical
  Organ = SLF Depth); the destination is saved in user presets
  and A/B slots. The wheel position is smoothed (~25 ms) and
  is not saved anywhere.
- MIDI program change selects presets: PC 0-13 factory, PC 14+
  user presets in menu order (adding/deleting user presets
  renumbers later ones). The GUI preset display follows.
- CC mapping added (see the MIDI table above), including
  sustain pedal CC64 holding the gate (One-Shot mode
  unchanged). CC120 / CC123 panic behaviour is unchanged.
- Master is no longer part of presets or A/B comparison
  (user request): changing presets no longer resets Master to
  0 dB. Master is still saved in the DAW project state, and
  old user preset files that contain a Master value have it
  ignored on load.
- Output level lowered by a fixed 16 dB (user request): with
  Master at 0 dB the output now peaks at about -16 dBFS
  (measured exactly -16.00 dB against the previous version).
  The Master range (-24 to +12 dB) is unchanged, so the old
  level is still reachable by raising Master.

### v1.0.1 (2026-12-12)

- Fix (user DAW report): switching to another preset while a sound
  was playing morphed the sounding voice into the new preset and
  could leave it droning on. Applying a preset (factory or user)
  now fades the voice out over about 8 ms and resets the gate /
  one-shot / envelope, so the next note-on (or Trigger) starts
  the new preset from the beginning. A key held through the
  switch stays silent until re-struck. Exception: with Drone ON
  the gate re-fires after the fade, so the drone resumes with
  the new preset (Drone stays ON across preset changes). A/B
  switching and plain knob operation are unchanged.

### v1.0.0 (2026-12-07)

- First release. Mac build succeeded 2026-12-12 (Actions Run #1).

## Licence

AGPLv3. See LICENSE.
