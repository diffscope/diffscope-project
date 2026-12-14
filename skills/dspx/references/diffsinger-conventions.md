# DiffSinger Synthesis Conventions in DSPX

When a singing clip targets DiffSinger via DiffSinger Synthesis Program (DSSP), `clip.sources.category` is `"diffsinger"`. This document defines the parameter set, numeric conversions, singer `extra` metadata, and note/phoneme conventions used by DiffScope and DSSP.

## Sources and Singer Metadata

### Category and Singer Hierarchy

```json
{
    "category": "diffsinger",
    "singers": [
        {
            "type": "single",
            "id": "singer-package-id",
            "extra": {
                "speaker": "default"
            },
            "workspace": {}
        }
    ],
    "mix": []
}
```

- `sources.category`: `"diffsinger"`.
- `sources.singers`: Non-empty array of `SingleSinger` or `MixedSinger` nodes. Multiple leaf singers require that all leaf singers belong to the same compatible DSSP synthesis group with `mixable: true`.
- `sources.mix`: Dynamic mixing anchors (`{ pos, ratio }`) in clip content ticks. Each anchor's `ratio` has length `sources.singers.length - 1`, with weights in `[0, 1]` and sum `<= 1`. The weight of the last top-level singer is `1 - sum(ratio)`. Weights interpolate linearly between adjacent anchors and clamp to the first or last anchor outside their span.
- Nested `MixedSinger` nodes flatten multiplicatively: a leaf singer's weight is the product of ratios along its path from the root singer entry.

### Singer `extra` Object

For DiffSinger `SingleSinger` nodes, `extra` must be a JSON object (typically `{}` or `{"speaker": "<speaker_id>"}`):

| Field | Type | Description |
| --- | --- | --- |
| `speaker` | `string` | Logical speaker ID within a multi-speaker voicebank. If omitted, DSSP selects the singer's first available speaker (or `""` for single-speaker voicebanks). |

Architecture-level DiffSinger synthesis options (`steps: { pitch, variance, acoustic }` defaulting to `20`, and `depth` in `[0, 1]` defaulting to `1.0`) are stored in DiffScope application settings rather than inside the `.dspx` file.

## DiffSinger Parameter Set

All parameter curve integers in `clip.params[id]` (`free.values[*]` and `anchor.nodes[*].y`) encode normalized values `x` in `[0, 1]` using the fixed integer scale `8064000`:

```text
x = storedValue / 8064000
storedValue = round(clamp(x, 0, 1) * 8064000)
```

At synthesis time, `clip.params[id]` evaluates `edited` over `original`, then applies `transform` (`multiplier = 2 * transform`, identity at `0.5` / `4032000`), and clamps the result to `[0, 1]`.

### Parameter Table

| Parameter ID | Engine Tag | Default `x` | Default Stored Int | Display / Engine Range | Unit | Fill Mode | Fallback-Capable |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `pitch` | `pitch` | note pitch (0 if none) | `round(cent / 12800 * 8064000)` | `[0, 12800]` (display) / `[0, 128]` (semitones) | cent | `No` | No |
| `expressiveness` | `expr` | `1.0` | `8064000` | `[0, 1]` | none | `Bottom` | Yes |
| `energy` | `energy` | `1.0` | `8064000` | `[-96, 0]` | dB | `Bottom` | No |
| `breathiness` | `breathiness` | `1.0` | `8064000` | `[-96, 0]` | dB | `Bottom` | No |
| `voicing` | `voicing` | `1.0` | `8064000` | `[-96, 0]` | dB | `Bottom` | No |
| `tension` | `tension` | `0.5` | `4032000` | `[-10, 10]` | none | `Bottom` | No |
| `mouth_opening` | `mouth_opening` | `0.0` | `0` | `[0, 1]` | none | `Bottom` | No |
| `gender` | `gender` | `0.5` | `4032000` | `[-1, 1]` | none | `Baseline` (`0.5`) | Yes |
| `velocity` | `velocity` | `0.5` | `4032000` | `[0.5, 2.0]` | factor | `Baseline` (`0.5`) | Yes |
| `tone_shift` | `tone_shift` | `0.5` | `4032000` | `[-1200, 1200]` | cent | `Baseline` (`0.5`) | Yes |

