# DSPX 1.0.0 Format Guide

Source: adapted from `diffscope/dspx` (`docs/1.0.0/guide.md`) for offline use. This guide complements [dspx.schema.json](dspx.schema.json) in describing the DSPX format version `1.0.0`. While the schema defines the document structure, field types, and validation constraints, this guide explains the semantics and processing rules required to interpret and manipulate DSPX files.

## Time

### Tick Resolution

DSPX uses a fixed resolution of **480 ticks per quarter note (TPQN)**. A tick represents musical time. Its duration in seconds depends on the tempo. The resolution remains 480 TPQN regardless of the time signature.

### Time Signatures and Measures

A time signature with numerator `N` and denominator `D` has `N` beats per measure, each with the note value `1/D` of a whole note. Its measure length is:

```text
ticksPerBeat = 480 * 4 / D
ticksPerMeasure = N * ticksPerBeat
```

For example, a measure in 4/4 contains `1920` ticks, while a measure in either 3/4 or 6/8 contains `1440` ticks. In 6/8, an eighth note is `240` ticks and a dotted-quarter pulse is `720` ticks. A quarter note is still `480` ticks.

Time signatures are stored in `content.timeline.timeSignatures`. Each entry's `index` is a zero-based measure number rather than a tick position: `index = 0` identifies the first measure. To locate a later measure on the project timeline, sum the lengths of the preceding measures using the time signatures in effect for those measures.

### Tempo and Elapsed Time

Tempo changes are stored in `content.timeline.tempos`. Each entry's `pos` is a tick position on the project timeline, and its `value` is the number of quarter notes per minute (BPM). This tempo unit remains quarter notes per minute even if the time signature has a denominator other than 4.

Within a segment at a constant tempo:

```text
seconds = ticks * 60 / (480 * BPM)
ticks = seconds * 480 * BPM / 60
```

For example, at 120 BPM, `480` ticks last `0.5` seconds, and one tick lasts approximately `1.041667` milliseconds. At 60 BPM, the same `480` ticks last `1` second.

If an interval crosses tempo changes, split it at each change, convert each segment using the tempo in effect there, and sum the segment durations. For example, if the tempo is 120 BPM from project tick `0` and changes to 60 BPM at tick `960`, the elapsed time from tick `0` to tick `1440` is:

```text
960 * 60 / (480 * 120) + 480 * 60 / (480 * 60) = 2 seconds
```

For a clip-relative interval, first map its endpoints to project tick positions as described in the clip trimming section so that tempo changes apply at the correct positions.

### Time Origins and Other Units

Project tick `0` is the start of the project. Timeline label positions, tempo change positions, and a clip's `time.pos` use this project timeline. A note's `pos` is relative to the start of its clip's underlying content before trimming. It is neither an absolute project position nor an offset from the visible clip start.

Not every time-related field uses ticks. In particular, a phoneme's `start` is measured in milliseconds relative to the note onset and can be negative. Vibrato `start` and `end` are ratios of the note length, while vibrato `freq` is measured in hertz. Interpret each field using its documented unit and time origin.

### Clip Trimming

A clip has an underlying content range and a visible range selected from that content. Trimming changes the visible range without deleting the underlying content.

```text
Underlying content:   |<--- trimmed (clipStart) --->|<====== visible (clipLen) ======>|<--- trimmed --->|
Content coordinates:  0                         clipStart                     clipStart + clipLen     length
Project timeline:  pos - clipStart                 pos                           pos + clipLen    pos - clipStart + length
```

The clip's `time` object contains four fields, all measured in ticks:

| Field | Meaning |
| --- | --- |
| `pos` | The position of the visible start of the clip on the project timeline. |
| `clipStart` | The offset from the start of the underlying content to the visible start of the clip. |
| `clipLen` | The length of the visible range, measured from `clipStart`. |
| `length` | The length of the underlying content before trimming. A value of `0` indicates unlimited content rather than empty content. |

The start of the underlying content on the project timeline is:

```text
contentStart = pos - clipStart
```

The visible range in content coordinates is `[clipStart, clipStart + clipLen)`. On the project timeline, the same range is `[pos, pos + clipLen)`. These intervals include their start and exclude their end.

A position `t` measured from the start of the underlying content maps to the project timeline as follows:

```text
projectPosition = pos - clipStart + t
```

If `length` is nonzero, the underlying content ends at content position `length`, or project position `pos - clipStart + length`. If `length` is `0`, it does not impose a finite content end, while `clipLen` still specifies the visible length.

For example, consider this clip time:

```json
{
    "pos": 1920,
    "clipStart": 480,
    "clipLen": 960,
    "length": 2400
}
```

The underlying content starts at project tick `1440` and ends at tick `3840`. Its visible portion is content ticks `[480, 1440)`, which appear at project ticks `[1920, 2880)`. The first `480` ticks and the last `960` ticks of the content are trimmed out.

- To move the clip without changing which content is visible, change `pos` and leave the other three fields unchanged.
- To trim another `240` ticks from the left while keeping the remaining content at the same project positions, increase both `pos` and `clipStart` by `240` and decrease `clipLen` by `240` (`pos = 2160`, `clipStart = 720`, `clipLen = 720`, `length = 2400`).
- To trim from the right, decrease `clipLen` while keeping `pos`, `clipStart`, and `length` unchanged.

