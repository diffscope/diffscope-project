// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

/// <reference lib="es2015.iterable" />

/**
 * Synchronous application, document, and model access for batch script handlers.
 *
 * Service properties and host-owned objects are accessible only in the synchronous
 * call chain of an executing action or method. Importing a service facade is permitted during
 * entry-script evaluation. The associated project is resolved for each execution.
 *
 * Host-owned objects cannot be constructed by scripts. Every document mutation
 * requires an active transaction owned by the executing handler for that document.
 * Selection and playhead changes do not require a transaction and are not undoable.
 * Methods documented as creating their own undo step require no active transaction.
 * Writes are visible immediately, before commit. A failed individual mutation must
 * leave its target unchanged. Previously successful mutations remain in the transaction.
 *
 * All numeric inputs must be finite unless otherwise documented. Integer model
 * fields use signed 32-bit integers. Non-negative ticks are from 0 through
 * 2147483647. Coordinate arithmetic must remain within the representable range.
 * Persisted tick positions and durations are non-negative. Loop duration is positive.
 * Model gain uses non-negative linear amplitude, with unity gain equal to 1.
 * Model pan is from -1 through 1. Indices and counts are non-negative integers.
 * A splice index is at most the array length and deleteCount must fit the remaining range.
 * A rotation requires 0 <= leftIndex <= middleIndex <= rightIndex <= length.
 * It swaps the adjacent ranges [leftIndex, middleIndex) and [middleIndex, rightIndex).
 * Invalid argument types cause TypeError. Invalid numeric ranges cause RangeError.
 * Invalid host objects, transaction conflicts, and invalid model data cause CoreError.
 * File permissions are enforced through diffscope:fs.
 * Init objects contain ordinary data only. Their fields use the same units and
 * constraints as the corresponding model properties. Creation and DSPX import
 * copy input data and validate the complete supplied tree before mutation.
 * Sequence insertions and replacements preserve their documented uniqueness
 * constraints. A conflicting position or key causes RangeError.
 * createFromOpenDSPX methods import one complete entity tree into the receiving
 * container. They require a script transaction and leave the container unchanged
 * on failure. Omitted insertion indices append to ordered lists.
 * Creation initializes and attaches the complete entity tree within one call.
 * Deletion destroys the entity tree. Detached entities are not exposed to scripts.
 * Uncommitted script transactions are aborted when a handler ends.
 */
declare module "diffscope:core" {
    import type * as DSPX from "diffscope:dspx";
    import type { FileHandle } from "diffscope:fs";
    import type { Color, Window } from "diffscope:shell";
    import type { Storage } from "diffscope:storage";

    export type JsonValue = DSPX.JsonValue;
    export type Tick = number;
    /** Represents a non-negative, zero-based measure index. */
    export type MeasureIndex = number;
    const handleBrand: unique symbol;

    /** Represents an opaque entity ID scoped to one document. Runtime values use strings. */
    export type Handle = {
        readonly [handleBrand]: unique symbol;
    };

    const projectIdBrand: unique symbol;
    /** Represents an opaque project identifier. Runtime values use strings. */
    export type ProjectId = {
        readonly [projectIdBrand]: unique symbol;
    };

    const problemIdBrand: unique symbol;
    /** Represents an opaque document problem identifier. Runtime values use strings. */
    export type ProblemId = {
        readonly [problemIdBrand]: unique symbol;
    };

    const problemActionIdBrand: unique symbol;
    /** Represents an opaque problem action identifier. Runtime values use strings. */
    export type ProblemActionId = {
        readonly [problemActionIdBrand]: unique symbol;
    };

    export type CoreErrorCode = "invalidState" | "invalidObject" | "transactionConflict" | "invalidData" | "unsupportedOperation" | "unknown";

    export class CoreError extends Error {
        readonly name: "CoreError";
        readonly code: CoreErrorCode;
        readonly operation: string;
        readonly project: Project | null;
        private constructor();
    }

    /**
     * Exports independently mutable plain data through the native OpenDSPX conversion
     * mechanism, including registered conversion delegates where applicable.
     */
    export interface OpenDSPXConvertible<T> {
        /**
         * Returns a detached snapshot of the current state, including uncommitted writes.
         * Returned data uses DSPX field names, decibel gain, and segmented parameter curves.
         * Native conversion may normalize representation. Export does not commit or save.
         *
         * @throws {CoreError} With code invalidData if the current state cannot be
         * represented as valid DSPX JSON, including non-finite decibel gain at zero
         * linear gain. Use mute with a positive linear gain for serializable silence.
         */
        toOpenDSPX(): T;
    }

    export interface OpenDSPXEditable<T> extends OpenDSPXConvertible<T> {
        /**
         * Replaces the complete contents through the native OpenDSPX conversion
         * mechanism. Requires the executing handler's transaction for this document.
         * Validates the entire input before mutation. Failure leaves the target unchanged.
         * Retains the target identity and parent membership. Sequence order follows
         * imported time coordinates. Replaced child entities become invalid and are
         * removed from selection. Collection wrappers retain their owner's lifetime.
         * A clip's or singer's discriminant must match the target's kind.
         * Serialized time and other data fields replace their corresponding model fields.
         *
         * Input data is copied. No references to caller-owned objects are retained.
         * Absent optional workspace extensions reset their mapped properties to
         * model defaults. Every mapped property receives an imported value or a default.
         * Persisted changes are undoable. Original pronunciation, phoneme, and
         * parameter caches are transient and may be regenerated independently of history.
         * Invalid input is rejected before mutation.
         */
        fromOpenDSPX(data: T): void;
    }

    export interface SingerLanguageDescriptor {
        /** The ID follows registry language identifiers without BCP 47 normalization. */
        readonly id: string;
        readonly name: string;
        readonly defaultLyric: string;
    }

    export type ParameterValueType = "absolute" | "relative";
    export type ParameterFillMode = "none" | "top" | "bottom" | "baseline";

    /** Separates DSPX integers, normalized values, and architecture-specific display values. */
    export interface ParameterDescriptor {
        readonly id: string;
        readonly transform: boolean;
        /** The display name may be empty if none was supplied. */
        readonly displayName: string;
        /** The fallback value uses the normalized domain from 0 through 1. */
        readonly defaultValue: number;
        /** The reference line and fill baseline use this normalized value. */
        readonly baselineValue: number;
        readonly valueType: ParameterValueType;
        readonly fillMode: ParameterFillMode;
        readonly showDefaultValue: boolean;

        /** Converts DSPX value to normalized value, or null for an undefined sample. */
        fromDSPXValue(value: number | null): number | null;
        /**
         * Converts normalized value to DSPX value.
         * Non-finite inputs use the normalized defaultValue.
         */
        toDSPXValue(value: number): number;
        /** Returns the display value for a clamped normalized value, or null for null or non-finite input. */
        toDisplayValue(value: number | null): number | null;
        /** Returns the clamped normalized value, or null if the architecture conversion is non-finite. */
        fromDisplayValue(value: number): number | null;
        /** Returns the localized display string for a normalized value, or an empty string for null or non-finite input. */
        formatValue(value: number | null): string;
    }

    export interface SingerArchitectureDescriptor {
        /** Matches Sources.category. */
        readonly id: string;
        readonly name: string;
        /** Contains parameter descriptors in the architecture's registered order. Built-in pitch is available through parameter lookup. */
        readonly parameters: readonly ParameterDescriptor[];
        /** The value contains architecture metadata. Sources has no corresponding extra field. */
        readonly defaultExtra: JsonValue;
    }

    export interface SingerDescriptor {
        readonly architectureId: string;
        readonly singerId: string;
        readonly name: string;
        readonly avatarUrl: string | null;
        readonly backgroundUrl: string | null;
        /** The registered default language may be empty. */
        readonly defaultLanguage: string;
        /** The registered languages are sorted by ID without synthetic fallback entries. */
        readonly languages: readonly SingerLanguageDescriptor[];
        /** Contains the singer's supported parameter IDs in registered order. Built-in pitch support is independent. */
        readonly supportedParameters: readonly string[];
        /** A common non-empty group is required for the application's singer mixing workflow. */
        readonly mixGroup: string;
        readonly defaultExtra: JsonValue;
    }

