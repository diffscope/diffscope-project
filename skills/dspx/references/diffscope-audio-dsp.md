# DiffScope AudioDSP Format and Built-In Effects

DiffScope stores master and per-track audio effect chains as arrays under `workspace.diffscope.audioDSP`:

- Master bus chain: `$.content.workspace.diffscope.audioDSP`
- Track chain: `$.content.tracks[*].workspace.diffscope.audioDSP`

Effects execute in array order from index `0` to the end of the chain.

## AudioDSP Entry Structure

Every item in an `audioDSP` array is an object with three required fields:

```json
{
    "id": "org.diffscope.equalizer",
    "data": {},
    "enabled": true
}
```

| Field | Type | Description |
| --- | --- | --- |
| `id` | `string` | Registered effect unit class identifier (reverse DNS for built-in units). |
| `data` | any JSON value | Effect-specific serialized state object or value. |
| `enabled` | `boolean` | Whether the effect unit processes audio (`false` bypasses the unit). |

### Unknown Effect Preservation

Third-party plugins or future DiffScope versions can register additional `id` values. Always preserve entries with unrecognized `id` values verbatim, including their `data` and `enabled` fields.

## Built-In Effect Units

Built-in DiffScope effects units ignore missing fields in `data` by falling back to defaults and clamp numeric values to their valid ranges on load.

### 1. Gain (`org.diffscope.gain`)

Applies per-channel stereo gain in decibels. Values at or below `-96.0` dB mute the channel (`0.0` linear gain).

```json
{
    "id": "org.diffscope.gain",
    "enabled": true,
    "data": {
        "leftGainDb": 0.0,
        "rightGainDb": 0.0,
        "channelsLinked": true
    }
}
```

| Field | Type | Range | Default | Description |
| --- | --- | --- | --- | --- |
| `leftGainDb` | `number` | `[-96.0, 12.0]` | `0.0` | Left channel gain in dB. |
| `rightGainDb` | `number` | `[-96.0, 12.0]` | `0.0` | Right channel gain in dB. |
| `channelsLinked` | `boolean` | `true` or `false` | `true` | UI channel link state. |

### 2. Channel Mapper (`org.diffscope.channelmapper`)

Applies a 2x2 stereo routing matrix in percent:

```text
outLeft  = inLeft * (leftLeftMixPercent / 100) + inRight * (leftRightMixPercent / 100)
outRight = inLeft * (rightLeftMixPercent / 100) + inRight * (rightRightMixPercent / 100)
```

Negative percentages invert phase.

```json
{
    "id": "org.diffscope.channelmapper",
    "enabled": true,
    "data": {
        "leftLeftMixPercent": 100.0,
        "leftRightMixPercent": 0.0,
        "rightLeftMixPercent": 0.0,
        "rightRightMixPercent": 100.0
    }
}
```

| Field | Type | Range | Default (Initial Unit) | Missing-Field Fallback on `setState` |
| --- | --- | --- | --- | --- |
| `leftLeftMixPercent` | `number` | `[-100.0, 100.0]` | `100.0` | `0.0` |
| `leftRightMixPercent` | `number` | `[-100.0, 100.0]` | `0.0` | `0.0` |
| `rightLeftMixPercent` | `number` | `[-100.0, 100.0]` | `0.0` | `0.0` |
| `rightRightMixPercent` | `number` | `[-100.0, 100.0]` | `100.0` | `0.0` |

Always emit all four matrix keys explicitly when creating a `org.diffscope.channelmapper` entry because omitted keys default to `0.0` on load.

### 3. Parametric Equalizer (`org.diffscope.equalizer`)

Multi-band parametric equalizer with up to `16` bands.

```json
{
    "id": "org.diffscope.equalizer",
    "enabled": true,
    "data": {
        "bands": [
            {
                "type": "bell",
                "frequencyHz": 112.46826503806983,
                "gainDb": 0.0,
                "q": 1.0,
                "enabled": true,
                "solo": false
            }
        ]
    }
}
```

