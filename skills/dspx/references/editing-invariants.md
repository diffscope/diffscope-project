# DSPX Editing Invariants and Validation Checklist

Beyond JSON Schema type and bound validation ([spec/dspx.schema.json](spec/dspx.schema.json)), DiffScope and OpenDSPX enforce structural and semantic invariants. Violating any rule below can cause load rejection, validation errors, or data loss.

## File Container and Encoding

- **Compression detection:** Check the first 4 bytes. If they equal `28 B5 2F FD`, decompress with Zstandard before parsing UTF-8 JSON. Otherwise parse directly as UTF-8 JSON.
- **Output encoding:** UTF-8 JSON without BOM. DiffScope compresses `.dspx` files with zstd by default. Preserve the original file's compression mode unless instructed otherwise.
- **Schema property:** Root `$schema` is optional. If present, set it to `"https://dspx.diffscope.org/schema/1.0.0/dspx.schema.json"`.

## Integer and Numeric Bounds

- Standard tick positions, lengths, and indices must fit in signed 32-bit integers (`0..2147483647` unless signed is explicitly allowed).
- **No 32-bit overflow on sums:**
  - `clip.time.pos + clip.time.clipLen <= 2147483647`
  - `clip.time.clipStart + clip.time.clipLen <= 2147483647`
  - `note.pos + note.length <= 2147483647`
  - `loop.start + loop.length <= 2147483647`
  - `freeCurve.start + len(freeCurve.values) * 5 <= 2147483647`
  - `anchorCurve.start + node.x <= 2147483647`
- **Decibel gain finiteness:** `10^(control.gain / 20)` must be a finite floating-point number (very large positive dB values overflow). Large negative values such as `-1e308` are valid and evaluate to `0.0` linear gain.
- **Time signatures:** `denominator` must be a power of two in `{1, 2, 4, 8, 16, 32, 64, 128}`. `numerator >= 1` and `numerator <= floor(2147483647 / 1920)` (`1118481`) in DiffScope.
- **Tempos:** `value` must be in `[10, 1000]` BPM.

## Sequence Uniqueness and Ordering

The following arrays require unique keys within their parent container and should be kept sorted in ascending order:

| Container | Unique Key Field | Additional Rules |
| --- | --- | --- |
| `content.timeline.tempos` | `pos` | Include at least one tempo at `pos: 0` for well-defined timing. |
| `content.timeline.timeSignatures` | `index` | Include an entry at `index: 0` for well-defined measure lengths. |
| `content.workspace.diffscope.keySignatures` | `pos` | `mode` in `0..4095`, `tonality` in `0..11`, `accidentalType` in `{0, 1}`. |
| `note.phonemes.original` | `start` | `start` is signed ms relative to note onset. |
| `note.phonemes.edited` | `start` | `start` is signed ms relative to note onset. |
| `sources.mix` | `pos` | Each `ratio` must match `sources.singers.length - 1` entries. |

`content.timeline.labels`, `content.tracks[*].clips`, and `singingClip.notes` allow duplicate `pos` values (overlapped items are permitted by the schema, though DiffScope marks overlapped clips/notes accordingly).

## Parameter Curve Encoding Rules

Inside every `clip.params[paramId]` (`original`, `transform`, `edited`):

1. **Free curves (`type: "free"`):**
   - `step` must be `5`.
   - In DiffScope, `start` must be `>= 0` and divisible by `5` (`start % 5 == 0`).
   - All `values` are signed 32-bit integers. For DiffScope normalized parameters, values lie in `[0, 8064000]`.
   - Do not overlap free curves within the same curve list.

2. **Anchor curves (`type: "anchor"`):**
   - `node.x` is relative to `curve.start` and must be `>= 0`.
   - Absolute anchor position is `absX = curve.start + node.x`.
   - Within a single anchor curve, `node.x` values must be strictly increasing.
   - Across all anchor curves in the same layer (`original`, `transform`, or `edited`), absolute `absX` positions must be unique and non-negative (`>= 0`).
   - Set the final node of every anchor curve segment to `interp: "none"` to terminate interpolation cleanly.
   - Valid `interp` values are `"none"`, `"linear"`, and `"hermite"`.

3. **Parameter key naming:**
   - DiffScope restricts parameter keys in `clip.params` to non-empty identifiers. Use standard keys from [diffsinger-conventions.md](diffsinger-conventions.md) when targeting DiffSinger.

## Singer and Mixing Ratio Invariants

- Every `MixedSinger.singers` and `Sources.singers` array must have at least 1 singer (`minItems: 1`).
- Every `ratio` array (`MixedSinger.ratio` and `DynamicMixingAnchor.ratio`) must satisfy:
  1. `len(ratio) == len(singers) - 1`
  2. Every element `r` satisfies `0 <= r <= 1`
  3. `sum(ratio) <= 1`
- The implicit weight of the final singer is `1 - sum(ratio)`.

## Safe Mutation Rules

- **Preserve unknown extensions:** Never strip unrecognized keys in `workspace` objects, unrecognized `audioDSP` entries, or `singer.extra` fields.
- **Maintain embedded audio consistency:** If removing or replacing an `AudioClip` that uses `workspace.diffscope.audio.embeddedKey`, remove orphaned keys from `content.workspace.diffscope.embeddedAudio` only if no other clip references that key. Never delete a key still referenced by an audio clip.
- **Avoid overwriting `original` data unintentionally:** `note.pronunciation.original`, `note.phonemes.original`, and `param.original` hold G2P/model outputs. Place manual overrides in `edited` (or `transform` for relative parameter shaping).
- **Validate before writing:** Run `python <skill>/scripts/dspx_tool.py validate <file>` after every edit to verify both JSON Schema compliance and DiffScope semantic invariants.