    /** Reads registry snapshots. Scripts cannot register or remove architectures or singers. */
    export interface SingerRegistry {
        /** Architecture snapshots sorted by ID. */
        readonly architectures: readonly SingerArchitectureDescriptor[];
        /** Returns null for an unregistered architecture. */
        getArchitecture(architectureId: string): SingerArchitectureDescriptor | null;
        /** Returns singers sorted by ID, or an empty array for an unregistered architecture. */
        getSingers(architectureId: string): readonly SingerDescriptor[];
        /** Returns null for an unregistered singer. */
        getSinger(architectureId: string, singerId: string): SingerDescriptor | null;
        /** A frozen snapshot of configured default sources in DSPX format, or null if unset. Registration is not required. */
        readonly defaultSources: Readonly<DSPX.Sources> | null;
        /**
         * Returns a parameter descriptor, or null if unavailable.
         * Built-in pitch is available even without a registered architecture.
         * Transform descriptors use the shared relative transform definition,
         * with normalized default and baseline 0.5 and display range 0 through 2.
         * Other descriptors require an architecture parameter with the supplied ID.
         * This lookup does not imply support by a particular singer.
         */
        getParameter(architectureId: string, parameterId: string, transform?: boolean): ParameterDescriptor | null;
    }

    export const singers: SingerRegistry;

    export interface LyricDefaults {
        /**
         * Returns the default lyric using the first non-empty single-singer ID in
         * depth-first list order. Uses the clip's default language if nonempty,
         * otherwise the singer's default language. Uses the first registry language
         * if both language IDs are empty. Missing singer, language, or lyric data
         * uses the application's configured fallback lyric.
         */
        lyricFor(clip: SingingClip): string;
    }

    export const lyricDefaults: LyricDefaults;

    export interface TrackColorPalette {
        /** The array contains a snapshot of the current palette. Track.colorId indexes this array. */
        readonly colors: readonly Color[];
    }

    export const trackColors: TrackColorPalette;

    export interface NewProjectOptions {
        /** Uses the application default if absent or empty. */
        readonly defaultName?: string;
        /** Uses the application template if absent. */
        readonly model?: DspxModelInit;
    }

    export interface Application {
        /**
         * The project associated with the executing handler, or null without a project
         * window. Fixed for that invocation, even if another project becomes active.
         * The reference may become closed during execution. An action's requiresProject ensures
         * an open associated project when invocation begins.
         */
        readonly project: Project | null;
        readonly projects: readonly Project[];
        /** Resolves the current home window on each read. */
        readonly homeWindow: Window | null;
        /** Returns an initialized project, or null if initialization fails. */
        newProject(options?: NewProjectOptions): Project | null;
        /** Creates a project from validated DSPX data. Returns null if project initialization fails. */
        newProjectFromOpenDSPX(data: DSPX.Model, options?: Omit<NewProjectOptions, "model">): Project | null;
        /** Returns a new project, or null on cancellation, rejected validation, or loading failure. */
        newProjectFromTemplate(templateFile: FileHandle, options?: Omit<NewProjectOptions, "model">): Project | null;
        /**
         * Opens a readable DSPX file, or displays a picker if file is omitted.
         * Returns the existing project and raises its window if the file is already
         * open. Returns null on cancellation, rejected validation, or loading failure.
         */
        openProject(file?: FileHandle): Project | null;
        /** Shows or raises the home window. */
        showHome(): void;
    }

    export const application: Application;

    export interface ProjectStorageService {
        /**
         * Opens a string storage bucket shared by the same project and non-empty ID.
         * Retained until project closure. Contents are not written into DSPX data.
         */
        getSessionStorage(id: string): Storage;
    }

    export interface Project {
        /** The ID remains stable within the application run. */
        readonly id: ProjectId;
        readonly window: Window;
        readonly storage: ProjectStorageService;
        readonly displayName: string;
        /** The path is absolute, or null before the first save. Reading it grants no file access. */
        readonly filePath: string | null;
        /** Compares committed history with the clean position. Uncommitted writes are excluded. */
        readonly modified: boolean;
        /**
         * Whether the project window is managed by another host component.
         * Managed projects are owned by the component that created the project window, such as an
         * external audio/VST bridge, and are closed by that component when it no longer needs them.
         * Ordinary user projects are not managed.
         */
        readonly managed: boolean;
        /** Remains readable after closure. Other members then throw CoreError with code invalidObject. */
        readonly closed: boolean;
        readonly document: Document;
        readonly timeline: Timeline;
        /** Saves to the current file, or invokes saveAs() if unsaved. Requires no active transaction. */
        save(): boolean;
        /** Saves to a writable target or a picker selection. Returns false on cancellation or failure. Requires no active transaction. */
        saveAs(target?: FileHandle): boolean;
        /** Saves a copy without changing filePath or modified. Returns false on cancellation or failure. Requires no active transaction. */
        saveCopy(target?: FileHandle): boolean;
        /**
         * Requests closure through the normal save prompt. Returns true if closed,
         * or false if cancellation prevents closure. Requires no active transaction.
         * Project-owned objects become invalid on successful closure.
         */
        close(): boolean;
        /**
         * Triggers an enabled action in the window's QActionKit action context.
         * Returns false for unknown or disabled IDs. Returns true if dispatched,
         * without guaranteeing the action's result. Requires no active script transaction.
         */
        triggerAction(actionId: string): boolean;
    }

    export interface MusicalPosition {
        readonly measure: MeasureIndex;
        /** The beat index is zero-based within the measure. */
        readonly beat: number;
        /** The tick offset is non-negative within the beat. */
        readonly tick: number;
    }

    export interface TimeSignatureValue {
        /** The numerator must be an integer from 1 through 1118481. */
        readonly numerator: number;
        readonly denominator: DSPX.TimeSignatureDenominator;
    }

    export interface Timeline {
        readonly ticksPerQuarter: 480;
        /** The playhead is from 0 through 2147483646. Assignment does not start playback. */
        playhead: Tick;
        /** The previous playhead is from 0 through 2147483646. */
        previousPlayhead: Tick;
        /** The non-negative range hint does not restrict document entity positions. */
        contentEndHint: Tick;
        /** Sets both playheads to a tick from 0 through 2147483646. */
        goTo(tick: Tick): void;
        /** Returns the zero-based musical position of a non-negative project tick. */
        toMusicalPosition(tick: Tick): MusicalPosition;
        /** Returns a project tick, normalizing excess non-negative beat and tick offsets. */
        toTick(position: MusicalPosition): Tick;
        /** Returns milliseconds from project start for a non-negative tick. */
        toMilliseconds(tick: Tick): number;
        /** Returns the nearest tick for non-negative milliseconds. */
        fromMilliseconds(milliseconds: number): Tick;
        /** Returns the tempo effective at the project tick. */
        tempoAt(tick: Tick): number;
        /** Returns the time signature effective at the measure. */
        timeSignatureAt(measure: MeasureIndex): TimeSignatureValue;
    }

    /**
     * Controls free edited pitch for a single batch of note moves.
     * `"auto"` uses the current Document preference in the application.
     * `"follow"` enables pitch follow for the batch, and `"doNotFollow"` disables it.
     */
    export type NotePitchFollowMode = "auto" | "follow" | "doNotFollow";

    /** Specifies absolute target values in the note's current singing clip. */
    export interface NoteMove {
        /** An attached note from the transaction's document. Each note may appear once per batch. */
        readonly note: Note;
        /** The nonnegative integer onset in clip content ticks. Omit to retain the current onset. */
        readonly position?: Tick;
        /** The integer MIDI key number from 0 through 127. Omit to retain the current key. */
        readonly keyNumber?: number;
        /** The nonnegative duration in ticks. Omit to retain the current duration. */
        readonly length?: Tick;
    }

    export interface Transaction {
        /** Remains readable after completion. */
        readonly active: boolean;
        /**
         * Moves an explicit batch of existing notes in this active write transaction.
         * Notes can belong to different singing clips in the same document. Each note
         * remains in its own clip. The selection has no effect on the operation.
         * Each resulting onset plus duration must fit in a signed 32-bit integer.
         *
         * Pitch follow defaults to `"auto"`. When enabled, only the free edited pitch
         * curve follows changes to the onset or MIDI key. Changing the duration alone
         * leaves the curve in place. The host associates continuous runs of valid
         * samples with the original notes using the effective phoneme timing. The
         * first phoneme of the following note can end the preceding note's pitch
         * range before its score end. A run can extend before or after its note
         * spans. A continuous transition between
         * notes with the same time and pitch offsets can follow the group. A shorter
         * target limits the portion that follows, and a longer target adds no samples.
         * A time shift preserves the anticipation's millisecond offset from the
         * note onset. Time shifts use silent linear resampling when necessary.
         * Valid incoming samples replace destination samples in writable regions.
         * Overlaps with stationary notes or competing shifts preserve protected
         * regions. The batch uses one snapshot, so its result is independent of input order.
         *
         * Returns true if any note changed, or false for an empty or unchanged batch.
         * The caller commits or aborts through this transaction. A successful commit
         * groups the note and pitch edits in one undo step.
         *
         * @throws {TypeError} If moves is not an array of records with Note objects,
         * or if a record contains unrecognized fields.
         * @throws {CoreError} With code invalidState if the transaction has ended,
         * transactionConflict if its write access is unavailable, invalidObject for
         * unavailable notes, invalidData for duplicate or detached notes, notes from a
         * different document, invalid coordinates, or an unsupported pitch policy, and
         * unknown if writing the edit fails. Input validation precedes model changes.
         * A failure during native writes aborts the transaction.
         */
        moveNotes(moves: readonly NoteMove[], pitchFollow?: NotePitchFollowMode): boolean;
        /**
         * Commits the transaction with a non-blank, localized user-facing undo step name.
         * Other calls after completion throw CoreError with code invalidState.
         */
        commit(name: string): void;
        /** Restores persisted model state and completes the transaction. Transient caches may be regenerated. */
        abort(): void;
    }

