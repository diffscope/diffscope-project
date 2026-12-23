// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

/**
 * Provides synchronous visual editor inspection and control for DiffScope batch script handlers.
 *
 * All operations complete immediately without animation and are accessible only in the
 * synchronous call chain of an executing action or method. Live handles cannot be
 * constructed by scripts and become invalid if the owning project closes. Accessing an
 * invalid handle throws CoreError with code invalidObject, except valid properties and
 * ParameterEditorRow.index. Omitted properties in update option objects leave the
 * corresponding settings unchanged.
 *
 * Operations in this module do not modify persisted DSPX document data, do not create
 * undo steps, and do not require an active document transaction. All numeric inputs must
 * be finite. All tick coordinates use project ticks, and integer tick endpoints and
 * results must fit in 0 through 2147483647. All pixel dimensions, widths, heights, and
 * scroll offsets use logical pixels.
 *
 * Project and entity arguments must be live and belong to the same open project.
 * Invalid argument types cause TypeError. Invalid numeric values, out-of-range indices,
 * or duplicate list entries cause RangeError. Invalid or cross-document host objects and
 * calls outside an executing handler cause CoreError. Editor-specific failures cause
 * EditorError.
 */
declare module "diffscope:editor" {
    import type {
        AnchorNode,
        Clip,
        DynamicMixingAnchor,
        KeySignature,
        Label,
        Note,
        Parameter,
        Phoneme,
        Project,
        SingingClip,
        Tempo,
        Tick,
        TimeSignature,
        Track,
    } from "diffscope:core";

    export type EditorErrorCode =
        | "panelUnavailable"
        | "unknownAdditionalTrack"
        | "unsupportedTarget"
        | "captureFailed"
        | "unknown";

    export class EditorError extends Error {
        private constructor();

        readonly name: "EditorError";
        readonly code: EditorErrorCode;
        readonly operation: string;
    }

    export type EditorPanelId = "arrangement" | "pianoRoll" | "mixer";

    export type ArrangementTool = "pointer" | "pencil" | "scissor" | "select" | "hand";

    export type PianoRollNoteTool = "pointer" | "pencil" | "scissor" | "select" | "hand";

    export type PianoRollPitchTool =
        | "pitchPencil"
        | "pitchLine"
        | "pitchFixing"
        | "pitchTransform"
        | "pitchEraser"
        | "pitchRangeSelect"
        | "pitchPointer"
        | "pitchPen"
        | "pitchConvert"
        | "pitchAnchorSelect";

    export type PianoRollTool = PianoRollNoteTool | PianoRollPitchTool;

    export type MixerTool = "pointer" | "hand";

    export type SnapDuration =
        | "auto"
        | "none"
        | "whole"
        | "half"
        | "quarter"
        | "eighth"
        | "sixteenth"
        | "thirtySecond"
        | "sixtyFourth"
        | "oneHundredTwentyEighth";

    export type ConcreteSnapDuration = Exclude<SnapDuration, "auto">;

    export type SnapTuplet = "none" | "triplet" | "quintuplet";

    export type SnapAlignMode = "round" | "floor" | "ceil";

    export interface SnapState {
        readonly duration: SnapDuration;
        /** Matches duration unless duration is "auto", in which case it reflects the current zoom level. */
        readonly resolvedDuration: ConcreteSnapDuration;
        readonly tuplet: SnapTuplet;
        /** Holds the resolved grid interval in ticks, ignoring temporary keyboard snap bypass. Equals 1 if duration is "none". */
        readonly ticks: Tick;
        /** Holds the active alignment interval in ticks. Equals 1 if temporarilyDisabled is true, and equals ticks otherwise. */
        readonly effectiveTicks: Tick;
        /** Indicates whether a keyboard modifier temporarily bypasses snapping. */
        readonly temporarilyDisabled: boolean;
    }

    export interface SnapOptions {
        readonly duration?: SnapDuration;
        readonly tuplet?: SnapTuplet;
    }

    export type PianoRollZoomAxis = "horizontal" | "vertical" | "both";

    /** Specifies a positive half-open integer project-tick interval. */
    export interface TimeRange {
        readonly start: Tick;
        /** The length must be a positive integer. */
        readonly length: Tick;
    }

    /** Specifies a non-negative integer project-tick interval. */
    export interface TimeRevealRange {
        readonly start: Tick;
        /** The length must be a non-negative integer and defaults to 0. */
        readonly length?: Tick;
    }