## Parameters

### Parameter Definitions

The DSPX specification does not prescribe a fixed set of parameters or the meaning of their values. Those definitions are determined by the editor and synthesis architecture. Most editors use the same normalization logic as DiffScope, described below.

Parameters are stored by name in a singing clip's `params` object. Each parameter has three curve lists: `original`, `edited`, and `transform`.

### DiffScope Normalization

DSPX files generated by DiffScope store parameter values as normalized values multiplied by `8064000` and rounded to integers:

```text
storedValue = round(normalizedValue * 8064000)
normalizedValue = storedValue / 8064000
```

This scaling applies to parameter values in both anchor nodes (`y`) and free-curve samples (`values`). Decode the stored integers into normalized values before applying the evaluation rules below. Do not apply the normalization factor to time coordinates.

Most editors and synthesis architectures support a `pitch` parameter. Where it supplies a value, `pitch` overrides the note's pitch. It is an absolute pitch rather than an offset added to the note's pitch. For DiffScope, multiplying the normalized pitch by `12800` gives its value in cents:

```text
pitchInCents = normalizedPitch * 12800
```

### Curve Evaluation

Each of the three curve lists can contain anchor curves (`type = "anchor"`) and free curves (`type = "free"`). If both types supply a value at the same time, the anchor-curve value overrides the free-curve value. Resolve this precedence within each list before combining `original`, `edited`, and `transform`.

At each time `t`, evaluate the interpolated, normalized curves as follows:

1. **Select the base value:** Use `edited(t)` if it is valid. Otherwise use `original(t)`. An edited value replaces the original value rather than adding to it.
2. **Apply the transform:** If `transform(t)` is valid, multiply the base value by `2 * transform(t)`. Otherwise use a multiplier of `1`.
3. **Clamp the range:** Clamp the result to `[0, 1]`.

Equivalently:

```text
B(t) = edited(t) if edited(t) is valid else original(t)
M(t) = 2 * transform(t) if transform(t) is valid else 1
V(t) = clamp(B(t) * M(t), 0, 1)
```

Validity is separate from numeric value: **`0` is a valid value and does not indicate absence**. These equations assume a valid base value is available. They do not prescribe a default if both `edited(t)` and `original(t)` are absent.

Thus, a normalized `transform` value of `0.5` preserves the base value, `0` sets it to zero, and `1` doubles it before clamping. For example, a base value of `0.75` with `transform(t) = 1` produces `1` after clamping, while a valid `edited(t) = 0` overrides a nonzero original value.

### Hermite Interpolation Algorithm

#### Overview

DSPX constructs a smooth curve of interpolation type `hermite` between two adjacent anchor nodes `P1(x1, y1)` and `P2(x2, y2)` using Fritsch-Butland derivative estimation via divided differences and piecewise cubic Hermite interpolation.

#### Input

- **Endpoints:** `P1(x1, y1)`, `P2(x2, y2)`
- **Reference Points:** `Pref1(xref1, yref1)` (the adjacent anchor node to the left of `P1`) and `Pref2(xref2, yref2)` (the adjacent anchor node to the right of `P2`). Provide a reference point only if a curve segment exists between that endpoint and the reference point (regardless of that adjacent segment's interpolation type). Omit the reference point if no segment connects them.

#### Output

- A cubic polynomial `H(x)` defined on `[x1, x2]`.

#### Algorithm

Define the slope function:

```text
delta(xa, ya, xb, yb) = (ya - yb) / (xa - xb)
```

Define the Fritsch-Butland derivative estimate `fb(xl, yl, x, y, xr, yr)`:

```text
hl = x - xl
hr = xr - x
dl = delta(x, y, xl, yl)
dr = delta(x, y, xr, yr)

if dl * dr <= 0:
    fb = 0
else:
    fb = 3 * (hl + hr) / ((2 * hr + hl) / dl + (hr + 2 * hl) / dr)
```

Compute endpoint derivatives `d1` and `d2`:

```text
d1 = fb(xref1, yref1, x1, y1, x2, y2) if Pref1 exists else delta(x1, y1, x2, y2)
d2 = fb(x1, y1, x2, y2, xref2, yref2) if Pref2 exists else delta(x1, y1, x2, y2)
```

Compute Newton divided-difference coefficients:

```text
d  = delta(x1, y1, x2, y2)
c0 = y1
c1 = d1
c2 = delta(x1, d1, x2, d)
d2_2 = delta(x1, d, x2, d2)
c3 = delta(x1, c2, x2, d2_2)
```

Evaluate `H(x) = a3 * x^3 + a2 * x^2 + a1 * x + a0`, where:

```text
a3 = c3
a2 = c2 - c3 * (2 * x1 + x2)
a1 = c1 - 2 * x1 * c2 + c3 * (x1^2 + 2 * x1 * x2)
a0 = c0 - x1 * c1 + x1^2 * c2 - x1^2 * x2 * c3
```