    export interface ReadLock {
        /** Indicates whether the read lock is held. Remains readable after release. */
        readonly active: boolean;
        /** Releases the read lock. Returns whether the lock was held. */
        release(): boolean;
    }

    export interface UndoHistoryStep {
        /** The zero-based index of this step in the complete history. */
        readonly index: number;

        /** The localized user-facing transaction name. */
        readonly name: string;
    }

    export interface UndoHistory {
        readonly position: number;
        readonly length: number;
        /** The saved history position is -1 if a history branch made it unreachable. */
        readonly cleanPosition: number;
        readonly canUndo: boolean;
        readonly canRedo: boolean;
        readonly undoName: string | null;
        readonly redoName: string | null;
        /**
         * All committed steps in chronological order, including steps after the current position.
         * Steps with an index below `position` are applied; remaining steps are redoable.
         * Each read returns a frozen snapshot; pending transactions are excluded.
         */
        readonly steps: readonly UndoHistoryStep[];
        /** Returns whether a step was undone. Requires permission to move the history position. */
        undo(): boolean;
        /** Returns whether a step was redone. Requires permission to move the history position. */
        redo(): boolean;
        /** Moves to an integer position from 0 through length. Requires permission to move the history position. */
        goTo(position: number): void;
    }

    export type EntitySelectionType = keyof SelectionEntityMap;
    export type SelectionType = EntitySelectionType | "freeParameter";

    export interface SelectionEntityMap {
        readonly anchorNode: AnchorNode;
        readonly clip: Clip;
        readonly dynamicMixingAnchor: DynamicMixingAnchor;
        readonly keySignature: KeySignature;
        readonly label: Label;
        readonly note: Note;
        readonly tempo: Tempo;
        readonly track: Track;
    }

    export type SelectableEntity = SelectionEntityMap[EntitySelectionType];

    /** Provides a live typed view. The current focus item need not belong to the selected set. */
    export interface EntitySelectionView<T extends EntitySelectionType> {
        readonly type: T;
        readonly active: boolean;
        readonly current: SelectionEntityMap[T] | null;
        /** The array contains a snapshot with unspecified order. */
        readonly items: readonly SelectionEntityMap[T][];
        readonly count: number;
        /** Returns false for invalid items or items from another document. */
        has(item: SelectionEntityMap[T]): boolean;
    }

    export interface AnchorNodeSelectionView extends EntitySelectionView<"anchorNode"> {
        /** The sequence context may remain set for an empty selection. */
        readonly context: AnchorNodeSequence | null;
    }

    export interface NoteSelectionView extends EntitySelectionView<"note"> {
        readonly context: NoteSequence | null;
    }

    export interface DynamicMixingAnchorSelectionView extends EntitySelectionView<"dynamicMixingAnchor"> {
        readonly context: DynamicMixingAnchorSequence | null;
    }

    export interface ClipSelectionView extends EntitySelectionView<"clip"> {
        readonly singingClipCount: number;
        readonly audioClipCount: number;
        readonly sequences: readonly ClipSequence[];
    }

    export interface SelectionViewMap {
        readonly anchorNode: AnchorNodeSelectionView;
        readonly clip: ClipSelectionView;
        readonly dynamicMixingAnchor: DynamicMixingAnchorSelectionView;
        readonly freeParameter: FreeParameterSelection;
        readonly keySignature: EntitySelectionView<"keySignature">;
        readonly label: EntitySelectionView<"label">;
        readonly note: NoteSelectionView;
        readonly tempo: EntitySelectionView<"tempo">;
        readonly track: EntitySelectionView<"track">;
    }

    export type AnySelectionView = SelectionViewMap[SelectionType];

    export interface SelectOptions {
        /** Defaults to false. A type or constrained-sequence switch always clears the previous set. */
        readonly clear?: boolean;
        /** Defaults to true. */
        readonly current?: boolean;
    }

    export interface FreeParameterSelectionContext {
        readonly clip: SingingClip;
        readonly parameterId: string;
        readonly layer: "edited" | "transform";
    }

    export interface FreeParameterSelection {
        readonly type: "freeParameter";
        readonly active: boolean;
        readonly clip: SingingClip | null;
        readonly parameterId: string | null;
        readonly layer: "edited" | "transform" | null;
        readonly hasRange: boolean;
        /** The range uses clip-local content ticks in [start, end), or null without a range. */
        readonly start: Tick | null;
        readonly end: Tick | null;
        /**
         * Binds an attached clip and non-empty parameter ID. The parameter need not
         * exist yet. Clears entity selection. A changed context clears the range.
         */
        setContext(clip: SingingClip, parameterId: string, layer: "edited" | "transform"): void;
        /** Sets a non-negative half-open range. Equal endpoints clear it. Requires a context. */
        setRange(start: Tick, end: Tick): void;
        /** Clears the range and retains the context. */
        clearRange(): void;
        /** Clears both range and context. */
        clearContext(): void;
    }

    export interface Selection {
        readonly type: SelectionType | null;
        /** The current entity, or null for a range selection. */
        readonly current: SelectableEntity | null;
        /** The number of selected entities. A range selection has a count of zero. */
        readonly count: number;
        /** Whether the active selection contains any entities or a nonempty range. */
        readonly hasSelection: boolean;
        readonly activeView: AnySelectionView | null;
        readonly anchorNodes: AnchorNodeSelectionView;
        readonly clips: ClipSelectionView;
        readonly dynamicMixingAnchors: DynamicMixingAnchorSelectionView;
        readonly keySignatures: EntitySelectionView<"keySignature">;
        readonly labels: EntitySelectionView<"label">;
        readonly notes: NoteSelectionView;
        readonly tempos: EntitySelectionView<"tempo">;
        readonly tracks: EntitySelectionView<"track">;
        /** This context is mutually exclusive with an active entity selection context. */
        readonly freeParameter: FreeParameterSelection;
        /** Returns the typed view even if inactive. */
        getView<T extends SelectionType>(type: T): SelectionViewMap[T];
        /** Returns a snapshot of the requested typed selection. */
        getItems<T extends EntitySelectionType>(type: T): readonly SelectionEntityMap[T][];
        /** Returns the typed current item, which may be retained while inactive. */
        getCurrentItem<T extends EntitySelectionType>(type: T): SelectionEntityMap[T] | null;
        /** Returns whether the active typed selection contains the item. */
        has(item: SelectableEntity): boolean;
        /**
         * Selects an attached item from this document. Switches type and sequence
         * context as required. Clears a free-parameter context when activated.
         */
        select(item: SelectableEntity, options?: SelectOptions): void;
        /** Removes an item from selection. Does not change an unrelated selection context. */
        deselect(item: SelectableEntity): void;
        /** Toggles selection and sets the current item. */
        toggle(item: SelectableEntity): void;
        /** Activates the item's type and context without selecting the item. */
        setCurrent(item: SelectableEntity): void;
        /** Clears the current item. An explicit type activates its selection context. */
        clearCurrent(type?: EntitySelectionType): void;
        /**
         * Clears the selected entities and current item, or clears the range and
         * retains the parameter context. An inactive explicit type is ignored.
         */
        clear(type?: SelectionType): void;
        /** Establishes a sequence context that permits an empty selection. */
        setContext(type: "note", context: NoteSequence): void;
        setContext(type: "anchorNode", context: AnchorNodeSequence): void;
        setContext(type: "dynamicMixingAnchor", context: DynamicMixingAnchorSequence): void;
        /** Establishes a free parameter context. A changed context clears the range. */
        setContext(type: "freeParameter", context: FreeParameterSelectionContext): void;
        /** Selects every eligible item within the supplied sequence or document scope. */
        selectAll(type: "note", context: NoteSequence): void;
        selectAll(type: "anchorNode", context: AnchorNodeSequence): void;
        selectAll(type: "dynamicMixingAnchor", context: DynamicMixingAnchorSequence): void;
        selectAll(type: Exclude<EntitySelectionType, "note" | "anchorNode" | "dynamicMixingAnchor">): void;
        /** Selects the visible clip span. Uses the active free parameter context if omitted. */
        selectAll(type: "freeParameter", context?: FreeParameterSelectionContext): void;
    }

