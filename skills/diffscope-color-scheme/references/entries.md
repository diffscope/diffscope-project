# Built-in color scheme entries

This reference covers 203 entries across six plugins, including 36 track entries represented by three indexed patterns. Search by full ID or the prefixes below. Spell each key exactly as shown in `values`. Include `@` only when referencing a key inside an expression.

| Prefix | Count | Coverage |
| --- | ---: | --- |
| `ui`, `music` | 97 | [UI and music](#ui-and-music), [track colors](#track-colors-and-foregrounds), [built-in variables](#built-in-variables) |
| `editor` | 83 | [Visual editor](#visual-editor), [clips](#clips), [piano roll](#piano-roll), [notes and pitch](#notes-phonemes-and-pitch), [parameters](#parameter-curves) |
| `audio` | 14 | [Audio effects and meters](#audio) |
| `synth` | 2 | [Tempo analysis](#synthesis) |
| `synthVisualizer` | 5 | [Waveforms and synthesis status](#synthesis-visualizer) |
| `batchProcess` | 2 | [Batch console](#batch-processing) |

`Color` is a concrete color. `ColorChange` transforms a color supplied at runtime. See [expressions and filters](expressions.md) for the allowed forms. When copying from raw Markdown tables, replace `\|` with a plain `|` in JSON.

The **default expression** applies when the merged preset has no valid override. Three expressions separated by slashes correspond to `dark`, `light`, and `highContrast` in that order. For the effective expression, check the preset and plugin fragments first. For example, the high contrast fragment sets `editor.grid.beat` to `#005fbf`, so changing `editor.grid.bar` alone leaves that beat color unchanged.

## UI and music

### Semantic colors

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.accent` | Color | Accent for selected items, primary actions, and dependent entries | `#5566ff` |
| `ui.success` | Color | Success indicators | `@ui.accent` |
| `ui.info` | Color | Informational notices | `@ui.accent` |
| `ui.warning` | Color | Warning indicators and default overlap borders | `#cb8743` |
| `ui.error` | Color | Error indicators | `#cc4455` |
| `ui.link` | Color | Hyperlink text | `@ui.accent` |
| `ui.highlight` | Color | Matched text highlights, including command palette results | `#b28300` |

`ui.warning` and `ui.error` define semantic base colors. Their corresponding `ui.foreground.warning.*` and `ui.foreground.error.*` entries control content drawn on those backgrounds.

### Surfaces and overlays

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.background.primary` | Color | Primary surface and base for several editor backgrounds | `#212124` |
| `ui.background.secondary` | Color | Secondary surface for areas distinct from the main background | `#232427` |
| `ui.background.tertiary` | Color | Third surface level, including default track items, labels, and audio graphs | `#252629` |
| `ui.background.quaternary` | Color | Fourth surface level, including default tooltip and clip drop colors | `#313235` |
| `ui.popup.background` | Color | Standard popup surface | `@ui.control.button` |
| `ui.tooltip.background` | Color | Tooltip surface | `@ui.background.quaternary` |
| `ui.overlay.modal` | Color | Scrim behind modal popups | `@ui.shadow \| alpha(0.5)` |
| `ui.overlay.modeless` | Color | Scrim behind modeless popups | `@ui.shadow \| alpha(0.12)` |

### Borders, dividers, and shadows

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.border.control` | Color | Button and input borders | `#4a4b4c` |
| `ui.border.container` | Color | Container and panel outlines | `@ui.border.control` |
| `ui.border.separator` | Color | Separators between controls and list items | `@ui.border.container` |
| `ui.border.focus` | Color | Input focus outline | `@ui.accent` |
| `ui.border.navigation` | Color | Keyboard navigation indicator | `#ffffff` |
| `ui.border.flatButtonHighContrast` | Color | Flat button outlines for high contrast | `transparent` |
| `ui.splitter` | Color | Draggable splitter at rest | `#121315` |
| `ui.splitter.pressed` | Color | Pressed splitter | `@ui.accent` |
| `ui.paneSeparator` | Color | Divider between panes | `#343538` |
| `ui.shadow` | Color | Shadow base color for popups and other surfaces | `#101113` |

### Text and icons

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.foreground.primary` | Color | Primary text and icons on ordinary surfaces | `#dadada` |
| `ui.foreground.secondary` | Color | Secondary text and icons on ordinary surfaces | `@ui.foreground.primary \| alpha(0.627451)` |
| `ui.foreground.accent.primary` | Color | Primary content over the accent color and default track foreground | `#fcfcfc` |
| `ui.foreground.accent.secondary` | Color | Secondary content over the accent color | `@ui.foreground.accent.primary \| alpha(0.627451)` |
| `ui.foreground.warning.primary` | Color | Primary content on warning surfaces | `@ui.foreground.accent.primary` |
| `ui.foreground.warning.secondary` | Color | Secondary content on warning surfaces | `@ui.foreground.warning.primary \| alpha(0.627451)` |
| `ui.foreground.error.primary` | Color | Primary content on error surfaces | `@ui.foreground.accent.primary` |
| `ui.foreground.error.secondary` | Color | Secondary content on error surfaces | `@ui.foreground.error.primary \| alpha(0.627451)` |

### Controls

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.control.button` | Color | Button surface at rest | `#333437` |
| `ui.control.textField` | Color | Text input surface | `#27282b` |
| `ui.control.textSelection` | Color | Selected text background | `@ui.accent` |
| `ui.control.menuItemHovered` | Color | Hovered menu item background | `@ui.accent` |
| `ui.control.tabBar` | Color | Tab bar surface | `@ui.control.button` |
| `ui.control.track` | Color | Control trough, such as the unfilled part of a progress bar | `@ui.control.button` |
| `ui.control.sliderThumb` | Color | Slider handle | `@ui.foreground.primary` |
| `ui.control.scrollBar` | Color | Scroll bar | `#7f7f7f7f` |
| `ui.control.closeButtonHovered` | Color | Window close button hover background | `#e81123` |
| `ui.control.closeButtonPressed` | Color | Window close button pressed background | `#9e1e2a` |

### Control states

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.state.controlDisabled` | ColorChange | Disabled control surface | `topBlend(#00000033)` |
| `ui.state.controlHovered` | ColorChange | Hovered control surface | `topBlend(#ffffff1a)` |
| `ui.state.controlPressed` | ColorChange | Pressed control surface | `identity` |
| `ui.state.controlChecked` | ColorChange | Checked control surface | `topBlend(#ffffff1a)` |
| `ui.state.foregroundDisabled` | ColorChange | Disabled text and icons | `alpha(0.5)` |
| `ui.state.foregroundHovered` | ColorChange | Hovered text and icons | `identity` |
| `ui.state.foregroundPressed` | ColorChange | Pressed text and icons | `alpha(0.8)` |
| `ui.state.systemButtonHovered` | ColorChange | Hover effect for window system buttons | `alpha(0.2)` |
| `ui.state.systemButtonPressed` | ColorChange | Press effect for window system buttons | `alpha(0.1)` |

### Docking and annotations

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `ui.docking.headerActiveChange` | ColorChange | Tint for the active dock panel header | `topBlend(@ui.accent \| alpha(0.15))` |
| `ui.docking.dropGuide` | Color | Docking guide during a drag | `@ui.foreground.primary \| alpha(0.16)` |
| `ui.docking.dropGuideHighlighted` | Color | Highlighted docking target | `@ui.accent \| alpha(0.25)` |
| `ui.annotation.titleChange` | ColorChange | Annotation popup title background derived from its semantic color | `alpha(0.72) \| bottomBlend(@ui.background.primary)` |
| `ui.annotation.contentChange` | ColorChange | Annotation popup body background derived from its semantic color | `alpha(0.16) \| bottomBlend(@ui.background.primary)` |

### Piano keys

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `music.clavier.whiteKey` | Color | White key surface | `#f8f9fa` |
| `music.clavier.blackKey` | Color | Black key surface | `#212529` |
| `music.clavier.whiteKeyText` | Color | Text on white keys | `#252525` |
| `music.clavier.blackKeyText` | Color | Text on black keys | `#dadada` |

### Track colors and foregrounds

Replace `N` with a decimal integer from 0 through 11. For example, the primary foreground of the fourth slot is `music.track.3.foreground.primary`. The index identifies a palette slot independently of track order in a project.

| Entry pattern | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `music.track.N.color` | Color | Base color for the track strip, clips, and notes | `@ui.accent` for slot 0 and the fixed dark column colors below for slots 1 through 11 |
| `music.track.N.foreground.primary` | Color | Main text and icons over the slot color | `@ui.foreground.accent.primary` |
| `music.track.N.foreground.secondary` | Color | Secondary content over the slot color | `@music.track.N.foreground.primary \| alpha(0.627451)` |

Dark, Light, High Contrast, Cozy, and Soft use `$accent` for slot 0. Neutral has a gray UI accent (`#e0e0e0`) and the same track colors as Soft. It sets slot 0 explicitly to `#8da0e9` and inherits slots 1 through 11. The accent choice labels are shared across presets.

| Entry ID | Accent choice | Dark | Light | High Contrast | Cozy | Soft and Neutral |
| --- | --- | --- | --- | --- | --- | --- |
| `music.track.0.color` | Default | `#5566ff` | `#5159e5` | `#0055ff` | `#9bbaff` | `#8da0e9` |
| `music.track.1.color` | Violet | `#994ce8` | `#894dc3` | `#7a2ff1` | `#c0aef7` | `#b093db` |
| `music.track.2.color` | Magenta | `#c333b5` | `#aa4199` | `#ab00bf` | `#dea4e0` | `#ce8dc4` |
| `music.track.3.color` | Rose | `#dd1b71` | `#c23164` | `#c20078` | `#f19fbe` | `#e289a2` |
| `music.track.4.color` | Red | `#e12b00` | `#c33a16` | `#cc002b` | `#f7a199` | `#e58a77` |
| `music.track.5.color` | Orange | `#b36700` | `#9d5c00` | `#a75100` | `#efa979` | `#da9d65` |
| `music.track.6.color` | Yellow | `#967a00` | `#7f6900` | `#8c6500` | `#dab669` | `#c7b064` |
| `music.track.7.color` | Yellow Green | `#6e8900` | `#587400` | `#6e7300` | `#b8c474` | `#9fb371` |
| `music.track.8.color` | Green | `#00954d` | `#007c44` | `#008503` | `#90cd92` | `#77b488` |
| `music.track.9.color` | Spring Green | `#009082` | `#00796e` | `#008067` | `#69d1b8` | `#67afa4` |
| `music.track.10.color` | Cyan | `#008ca0` | `#007588` | `#007c84` | `#5ccedb` | `#6ab3c2` |
| `music.track.11.color` | Azure | `#0084c8` | `#0070b0` | `#0076a1` | `#74c6f5` | `#6ba7d4` |

Cozy uses `$neutral.950` for primary track text and `alpha(0.65)` for secondary text. The other presets use `@ui.foreground.accent.primary` for primary track text. Light applies `$onColorSecondary` to that text color, while Dark, High Contrast, Soft, and Neutral use `alpha(0.627451)`.

Choosing an alternative accent slot `k` rotates all three track entries together. New slot `i` takes the resolved hex colors of old slot `(i + k) % 12`. For example, choosing slot 3 moves old slot 3 to slot 0 and old slot 0 to slot 9. Except in Neutral, DiffScope also sets `accent` to the chosen track color and copies the slot's two foregrounds to `ui.foreground.accent.primary` and `ui.foreground.accent.secondary`. Neutral keeps its UI accent and foregrounds unchanged. Check the fixed track colors when editing a derived copy.

### Built-in variables

Variables are available through inheritance. Define them explicitly in an independent preset. The table shows effective values, including the variables Soft inherits from Dark. The last three rows hold filters. The others hold colors.

| Reference | Role | Dark | Light | High Contrast | Soft |
| --- | --- | --- | --- | --- | --- |
| `$accent` | UI accent and first track base color | `#5566ff` | `#5159e5` | `#0055ff` | `#8da0e9` |
| `$bg.primary` | Primary surface | `#212124` | `#f4f5f9` | `#000000` | `#212121` |
| `$bg.secondary` | Secondary surface | `#232427` | `#f8f9fb` | `#060606` | `#242424` |
| `$bg.tertiary` | Third surface level | `#252629` | `#fcfdff` | `#0c0c0c` | `#272727` |
| `$bg.quaternary` | Fourth surface level | `#313235` | `#ffffff` | `#121212` | `#323232` |
| `$fg.primary` | Ordinary foreground | `#dadada` | `#253047` | `#ffffff` | `#dadada` |
| `$fg.accent` | Foreground on the accent color | `#fcfcfc` | `#ffffff` | `#ffffff` | `#161616` |
| `$border.control` | Control border | `#4a4b4c` | `#b8c1d0` | `#bbcc00` | `#505050` |
| `$control.button` | Button surface | `#333437` | `#e9ecf3` | `#00212b` | `#363636` |
| `$control.textField` | Text input surface | `#27282b` | `#ffffff` | `#00211c` | `#292929` |
| `$splitter` | Draggable splitter | `#121315` | `#cbd3e0` | `#00aacc` | `#131313` |
| `$paneSeparator` | Pane divider | `#343538` | `#d9dfea` | `#7f7f7f` | `#373737` |
| `$shadow` | Shadow base | `#101113` | `#192439` | `#101113` | `#101010` |
| `$hoverOverlay` | Hover filter | `topBlend(#ffffff1a)` | `topBlend(#c8cfe7, darken) \| value(0.87)` | `topBlend(#00c4ff1a)` | `topBlend(#ffffff20)` |
| `$disabledOverlay` | Disabled surface filter | `topBlend(#00000033)` | `topBlend(#ffffff59)` | `topBlend(#00000033)` | `topBlend(#00000033)` |
| `$headerTint` | Accent filter for the active dock header | `alpha(0.15)` | `alpha(0.115)` | `alpha(0.251)` | `alpha(0.12)` |

Dark and High Contrast also use `$hoverOverlay` for checked controls. Light and Soft define `ui.state.controlChecked` separately. Light sets container and separator borders independently of `$border.control`.

#### Light

| Additional variable | Value | Role |
| --- | --- | --- |
| `$onColorSecondary` | `alpha(0.92)` | Secondary text on accent, warning, error, and track backgrounds |
| `$gridInk` | `#485776` | Grid lines, track dividers, octave lines, phoneme boundaries, and parameter baselines |
| `$selectionInk` | `#172141` | Keyboard navigation, clip thumbnail tint, and selected clip, note, and parameter anchor borders |

For example, the Light preset sets `editor.arrangement.background` to `#f7f9fc`. The `light` appearance default for this entry is `#d4d6dc`. Use the preset value when reproducing Light.

#### Soft and Neutral

Soft adds `$scaleHighlight` (`#99adc2`) for highlighted piano roll rows. Neutral inherits Soft's variables except for `$accent` (`#e0e0e0`) and `$headerTint` (`alpha(0.075)`). Its explicit first track color keeps the track palette independent of the UI accent.

#### Cozy

Cozy defines its own variables. Use its numbered grays for shared surfaces or override an individual `ui.background.*` entry for a local edit.

| Reference | Value | Role |
| --- | --- | --- |
| `$accent` | `#9bbaff` | UI accent and first track color |
| `$accent.ink` | `#001c5c` | Primary foreground on the UI accent |
| `$neutral.0` through `$neutral.950` | Steps of 50 from `#d9dee8` to `#07090e` | Grays from light to dark. The four UI backgrounds use 850, 800, 750, and 700 respectively. |
| `$feedback.success`, `$feedback.info` | `#9bffae`, `#9be0ff` | Success and information colors |
| `$feedback.warning`, `$feedback.warningStrong` | `#ffcd9b`, `#ffda71` | Warnings and matched text highlights |
| `$feedback.error`, `$feedback.errorStrong` | `#ff9b9d`, `#ff6464` | Errors and stronger indicators such as the hovered close button |
| `$control.disabledChange` | `topBlend(#00000033)` | Disabled control filter |
| `$control.hoverChange` | `oklabLightnessOffset(0.04)` | Hovered and checked control filter |
| `$control.pressedChange` | `oklabLightnessOffset(-0.025)` | Pressed control filter |

## Visual editor

### Arrangement, track list, and mixer

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.arrangement.background` | Color | Arrangement canvas behind clips | `#333740` / `#d4d6dc` / `#292c33` |
| `editor.arrangement.trackDivider` | Color | Horizontal divider between track lanes | `@editor.grid.subdivision` |
| `editor.trackList.background` | Color | Track list surface | `@ui.background.primary` |
| `editor.trackList.itemBackground` | Color | Individual track list row | `@ui.background.tertiary` |
| `editor.track.itemSelectedChange` | ColorChange | Selection effect for track rows, mixer channels, and labels | `topBlend(#ffffff11)` / `topBlend(#00000011)` / `topBlend(#ffffff11)` |
| `editor.track.mute` | Color | Mute control indicator | `#e67700` |
| `editor.track.solo` | Color | Solo control indicator | `#2b8a3e` |
| `editor.track.route` | Color | Routing control indicator | `#5f3dc4` |
| `editor.mixer.background` | Color | Mixer surface | `@editor.trackList.background` |
| `editor.mixer.itemBackground` | Color | Individual mixer channel surface | `@editor.trackList.itemBackground` |
| `editor.mixer.minorTick` | Color | Minor ticks in the mixer | `@ui.foreground.primary \| alpha(0.5)` |

### Grid, ruler, and additional tracks

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.grid.bar` | Color | Bar grid lines | `#000000` / `#ffffff` / `#007fff` |
| `editor.grid.beat` | Color | Beat grid lines | `@editor.grid.bar \| alpha(0.75)` |
| `editor.grid.subdivision` | Color | Subdivisions within beats | `@editor.grid.bar \| alpha(0.5)` |
| `editor.timeline.background` | Color | Time ruler background | `@ui.background.primary` |
| `editor.timeline.text` | Color | Time and measure labels on the ruler | `@ui.foreground.primary` |
| `editor.timeline.majorTick` | Color | Major ruler ticks | `@editor.timeline.text` |
| `editor.timeline.minorTick` | Color | Minor ruler ticks | `@editor.timeline.majorTick` |
| `editor.timeline.loop` | Color | Loop range and marker base color | `#cc7f00` |
| `editor.timeline.loopFlagFill` | Color | Fill inside loop endpoint flags | `@editor.timeline.loop \| alpha(0.5)` |
| `editor.timeline.zoomSelection` | Color | Range selected for zooming on the ruler | `@ui.foreground.primary \| alpha(0.5)` |
| `editor.additionalTrack.headerBackground` | Color | Header area of additional tracks | `@ui.background.primary` |
| `editor.additionalTrack.background` | Color | Additional track content area | `@ui.background.primary` |
| `editor.additionalTrack.labelBackground` | Color | Label background in additional tracks | `@ui.background.tertiary` |
| `editor.additionalTrack.bottomBackground` | Color | Bottom area below additional tracks | `@editor.additionalTrack.background` |

### Position indicators and selection

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.indicator.playheadPrimary` | Color | Primary playhead marker and vertical line | `#cc4455` |
| `editor.indicator.playheadSecondary` | Color | Secondary playhead marker and vertical line | `@editor.indicator.playheadPrimary \| alpha(0.5)` |
| `editor.indicator.cursor` | Color | Time position under the pointer | `#00bfffbf` / `#007399bf` / `#00ff55bf` |
| `editor.indicator.scissor` | Color | Cut position for the scissors tool | `#cc4455` |
| `editor.selection.marqueeBorder` | Color | Drag selection rectangle border | `@ui.foreground.primary` |
| `editor.selection.marqueeFill` | Color | Drag selection rectangle fill | `@editor.selection.marqueeBorder \| alpha(0.375)` |

### Clips

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.clip.muted` | Color | Base color of a muted clip | `#7c7c7c` |
| `editor.clip.selectedChange` | ColorChange | Selection effect applied separately to the header and body | `oklabLighter(1.2)` |
| `editor.clip.bodyChange` | ColorChange | Body fill derived from the track or muted color | `alpha(0.5)` |
| `editor.clip.thumbnailChange` | ColorChange | Thumbnail content such as miniature notes and waveforms | `topBlend(@ui.foreground.accent.primary)` |
| `editor.clip.selectedBorder` | Color | Selected clip outline | `@ui.foreground.primary` |
| `editor.clip.overlappedBorder` | Color | Overlap warning outline | `@ui.warning` |
| `editor.clip.viewportFillChange` | ColorChange | Visible piano roll range inside a thumbnail, derived from the thumbnail content color | `alpha(0.25)` |
| `editor.clip.dropHighlight` | Color | Highlight at a clip drop target | `@ui.background.quaternary \| alpha(0.5)` |

The base color comes from the track, or `editor.clip.muted` for a muted clip. The header uses the base directly. The body first applies `editor.clip.bodyChange`. Selection applies `editor.clip.selectedChange` separately to each result. The selected outline takes precedence over the overlap outline.

Use `editor.clip.bodyChange` to adjust the surface behind the thumbnail. Use `editor.clip.thumbnailChange` to adjust the notes or waveform drawn on that surface. Both filters take the same base color independently. `editor.clip.viewportFillChange` then transforms the thumbnail content color into the fill for the visible piano roll range.

### Piano roll

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.pianoRoll.whiteKeyRow` | Color | Row behind notes on a white key | `#444954` / `#e4e6eb` / `#535966` |
| `editor.pianoRoll.blackKeyRow` | Color | Row behind notes on a black key | `#333740` / `#d4d6dc` / `#292c33` |
| `editor.pianoRoll.whiteKeyRowHighlight` | Color | Highlighted white key row | `@editor.pianoRoll.whiteKeyRow \| topBlend(@ui.accent \| alpha(0.25))` |
| `editor.pianoRoll.blackKeyRowHighlight` | Color | Highlighted black key row | `@editor.pianoRoll.blackKeyRow \| topBlend(@ui.accent \| alpha(0.25))` |
| `editor.pianoRoll.octaveLine` | Color | Line between octaves | `@editor.grid.beat` |
| `editor.pianoRoll.clavierKeyActive` | Color | Active piano key highlight | `@ui.accent` |
| `editor.pianoRoll.outsideClipOverlay` | Color | Overlay outside the edited clip | `@ui.background.primary \| alpha(0.5)` |
| `editor.pianoRoll.problemErrorOverlay` | Color | Overlay over regions with errors | `@ui.error \| alpha(0.125)` |
| `editor.pianoRoll.problemWarningOverlay` | Color | Overlay over regions with warnings | `@ui.warning \| alpha(0.125)` |

Dark and Cozy blend the accent over both rows at alpha 0.25 and 0.10 respectively. Light mixes each row with `@ui.accent` at a ratio of 0.13 for white keys and 0.16 for black keys. Soft and Neutral overlay `$scaleHighlight` at alpha 0.28. High Contrast uses the ordinary row backgrounds. Check both `RowHighlight` entries when changing these relationships.

### Notes, phonemes, and pitch

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.note.selectedChange` | ColorChange | Selection effect on note fill | `oklabLighter(1.2)` |
| `editor.note.transparentChange` | ColorChange | Note fill in transparent display mode | `alpha(0.25)` |
| `editor.note.transparentTextChange` | ColorChange | Text on notes in transparent display mode | `alpha(0.75)` |
| `editor.note.overlayTrackChange` | ColorChange | Notes from other tracks shown as overlays | `alpha(0.5)` |
| `editor.note.selectedBorder` | Color | Selected note outline | `@ui.foreground.primary` |
| `editor.note.overlappedBorder` | Color | Overlapping note outline | `@ui.warning` |
| `editor.note.secondaryText` | Color | Additional text on a note | `@ui.foreground.secondary` |
| `editor.phoneme.marker` | Color | Unedited phoneme marker | `@ui.foreground.primary` |
| `editor.phoneme.editedMarker` | Color | Edited phoneme marker | `@ui.accent` |
| `editor.phoneme.boundaryOverlay` | Color | Phoneme sequence boundary overlay | `@ui.foreground.secondary` |
| `editor.pitch.curve` | Color | Current pitch curve | `@ui.foreground.primary` |
| `editor.pitch.originalCurve` | Color | Original pitch curve | `@ui.foreground.secondary` |
| `editor.pitch.passiveChange` | ColorChange | Effect on both pitch curves while the pitch tool is inactive | `alpha(0.5)` |

### Parameter curves

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.parameter.activeCurveChange` | ColorChange | Active editing curve derived from the current track color | `identity` |
| `editor.parameter.activeDimmedCurveChange` | ColorChange | Dimmed editing curve derived from the current track color | `alpha(0.667)` |
| `editor.parameter.activeFillChange` | ColorChange | Fill for the active parameter curve | `alpha(0.25)` |
| `editor.parameter.activeDimmedFillChange` | ColorChange | Fill for the dimmed editing curve | `alpha(0.1875)` |
| `editor.parameter.selectionFillChange` | ColorChange | Parameter selection fill | `alpha(0.1875)` |
| `editor.parameter.finalCurve` | Color | Final parameter curve | `@ui.foreground.secondary` |
| `editor.parameter.finalFillChange` | ColorChange | Final result fill derived from the active curve color | `alpha(0.125)` |
| `editor.parameter.transformCurve` | Color | Parameter transformation curve | `@ui.foreground.primary \| alpha(0.8125)` |
| `editor.parameter.transformPassiveCurve` | Color | Transformation curve in its passive state | `@editor.parameter.transformCurve \| alpha(0.5)` |
| `editor.parameter.referenceCurve` | Color | Reference parameter curve | `@ui.foreground.primary \| alpha(0.375)` |
| `editor.parameter.referenceFill` | Color | Area fill for the reference curve | `@editor.parameter.referenceCurve \| alpha(0.333333)` |
| `editor.parameter.baseline` | Color | Parameter baseline | `@ui.foreground.primary \| alpha(0.5)` |
| `editor.parameter.selectedAnchorBorder` | Color | Selected parameter anchor border | `@ui.foreground.primary` |
| `editor.parameter.valueIndicatorBackground` | Color | Parameter value readout background | `@ui.background.primary \| alpha(0.5)` |

### Dynamic mixing and level meters

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `editor.dynamicMixing.fillChange` | ColorChange | Area fill derived from each mixing component color | `alpha(0.25)` |
| `editor.dynamicMixing.boundaryLine` | Color | Boundary between mixing regions | `@ui.foreground.primary` |
| `editor.dynamicMixing.anchorLine` | Color | Line at a mixing anchor | `@ui.foreground.secondary` |
| `editor.dynamicMixing.selectedAnchor` | Color | Selected mixing anchor | `@ui.accent` |
| `editor.meter.background` | Color | Editor level meter background | `#111112` / `#c9cbd1` / `#111112` |
| `editor.meter.low` | Color | Low level range | `#00c853` |
| `editor.meter.medium` | Color | Medium level range | `#ffab00` |
| `editor.meter.high` | Color | High level range | `#ff2c00` |

## Audio

### Effect graphs and meters

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `audio.graph.background` | Color | Audio effect graph background | `@ui.background.tertiary` |
| `audio.graph.grid` | Color | Graph grid | `@ui.border.control` |
| `audio.graph.responseCurve` | Color | Response curve | `@ui.foreground.primary` |
| `audio.graph.referenceCurve` | Color | Reference curve | `@ui.foreground.secondary` |
| `audio.graph.activeCurve` | Color | Active curve | `@ui.accent` |
| `audio.graph.spectrumFill` | Color | Spectrum area fill | `@ui.accent \| alpha(0.18)` |
| `audio.graph.spectrumStroke` | Color | Spectrum outline | `@ui.accent \| alpha(0.36)` |
| `audio.graph.inactiveMask` | Color | Mask over inactive regions | `@ui.foreground.primary \| alpha(0.12)` |
| `audio.graph.thresholdLine` | Color | Threshold indicator | `@ui.foreground.primary` |
| `audio.meter.gainReduction` | Color | Gain reduction indicator | `@audio.meter.high` |
| `audio.meter.background` | Color | Audio meter background | `@editor.meter.background` |
| `audio.meter.low` | Color | Low level range | `@editor.meter.low` |
| `audio.meter.medium` | Color | Medium level range | `@editor.meter.medium` |
| `audio.meter.high` | Color | High level range | `@editor.meter.high` |

The audio meter defaults reference the corresponding editor meter entries. Override the `audio.meter` keys to change audio effects independently. If the editor plugin is absent, supply explicit audio meter colors to avoid relying on missing editor entries.

## Synthesis

### Tempo analysis

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `synth.tempoPlot.candidateBeat` | Color | Candidate beats in the tempo plot | `@ui.accent \| alpha(0.45)` |
| `synth.tempoPlot.detectedBeat` | Color | Detected beats in the tempo plot | `@ui.foreground.primary` |

## Synthesis visualizer

### Waveforms and status

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `synthVisualizer.clipWaveformChange` | ColorChange | Synthesized waveform inside a clip | `alpha(0.5)` |
| `synthVisualizer.backgroundWaveformChange` | ColorChange | Synthesized waveform behind the editor | `alpha(0.25)` |
| `synthVisualizer.statusPending` | Color | Pending synthesis status background | `@ui.control.button` |
| `synthVisualizer.statusFailed` | Color | Failed synthesis status background | `@ui.error` |
| `synthVisualizer.statusPulse` | Color | Pulse animation on the synthesis status indicator | `@ui.foreground.secondary` |

## Batch processing

### Console

| Entry ID | Type | Visual role | Default expression |
| --- | --- | --- | --- |
| `batchProcess.console.warningRow` | Color | Warning row background | `@ui.warning \| alpha(0.25)` |
| `batchProcess.console.errorRow` | Color | Error row background | `@ui.error \| alpha(0.25)` |