    /**
     * Specifies an inclusive integer MIDI key interval from 0 through 127.
     * Integer key k occupies [k, k + 1] in continuous clavier coordinates.
     */
    export interface PitchRange {
        readonly minKey: number;
        /** The upper key must be at least minKey and defaults to minKey. */
        readonly maxKey?: number;
    }

    export interface ArrangementViewport {
        /** Holds the non-negative left edge in project ticks, which may be fractional. */
        readonly startTick: number;
        /** Holds the visible span in ticks, or 0 if viewportWidth is 0. */
        readonly visibleTicks: number;
        /** Holds the right edge, equal to startTick + visibleTicks. */
        readonly endTick: number;
        /** Holds the horizontal scale in pixels per tick. */
        readonly pixelDensity: number;
        readonly minPixelDensity: number;
        readonly maxPixelDensity: number;
        /** Holds the vertical scroll offset from the top of the track list. */
        readonly trackScrollOffset: number;
        readonly totalTrackHeight: number;
        readonly viewportWidth: number;
        readonly viewportHeight: number;
        /** Lists tracks intersecting the vertical viewport in track list order. */
        readonly visibleTracks: readonly Track[];
    }

    /** Zoom updates are applied before scroll updates. */
    export interface ArrangementViewportUpdate {
        /** Must be non-negative and may be fractional. Expands project.timeline.contentEndHint if the right edge exceeds it. */
        readonly startTick?: number;
        /** Must be positive, in pixels per tick, and is clamped to [minPixelDensity, maxPixelDensity]. */
        readonly pixelDensity?: number;
        /** Must be non-negative and is clamped to the scrollable range. */
        readonly trackScrollOffset?: number;
    }

    export interface PianoRollViewport {
        /** Holds the non-negative left edge in project ticks, which may be fractional. */
        readonly startTick: number;
        /** Holds the visible span in ticks, or 0 if viewportWidth is 0. */
        readonly visibleTicks: number;
        /** Holds the right edge, equal to startTick + visibleTicks. */
        readonly endTick: number;
        /** Holds the horizontal scale in pixels per tick. */
        readonly pixelDensity: number;
        readonly minPixelDensity: number;
        readonly maxPixelDensity: number;
        /** Holds the top edge in continuous MIDI key coordinates from 0 through 128. Integer key k occupies [k, k + 1]. */
        readonly topKey: number;
        /** Holds the bottom edge, equal to topKey - visibleKeys. */
        readonly bottomKey: number;
        /** Holds the visible pitch span in semitones, or 0 if viewportHeight is 0. */
        readonly visibleKeys: number;
        /** Holds the vertical scale in pixels per semitone. */
        readonly keyPixelDensity: number;
        readonly minKeyPixelDensity: number;
        readonly maxKeyPixelDensity: number;
        readonly viewportWidth: number;
        readonly viewportHeight: number;
    }

    /** Zoom updates are applied before scroll updates. */
    export interface PianoRollViewportUpdate {
        /** Must be non-negative and may be fractional. Expands project.timeline.contentEndHint if the right edge exceeds it. */
        readonly startTick?: number;
        /** Must be positive, in pixels per tick, and is clamped to [minPixelDensity, maxPixelDensity]. */
        readonly pixelDensity?: number;
        /** Must be from 0 through 128 and is clamped so the visible pitch range remains within [0, 128]. */
        readonly topKey?: number;
        /** Must be positive, in pixels per semitone, and is clamped to [minKeyPixelDensity, maxKeyPixelDensity]. */
        readonly keyPixelDensity?: number;
    }

    export interface PianoRollRevealTarget {
        readonly time?: TimeRevealRange;
        readonly pitch?: PitchRange;
    }

    export interface PianoRollFitTarget {
        readonly time?: TimeRange;
        readonly pitch?: PitchRange;
    }

    export interface MixerViewport {
        /** Holds the horizontal scroll offset from the left edge of the track strip. */
        readonly scrollOffset: number;
        readonly contentWidth: number;
        readonly viewportWidth: number;
        readonly viewportHeight: number;
        /** Lists tracks intersecting the horizontal viewport in track list order. */
        readonly visibleTracks: readonly Track[];
    }

    export interface MixerViewportUpdate {
        /** Must be non-negative and is clamped to the scrollable range. */
        readonly scrollOffset?: number;
    }

    export interface AdditionalTrackInfo {
        readonly id: string;
        /** Contains the localized display name. */
        readonly name: string;
        readonly visible: boolean;
    }