    export type PasteMode = "currentPosition" | "relativeToCopiedPlayhead" | "originalPosition";

    /** Uses the system DSPX clipboard. Operations require no active transaction. Cut and paste also require write access. */
    export interface DocumentClipboard {
        readonly canCopy: boolean;
        /** Indicates whether the clipboard has a resolved target for currentPosition. */
        readonly canPaste: boolean;
        /** Copies current selection using the project playhead if referenceTick is omitted. */
        copy(referenceTick?: Tick): void;
        /** Copies and deletes current selection through a named undo step. */
        cut(referenceTick?: Tick): void;
        /**
         * Pastes through a named undo step. Defaults to currentPosition and the
         * project playhead. Relative mode offsets from the copied playhead.
         * Original mode retains copied positions and, for clips, original tracks.
         * Parameter paste may display a resampling confirmation in an associated project.
         * Pass allowResampling to make the resampling decision without a dialog.
         * A standalone document requires explicit approval for parameter resampling.
         */
        paste(referenceTick?: Tick, mode?: PasteMode, allowResampling?: boolean): void;
    }

    export type ProblemSeverity = "error" | "warning" | "notice";
    export type ProblemScope = "direct" | "includeDescendants";
    export type ProblemEntity = AnyEntity | DspxModel;

    export interface ProblemQueryOptions {
        /** The scope of an entity query. Defaults to `"includeDescendants"`. */
        readonly scope?: ProblemScope;

        /**
         * Severities to include. Defaults to all severities.
         * An empty array matches no problem.
         */
        readonly severities?: readonly ProblemSeverity[];

        /**
         * Exact problem types to include. Omitted or empty includes every type.
         */
        readonly types?: readonly string[];
    }

    export interface DocumentProblemAction {
        readonly id: ProblemActionId;
        readonly text: string;
    }

    export interface DocumentProblem {
        /** Identifies the problem within the document. */
        readonly id: ProblemId;
        readonly type: string;
        readonly severity: ProblemSeverity;
        readonly message: string;
        /** The target entity, or `null` when the target is unavailable. */
        readonly entity: ProblemEntity | null;
        /** Provider-defined data for the problem. The value has no fixed shape. */
        readonly data: unknown;
        /**
         * Returns the target entity followed by its ancestors up to the document model.
         * Returns an empty array when the problem is unavailable.
         */
        getEntityPath(): readonly ProblemEntity[];
        /** Returns whether a navigation operation is available for this problem. */
        canNavigate(): boolean;
        /** Returns the actions available for this problem in registration order. */
        getActions(): readonly DocumentProblemAction[];
        /**
         * Executes the available navigation operations synchronously in registration order.
         * Returns whether a handler handled the request.
         */
        navigate(): boolean;
        /**
         * Executes the selected available action synchronously.
         * Returns whether the action handled the request.
         */
        triggerAction(actionId: ProblemActionId): boolean;
    }

    export interface DocumentProblems {
        /** Returns all current problems in the document. */
        getProblems(options?: ProblemQueryOptions): readonly DocumentProblem[];
        /**
         * Returns current problems for an entity and its descendants by default.
         * The entity must be live and belong to this document; otherwise throws CoreError with code `invalidObject`.
         */
        getProblemsFor(entity: ProblemEntity, options?: ProblemQueryOptions): readonly DocumentProblem[];
        /** Returns the current problem for the ID, or `null` when it is unavailable. */
        getProblem(id: ProblemId): DocumentProblem | null;
    }

    export interface Document extends OpenDSPXConvertible<DSPX.Model> {
        readonly model: DspxModel;
        readonly selection: Selection;
        readonly history: UndoHistory;
        readonly clipboard: DocumentClipboard;
        readonly problems: DocumentProblems;
        /** Includes ordinary and automatic commit transactions. */
        readonly transactionActive: boolean;
        /**
         * Begins a write transaction. An ordinary transaction, an active read lock,
         * or a history operation causes CoreError with code transactionConflict.
         * An active automatic commit transaction is committed first.
         * Any script transaction still active when the handler returns, throws, or
         * is interrupted is aborted. Previously committed steps remain committed.
         */
        beginTransaction(): Transaction;
        /**
         * Acquires a shared read lock, or returns null while a transaction or history
         * operation prevents acquisition. A read lock blocks controller-managed
         * write transactions and history navigation until release. The host releases
         * remaining script locks when the handler ends or the document closes.
         */
        tryAcquireReadLock(): ReadLock | null;
        /**
         * Acquires a shared read lock. Throws CoreError with code transactionConflict
         * if a transaction or history operation prevents acquisition.
         */
        mustAcquireReadLock(): ReadLock;
        /** Deletes selected entities or a free-parameter range through a named undo step. */
        deleteSelection(): void;
        /**
         * Splits selected clips or notes strictly crossing tick through a named
         * undo step. Uses project ticks for clip selection and clip-local content
         * ticks for note selection.
         */
        splitSelectionAt(tick: Tick): void;
        /** Includes singer-layout, overlap, and parameter-resampling restrictions. */
        readonly canBounceSelection: boolean;
        /** Compares singer layouts separately within each selected track. False without eligible clips. */
        readonly selectedClipSingerLayoutIdentical: boolean;
        /** Merges selected singing clips by track through a named undo step. Requires canBounceSelection. */
        bounceSelectionToClip(): void;
    }

    export type EntityData = DSPX.Track | DSPX.Clip | DSPX.Note | DSPX.Phoneme | DSPX.Param | DSPX.AnchorNode | DSPX.Sources | DSPX.Singer | DSPX.DynamicMixingAnchor | DSPX.Tempo | DSPX.TimeSignature | DSPX.Label | KeySignatureData | AudioDSPData;

    /** Maps entity type identifiers to their corresponding document entity interfaces. */
    export interface EntityTypeMap {
        track: Track;
        clip: Clip;
        note: Note;
        phoneme: Phoneme;
        parameter: Parameter;
        anchorNode: AnchorNode;
        sources: Sources;
        singer: Singer;
        dynamicMixingAnchor: DynamicMixingAnchor;
        tempo: Tempo;
        timeSignature: TimeSignature;
        label: Label;
        keySignature: KeySignature;
        audioDSP: AudioDSP;
    }

    export type EntityType = keyof EntityTypeMap;
    /** Represents all document entities as a union discriminated by entityType. */
    export type AnyEntity = EntityTypeMap[EntityType];

    export interface Entity<T extends EntityData = EntityData> extends OpenDSPXEditable<T> {
        /** Identifies the entity type. Remains readable after invalidation. Clip and singer subtypes use kind. */
        readonly entityType: EntityType;
        /** Remains readable after invalidation. Does not identify an entity across documents or application runs. */
        readonly handle: Handle;
        readonly model: DspxModel;
        /**
         * Remains readable after deletion or project closure. Members other than
         * entityType, valid, and handle then throw CoreError with code invalidObject. Undo
         * restoration does not make an invalidated wrapper usable again.
         * Reacquire restored entities.
         */
        readonly valid: boolean;
    }

    /**
     * Iterators capture an ordered snapshot when created. Subsequent mutations do
     * not change that snapshot, but deleting a captured entity invalidates its wrapper.
     * Every mutating collection operation requires the document's script transaction.
     */
    export interface EntityCollection<T extends Entity> extends Iterable<T> {
        readonly length: number;
        readonly first: T | null;
        readonly last: T | null;
        /** Returns a snapshot in current collection order. */
        toArray(): readonly T[];
        /** Returns false for invalid items or items from another model. */
        has(item: T): boolean;
    }

