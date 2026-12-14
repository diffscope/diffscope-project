---
name: dspx
description: Read, inspect, validate, modify, and generate DiffScope Project Exchange (DSPX 1.0.0) project files. Use when working with .dspx files, inspecting or editing tracks, clips, notes, phonemes, parameters, dynamic singer mixing, DiffScope workspace extensions (key signatures, loop range, embedded audio, audio DSP chains), built-in DiffScope audio effects, or DiffSinger parameter curves and score conventions.
---

# DSPX Project Handling

Process DiffScope Project Exchange (`.dspx`, version `1.0.0`) files using the bundled specification, DiffScope extension references, and helper script.

## Core Format Facts

- **Container format:** A `.dspx` file is UTF-8 JSON stored either uncompressed or compressed with Zstandard (zstd magic bytes `28 B5 2F FD`). DiffScope writes zstd-compressed `.dspx` files by default and reads both compressed and plain JSON transparently. Always inspect the magic bytes or use `scripts/dspx_tool.py` before opening a `.dspx` file as text.
- **Root structure:** A valid DSPX `1.0.0` document is a JSON object with `version: "1.0.0"`, `content` (`global`, `master`, `timeline`, `tracks`, `workspace`), and optional `$schema` (`"https://dspx.diffscope.org/schema/1.0.0/dspx.schema.json"`).
- **Musical time:** Fixed resolution of `480` ticks per quarter note (TPQN). `timeline.timeSignatures[*].index` is a zero-based measure index, whereas `timeline.tempos[*].pos`, `timeline.labels[*].pos`, and `clip.time.pos` are project ticks.
- **Clip coordinates:** A clip maps content tick `t` to project tick `pos - clipStart + t`. Its visible range in content coordinates is `[clipStart, clipStart + clipLen)`. `time.length == 0` indicates an unbounded content length. Notes, parameter curves, and dynamic mixing anchors inside a singing clip use content-relative ticks.
- **Non-tick time units:** `phoneme.start` is in milliseconds relative to note onset and may be negative. `vibrato.start` and `vibrato.end` are ratios of note length in `[0, 1]`. `vibrato.freq` is in hertz.
- **Gain and pan:** `control.gain` is in decibels (dB). Very small negative values such as `-1e308` represent silence (`0` linear gain). `control.pan` is in `[-1, 1]`.
- **Normalized parameter scaling:** DiffScope stores parameter sample integers (`free.values[*]` and `anchor.nodes[*].y`) as `round(normalized * 8064000)` where `normalized` is in `[0, 1]`. Each parameter combines three curve lists: `edited` overrides `original`, and `transform` scales the base value by `2 * transform` (with `0.5` or `4032000` as identity) before clamping to `[0, 1]`. Within any single curve list, `anchor` overrides `free`.

## Reference Index

Load only the reference files needed for the current task:

- **Base JSON Schema (authoritative v1.0.0 structure, types, and bounds):** [references/spec/dspx.schema.json](references/spec/dspx.schema.json)
- **Base DSPX 1.0.0 semantics (time, clip trimming, parameter evaluation, Fritsch-Butland cubic Hermite interpolation):** [references/spec/guide.md](references/spec/guide.md)
- **DiffScope `workspace.diffscope` extensions (editor metadata, loop, master multichannel output, key signatures, track visuals, audio clip path metadata, embedded audio, clip default language, mixed singer names):** [references/diffscope-workspace.md](references/diffscope-workspace.md)
- **DiffScope `audioDSP` effect chains and built-in effect unit schemas (`gain`, `channelmapper`, `equalizer`, `compressor`, `deesser`, `reverb`):** [references/diffscope-audio-dsp.md](references/diffscope-audio-dsp.md)
- **DiffSinger synthesis conventions (`sources.category == "diffsinger"`, all 10 parameter definitions and exact value conversions, `singer.extra`, slurs, continuations, phonemes, and reserved tokens):** [references/diffsinger-conventions.md](references/diffsinger-conventions.md)
- **Editing invariants and pitfalls (sequence uniqueness, curve encoding rules, safe mutation checklist):** [references/editing-invariants.md](references/editing-invariants.md)

## Recommended Workflow

Use the bundled CLI tool `scripts/dspx_tool.py` to avoid binary read errors and context overflow from large `free` parameter arrays or base64 `embeddedAudio` payloads.

1. **Inspect before reading raw JSON:**
   ```bash
   python <skill>/scripts/dspx_tool.py inspect path/to/project.dspx
   ```
   This reports compression status, project metadata, timeline summary, track and clip counts, DiffScope workspace extensions, audio DSP chains, parameter coverage, and embedded audio sizes without dumping large arrays.

2. **Query specific paths or unpack for targeted editing:**
   ```bash
   python <skill>/scripts/dspx_tool.py query path/to/project.dspx "content.tracks[0].clips[0].notes"
   python <skill>/scripts/dspx_tool.py unpack path/to/project.dspx -o work.json --indent 2
   ```
   Pass `--strip-heavy` on `query` or inspect summaries first when clips contain dense parameter curves or embedded audio.

3. **Convert between human-readable DiffSinger parameter values and stored DSPX integers:**
   ```bash
   python <skill>/scripts/dspx_tool.py convert-param pitch --to-dspx 6000
   python <skill>/scripts/dspx_tool.py convert-param breathiness --from-dspx 8064000
   ```

4. **Edit safely:**
   - Preserve unknown keys in any `workspace` object, unknown `audioDSP` entries, and unedited `embeddedAudio` entries.
   - Maintain every ordering, uniqueness, and range invariant documented in [references/editing-invariants.md](references/editing-invariants.md).
   - When modifying `content.workspace.diffscope.embeddedAudio` or `AudioClip.workspace.diffscope.audio.embeddedKey`, keep references consistent.

5. **Validate and repack:**
   ```bash
   python <skill>/scripts/dspx_tool.py validate work.json
   python <skill>/scripts/dspx_tool.py pack work.json -o output.dspx
   ```
   Use `--no-compress` on `pack` only when uncompressed plain JSON output is explicitly requested. Match the input file's compression mode unless instructed otherwise.
