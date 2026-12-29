# Expressions and filters

## Types and pipelines

Every supported `values` key has a target type in the [entry reference](entries.md). A variable can hold either type. Its expression determines the type.

| Expression | Result | Meaning |
| --- | --- | --- |
| `@ui.accent` | `Color` | Resolve the accent color. |
| `alpha(0.5)` | `ColorChange` | Halve the opacity of a future input color. |
| `@ui.accent \| alpha(0.5)` | `Color` | Halve the accent color's opacity immediately. |
| `alpha(0.5) \| bottomBlend(#202428)` | `ColorChange` | Compose two filters to apply when the control supplies a color. |

Pipelines evaluate from left to right. The first term determines the result type. Every later term must produce a `ColorChange`. A `Color` on the right of `|` is invalid. Parentheses can group expressions. A color argument can contain a complete pipeline.

In this preset the arrangement background resolves to a fixed color. The clip body retains the track color as a dynamic input.

```json
{
    "name": "Night Grid",
    "extends": "dark",
    "variables": {
        "wash": "topBlend(@ui.accent | alpha(0.12))",
        "surface": "@ui.background.tertiary | $wash"
    },
    "values": {
        "editor.arrangement.background": "$surface",
        "editor.clip.bodyChange": "saturation(0.85) | alpha(0.6)",
        "editor.clip.selectedChange": "oklabLightnessOffset(0.09) | @ui.state.controlHovered"
    }
}
```

## Grammar

```text
expression = term ("|" term)*
term       = hex | "$" path | "@" path | number | identifier
           | identifier "(" [expression ("," expression)*] ")"
           | "(" expression ")"
identifier = [A-Za-z_][A-Za-z0-9_]*
path       = identifier ("." [A-Za-z0-9_]+)*
number     = -?[0-9]+(\.[0-9]+)?
hex        = "#" followed by 3, 4, 6, or 8 hexadecimal digits
```

- Names are case-sensitive. `$bg.primary` reads `variables["bg.primary"]`. `@music.track.10.color` reads an entry. Start the path immediately after the sigil. Later segments can start with digits. Paths exclude hyphens, brackets, and spaces.
- Spaces, tabs, carriage returns, and line feeds may separate tokens. Follow JSON string escaping rules. The expression language has no string literals, comments, arithmetic, or conditionals.
- Write numeric arguments as decimal literals such as `0.35`, `-0.08`, or `120`. Forms such as `.35`, `35%`, `+1`, and `1e-2` are invalid. Numbers and blend modes cannot be stored in variables. To reuse an opacity factor, store the entire `alpha(0.35)` filter.
- Check for cycles across both `$` and `@` references after resolving inheritance.

## Colors and constants

| Syntax | Semantics |
| --- | --- |
| `#RGB`, `#RGBA`, `#RRGGBB`, `#RRGGBBAA` | Return a `Color`. **Alpha comes last.** Duplicate each digit in short forms. `#3698` equals `#33669988`. `#00000080` is black at about 50% opacity. |
| `transparent` | Return `#00000000` as a `Color`. |
| `identity` | Return an empty `ColorChange`. Both constants omit parentheses. |
| `rgb(r, g, b)` | Return an opaque `Color`. Round each channel to the nearest integer and clamp to 0 through 255. |
| `rgba(r, g, b, a)` | Use the same RGB conversion. Clamp alpha to [0, 1], multiply by 255, and round. `rgba(51, 102, 153, 0.5)` equals `#33669980`. |
| `highestContrast(base, c1, …)` | Return the candidate `Color` with the highest contrast against the base. Supply at least one candidate. The first candidate wins a tie. |

`highestContrast` uses relative luminance from linearized RGB and ignores alpha. For a translucent base, composite it against its real background first, as in `highestContrast(#33669980 | bottomBlend(#fff), #000, #fff)`. The function chooses among the supplied colors without enforcing a minimum contrast ratio.

## Filters

All 13 functions return `ColorChange`. The argument `c` must resolve to `Color`. Square brackets denote an optional argument and do not appear in expressions.