    /** All writable properties require the document's script transaction. */
    export interface DspxModel extends OpenDSPXEditable<DSPX.Model> {
        readonly document: Document;
        /**
         * Returns an attached entity from this document, or null if the handle is
         * absent, deleted, detached, or does not identify a supported entity.
         * Reuses the existing JavaScript wrapper for the same live native object
         * in this engine and document registration. Undo restoration may produce
         * a new wrapper. Requires an executing handler without requiring a transaction.
         * Runtime arguments must contain a canonical unsigned 64-bit decimal string.
         * Invalid argument types cause TypeError. Invalid representations cause RangeError.
         */
        findEntity(handle: Handle): AnyEntity | null;
        projectName: string;
        projectAuthor: string;
        /** The global shift is an integer from -50 through 50, in cents. */
        globalCentShift: number;
        /** Routes tracks to separate stereo pairs if true. */
        multiChannelOutput: boolean;
        /** The linear amplitude gain must be non-negative. Unity gain is 1. */
        gain: number;
        /** The pan must be from -1 through 1. */
        pan: number;
        mute: boolean;
        loopEnabled: boolean;
        loopStart: Tick;
        /** The loop length must be positive, in ticks. */
        loopLength: Tick;
        readonly labels: LabelSequence;
        readonly keySignatures: KeySignatureSequence;
        readonly tempos: TempoSequence;
        readonly timeSignatures: TimeSignatureSequence;
        readonly tracks: TrackList;
        readonly audioDSPs: AudioDSPList;
    }

    export interface TrackList extends EntityCollection<Track>, OpenDSPXEditable<DSPX.Track[]> {
        readonly model: DspxModel;
        /** Returns null for an index outside the list. */
        at(index: number): Track | null;
        /** Creates and inserts a track. The index defaults to length. */
        create(initial?: TrackInit, index?: number): Track;
        /** Imports and inserts one track, including its clips and effects. */
        createFromOpenDSPX(data: DSPX.Track, index?: number): Track;
        /** Destroys the track and its descendants. Returns false if the track is not in this list. */
        delete(track: Track): boolean;
        /** Rotates adjacent ranges without changing entity identity. Requires a transaction. */
        rotate(leftIndex: number, middleIndex: number, rightIndex: number): void;
    }

    export interface Track extends Entity<DSPX.Track> {
        readonly entityType: "track";
        name: string;
        /** The palette ID is an integer. Unavailable IDs use the application's display fallback. */
        colorId: number;
        /** The editor height hint must be positive. */
        height: number;
        /** The linear amplitude gain must be non-negative. */
        gain: number;
        pan: number;
        mute: boolean;
        solo: boolean;
        readonly clips: ClipSequence;
        readonly audioDSPs: AudioDSPList;
        readonly trackList: TrackList | null;
    }

    export type ClipKind = "audio" | "singing";
    export type Clip = AudioClip | SingingClip;

    export interface ClipBase<T extends DSPX.Clip = DSPX.Clip> extends Entity<T> {
        readonly entityType: "clip";
        readonly kind: ClipKind;
        name: string;
        /** The linear amplitude gain must be non-negative. */
        gain: number;
        pan: number;
        mute: boolean;
        /** The visible clip begins at this position in project ticks. */
        position: Tick;
        /** The length measures the logical duration of the underlying content. */
        length: Tick;
        /** The content tick at position equals clipStart. */
        clipStart: Tick;
        /** The clipped length measures the visible duration in project ticks. */
        clipLength: Tick;
        /** Equals position - clipStart. May be negative. */
        readonly start: Tick;
        readonly overlapped: boolean;
        readonly previous: Clip | null;
        readonly next: Clip | null;
        readonly clipSequence: ClipSequence | null;
        /** Returns start + localTick. The result may be negative. */
        toProjectTick(localTick: Tick): Tick;
        /** Returns projectTick - start. The result may be negative. */
        toLocalTick(projectTick: Tick): Tick;
    }

    /** Describes audio references without granting file access or decoding the file. */
    export interface AudioPathInfo {
        readonly absoluteDir?: string;
        readonly relativeDir?: string;
        readonly fileName?: string;
        readonly formatEntryClassName?: string;
        /** Preserves opaque QVariant data using the same base64 encoding as DSPX audio metadata. */
        readonly serializedUserData?: string;
        readonly digest?: string;
        readonly embeddedKey?: string;
    }

    export interface AudioClip extends ClipBase<DSPX.AudioClip> {
        readonly kind: "audio";
        /** Assignment requires a transaction. Does not copy, read, or validate an audio file. */
        path: AudioPathInfo;
    }

    export interface SingingClip extends ClipBase<DSPX.SingingClip> {
        readonly kind: "singing";
        /** Defines the default language for the clip. An empty string uses the singer's default language or the first registered language. */
        defaultLanguage: string;
        readonly notes: NoteSequence;
        readonly parameters: ParameterMap;
        readonly sources: Sources | null;
        /** Replaces sources and invalidates the previous configuration and its descendants. */
        setSources(initial: SourcesInit): Sources;
        /** Imports and replaces sources, including singers and dynamic mixing anchors. */
        setSourcesFromOpenDSPX(data: DSPX.Sources): Sources;
        /** Removes sources and invalidates the configuration and its descendants. */
        clearSources(): void;
        /**
         * Moves sources from another singing clip in the same document. Requires a transaction.
         * Clears the source clip and destroys the destination's previous configuration and descendants.
         * Preserves the incoming configuration's attributes, descendant entities, and JavaScript identity.
         */
        moveSourcesHere(sources: Sources): void;
    }

    /** Clips are ordered by visible position. Overlap is permitted. */
    export interface ClipSequence extends EntityCollection<Clip>, OpenDSPXEditable<DSPX.Clip[]> {
        readonly track: Track;
        readonly audioClipCount: number;
        readonly singingClipCount: number;
        /** Returns clips whose visible intervals intersect the half-open project range. */
        inRange(start: Tick, length: Tick): readonly Clip[];
        /** Creates an audio clip with its required path and time fields. */
        createAudio(initial: AudioClipInit): AudioClip;
        /** Creates a singing clip and its initialized child data. */
        createSinging(initial: SingingClipInit): SingingClip;
        /** Imports and inserts one clip. The DSPX type determines its kind. */
        createFromOpenDSPX(data: DSPX.AudioClip): AudioClip;
        createFromOpenDSPX(data: DSPX.SingingClip): SingingClip;
        createFromOpenDSPX(data: DSPX.Clip): Clip;
        /** Destroys a contained clip and its descendants. Returns false if not contained. */
        delete(clip: Clip): boolean;
        /** Moves a clip from another sequence in the same document without changing its time fields. */
        moveHere(clip: Clip): void;
    }

    export interface NoteSequence extends EntityCollection<Note>, OpenDSPXEditable<DSPX.Note[]> {
        readonly clip: SingingClip;
        /** Returns notes intersecting the half-open clip-local content range. */
        inRange(start: Tick, length: Tick): readonly Note[];
        /** Creates and inserts a note using model defaults for omitted fields. */
        create(initial?: NoteInit): Note;
        /** Imports and inserts one note, including pronunciation, phonemes, and vibrato. */
        createFromOpenDSPX(data: DSPX.Note): Note;
        /** Destroys a contained note and its descendants. Returns false if not contained. */
        delete(note: Note): boolean;
        /** Moves a note from another clip in the same document without changing local coordinates. */
        moveHere(note: Note): void;
    }

    export interface Point {
        /** The position is expressed as a ratio of note duration. */
        readonly x: number;
        /** The value multiplies vibrato amplitude or frequency. */
        readonly y: number;
    }

    export interface VibratoPointArray extends Iterable<Point>, OpenDSPXEditable<DSPX.ControlPoint[]> {
        readonly note: Note;
        readonly role: "amplitude" | "frequency";
        readonly length: number;
        /** Returns independent point values. */
        toArray(): readonly Point[];
        /**
         * Returns an independent snapshot of at most length elements starting at index.
         * Returns an empty array if index is at or past the end. Requires no transaction.
         * The index and element count must be non-negative 32-bit integers.
         */
        slice(index: number, length: number): readonly Point[];
        /** Replaces a bounded index range. Requires a transaction. */
        splice(index: number, deleteCount: number, values?: readonly Point[]): void;
        /** Rotates adjacent ranges. Requires a transaction. */
        rotate(leftIndex: number, middleIndex: number, rightIndex: number): void;
    }