    /**
     * Manages registered additional track lanes in one panel slot, including plugin-registered lanes.
     * Methods taking a lane ID throw EditorError with code unknownAdditionalTrack for unregistered IDs,
     * except isVisible(), which returns false.
     */
    export interface AdditionalTrackLanes {
        /** Returns all lanes registered for this slot in registry order. */
        getAvailable(): readonly AdditionalTrackInfo[];
        /** Returns visible lane IDs in display order. */
        getVisibleIds(): readonly string[];
        /** Returns whether id is registered for this slot and currently visible. */
        isVisible(id: string): boolean;
        /** Appends the lane if hidden. Returns whether the visible list changed. */
        show(id: string): boolean;
        /** Hides the lane. Returns whether the lane was visible. */
        hide(id: string): boolean;
        /** Moves a visible lane by one position. Returns whether the lane moved, or false if hidden or at the edge. */
        move(id: string, direction: "up" | "down"): boolean;
        /** Replaces the ordered list of visible lanes. Rejects duplicate IDs with RangeError. */
        setVisibleIds(ids: readonly string[]): void;
    }

    export interface ResizableAdditionalTrackLanes extends AdditionalTrackLanes {
        /** Returns the lane's preferred height, or null if hidden. */
        getHeight(id: string): number | null;
        /**
         * Sets the lane's preferred height to a non-negative number. The layout enforces
         * a minimum height of 24. Returns true if the lane is visible, or false if hidden.
         */
        setHeight(id: string, height: number): boolean;
        /** Resets the lane's preferred height to its default. Returns true if the lane is visible, or false if hidden. */
        resetHeight(id: string): boolean;
    }

    /** Describes a selectable parameter in the bottom parameter editor, excluding built-in "pitch". */
    export interface ParameterOption {
        readonly parameterId: string;
        readonly displayName: string;
        /** Indicates whether the editing clip's singer configuration supports this parameter. */
        readonly supported: boolean;
        /** Indicates whether this parameter exists in editingClip.parameters. */
        readonly exists: boolean;
    }

    /**
     * Represents a live row in the piano roll parameter editor.
     * Status flags distinguish three states. Available is true if editingClip is non-null and the
     * parameter ID is non-empty. Supported reflects singer support. ParameterExists reflects
     * presence in editingClip.parameters.
     */
    export interface ParameterEditorRow {
        /** Remains readable after row removal or project closure. */
        readonly valid: boolean;
        /** Holds the zero-based index in ParameterEditor.rows, or -1 if invalid. */
        readonly index: number;
        /**
         * Stores the edited parameter ID, or "" if unset.
         * Accepts any non-empty ID except "pitch", which causes RangeError.
         * Unregistered IDs remain editable with editingSupported equal to false.
         * Changing this value clears project.selection and updates anchor selection if this row is current.
         */
        editingParameterId: string;
        /** Stores the reference parameter ID, or "" if unset. Assigning "pitch" causes RangeError. */
        referenceParameterId: string;
        readonly editingParameterDisplayName: string;
        readonly referenceParameterDisplayName: string;
        readonly editingSupported: boolean;
        readonly editingAvailable: boolean;
        readonly editingParameterExists: boolean;
        readonly referenceSupported: boolean;
        readonly referenceAvailable: boolean;
        readonly referenceParameterExists: boolean;
        /** Swaps editingParameterId and referenceParameterId. Clears project.selection and updates anchor selection if this row is current. */
        swapParameters(): void;
    }

    export interface ParameterEditor {
        /** Returns a snapshot of parameter rows in display order. Always contains at least one row. */
        readonly rows: readonly ParameterEditorRow[];
        readonly rowCount: number;
        /** The zero-based active row index must be in [0, rowCount - 1]. */
        currentRowIndex: number;
        readonly currentRow: ParameterEditorRow;
        /**
         * Indicates whether edits target the transform layer rather than the edited layer.
         * Changing this value clears project.selection and updates anchor selection for currentRow.
         */
        transformEditing: boolean;
        /** Returns selectable parameters for the current editing clip, excluding built-in "pitch". */
        getAvailableParameters(): readonly ParameterOption[];
        /** Appends a new row initialized with an automatic parameter, sets currentRowIndex to it, and returns it. */
        addRow(): ParameterEditorRow;
        /**
         * Removes the specified row or zero-based index and clears project.selection.
         * Returns false without modifying selection if it is the only remaining row.
         */
        removeRow(target: ParameterEditorRow | number): boolean;
    }

    export interface DynamicMixingEditor {
        /** Indicates whether the current editing clip has sources with at least one singer. */
        readonly available: boolean;
    }

