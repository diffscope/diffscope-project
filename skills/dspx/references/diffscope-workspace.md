# DiffScope Workspace Extensions

In DSPX `1.0.0`, every `workspace` object maps application identifiers to nested JSON objects. DiffScope stores its editor-specific data under the `"diffscope"` namespace key (`workspace.diffscope`) at five document levels: project root (`content`), track, audio clip, singing clip, and singer.

When editing a DSPX file, preserve all unknown namespaces under `workspace` and all unknown keys inside `workspace.diffscope`.

## Global Identification Fields

DiffScope also populates standard `content.global` metadata on load and save:

| JSON Path | Value Written by DiffScope | Purpose |
| --- | --- | --- |
| `$.content.global.editorId` | `"org.diffscope.diffscope"` | Identifies the saving application. DiffScope warns on open if this value differs. |
| `$.content.global.editorName` | `"DiffScope"` | Human-readable editor name. |

## Project Root: `$.content.workspace.diffscope`

| Field | Type | Constraints / Defaults | Description |
| --- | --- | --- | --- |
| `editorVersion` | `string` | SemVer string (for example `"0.1.0"`) | Version of DiffScope that wrote the file. DiffScope warns if the file version is newer or is a prerelease/build version different from the current build. |
| `loop` | `object` | `{ enabled: false, start: 0, length: 1920 }` | Loop playback region. `enabled` is boolean. `start` is an integer `>= 0` (ticks). `length` is an integer `>= 1` (ticks). `start + length` must fit in signed 32-bit int (`<= 2147483647`). |
| `master` | `object` | `{ multiChannelOutput: false }` | Master output options. `multiChannelOutput` is a boolean selecting multichannel output mode. |
| `keySignatures` | `array` | Array of KeySignature objects, unique `pos` | Timeline key signatures (see below). |
| `audioDSP` | `array` | Array of AudioDSP objects | Ordered master bus audio effects chain. See [diffscope-audio-dsp.md](diffscope-audio-dsp.md). |
| `embeddedAudio` | `object` | Map of `key -> base64 string` | Project-embedded audio binary store (see below). Omitted when no audio clip uses embedded audio. |

### Key Signatures (`keySignatures[*]`)

Each element in `$.content.workspace.diffscope.keySignatures` is a JSON object with four fields:

```json
{
    "pos": 0,
    "mode": 2741,
    "tonality": 0,
    "accidentalType": 1
}
```

| Field | Type | Range / Values | Semantics |
| --- | --- | --- | --- |
| `pos` | `integer` | `>= 0` (project ticks) | Position on the project timeline. Must be unique across `keySignatures`. |
| `mode` | `integer` | `0..4095` (12-bit bitmask) | Bit `n` (`0 <= n <= 11`, LSB first) indicates whether the pitch class `n` semitones above the tonic belongs to the scale. |
| `tonality` | `integer` | `0..11` | Pitch class of the tonic: `0 = C`, `1 = C#/Db`, `2 = D`, `3 = D#/Eb`, `4 = E`, `5 = F`, `6 = F#/Gb`, `7 = G`, `8 = G#/Ab`, `9 = A`, `10 = A#/Bb`, `11 = B`. |
| `accidentalType` | `integer` | `0` or `1` | Preferred accidental spelling: `0 = Flat`, `1 = Sharp`. |

Common `mode` bitmask values:

| Scale | Scale Degrees (Semitones from Tonic) | Binary (bit 11 .. bit 0) | Decimal `mode` |
| --- | --- | --- | --- |
| Major (Ionian) | `0, 2, 4, 5, 7, 9, 11` | `101010110101` | `2741` |
| Natural Minor (Aeolian) | `0, 2, 3, 5, 7, 8, 10` | `010110101101` | `1453` |
| Harmonic Minor | `0, 2, 3, 5, 7, 8, 11` | `100110101101` | `2477` |
| Melodic Minor (Ascending) | `0, 2, 3, 5, 7, 9, 11` | `101010101101` | `2733` |
| Dorian | `0, 2, 3, 5, 7, 9, 10` | `011010101101` | `1709` |
| Phrygian | `0, 1, 3, 5, 7, 8, 10` | `010110101011` | `1451` |
| Lydian | `0, 2, 4, 6, 7, 9, 11` | `101011010101` | `2773` |
| Mixolydian | `0, 2, 4, 5, 7, 9, 10` | `011010110101` | `1717` |
| Pentatonic Major | `0, 2, 4, 7, 9` | `001010010101` | `661` |
| Pentatonic Minor | `0, 3, 5, 7, 10` | `010010101001` | `1193` |
| Chromatic (All 12 notes) | `0..11` | `111111111111` | `4095` |

DiffScope creates a new untitled project with a single C major key signature at tick `0`: `{"pos": 0, "mode": 2741, "tonality": 0, "accidentalType": 1}`.

### Embedded Audio Store (`embeddedAudio`)

`$.content.workspace.diffscope.embeddedAudio` maps content keys to base64-encoded audio container files:

- **Key format:** Exactly 32 lowercase hexadecimal characters (`^[0-9a-f]{32}$`). When embedding audio, DiffScope computes the big-endian canonical `XXH3_128bits` hash (`XXH128_canonicalFromHash`) of the canonical WAVE header plus PCM bytes and encodes it as lowercase hex. On load, DiffScope validates only the 32-character lowercase hex syntax and key match rather than recomputing the hash from the decoded audio.
- **Value format:** Standard RFC 4648 base64 without whitespace or line breaks (length divisible by 4, `=` padding allowed only at the end). Decoded bytes must be a valid stream with positive channel count, sample rate, and length in one of two exact formats:
  - **Lossless:** **WavPack** (`.wv`, magic bytes `wvpk`), strictly lossless mode (not hybrid/lossy).
  - **Lossy:** **Ogg Vorbis** (`.ogg`, magic bytes `OggS`), strictly Vorbis codec (not Opus or FLAC in Ogg).
- **Referential integrity:** Audio clips reference entries via `clip.workspace.diffscope.audio.embeddedKey`. On save, DiffScope writes only keys referenced by at least one audio clip and removes `embeddedAudio` entirely if no clip references embedded audio. On load, DiffScope extracts `embeddedAudio` from `content.workspace.diffscope` into its runtime store.
- **Decoding or creating embedded audio:** `scripts/dspx_tool.py` inspects metadata and validates base64 and key references, without decoding waveforms. To decode, inspect, or transcode `.wv` or `.ogg` payloads, base64-decode or encode the entry and process the binary stream with external tools such as `ffmpeg`, `ffprobe`, `wavpack`/`wvunpack`, or `oggenc`/`oggdec`.

## Track: `$.content.tracks[*].workspace.diffscope`

| Field | Type | Constraints / Defaults | Description |
| --- | --- | --- | --- |
| `colorId` | `integer` | Signed 32-bit int, default `0` | Track display color palette index. |
| `height` | `number` | Finite number `> 0`, default `80` | Track lane height in logical pixels in the arrangement view. |
| `audioDSP` | `array` | Array of AudioDSP objects | Ordered per-track audio effects chain. See [diffscope-audio-dsp.md](diffscope-audio-dsp.md). |

## Audio Clip: `$.content.tracks[*].clips[type="audio"].workspace.diffscope`

DiffScope stores audio source resolution metadata under `workspace.diffscope.audio`. Two mutually exclusive modes exist:

### External File Mode

Used if `embeddedKey` is absent or empty. The standard `clip.path` field is sufficient for DiffScope to locate and decode an external audio file. Every field in `workspace.diffscope.audio` is optional and serves only as an auxiliary hint for file relocation, integrity checking, and decoder prioritization. An audio clip with `workspace: {}` or an omitted `audio` object loads normally from `clip.path`.

```json
{
    "diffscope": {
        "audio": {
            "relativeDir": "audio",
            "formatEntryClassName": "talcs::StandardFormatEntry",
            "userData": "",
            "digest": ""
        }
    }
}
```

| Field | Type | Description |
| --- | --- | --- |
| `relativeDir` | `string` | Optional directory path of the audio file relative to the `.dspx` project directory. Updated automatically on save. If `clip.path` is missing on disk and `digest` is present, DiffScope searches `<projectDir>/<relativeDir>/<fileName>` and `<projectDir>/<fileName>` for a file matching `digest`. |
| `formatEntryClassName` | `string` | Optional Qt `QMetaObject::className()` string identifying the TALCS `FormatEntry` decoder prioritized when opening the file. Supported values in DiffScope are `"talcs::StandardFormatEntry"` (libsndfile formats such as WAV, FLAC, Ogg Vorbis, MP3, AIFF, Opus), `"talcs::WavpackFormatEntry"` (WavPack `.wv`), and `"talcs::AACFormatEntry"` (AAC/M4A on Windows and macOS). If empty or unrecognized, DiffScope falls back to extension hints and probes all registered decoders. |
| `userData` | `string` | Optional serialized decoder-specific configuration (`QVariant` via `QDataStream` encoded in base64). Empty (`""`) in most cases. Leave empty when generating clips and preserve verbatim when editing existing clips. |
| `digest` | `string` | Optional checksum of the external audio file used to detect content modifications and verify relocated files. Computed as `XXH3_128bits` over the raw file bytes, with the 16-byte host-endian `XXH128_hash_t` struct (`{low64, high64}`) encoded in Base64URL (`QByteArray::Base64UrlEncoding`). If empty, DiffScope still loads the file from `clip.path` and only reports a missing-checksum warning. |

### Embedded Audio Mode

Used if `embeddedKey` is a non-empty 32-character lowercase hex string. In this mode DiffScope ignores `clip.path` and resolves audio bytes from `$.content.workspace.diffscope.embeddedAudio[embeddedKey]`.

```json
{
    "diffscope": {
        "audio": {
            "embeddedKey": "0123456789abcdef0123456789abcdef"
        }
    }
}
```

## Singing Clip: `$.content.tracks[*].clips[type="singing"].workspace.diffscope`

| Field | Type | Constraints / Defaults | Description |
| --- | --- | --- | --- |
| `defaultLanguage` | `string` | ISO 639-3 code or `""` | Default language applied to notes whose own `language` field is `""`. Falls back to the singer's default language if also empty. |

## Singer: `...singers[*].workspace.diffscope`

| Field | Type | Applies To | Description |
| --- | --- | --- | --- |
| `name` | `string` | `MixedSinger` (`type == "mixed"`) | Custom display name assigned by the user to a mixed singer node. |
