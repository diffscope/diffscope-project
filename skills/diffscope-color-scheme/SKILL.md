---
name: diffscope-color-scheme
description: Create, edit, review, and troubleshoot DiffScope color scheme JSON presets and plugin fragments. Use for built-in themes, editor palettes, track colors, accent variants, preset inheritance, and Color or ColorChange expressions in DiffScope.
---

# DiffScope Color Schemes

## Editing workflow

1. Identify the target. For a new importable preset, start with the closest built-in preset and override only the requested colors. For an existing preset, preserve its ID, inheritance, unrelated expressions, and entries owned by other plugins.
2. Find the element in the [entry reference](references/entries.md). Check its type, visual role, and default expression. Search both the target file and its ancestors for the key and its dependencies.
3. Choose the narrowest change that matches the request. Change a shared variable for a coordinated palette update or override one entry for a local change. Consult the [expression and filter reference](references/expressions.md) for syntax, parameter scales, blend modes, and diagnostics.
4. Deliver a UTF-8 `.json` file. Only import or activate the preset if requested.

## Importable example

This preset uses a deep teal accent and first track color. It selects a contrasting foreground for that track, increases clip body opacity, and gives the playhead a separate orange color.

```json
{
    "id": "user:lagoon",
    "name": "Lagoon",
    "extends": "dark",
    "variables": {
        "accent": "#00776c"
    },
    "values": {
        "music.track.0.foreground.primary": "highestContrast(@music.track.0.color, #101820, #fff)",
        "editor.clip.bodyChange": "alpha(0.65)",
        "editor.indicator.playheadPrimary": "#ff9166"
    }
}
```

## File structure

Use a single JSON object. Write dotted keys literally, as in `"ui.background.primary": "#20242b"`. Keep `$` and `@` in expressions only. Use strings for every expression, including constants. Omit comments and trailing commas.

| Field | Meaning |
| --- | --- |
| `name` | Display name. A complete preset requires a string that remains nonempty after trimming. Plugin fragments can omit it. |
| `id` | Optional string. Give a new preset a stable, unique ID such as `user:lagoon` when other presets will inherit from it. |
| `extends` | ID of a single parent preset. Omit it or use `null` for an independent preset. The parent must be available by ID. |
| `appearance` | Optional string selecting appearance-specific defaults. Inherits from the closest ancestor with an explicit appearance and otherwise defaults to `dark`. |
| `variables` | Optional flat object of reusable expressions. Reference a variable such as `accent` with `$accent`. |
| `values` | Optional flat object of entry expressions. Reference an entry such as `ui.accent` with `@ui.accent`. |

| Built-in preset | ID to use in `extends` | Inherits from | Effective `appearance` |
| --- | --- | --- | --- |
| DiffScope Dark | `dark` | None | `dark` |
| DiffScope Light | `light` | None | `light` |
| DiffScope High Contrast | `high-contrast` | None | `highContrast` |
| DiffScope Cozy | `cozy` | None | `dark` |
| DiffScope Soft | `soft` | `dark` | `dark` |
| DiffScope Neutral | `neutral` | `soft` | `dark` |

Use `"extends": "light"` to inherit the Light preset's variables and explicit entries. Setting `"appearance": "light"` alone selects only appearance-specific defaults. The only valid appearance values are `dark`, `light`, and `highContrast`. For example, use `"extends": "cozy"` to inherit Cozy.

## Resolution order

1. Merge the inheritance chain from the oldest ancestor to the target preset. At each level merge the preset's `variables` and `values`, followed by the plugin fragments registered for its ID in registration order. Fragments contribute only these two maps. Apply runtime overrides last.
2. Later definitions replace earlier definitions with the same key in the same map. Evaluation follows merging. An inherited expression using `$accent` therefore picks up a child's definition of `accent`. Forward references work.
3. References always see the merged definitions. There is no parent-value operator. Defining `ui.accent` as `@ui.accent | alpha(0.8)` creates a cycle. Use `$accent | alpha(0.8)` if the variable is independent of `@ui.accent`.
4. If an entry is missing or invalid, DiffScope tries the default expression for the effective appearance, or the generic default if there is no appearance-specific expression. If evaluation still fails, DiffScope uses the fallback value. An invalid override does not restore the shadowed parent expression.

## Common edits

- **UI accent only.** Override `values["ui.accent"]` to keep the built-in track colors. Review links, focus borders, graphs, and other entries that reference `@ui.accent`.
- **UI accent and first track.** Override `variables["accent"]`. Dark, Light, High Contrast, Cozy, and Soft use `$accent` for the first track. Neutral fixes that slot at `#8da0e9`. To link it to the UI accent, also set `"music.track.0.color": "$accent"`. Check text contrast and inspect fixed colors in derived [accent variants](references/entries.md#track-colors-and-foregrounds).
- **One track color slot.** Edit the matching `color`, `foreground.primary`, and `foreground.secondary` entries at the same zero-based index. For a uniformly spaced palette, sample OKLCH hues at 30° intervals outside the expression language. Preserve lightness and chroma where possible, reduce chroma to fit sRGB, and store the resulting hex colors. The expression language has no hue rotation function.
- **Arrangement and piano roll.** Distinguish the track base color, clip body, thumbnail content, note states, and canvas. `music.clavier.*` covers piano keys. `editor.pianoRoll.*` includes the rows behind notes. Wildcards in this guide denote families of keys and cannot be used in JSON.
- **State effects.** Use `identity` to leave a dynamic input color unchanged. Use `transparent` for a fully transparent fixed color. Check the target type before substituting either.

## Import, export, and review

- Import assigns a new unique ID when the supplied ID is missing or already taken. When distributing related presets, import the parent first and confirm that the child’s `extends` matches the imported ID.
- Exporting a built-in preset merges its registered fragments. Export preserves expressions and any `extends` dependency. It does not flatten the whole inheritance chain or include every default expression. Include a custom parent with a distributed preset or merge the parent definitions into an independent file.
- Check key spelling and case, result types, parent availability, and cycles in both inheritance and expression references. Keep keys for optional plugins. Other expressions can reference custom keys in `values`. A custom key affects the interface only through a supported entry. Unused variables and misspelled keys may produce no diagnostics.
- Import success alone does not establish expression validity. The settings preview shows a subset of entries. Its track indices start at 0 and 3 and advance by 5 modulo 12 each second. Clip content and most interactive states require separate inspection.