    export interface Note extends Entity<DSPX.Note> {
        readonly entityType: "note";
        /** The pitch shift is an integer from -50 through 50. */
        centShift: number;
        /** The MIDI key number is an integer from 0 through 127. */
        keyNumber: number;
        /** An empty string uses the clip's default language for synthesis. */
        language: string;
        length: Tick;
        lyric: string;
        /** The position is a non-negative clip-local content tick. */
        position: Tick;
        readonly originalPronunciation: string;
        /** An empty string uses the generated original pronunciation. */
        editedPronunciation: string;
        readonly overlapped: boolean;
        readonly previous: Note | null;
        readonly next: Note | null;
        readonly noteSequence: NoteSequence | null;
        /** The amplitude is a non-negative integer in cents. */
        vibratoAmplitude: number;
        /** The end is a ratio from 0 through 1. */
        vibratoEnd: number;
        /** The frequency is non-negative and expressed in hertz. */
        vibratoFrequency: number;
        /** The pitch offset is a signed integer in cents. */
        vibratoOffset: number;
        /** The phase must be from 0 through 1. */
        vibratoPhase: number;
        /** The start is a ratio from 0 through 1. */
        vibratoStart: number;
        readonly editedPhonemes: EditablePhonemeSequence;
        readonly originalPhonemes: ReadonlyPhonemeSequence;
        readonly vibratoAmplitudeControlPoints: VibratoPointArray;
        readonly vibratoFrequencyControlPoints: VibratoPointArray;
    }

    /** Original fields are read-only except through explicit whole-object DSPX replacement. */
    export interface Phoneme extends Entity<DSPX.Phoneme> {
        readonly entityType: "phoneme";
        readonly role: "original" | "edited";
        readonly language: string;
        /** The start is an integer millisecond offset from note onset. Negative values are permitted. */
        readonly start: number;
        readonly token: string;
        readonly onset: boolean;
        readonly previous: Phoneme | null;
        readonly next: Phoneme | null;
        readonly phonemeSequence: ReadonlyPhonemeSequence | EditablePhonemeSequence | null;
    }

    export interface EditablePhoneme extends Phoneme {
        readonly role: "edited";
        readonly phonemeSequence: EditablePhonemeSequence | null;
        language: string;
        start: number;
        token: string;
        onset: boolean;
    }

    export interface ReadonlyPhonemeSequence extends EntityCollection<Phoneme>, OpenDSPXEditable<DSPX.Phoneme[]> {
        readonly note: Note;
        readonly role: "original";
        /** Returns phonemes whose starts fall in the millisecond half-open range. */
        inRange(startMilliseconds: number, lengthMilliseconds: number): readonly Phoneme[];
    }

    export interface EditablePhonemeSequence extends EntityCollection<EditablePhoneme>, OpenDSPXEditable<DSPX.Phoneme[]> {
        readonly note: Note;
        readonly role: "edited";
        /** Returns phonemes whose starts fall in the millisecond half-open range. */
        inRange(startMilliseconds: number, lengthMilliseconds: number): readonly EditablePhoneme[];
        /** Creates and inserts an edited phoneme. Starts must be unique within the sequence. */
        create(initial: PhonemeInit): EditablePhoneme;
        /** Imports and inserts one edited phoneme. */
        createFromOpenDSPX(data: DSPX.Phoneme): EditablePhoneme;
        /** Destroys a contained phoneme. Returns false if not contained. */
        delete(phoneme: EditablePhoneme): boolean;
        /**
         * Moves a phoneme from another edited sequence in the same document.
         * Preserves its handle and attributes. The start remains relative to the destination note onset.
         * Requires a script transaction and a unique start in the destination sequence.
         */
        moveHere(phoneme: EditablePhoneme): void;
    }

    /** Uses signed DSPX integer values. Null marks an undefined sample. */
    export interface ReadonlyParameterSamples extends Iterable<number | null> {
        readonly parameter: Parameter;
        readonly role: "original" | "transform" | "edited";
        readonly step: 5;
        readonly length: number;
        /** Returns a snapshot. Index i corresponds to content tick i * 5. */
        toArray(): readonly (number | null)[];
        /**
         * Returns a snapshot of at most length samples starting at index, preserving null gaps.
         * Returns an empty array if index is at or past the end. Requires no transaction.
         * The index and sample count must be non-negative 32-bit integers.
         */
        slice(index: number, length: number): readonly (number | null)[];
        /** Returns undefined outside the array, or null for an undefined sample. */
        at(index: number): number | null | undefined;
    }

    export interface ParameterSamples extends ReadonlyParameterSamples {
        readonly role: "transform" | "edited";
        /** Replaces a bounded index range with signed integers or null. Requires a transaction. */
        splice(index: number, deleteCount: number, values?: readonly (number | null)[]): void;
        /** Rotates adjacent ranges, including undefined samples. Requires a transaction. */
        rotate(leftIndex: number, middleIndex: number, rightIndex: number): void;
    }

    export type AnchorInterpolation = DSPX.AnchorInterpolation;

    export interface AnchorNode extends Entity<DSPX.AnchorNode> {
        readonly entityType: "anchorNode";
        interpolationMode: AnchorInterpolation;
        /** The content tick must be non-negative and unique within this sequence. */
        x: Tick;
        /** The parameter value is a signed DSPX integer. */
        y: number;
        readonly previous: AnchorNode | null;
        readonly next: AnchorNode | null;
        readonly sequence: AnchorNodeSequence | null;
    }

    /** Individual nodes use content coordinates. Parameter conversion handles curve-relative offsets. */
    export interface AnchorNodeSequence extends EntityCollection<AnchorNode>, OpenDSPXEditable<DSPX.AnchorNode[]> {
        readonly role: "transform" | "edited";
        readonly parameter: Parameter;
        /** Returns nodes whose x coordinates fall in the half-open content range. */
        inRange(start: Tick, length: Tick): readonly AnchorNode[];
        /** Returns nodes contributing to interpolation, including outer reference nodes required by Hermite segments. */
        effectiveInRange(start: Tick, length: Tick): readonly AnchorNode[];
        /** Creates and inserts a node. Its x must be unique. */
        create(initial: AnchorNodeInit): AnchorNode;
        /** Imports a standalone node, treating its x as a content tick. */
        createFromOpenDSPX(data: DSPX.AnchorNode): AnchorNode;
        /** Destroys a contained node. Returns false if not contained. */
        delete(node: AnchorNode): boolean;
        /** Moves a node between layers of the same role in the same document. Requires a unique target x. */
        moveHere(node: AnchorNode): void;
    }

    /**
     * Stores free samples and anchors separately for editable layers.
     * Native export splits free samples at nulls and anchor curves at none interpolation.
     * Native import resamples original anchor curves to free samples. Imported free
     * curves must start on a non-negative multiple of 5. Effective anchor coordinates
     * must be non-negative. Inputs outside the live model's representable domain are rejected.
     * Original anchor coordinates must not exceed 2147483643 during native resampling.
     */
    export interface Parameter extends Entity<DSPX.Param> {
        readonly entityType: "parameter";
        readonly parameterId: string | null;
        readonly original: ReadonlyParameterSamples;
        readonly freeTransform: ParameterSamples;
        readonly freeEdited: ParameterSamples;
        readonly anchorTransform: AnchorNodeSequence;
        readonly anchorEdited: AnchorNodeSequence;
        readonly parameterMap: ParameterMap | null;
    }

    /** Uses non-empty parameter IDs without unpaired UTF-16 surrogates. */
    export interface ParameterMap extends Iterable<readonly [string, Parameter]>, OpenDSPXEditable<DSPX.Params> {
        readonly clip: SingingClip;
        readonly size: number;
        readonly keys: readonly string[];
        /** Returns whether the key exists. */
        has(parameterId: string): boolean;
        /** Returns null for an absent key. */
        get(parameterId: string): Parameter | null;
        /** Returns the existing parameter, or creates an empty parameter within an active transaction. */
        ensure(parameterId: string): Parameter;
        /** Creates a parameter under an unused non-empty key. */
        create(parameterId: string, initial?: ParameterInit): Parameter;
        /** Imports one parameter under an unused non-empty key. */
        createFromOpenDSPX(parameterId: string, data: DSPX.Param): Parameter;
        /** Destroys a parameter and its descendants. Returns false for an absent key. */
        delete(parameterId: string): boolean;
        /** Renames an existing key to an unused non-empty key. Requires a transaction. */
        rename(oldId: string, newId: string): void;
        /**
         * Moves a parameter from another map in the same document. Requires a transaction.
         * Uses the existing parameter ID if newId is omitted. Requires an unused destination key.
         * Preserves attributes, sample arrays, anchor entities, and JavaScript identity.
         */
        moveHere(parameter: Parameter, newId?: string): void;
    }

    export interface Sources extends Entity<DSPX.Sources> {
        readonly entityType: "sources";
        /** The category identifies the architecture. Unknown identifiers may be preserved in document data. */
        category: string;
        readonly singers: SingerList;
        readonly dynamicMixingAnchors: DynamicMixingAnchorSequence;
        readonly clip: SingingClip | null;
    }