| Function | Operation on the input color | Example |
| --- | --- | --- |
| `alpha(f)` | Multiply existing alpha by `f`. | `alpha(0.5)` |
| `setAlpha(a)` | Replace alpha with `a`. | `setAlpha(0.8)` |
| `saturation(f)` | Multiply HSV saturation by `f`. | `saturation(0)` |
| `value(f)` | Multiply HSV value by `f`. | `value(0.85)` |
| `hslSaturation(f)` | Multiply HSL saturation by `f`. | `hslSaturation(1.15)` |
| `lightness(f)` | Multiply HSL lightness by `f`. | `lightness(0.9)` |
| `lighter(n)` | Round `n` and use a percentage scale. 100 preserves the input, positive values below 100 darken it, and values above 100 lighten it. Nonpositive values produce black with the original alpha. | `lighter(120)` |
| `oklabLighter(f)` | Multiply OKLab L by `f`, preserving a, b, and alpha before conversion back to RGB. | `oklabLighter(1.2)` |
| `oklabLightnessOffset(d)` | Add the signed offset `d` to OKLab L. | `oklabLightnessOffset(-0.08)` |
| `topBlend(c[, mode])` | Composite `c` over the input. | `topBlend(#ffffff1a)` |
| `bottomBlend(c[, mode])` | Composite the input over `c`. | `bottomBlend(@ui.background.primary)` |
| `mix(c, r)` | Interpolate RGB channels and alpha separately toward `c`. | `mix(#fff, 0.2)` |
| `oklabMix(c, r)` | Interpolate OKLab L, a, b, and alpha toward `c`. | `oklabMix(@ui.accent, 0.25)` |

Alpha, adjusted HSV and HSL components, and OKLab L are clamped to [0, 1]. Both interpolation filters clamp `r` to [0, 1]. A ratio of 0 selects the input and 1 selects the target color.

- `#33669980 | alpha(0.5)` yields about 25% opacity. Replacing the filter with `setAlpha(0.5)` yields 50%.
- `alpha(0.5) | bottomBlend(#fff)` reduces the input opacity before compositing over white. Reversing the order halves the opacity of the entire composite.
- To tint different track colors uniformly, try `topBlend(#ffffff20)`. An opaque `topBlend(#fff)` in normal mode replaces every input with white.

## Blend modes

The optional second argument to `topBlend` and `bottomBlend` is an unquoted identifier. It defaults to `normal`. For example, `@ui.control.button | topBlend(#8899ff80, softLight)` tints the button surface.

| Identifier | Effect |
| --- | --- |
| `normal` | Apply the source according to its alpha. |
| `multiply` | Multiply channels to darken. |
| `screen` | Multiply inverted channels and invert the result to lighten. |
| `overlay` | Switch between darkening and lightening based on the backdrop. |
| `darken` | Select the lower value per channel. |
| `lighten` | Select the higher value per channel. |
| `colorDodge` | Brighten the backdrop using the source. |
| `colorBurn` | Darken the backdrop using the source. |
| `hardLight` | Switch between darkening and lightening based on the source. |
| `softLight` | Adjust backdrop contrast more gently. |
| `difference` | Take the absolute channel difference. |
| `exclusion` | Produce a difference effect with lower midtone contrast. |

## Diagnostics

The displayed `column` starts at 1 within the expression. A diagnostic key beginning with `$` points to a variable definition.

| Diagnostic | Correction |
| --- | --- |
| `Type mismatch` | Check the target type. In `editor.clip.bodyChange`, use `topBlend(#ffffff33)` for a white overlay or `alpha(0.2)` to reduce opacity. A bare `#ffffff33` is a fixed color. |
| `Right-hand side of '\|' must evaluate to ColorChange` | Replace `@ui.accent \| #fff` with an operation such as `@ui.accent \| mix(#fff, 0.2)`. |
| `Unknown variable` or `Unknown entry` | Check the sigil, spelling, parent, and loaded plugins. A missing variable produces an error. Referencing an entry that is neither registered nor defined in `values` produces a warning. |
| `Cyclic reference` or `Cyclic 'extends'` | Inspect the expression graph or the parent chain respectively. Remove the reference that leads back to the starting key or preset. |
| `Unknown function` or `Unknown identifier` | Use only supported names. `hsl()`, `oklch()`, `darken(0.2)`, and `white` are invalid. The identifier `darken` is a blend mode. |
