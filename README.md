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
- 14 factory presets named after the datasheet's own application
  circuits (Steam Train, Race Car, Siren, Space War, Phasor Gun,
  Gunshot, Explosion, Bird Chirp, ...), user preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in
  the DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.0.1 fix implemented on 2026-12-12 (applying a preset
while sounding now fades the voice out and resets it instead of
morphing it into the new preset; see Changelog). The v1.0.0 Mac
build succeeded on 2026-12-12 (GitHub Actions Run #1, artifact
ReviChip77-macOS with VST3 + AU; vtool minimum macOS Intel 10.13
/ Apple Silicon 11.0 for all formats) and its DAW check reported
a very good sound character and working preset re-selection.
DAW check of v1.0.1 is pending. See SPEC.md and PROGRESS.md.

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

## Changelog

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