    export interface SetEditingClipOptions {
        /** Scrolls the piano roll viewport to show the clip if true. Defaults to true and is ignored if clip is null. */
        readonly reveal?: boolean;
    }

    export interface EditorPanelBase {
        readonly id: EditorPanelId;
        /** Indicates whether the panel is shown in the project window layout. */
        readonly shown: boolean;
        /**
         * Indicates whether the panel is the active docking panel. All three editor panels
         * may be false if another workspace panel is active.
         */
        readonly active: boolean;
        /**
         * Captures the panel's view contents, excluding docking chrome and header toolbar, as PNG bytes.
         *
         * @throws {EditorError} With code panelUnavailable if the panel is hidden or has zero visible area,
         * or captureFailed if the image cannot be captured or encoded.
         */
        getScreenshot(): Uint8Array;
    }

    export interface ArrangementPanel extends EditorPanelBase {
        readonly id: "arrangement";
        tool: ArrangementTool;
        autoPageScrolling: boolean;
        /** Stores the non-negative preferred width of the track list area. */
        trackListWidth: number;
        readonly additionalTracks: AdditionalTrackLanes;
        resetTrackListWidth(): void;
        getSnap(): SnapState;
        setSnap(options: SnapOptions): void;
        /**
         * Aligns a non-negative integer tick to a multiple of SnapState.ticks from tick 0,
         * ignoring temporary keyboard snap bypass. Mode defaults to "round".
         */
        alignTick(tick: Tick, mode?: SnapAlignMode): Tick;
        getViewport(): ArrangementViewport;
        setViewport(options: ArrangementViewportUpdate): void;
        /**
         * Scrolls horizontally to reveal [startTick, startTick + length] without changing zoom.
         * Length must be a non-negative integer and defaults to 0. Returns whether viewportWidth is positive.
         */
        revealTimeRange(startTick: Tick, length?: Tick): boolean;
        /**
         * Zooms, clamped to [minPixelDensity, maxPixelDensity], and scrolls horizontally to fit
         * [startTick, startTick + length]. Length must be a positive integer.
         * Returns whether viewportWidth is positive.
         */
        fitTimeRange(startTick: Tick, length: Tick): boolean;
        /** Scrolls vertically to reveal track. Returns whether viewportHeight is positive. */
        scrollToTrack(track: Track): boolean;
        /** Scrolls horizontally to reveal project.timeline.playhead. Returns whether viewportWidth is positive. */
        scrollToPlayhead(): boolean;
        /** Resets horizontal zoom to its default scale around the viewport center. */
        resetZoom(): void;
    }

    export interface PianoRollPanel extends EditorPanelBase {
        readonly id: "pianoRoll";
        /** Switching between note, free-pitch, and anchor-pitch tools updates the active selection context and may clear project.selection. */
        tool: PianoRollTool;
        readonly pitchToolActive: boolean;
        autoPageScrolling: boolean;
        scaleHighlightEnabled: boolean;
        /** Stores the default drawn note duration as a positive integer tick. */
        implicitNoteLength: Tick;
        /** Controls visibility of the track overlay selector sidebar. */
        trackSelectorVisible: boolean;
        /** Stores the non-negative preferred width of the track overlay selector sidebar. The layout enforces a minimum width of 80. */
        trackSelectorWidth: number;
        readonly editingClip: SingingClip | null;
        /** Manages top additional track lanes above the note edit area. */
        readonly additionalTracks: AdditionalTrackLanes;
        /** Manages vertically resizable bottom lanes below the note edit area. */
        readonly bottomAdditionalTracks: ResizableAdditionalTrackLanes;
        readonly parameterEditor: ParameterEditor;
        readonly dynamicMixing: DynamicMixingEditor;
        resetTrackSelectorWidth(): void;
        /**
         * Sets or clears the edited singing clip. Changing the clip clears project.selection,
         * and changing to a non-null clip activates its note selection context and shows the piano roll panel.
         */
        setEditingClip(clip: SingingClip | null, options?: SetEditingClipOptions): void;
        /**
         * Opens and reveals the singing clip on track nearest to the current piano roll viewport.
         * Returns null without changing state if track has no singing clips.
         */
        editTrack(track: Track): SingingClip | null;
        /**
         * Opens and reveals the previous or next singing clip on the current editing clip's track.
         * Returns null if editingClip is null or no adjacent clip exists.
         */
        editAdjacentClip(direction: "previous" | "next"): SingingClip | null;
        /**
         * Opens and reveals the nearest singing clip on the previous or next track containing singing clips.
         * Returns null if editingClip is null or no adjacent track exists.
         */
        editAdjacentTrack(direction: "previous" | "next"): SingingClip | null;
        /**
         * Returns whether ghost-note overlay is enabled for track.
         * The editing clip's own track is always rendered regardless of this toggle.
         */
        isTrackOverlayVisible(track: Track): boolean;
        setTrackOverlayVisible(track: Track, visible: boolean): void;
        /** Returns tracks with overlay enabled in track list order. */
        getVisibleOverlayTracks(): readonly Track[];
        getSnap(): SnapState;
        setSnap(options: SnapOptions): void;
        /**
         * Aligns a non-negative integer tick to a multiple of SnapState.ticks from tick 0,
         * ignoring temporary keyboard snap bypass. Mode defaults to "round".
         */
        alignTick(tick: Tick, mode?: SnapAlignMode): Tick;
        getViewport(): PianoRollViewport;
        setViewport(options: PianoRollViewportUpdate): void;
        /**
         * Scrolls to reveal the requested time or pitch intervals without changing zoom.
         * Returns whether at least one requested axis had positive viewport size.
         */
        revealRange(target: PianoRollRevealTarget): boolean;
        /**
         * Zooms within valid pixel density bounds and scrolls to fit the requested intervals.
         * Returns whether at least one requested axis had positive viewport size.
         */
        fitRange(target: PianoRollFitTarget): boolean;
        /** Scrolls horizontally to reveal project.timeline.playhead. Returns whether viewportWidth is positive. */
        scrollToPlayhead(): boolean;
        /** Resets the specified zoom axes to their defaults around the viewport center. Axis defaults to "both". */
        resetZoom(axis?: PianoRollZoomAxis): void;
    }