If `data` is not an object or `data.bands` is not an array, DiffScope loads 3 default flat bell bands at approximately `112.47 Hz`, `632.46 Hz`, and `3556.56 Hz`. If `bands` contains more than `16` entries, entries past index `15` are truncated.

Each band object supports:

| Field | Type | Range / Enum | Default | Description |
| --- | --- | --- | --- | --- |
| `type` | `string` | `"bell"`, `"lowShelf"`, `"highShelf"` | `"bell"` | Filter shape. |
| `frequencyHz` | `number` | `[20.0, 20000.0]` | `1000.0` | Center or corner frequency in Hz. |
| `gainDb` | `number` | `[-96.0, 12.0]` | `0.0` | Band boost or cut in dB (UI display range `[-12.0, 12.0]`). |
| `q` | `number` | `[0.1, 24.0]` | `1.0` | Quality factor. |
| `enabled` | `boolean` | `true` or `false` | `true` | Band enable flag. |
| `solo` | `boolean` | `true` or `false` | `false` | Band solo audition flag. |

### 4. Compressor (`org.diffscope.compressor`)

Dynamic range compressor.

```json
{
    "id": "org.diffscope.compressor",
    "enabled": true,
    "data": {
        "thresholdDb": -12.0,
        "ratio": 4.0,
        "attackMilliseconds": 10.0,
        "releaseMilliseconds": 100.0
    }
}
```

| Field | Type | Range | Default | Description |
| --- | --- | --- | --- | --- |
| `thresholdDb` | `number` | `[-96.0, 0.0]` | `-12.0` | Compression threshold in dB. |
| `ratio` | `number` | `[1.0, 100.0]` | `4.0` | Compression ratio (`N:1`). |
| `attackMilliseconds` | `number` | `[0.01, 1000.0]` | `10.0` | Attack time in ms. |
| `releaseMilliseconds` | `number` | `[10.0, 10000.0]` | `100.0` | Release time in ms. |

### 5. De-Esser (`org.diffscope.deesser`)

Band-limited sibilance attenuator.

```json
{
    "id": "org.diffscope.deesser",
    "enabled": true,
    "data": {
        "frequencyHz": 6000.0,
        "bandwidthHz": 3000.0,
        "thresholdDb": -30.0,
        "outputSibilanceOnly": false
    }
}
```

| Field | Type | Range | Default | Description |
| --- | --- | --- | --- | --- |
| `frequencyHz` | `number` | `[100.0, 12000.0]` | `6000.0` | Sibilance detection center frequency in Hz. |
| `bandwidthHz` | `number` | `[100.0, 6000.0]` | `3000.0` | Detection band width in Hz. |
| `thresholdDb` | `number` | `[-96.0, 0.0]` | `-30.0` | Attenuation threshold in dB. |
| `outputSibilanceOnly` | `boolean` | `true` or `false` | `false` | Audition mode outputting only the detected sibilance band. |

### 6. Reverb (`org.diffscope.reverb`)

Algorithmic stereo reverberator.

```json
{
    "id": "org.diffscope.reverb",
    "enabled": true,
    "data": {
        "sizeMilliseconds": 40.0,
        "decaySeconds": 0.8,
        "dampingPercent": 50.0,
        "preDelayMilliseconds": 20.0,
        "mixPercent": 25.0
    }
}
```

| Field | Type | Range | Default | Description |
| --- | --- | --- | --- | --- |
| `sizeMilliseconds` | `number` | `[10.0, 120.0]` | `40.0` | Room size parameter in ms. |
| `decaySeconds` | `number` | `[0.02, 6.0]` | `0.8` | Decay time in seconds. |
| `dampingPercent` | `number` | `[0.0, 100.0]` | `50.0` | High-frequency damping percentage. |
| `preDelayMilliseconds` | `number` | `[0.0, 250.0]` | `20.0` | Pre-delay before early reflections in ms. |
| `mixPercent` | `number` | `[0.0, 100.0]` | `25.0` | Wet/dry mix percentage (`0` dry, `100` wet). |