### Exact Conversion Formulas (`x` in `[0, 1]` <-> Display Value `y`)

Let `s = 2 * x - 1` (the signed axis in `[-1, 1]`).

- **`pitch`** (cents `y` in `[0, 12800]`, MIDI semitones `y / 100` in `[0, 128]`):
  - Forward: `y = 12800 * x` (engine receives `128 * x` semitones; frequency is `440 * 2^((semitone - 69) / 12)` Hz if `semitone > 0`, unvoiced if `<= 0`).
  - Inverse: `x = y / 12800`.
  - Note: For a MIDI note with `keyNum` and `centShift`, base pitch in cents is `keyNum * 100 + centShift`. DiffScope adds `content.global.centShift` to evaluated pitch before synthesis.
- **`expressiveness`** (`y` in `[0, 1]`):
  - Forward: `y = x`. Inverse: `x = y`.
- **`energy`**, **`breathiness`**, **`voicing`** (`y` in `[-96, 0]` dB):
  - Forward: `y = -96 * (1 - x)^0.8`.
  - Inverse: `x = 1 - (-y / 96)^1.25`.
- **`tension`** (`y` in `[-10, 10]`):
  - Forward: `y = 10 * sign(s) * (1 - (1 - |s|)^0.7)`.
  - Inverse: `x = 0.5 + 0.5 * sign(y) * (1 - (1 - |y| / 10)^(1 / 0.7))`.
- **`mouth_opening`** (`y` in `[0, 1]`):
  - Forward: `y = x`. Inverse: `x = y`.
- **`gender`** (`y` in `[-1, 1]`):
  - Forward: `y = 2 * x - 1`.
  - Inverse: `x = (y + 1) / 2`.
- **`velocity`** (`y` in `[0.5, 2.0]`):
  - Forward: `y = 2^(2 * x - 1)`.
  - Inverse: `x = (log2(y) + 1) / 2`.
- **`tone_shift`** (`y` in `[-1200, 1200]` cents):
  - Forward: `y = 2400 * x - 1200`.
  - Inverse: `x = (y + 1200) / 2400`.
  - At synthesis time, `tone_shift` offsets voiced `pitch` by `y / 100` semitones without shifting unvoiced (`<= 0`) frames.

Use `scripts/dspx_tool.py convert-param` to perform these conversions accurately without manual arithmetic.

## Note, Lyric, Pronunciation, and Phoneme Conventions

### Effective Language, Pronunciation, and Phonemes

- **Language resolution:** `note.language` -> `clip.workspace.diffscope.defaultLanguage` -> singer's default language.
- **Effective pronunciation:** `note.pronunciation.edited` if non-empty -> `note.pronunciation.original` if non-empty -> `note.lyric`.
- **Effective phonemes:** `note.phonemes.edited` if non-empty -> `note.phonemes.original`.

### Slurs and Multi-Syllable Continuations

DiffScope interprets two special lyric tokens during synthesis score construction:

- **`"-"` (slur / melisma):** Continues the preceding singing note's syllable onto a new pitch without starting a new word or introducing new phonemes. A slur note must be contiguous with (zero gap after) a preceding singing note and must not have phonemes.
- **`"+"` (multi-syllable continuation):** Takes the next syllable slice of the preceding multi-syllable note's lyric and pronunciation.

### Phoneme Onsets and Reserved Tokens

- **Onset marker (`phoneme.onset`):** Every non-rest singing note with phonemes must mark its vowel/syllable nucleus onset with `onset: true`. Phonemes appearing before the onset phoneme (typically initial consonants with negative `start` in ms) are treated as anticipation phonemes attached to the preceding word boundary.
- **Reserved tokens:** Singer packages declare reserved tokens such as `"SP"` (silence / rest) and `"AP"` (aspiration / audible breath). A note whose effective pronunciation is a reserved token is treated as a rest/breath word rather than a pitched singing syllable. Gaps between notes are implicitly filled with `"SP"`.