    export interface MixerPanel extends EditorPanelBase {
        readonly id: "mixer";
        tool: MixerTool;
        getViewport(): MixerViewport;
        setViewport(options: MixerViewportUpdate): void;
        /** Scrolls horizontally to reveal track. Returns whether viewportWidth is positive. */
        scrollToTrack(track: Track): boolean;
    }

    export type RevealableEntity =
        | Track
        | Clip
        | Note
        | Phoneme
        | Parameter
        | AnchorNode
        | DynamicMixingAnchor
        | Tempo
        | KeySignature
        | Label
        | TimeSignature;

    export interface RevealEntityOptions {
        /**
         * Selects the target panel and defaults to "auto".
         * Under "auto", clip-scoped entities target "pianoRoll", Track and Clip target "arrangement",
         * and global timeline entities target "pianoRoll" if activeEditingArea is "pianoRoll" with
         * positive viewport width and target "arrangement" otherwise.
         * Explicit "arrangement" accepts Track, Clip, and global timeline entities.
         * Explicit "pianoRoll" accepts SingingClip, clip-scoped entities, and global timeline entities.
         * Explicit "mixer" accepts Track only.
         */
        readonly panel?: "auto" | EditorPanelId;
        /**
         * Selects the entity, or its nearest selectable ancestor such as a phoneme's owning note
         * or a parameter's owning clip, and sets it as current if true.
         * Ignored for TimeSignature. Defaults to false.
         */
        readonly select?: boolean;
        /**
         * Adjusts zoom to fit the entity's time or pitch span if true and applicable.
         * In the piano roll, fits the time span of a singing clip and the pitch range of
         * its positive-duration notes intersecting the visible clip interval. Defaults to false.
         */
        readonly fit?: boolean;
    }

    export interface ProjectEditor {
        /** Remains readable after project closure. */
        readonly valid: boolean;
        readonly project: Project;
        /** Identifies the last activated visual editor panel targeted by editor scroll and zoom commands. */
        readonly activeEditingArea: EditorPanelId;
        readonly arrangement: ArrangementPanel;
        readonly pianoRoll: PianoRollPanel;
        readonly mixer: MixerPanel;
        /**
         * Navigates an editor panel viewport to reveal entity. Targeting the piano roll for a
         * singing clip or clip-scoped entity switches editingClip to that clip. Revealing a
         * Parameter targets its owning singing clip's time span. Returns whether the target
         * panel had positive viewport size on at least one scrolled axis.
         *
         * @throws {EditorError} With code unsupportedTarget if an explicit panel does not display
         * the entity's kind.
         */
        revealEntity(entity: RevealableEntity, options?: RevealEntityOptions): boolean;
    }

    /** Returns the live visual editor facade for an open project. */
    export function getEditor(project: Project): ProjectEditor;
}