    export type SingerKind = "single" | "mixed";
    export type Singer = SingleSinger | MixedSinger;

    export interface SingerBase<T extends DSPX.Singer = DSPX.Singer> extends Entity<T> {
        readonly entityType: "singer";
        readonly kind: SingerKind;
        /** Returns a copy. Assignment replaces the complete value and requires a transaction. */
        extra: JsonValue;
        readonly singerList: SingerList | null;
    }

    export interface SingleSinger extends SingerBase<DSPX.SingleSinger> {
        readonly kind: "single";
        /** The ID identifies a singer within the enclosing Sources.category. */
        id: string;
    }

    export interface MixedSinger extends SingerBase<DSPX.MixedSinger> {
        readonly kind: "mixed";
        /**
         * The array contains weights except for the last child. Each weight is from 0 through 1 and
         * their sum must not exceed 1. A serializable configuration requires
         * singers.length - 1 weights. Assignment copies the array.
         */
        ratio: readonly number[];
        readonly singers: SingerList;
    }

    /**
     * Contains top-level singers or the children of a mixed singer.
     * Structural changes do not automatically rewrite mixed or dynamic weights.
     * The caller must restore consistent weights before exporting or saving.
     */
    export interface SingerList extends EntityCollection<Singer>, OpenDSPXEditable<DSPX.Singer[]> {
        readonly owner: Sources | MixedSinger;
        /** Returns null for an index outside the list. */
        at(index: number): Singer | null;
        /** Creates and inserts a single singer. The index defaults to length. */
        createSingle(initial: SingleSingerInit, index?: number): SingleSinger;
        /** Creates and inserts a mixed singer. The index defaults to length. */
        createMixed(initial?: MixedSingerInit, index?: number): MixedSinger;
        /** Imports and inserts one singer subtree. */
        createFromOpenDSPX(data: DSPX.SingleSinger, index?: number): SingleSinger;
        createFromOpenDSPX(data: DSPX.MixedSinger, index?: number): MixedSinger;
        createFromOpenDSPX(data: DSPX.Singer, index?: number): Singer;
        /** Destroys a contained singer and its descendants. Returns false if not contained. */
        delete(singer: Singer): boolean;
        /** Rotates adjacent ranges without changing entity identity or mixing weights. Requires a transaction. */
        rotate(leftIndex: number, middleIndex: number, rightIndex: number): void;
        /**
         * Moves a singer from another list in the same document. Retains its
         * descendants and extra data. Rejects placement within its own subtree.
         * Does not convert architecture-specific data when moving between sources.
         */
        moveHere(singer: Singer, index?: number): void;
    }

    export interface DynamicMixingAnchor extends Entity<DSPX.DynamicMixingAnchor> {
        readonly entityType: "dynamicMixingAnchor";
        /** The content tick must be non-negative and unique within this sequence. */
        position: Tick;
        /** The array contains weights for all top-level singers except the last. Assignment copies it. */
        ratio: readonly number[];
        readonly previous: DynamicMixingAnchor | null;
        readonly next: DynamicMixingAnchor | null;
        readonly sequence: DynamicMixingAnchorSequence | null;
    }

    export interface DynamicMixingAnchorSequence extends EntityCollection<DynamicMixingAnchor>, OpenDSPXEditable<DSPX.DynamicMixingAnchor[]> {
        readonly sources: Sources;
        /** Returns anchors within the half-open content range. */
        inRange(start: Tick, length: Tick): readonly DynamicMixingAnchor[];
        /** Returns anchors contributing to interpolation, including required neighbors. */
        effectiveInRange(start: Tick, length: Tick): readonly DynamicMixingAnchor[];
        /** Creates and inserts an anchor with a unique position. */
        create(initial: DynamicMixingAnchorInit): DynamicMixingAnchor;
        /** Imports and inserts one anchor with a unique position. */
        createFromOpenDSPX(data: DSPX.DynamicMixingAnchor): DynamicMixingAnchor;
        /** Destroys a contained anchor. Returns false if not contained. */
        delete(anchor: DynamicMixingAnchor): boolean;
        /** Moves an anchor from another sequence in the same document. Requires a unique target position. */
        moveHere(anchor: DynamicMixingAnchor): void;
    }

    export interface Tempo extends Entity<DSPX.Tempo> {
        readonly entityType: "tempo";
        /** The project tick must be non-negative and unique within the tempo sequence. */
        position: Tick;
        /** The tempo is from 10 through 1000 quarter notes per minute. */
        value: number;
        readonly previous: Tempo | null;
        readonly next: Tempo | null;
        readonly tempoSequence: TempoSequence | null;
    }

    export interface TempoSequence extends EntityCollection<Tempo>, OpenDSPXEditable<DSPX.Tempo[]> {
        readonly model: DspxModel;
        /** Returns tempo points within the half-open project range. */
        inRange(start: Tick, length: Tick): readonly Tempo[];
        /** Creates and inserts a tempo point with a unique position. */
        create(initial: TempoInit): Tempo;
        /** Imports and inserts one tempo point. */
        createFromOpenDSPX(data: DSPX.Tempo): Tempo;
        /** Destroys a contained tempo point. Returns false if not contained. */
        delete(tempo: Tempo): boolean;
    }

    export interface TimeSignature extends Entity<DSPX.TimeSignature> {
        readonly entityType: "timeSignature";
        /** The measure index must be non-negative and unique within the time-signature sequence. */
        index: MeasureIndex;
        /** The numerator must be an integer from 1 through 1118481. */
        numerator: number;
        denominator: DSPX.TimeSignatureDenominator;
        readonly previous: TimeSignature | null;
        readonly next: TimeSignature | null;
        readonly timeSignatureSequence: TimeSignatureSequence | null;
    }

    export interface TimeSignatureSequence extends EntityCollection<TimeSignature>, OpenDSPXEditable<DSPX.TimeSignature[]> {
        readonly model: DspxModel;
        /** Returns points whose measure indices fall in the half-open measure range. */
        inMeasureRange(startMeasure: MeasureIndex, measureCount: number): readonly TimeSignature[];
        /** Creates and inserts a point with a unique measure index. */
        create(initial: TimeSignatureInit): TimeSignature;
        /** Imports and inserts one time signature. */
        createFromOpenDSPX(data: DSPX.TimeSignature): TimeSignature;
        /** Destroys a contained time signature. Returns false if not contained. */
        delete(timeSignature: TimeSignature): boolean;
    }

    export interface Label extends Entity<DSPX.Label> {
        readonly entityType: "label";
        /** The position is a non-negative project tick. Duplicate positions are permitted. */
        position: Tick;
        text: string;
        readonly previous: Label | null;
        readonly next: Label | null;
        readonly labelSequence: LabelSequence | null;
    }

    export interface LabelSequence extends EntityCollection<Label>, OpenDSPXEditable<DSPX.Label[]> {
        readonly model: DspxModel;
        /** Returns labels within the half-open project range. */
        inRange(start: Tick, length: Tick): readonly Label[];
        /** Creates and inserts a label. */
        create(initial: LabelInit): Label;
        /** Imports and inserts one label. */
        createFromOpenDSPX(data: DSPX.Label): Label;
        /** Destroys a contained label. Returns false if not contained. */
        delete(label: Label): boolean;
    }

    export type AccidentalType = "flat" | "sharp";

    /** Defines a DiffScope key signature as a workspace extension. */
    export type KeySignatureData = {
        /** The position is a non-negative project tick. */
        pos: Tick;
        /** The mode is an integer from 0 through 4095. Bit n represents semitone offset n from the tonic. */
        mode: number;
        /** The tonic is an integer from 0 for C through 11 for B. */
        tonality: number;
        /** Zero selects flats. One selects sharps. */
        accidentalType: 0 | 1;
    };

    export interface KeySignature extends Entity<KeySignatureData> {
        readonly entityType: "keySignature";
        /** The project tick must be non-negative and unique within the key-signature sequence. */
        position: Tick;
        /** The mode is a 12-bit pitch-class mask relative to the tonic. */
        mode: number;
        /** The tonic is an integer from 0 for C through 11 for B. */
        tonality: number;
        accidentalType: AccidentalType;
        readonly previous: KeySignature | null;
        readonly next: KeySignature | null;
        readonly keySignatureSequence: KeySignatureSequence | null;
    }

    export interface KeySignatureSequence extends EntityCollection<KeySignature>, OpenDSPXEditable<KeySignatureData[]> {
        readonly model: DspxModel;
        /** Returns points within the half-open project range. */
        inRange(start: Tick, length: Tick): readonly KeySignature[];
        /** Creates and inserts a key signature with a unique position. */
        create(initial: KeySignatureInit): KeySignature;
        /** Imports and inserts one DiffScope workspace key signature. */
        createFromOpenDSPX(data: KeySignatureData): KeySignature;
        /** Destroys a contained key signature. Returns false if not contained. */
        delete(keySignature: KeySignature): boolean;
    }

    /** Defines a DiffScope audio effect configuration as a workspace extension. */
    export type AudioDSPData = {
        id: string;
        data: JsonValue;
        enabled: boolean;
    };

    export interface AudioDSP extends Entity<AudioDSPData> {
        readonly entityType: "audioDSP";
        id: string;
        /** Returns a copy. Assignment replaces the complete effect configuration. */
        data: JsonValue;
        enabled: boolean;
        readonly audioDSPList: AudioDSPList | null;
    }

    export interface AudioDSPList extends EntityCollection<AudioDSP>, OpenDSPXEditable<AudioDSPData[]> {
        readonly model: DspxModel;
        /** The track is null for the master effect chain. */
        readonly track: Track | null;
        /** Returns null for an index outside the list. */
        at(index: number): AudioDSP | null;
        /** Creates and inserts an effect. The index defaults to length. */
        create(initial: AudioDSPInit, index?: number): AudioDSP;
        /** Imports and inserts one effect configuration. */
        createFromOpenDSPX(data: AudioDSPData, index?: number): AudioDSP;
        /** Destroys a contained effect. Returns false if not contained. */
        delete(audioDSP: AudioDSP): boolean;
        /** Rotates adjacent ranges without changing entity identity. Requires a transaction. */
        rotate(leftIndex: number, middleIndex: number, rightIndex: number): void;
        /** Moves an effect from another chain in the same document. */
        moveHere(audioDSP: AudioDSP, index?: number): void;
    }

    /**
     * Contains ordinary initialization data, without methods or host references.
     * Creation copies all supplied data. Omitted scalar fields use native model
     * defaults unless documented otherwise. Omitted child collections are empty.
     * Workspace data is copied and explicit model fields take precedence over
     * corresponding DiffScope workspace fields. Creation validates the complete
     * supplied tree before inserting it into the document.
     */
    export interface DspxModelInit {
        readonly projectName?: string;
        readonly projectAuthor?: string;
        readonly globalCentShift?: number;
        readonly multiChannelOutput?: boolean;
        readonly gain?: number;
        readonly pan?: number;
        readonly mute?: boolean;
        readonly loopEnabled?: boolean;
        readonly loopStart?: Tick;
        readonly loopLength?: Tick;
        readonly labels?: readonly LabelInit[];
        readonly keySignatures?: readonly KeySignatureInit[];
        readonly tempos?: readonly TempoInit[];
        readonly timeSignatures?: readonly TimeSignatureInit[];
        readonly tracks?: readonly TrackInit[];
        readonly audioDSPs?: readonly AudioDSPInit[];
        readonly workspace?: DSPX.Workspace;
    }

    export interface TrackInit {
        readonly name?: string;
        readonly colorId?: number;
        readonly height?: number;
        readonly gain?: number;
        readonly pan?: number;
        readonly mute?: boolean;
        readonly solo?: boolean;
        readonly clips?: readonly ClipInit[];
        readonly audioDSPs?: readonly AudioDSPInit[];
        readonly workspace?: DSPX.Workspace;
    }

    export interface ClipInitBase {
        readonly name?: string;
        /** The visible position is a non-negative project tick. */
        readonly position: Tick;
        /** The logical content duration must be non-negative. */
        readonly length: Tick;
        /** Defaults to zero. */
        readonly clipStart?: Tick;
        /** The visible duration must be non-negative, in ticks. */
        readonly clipLength: Tick;
        readonly gain?: number;
        readonly pan?: number;
        readonly mute?: boolean;
        readonly workspace?: DSPX.Workspace;
    }

    /** Requires an explicit kind when initializing a heterogeneous clip collection. */
    export type ClipInit = (AudioClipInit & { readonly kind: "audio" }) | (SingingClipInit & { readonly kind: "singing" });

    export interface AudioClipInit extends ClipInitBase {
        /** The kind may be omitted when calling createAudio(). */
        readonly kind?: "audio";
        readonly path: AudioPathInfo;
    }

    export interface SingingClipInit extends ClipInitBase {
        /** The kind may be omitted when calling createSinging(). */
        readonly kind?: "singing";
        readonly defaultLanguage?: string;
        readonly notes?: readonly NoteInit[];
        readonly parameters?: Readonly<Record<string, ParameterInit>>;
        readonly sources?: SourcesInit | null;
    }

    export interface NoteInit {
        /** Defaults to zero. */
        readonly position?: Tick;
        /** Defaults to zero. */
        readonly length?: Tick;
        /** Defaults to 60. */
        readonly keyNumber?: number;
        readonly centShift?: number;
        /** Defaults to an empty string. */
        readonly lyric?: string;
        /** Defaults to an empty string. */
        readonly language?: string;
        readonly editedPronunciation?: string;
        readonly editedPhonemes?: readonly PhonemeInit[];
        /** Initializes a transient cache. Subsequent synthesis may replace it. */
        readonly originalPronunciation?: string;
        readonly originalPhonemes?: readonly PhonemeInit[];
        readonly vibratoAmplitude?: number;
        readonly vibratoEnd?: number;
        readonly vibratoFrequency?: number;
        readonly vibratoOffset?: number;
        readonly vibratoPhase?: number;
        readonly vibratoStart?: number;
        readonly vibratoAmplitudeControlPoints?: readonly Point[];
        readonly vibratoFrequencyControlPoints?: readonly Point[];
        readonly workspace?: DSPX.Workspace;
    }

    export interface PhonemeInit {
        /** The start is an integer millisecond offset from note onset. */
        readonly start: number;
        readonly token: string;
        /** Defaults to an empty string. */
        readonly language?: string;
        /** Defaults to false. */
        readonly onset?: boolean;
    }

    export interface ParameterInit {
        /** Initializes transient samples at five-tick intervals, with null for gaps. */
        readonly original?: readonly (number | null)[];
        readonly freeTransform?: readonly (number | null)[];
        readonly freeEdited?: readonly (number | null)[];
        readonly anchorTransform?: readonly AnchorNodeInit[];
        readonly anchorEdited?: readonly AnchorNodeInit[];
    }

    export interface AnchorNodeInit {
        readonly x: Tick;
        readonly y: number;
        readonly interpolationMode?: AnchorInterpolation;
    }

    export interface SourcesInit {
        readonly category: string;
        readonly singers?: readonly SingerInit[];
        readonly dynamicMixingAnchors?: readonly DynamicMixingAnchorInit[];
    }

    /** Requires an explicit kind when initializing a heterogeneous singer collection. */
    export type SingerInit = (SingleSingerInit & { readonly kind: "single" }) | (MixedSingerInit & { readonly kind: "mixed" });

    export interface SingleSingerInit {
        /** The kind may be omitted when calling createSingle(). */
        readonly kind?: "single";
        readonly id: string;
        /** Uses the registered singer's defaultExtra if absent, or null if unavailable. */
        readonly extra?: JsonValue;
        readonly workspace?: DSPX.Workspace;
    }

    export interface MixedSingerInit {
        /** The kind may be omitted when calling createMixed(). */
        readonly kind?: "mixed";
        /** Defaults to an empty array. Must be adjusted to match initialized children. */
        readonly ratio?: readonly number[];
        readonly singers?: readonly SingerInit[];
        /** Defaults to null. Architecture defaultExtra is not applied automatically. */
        readonly extra?: JsonValue;
        readonly workspace?: DSPX.Workspace;
    }

    export interface DynamicMixingAnchorInit {
        readonly position: Tick;
        /** Contains all top-level singer weights except the last, with the DSPX ratio constraints. */
        readonly ratio: readonly number[];
    }

    export interface TempoInit {
        readonly position: Tick;
        readonly value: number;
    }

    export interface TimeSignatureInit extends TimeSignatureValue {
        readonly index: MeasureIndex;
    }

    export interface LabelInit {
        readonly position: Tick;
        readonly text: string;
    }

    export interface KeySignatureInit {
        readonly position: Tick;
        readonly mode: number;
        readonly tonality: number;
        readonly accidentalType: AccidentalType;
    }

    export interface AudioDSPInit {
        readonly id: string;
        /** Defaults to null. */
        readonly data?: JsonValue;
        /** Defaults to false. */
        readonly enabled?: boolean;
    }
}
