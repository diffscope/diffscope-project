// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

/**
 * Synchronous synthesis inspection, control, direct inference, audio extraction,
 * local DSSP server management, and package inspection for DiffScope batch script handlers.
 *
 * Operations complete before returning and are callable only during an executing handler.
 * Service facades may be imported during entry-script evaluation. Live project facades
 * become invalid when the owning project closes. Returned snapshots are detached and read-only.
 *
 * Waiting operations pause the script watchdog, show a cancellable progress notification
 * (on the target project window if project-scoped, or globally otherwise), and throw
 * SynthError with code canceled if the user cancels the notification or the script is
 * interrupted. Operations documented as requiring no active document transaction throw
 * CoreError with code transactionConflict if a transaction is active on the target document.
 * Operations documented as creating an undo step commit their edits in one named undo step.
 *
 * Remote callers including MCP clients should access the synthesis service directly through
 * the DSSP API for stateless synthesis operations (such as those on inference) when the
 * service is directly reachable, rather than routing requests through batch scripts.
 * Likewise, callers should query package information directly through DSPM when DSPM is
 * directly accessible. Package installation and uninstallation are not exposed here and must
 * be performed through DSPM.
 *
 * Service credentials and sensitive headers are omitted from returned metadata. Internal
 * cache, diagnostic, executable, and package paths are never exposed. External file access
 * uses diffscope:fs capabilities. Reading a project AudioClip uses its project audio source
 * without granting external file-system access.
 *
 * Invalid argument types throw TypeError. Invalid numeric ranges, empty required lists, or
 * duplicate entries throw RangeError. Invalid or cross-document host objects, transaction
 * conflicts, and calls outside an executing handler throw CoreError. File-system and audio
 * errors use diffscope:fs and diffscope:audio error types. Synthesis failures throw SynthError.
 */
declare module "diffscope:synth" {
    import type {
        AudioBuffer,
        AudioCompression,
        AudioFileWriteOptions,
        EncodedAudioSource,
    } from "diffscope:audio";
    import type {
        AudioClip,
        JsonValue,
        Project,
        SingerInit,
        SingingClip,
        Tick,
        Track,
    } from "diffscope:core";
    import type { DirectoryHandle } from "diffscope:fs";

    const serviceInstanceIdBrand: unique symbol;
    /** Opaque synthesis service instance identifier. Runtime values are strings. */
    export type ServiceInstanceId = {
        readonly [serviceInstanceIdBrand]: unique symbol;
    };

    const synthesisPieceIdBrand: unique symbol;
    /** Opaque synthesis piece identifier scoped to one project. Runtime values are strings. */
    export type SynthesisPieceId = {
        readonly [synthesisPieceIdBrand]: unique symbol;
    };

    const synthesisTaskIdBrand: unique symbol;
    /** Opaque synthesis task identifier. Runtime values are strings. */
    export type SynthesisTaskId = {
        readonly [synthesisTaskIdBrand]: unique symbol;
    };

    export type SynthErrorCode =
        | "serviceUnavailable"
        | "unknownService"
        | "unknownArchitecture"
        | "unknownSinger"
        | "unsupportedPipeline"
        | "schemaUnavailable"
        | "invalidConfiguration"
        | "unknownPiece"
        | "unknownTask"
        | "unknownExtractor"
        | "unknownPackage"
        | "synthesisFailed"
        | "extractionFailed"
        | "tempoPlanFailed"
        | "dependencyCycle"
        | "audioUnavailable"
        | "localServerUnavailable"
        | "localServerFailed"
        | "packageManagerUnavailable"
        | "packageManagerFailed"
        | "timeout"
        | "canceled"
        | "unknown";

    export class SynthError extends Error {
        private constructor();

        readonly name: "SynthError";
        readonly code: SynthErrorCode;
        readonly operation: string;
        /** Structured service error JSON payload if reported by the service, or null. */
        readonly errorPayload: JsonValue | null;
    }

    /** Ordered DSSP synthesis pipeline stages. */
    export type SynthesisStage = "pronunciation" | "phoneme" | "duration" | "parameter" | "audio";

    export type SynthesisPieceState =
        | "idle"
        | "stale"
        | "queued"
        | "awaitingResponse"
        | "streamingQueued"
        | "synthesizing"
        | "ready"
        | "failed";

    export type SynthesisTaskState =
        | "queued"
        | "awaitingResponse"
        | "streamingQueued"
        | "synthesizing"
        | "succeeded"
        | "failed"
        | "canceled";

    export type ServiceHealthStatus = "disabled" | "unknown" | "checking" | "healthy" | "error";

    export interface SynthesisPieceInfo {
        readonly id: SynthesisPieceId;
        readonly clip: SingingClip;
        /** Clip-local start position in content ticks (may be fractional). */
        readonly position: number;
        /** Clip-local duration in content ticks (may be fractional). */
        readonly length: number;
        /** Whether the piece intersects [clipStart, clipStart + clipLength). */
        readonly inVisibleRange: boolean;
        readonly state: SynthesisPieceState;
        /** Normalized active-stage progress in [0, 1]. */
        readonly progress: number;
        readonly currentStage: SynthesisStage;
        readonly hasAudio: boolean;
        /** Non-null if state is "failed". */
        readonly errorMessage: string | null;
    }

    export type SynthesisPieceRef = SynthesisPieceId | SynthesisPieceInfo;

    export interface ResynthesizeOptions {
        /** Stage from which cascading resynthesis starts. Defaults to "pronunciation". */
        readonly fromStage?: SynthesisStage;
        /** Defaults to true. */
        readonly readCache?: boolean;
        /** Defaults to true. */
        readonly writeCache?: boolean;
    }

    export interface WaitForSynthesisOptionsBase {
        /**
         * Stage that targeted in-range pieces must complete. Skipped pipeline stages count as
         * satisfied once the pipeline advances past them. Defaults to "audio".
         */
        readonly untilStage?: SynthesisStage;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
        /** Throws SynthError(synthesisFailed) if any targeted piece fails. Defaults to false. */
        readonly throwOnFailure?: boolean;
    }

    export interface WaitForProjectSynthesisOptions extends WaitForSynthesisOptionsBase {
        readonly clips?: never;
        readonly pieces?: never;
    }

    export interface WaitForClipsSynthesisOptions extends WaitForSynthesisOptionsBase {
        /** Non-empty list of distinct singing clips from this project. */
        readonly clips: readonly SingingClip[];
        readonly pieces?: never;
    }

    export interface WaitForPiecesSynthesisOptions extends WaitForSynthesisOptionsBase {
        readonly clips?: never;
        /** Non-empty list of distinct pieces from this project. */
        readonly pieces: readonly SynthesisPieceRef[];
    }

    export type WaitForSynthesisOptions =
        | WaitForProjectSynthesisOptions
        | WaitForClipsSynthesisOptions
        | WaitForPiecesSynthesisOptions;

    export interface SynthesisWaitResult {
        readonly completed: boolean;
        readonly timedOut: boolean;
        /** Final snapshots of targeted in-range pieces in project order. */
        readonly pieces: readonly SynthesisPieceInfo[];
        readonly failedPieces: readonly SynthesisPieceInfo[];
    }

    export interface CancelPieceOptions {
        /** Cancels only the active task if true, or the full piece pipeline and pending writebacks if false. Defaults to false. */
        readonly currentTaskOnly?: boolean;
    }

    /** Replacement singer tree without dynamic mixing anchors. */
    export interface OtherSingersSourcesInit {
        /** Architecture ID matching Sources.category. */
        readonly category: string;
        /** Non-empty top-level singer tree. */
        readonly singers: readonly SingerInit[];
    }

    /** Uses the clip's own singer if "current", or an explicit singer tree otherwise. */
    export type OtherSingersSourceSpec = "current" | OtherSingersSourcesInit;

    export interface OtherSingersParameterMapping {
        readonly targetParameterId: string;
        readonly source: OtherSingersSourceSpec;
        /** Predictable parameter ID on source. Defaults to targetParameterId. */
        readonly sourceParameterId?: string;
    }

    export interface OtherSingersPlan {
        /** Omit to skip pronunciation prediction. */
        readonly pronunciation?: OtherSingersSourceSpec;
        /** Omit to skip phoneme prediction. */
        readonly phoneme?: OtherSingersSourceSpec;
        /** Omit to skip duration prediction. */
        readonly duration?: OtherSingersSourceSpec;
        /** Omit or pass empty array to skip parameter prediction. */
        readonly parameters?: readonly OtherSingersParameterMapping[];
        /** Defaults to true. */
        readonly readCache?: boolean;
        /** Defaults to true. */
        readonly writeCache?: boolean;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export type OtherSingersTarget =
        | { readonly clips: readonly SingingClip[]; readonly pieces?: never }
        | { readonly pieces: readonly SynthesisPieceRef[]; readonly clips?: never };

    export interface OtherSingersPreviewResult {
        /** True if the plan is valid and has at least one runnable stage. */
        readonly ready: boolean;
        readonly error: string | null;
        readonly warnings: readonly string[];
        /** In-range pieces resolved from target. */
        readonly pieces: readonly SynthesisPieceInfo[];
        readonly skippedPronunciationNoteCount: number;
        readonly skippedPhonemeNoteCount: number;
        readonly replacedEditedPronunciationNoteCount: number;
        readonly replacedEditedPhonemeNoteCount: number;
        readonly replacedEditedParameters: readonly string[];
        /** Target parameter IDs falling back to the clip's singer. */
        readonly fallbackParameters: readonly string[];
        readonly skippedParameters: readonly string[];
        /** True if the clip's singer will automatically time newly predicted phonemes. */
        readonly automaticDuration: boolean;
    }

    export type OtherSingersPieceStatus = "succeeded" | "failed" | "canceled" | "skipped";

    export interface OtherSingersPieceResult {
        readonly pieceId: SynthesisPieceId;
        readonly clip: SingingClip;
        readonly status: OtherSingersPieceStatus;
        readonly appliedResults: boolean;
        readonly errorMessage: string | null;
        readonly errorPayload: JsonValue | null;
    }

    export interface OtherSingersResult {
        /** True if document data changed and an undo step was committed. */
        readonly changed: boolean;
        readonly succeededPieceCount: number;
        readonly failedPieceCount: number;
        readonly canceledPieceCount: number;
        readonly pieces: readonly OtherSingersPieceResult[];
    }

    export interface ProjectSynthesis {
        /** Readable after project closure. Other members then throw CoreError(invalidObject). */
        readonly valid: boolean;
        readonly project: Project;
        readonly synthesizingPieceCount: number;
        readonly queuedPieceCount: number;

        /** Returns all known pieces in project order, including out-of-range pieces. */
        getPieces(): readonly SynthesisPieceInfo[];

        /** Returns ordered pieces of clip, including out-of-range pieces. */
        getPiecesForClip(clip: SingingClip): readonly SynthesisPieceInfo[];

        /** Returns ordered pieces intersecting clip-local [start, start + length). Both must be finite and non-negative. */
        getPiecesInRange(clip: SingingClip, start: number, length: number): readonly SynthesisPieceInfo[];

        getPiece(pieceId: SynthesisPieceId): SynthesisPieceInfo | null;

        /** Schedules cascading resynthesis for all managed clips. Defers execution until commit if a transaction is active. */
        resynthesize(options?: ResynthesizeOptions): void;

        /** Schedules cascading resynthesis for clip. Defers execution until commit if a transaction is active. */
        resynthesizeClip(clip: SingingClip, options?: ResynthesizeOptions): void;

        /**
         * Schedules cascading resynthesis for piece. Defers execution until commit if a transaction is active.
         * @throws {SynthError} With code unknownPiece if piece does not belong to this project.
         */
        resynthesizePiece(piece: SynthesisPieceRef, options?: ResynthesizeOptions): void;

        /**
         * Synchronizes committed edits and waits until targeted in-range pieces complete untilStage or settle.
         * Out-of-range pieces are excluded. Requires no active document transaction.
         */
        waitForSynthesis(options?: WaitForSynthesisOptions): SynthesisWaitResult;

        /** Returns whether any pending or active work was canceled. */
        cancelPiece(piece: SynthesisPieceRef, options?: CancelPieceOptions): boolean;

        /** Returns whether any work was canceled. */
        cancelClip(clip: SingingClip): boolean;

        cancelAll(): void;

        /**
         * Decodes ready synthesized audio for piece as planar float32 PCM.
         * @throws {SynthError} With code unknownPiece or audioUnavailable.
         */
        readPieceAudio(piece: SynthesisPieceRef): AudioBuffer;

        /** Validates a cross-singer resynthesis plan without running inference or editing the document. */
        previewResynthesizeWithOtherSingers(target: OtherSingersTarget, plan: OtherSingersPlan): OtherSingersPreviewResult;

        /**
         * Runs cross-singer prediction for target, commits predicted results to the edited layer in one undo step,
         * and schedules downstream audio synthesis. Requires no active document transaction.
         * @throws {SynthError} With code dependencyCycle, invalidConfiguration, serviceUnavailable, timeout, or canceled.
         */
        resynthesizeWithOtherSingers(target: OtherSingersTarget, plan: OtherSingersPlan): OtherSingersResult;
    }

    /** Returns the live synthesis facade for an open project. */
    export function getProjectSynthesis(project: Project): ProjectSynthesis;

    export interface ServiceInstanceInfo {
        readonly id: ServiceInstanceId;
        readonly enabled: boolean;
        readonly name: string;
        readonly baseUrl: string;
        readonly host: string;
        readonly port: number;
        readonly useSsl: boolean;
        readonly endpointPrefix: string;
        /** Credentials and custom headers are never exposed. */
        readonly authenticationEnabled: boolean;
        readonly requestTimeoutSeconds: number;
        readonly retryCount: number;
        readonly taskConcurrency: number;
        readonly globalConcurrency: number;
        readonly healthCheckIntervalSeconds: number;
        readonly healthStatus: ServiceHealthStatus;
        readonly maximumApiVersion: number;
        readonly selectedApiVersion: number;
        readonly lastHealthCheck: Date | null;
        readonly lastMetadataRefresh: Date | null;
        readonly metadataStale: boolean;
        readonly errorMessage: string | null;
        readonly runningTaskCount: number;
        readonly queuedTaskCount: number;
    }

    export type LanguagePronunciationMode = "full" | "skip";
    export type LanguagePhonemeMode = "full" | "tokenOnly" | "skip";
    export type DurationMode = "full" | "skip";
    export type ParameterPipelineType = "direct" | "indirect";
    export type ParameterRetakeMode = "full" | "range";

    export interface GroupLanguagePipelineInfo {
        readonly id: string;
        readonly name: string;
        readonly defaultLyric: string;
        readonly pronunciationMode: LanguagePronunciationMode;
        readonly phonemeMode: LanguagePhonemeMode;
    }

    export interface ParameterPipelineInfo {
        readonly type: ParameterPipelineType;
        /** Upstream parameter IDs required for prediction. Empty for direct parameters. */
        readonly dependsOn: readonly string[];
        /** Null for direct parameters. */
        readonly retakeMode: ParameterRetakeMode | null;
    }

    export interface SynthArchitectureInfo {
        readonly id: string;
        readonly name: string;
        /** True if eligible for DSSP scheduling. */
        readonly managed: boolean;
        /** Enabled service IDs advertising this architecture, in priority order. */
        readonly serviceIds: readonly ServiceInstanceId[];
        readonly parameterIds: readonly string[];
        readonly defaultExtra: JsonValue;
        readonly extraSchema: import("json-schema-2020-12").JSONSchema | null;
        /** Application-level architecture extra override, or null if unset. */
        readonly configuredExtra: JsonValue | null;
    }

    export interface SynthGroupInfo {
        readonly id: string;
        readonly architectureId: string;
        readonly serviceId: ServiceInstanceId;
        readonly languages: Readonly<Record<string, GroupLanguagePipelineInfo>>;
        readonly durationMode: DurationMode;
        readonly parameterPipeline: Readonly<Record<string, ParameterPipelineInfo>>;
        readonly audioDependencies: readonly string[];
        readonly mixable: boolean;
        readonly architectureSpecificInfo: JsonValue;
        readonly outputAudio: JsonValue | null;
    }

    export interface SingerDemoAudioInfo {
        readonly name: string;
        readonly audioUrl: string;
    }

    export interface SynthSingerInfo {
        readonly architectureId: string;
        readonly singerId: string;
        readonly name: string;
        readonly groupId: string;
        /** Shared non-empty group identifier for singer mixing, or empty string if unmixable. */
        readonly mixGroup: string;
        /** True if eligible for DSSP scheduling. */
        readonly managed: boolean;
        /** Enabled service IDs advertising this singer, in priority order. */
        readonly serviceIds: readonly ServiceInstanceId[];
        readonly defaultLanguage: string;
        readonly languages: Readonly<Record<string, GroupLanguagePipelineInfo>>;
        readonly supportedParameters: readonly string[];
        readonly architectureSpecificInfo: JsonValue;
        readonly defaultExtra: JsonValue;
        readonly extraSchema: import("json-schema-2020-12").JSONSchema | null;
        readonly avatarUrl: string | null;
        readonly backgroundUrl: string | null;
        readonly demos: readonly SingerDemoAudioInfo[];
    }

    export interface ServiceMetadataInfo {
        readonly serviceId: ServiceInstanceId;
        readonly architectures: readonly SynthArchitectureInfo[];
        readonly groups: readonly SynthGroupInfo[];
        readonly singers: readonly SynthSingerInfo[];
    }

    export interface ResolvedSynthesisPipeline {
        readonly serviceId: ServiceInstanceId;
        readonly architecture: SynthArchitectureInfo;
        readonly group: SynthGroupInfo;
        readonly defaultLanguage: string;
        readonly supportedParameters: readonly string[];
        /** Indirect (predictable) parameter IDs in architecture order. */
        readonly predictableParameters: readonly string[];
    }

    export interface SchemaValidationError {
        /** JSON Pointer relative to the validated value, or empty string for root. */
        readonly path: string;
        readonly message: string;
    }

    export interface SchemaValidationResult {
        readonly valid: boolean;
        readonly errors: readonly SchemaValidationError[];
    }

    export interface SynthesisSettingsInfo {
        readonly paddingBaseMilliseconds: number;
        readonly paddingAdditionalMilliseconds: number;
        readonly paddingGapMilliseconds: number;
        readonly restLyrics: readonly string[];
        readonly parameterSampleRate: number;
        readonly mixSampleRate: number;
        readonly architectureExtras: Readonly<Record<string, JsonValue>>;
    }

    export interface RefreshServicesOptions {
        /** Waits until the refresh pass completes if true. Defaults to true. */
        readonly wait?: boolean;
        /** Positive safe integer timeout in milliseconds when wait is true. */
        readonly timeoutMs?: number;
    }

    export interface SynthesisServiceRegistry {
        readonly refreshing: boolean;

        /** Returns configured synthesis services in priority order without credentials. */
        getServices(): readonly ServiceInstanceInfo[];

        getService(serviceId: ServiceInstanceId): ServiceInstanceInfo | null;

        getServiceMetadata(serviceId: ServiceInstanceId): ServiceMetadataInfo | null;

        /** Refreshes health and metadata for all enabled services and returns updated snapshots. */
        refresh(options?: RefreshServicesOptions): readonly ServiceInstanceInfo[];

        /** Returns merged architecture metadata across enabled services. */
        getArchitectures(): readonly SynthArchitectureInfo[];

        getArchitecture(architectureId: string): SynthArchitectureInfo | null;

        /** Returns merged singer metadata across enabled services. */
        getSingers(architectureId?: string): readonly SynthSingerInfo[];

        getSinger(architectureId: string, singerId: string): SynthSingerInfo | null;

        getGroups(architectureId?: string, serviceId?: ServiceInstanceId): readonly SynthGroupInfo[];

        /** Resolves the active DSSP pipeline for target, or returns null if unsupported. */
        resolvePipeline(target: SingingClip | SynthesisContextInput): ResolvedSynthesisPipeline | null;

        /** @throws {SynthError} With code unknownArchitecture or schemaUnavailable. */
        validateArchitectureExtra(architectureId: string, extra: JsonValue): SchemaValidationResult;

        /** @throws {SynthError} With code unknownSinger or schemaUnavailable. */
        validateSingerExtra(architectureId: string, singerId: string, extra: JsonValue): SchemaValidationResult;

        getSynthesisSettings(): SynthesisSettingsInfo;
    }

    export const services: Readonly<SynthesisServiceRegistry>;

    export interface SynthesisSingerInput {
        readonly id: string;
        /** Defaults to the registered singer's defaultExtra. */
        readonly extra?: JsonValue;
    }

    export interface SynthesisContextInput {
        readonly architectureId: string;
        /** Defaults to the configured or architecture default extra. */
        readonly architectureExtra?: JsonValue;
        /** Non-empty list of leaf singers. Multiple singers require a mixable group. */
        readonly singers: readonly SynthesisSingerInput[];
    }

    export type SynthesisContextSource = SynthesisContextInput | SingingClip;

    export interface InferenceTaskOptions {
        /** Defaults to true. */
        readonly readCache?: boolean;
        /** Defaults to true. */
        readonly writeCache?: boolean;
        /** Signed 32-bit scheduling priority (higher runs earlier). Defaults to 0. */
        readonly priority?: number;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
        readonly displayName?: string;
    }

    export interface PronunciationNoteInput {
        readonly lyric: string;
        /** Defaults to the resolved context default language if omitted or empty. */
        readonly language?: string;
    }

    export interface PredictedPronunciation {
        readonly pronunciation: string;
        readonly candidates: readonly string[];
    }

    export interface PronunciationPredictionResult {
        readonly notes: readonly PredictedPronunciation[];
        readonly fromCache: boolean;
    }

    export interface PhonemeNoteInput {
        readonly pronunciation: string;
        /** Defaults to the resolved context default language if omitted or empty. */
        readonly language?: string;
        /** Zero-based inclusive syllable slice start. */
        readonly syllableSliceStart?: number;
        /** Zero-based exclusive syllable slice end. */
        readonly syllableSliceEnd?: number;
    }

    export interface SynthesisPhonemeData {
        readonly token: string;
        readonly onset: boolean;
        readonly language: string;
        /** Start offset in seconds relative to note onset. */
        readonly start: number;
    }

    export interface PhonemePredictionResult {
        readonly notes: readonly (readonly SynthesisPhonemeData[])[];
        readonly fromCache: boolean;
    }

    export interface DurationPhonemeInput {
        readonly token: string;
        readonly onset: boolean;
        readonly language: string;
    }

    export interface TimedPhonemeInput extends DurationPhonemeInput {
        /** Start offset in seconds relative to note onset. */
        readonly start: number;
    }

    export interface SynthesisScoreNoteBase {
        /** Non-negative gap in seconds from previous note end or piece start. */
        readonly gap: number;
        /** Positive duration in seconds. */
        readonly duration: number;
        /** Integer MIDI cents (C4 = 6000). */
        readonly cent: number;
        /** Defaults to false. */
        readonly slur?: boolean;
        readonly pronunciation: string;
        readonly language: string;
    }

    export interface DurationScoreNoteInput extends SynthesisScoreNoteBase {
        readonly phonemes: readonly DurationPhonemeInput[];
    }

    export interface TimedScoreNoteInput extends SynthesisScoreNoteBase {
        readonly phonemes: readonly TimedPhonemeInput[];
    }

    export interface SynthesisMixInput {
        /** One equal-length weight curve per leaf singer in context.singers. */
        readonly weights: readonly (readonly number[])[];
        /** Positive sample rate in Hz. Defaults to 100. */
        readonly sampleRate?: number;
    }

    export interface SynthesisParameterInput {
        readonly values: readonly number[];
        /** Positive sample rate in Hz. Defaults to 100. */
        readonly sampleRate?: number;
    }

    export interface SynthesisParameterData {
        readonly values: readonly number[];
        /** Positive sample rate in Hz. */
        readonly sampleRate: number;
    }

    export interface DurationScoreInput {
        /** Positive total piece duration in seconds. */
        readonly pieceDuration: number;
        readonly notes: readonly DurationScoreNoteInput[];
        /** Required when context.singers contains multiple singers. */
        readonly mix?: SynthesisMixInput;
    }

    export interface ParameterScoreInput {
        /** Positive total piece duration in seconds. */
        readonly pieceDuration: number;
        readonly notes: readonly TimedScoreNoteInput[];
        /** Required when context.singers contains multiple singers. */
        readonly mix?: SynthesisMixInput;
        readonly parameters?: Readonly<Record<string, SynthesisParameterInput>>;
        /** Non-empty list of distinct predictable parameter IDs. */
        readonly requestedParameters: readonly string[];
    }

    export interface AudioScoreInput {
        /** Positive total piece duration in seconds. */
        readonly pieceDuration: number;
        readonly notes: readonly TimedScoreNoteInput[];
        /** Required when context.singers contains multiple singers. */
        readonly mix?: SynthesisMixInput;
        readonly parameters?: Readonly<Record<string, SynthesisParameterInput>>;
    }

    export interface DurationPredictionResult {
        readonly notes: readonly (readonly SynthesisPhonemeData[])[];
        readonly fromCache: boolean;
    }

    export interface ParameterPredictionResult {
        readonly parameters: Readonly<Record<string, SynthesisParameterData>>;
        readonly fromCache: boolean;
    }

    export interface AudioSynthesisResult {
        readonly audio: AudioBuffer;
        readonly fromCache: boolean;
    }

    /** Executes standalone DSSP inference tasks synchronously without modifying project documents. */
    export interface SynthesisInferenceService {
        predictPronunciation(
            context: SynthesisContextSource,
            notes: readonly PronunciationNoteInput[],
            options?: InferenceTaskOptions,
        ): PronunciationPredictionResult;

        predictPhonemes(
            context: SynthesisContextSource,
            notes: readonly PhonemeNoteInput[],
            options?: InferenceTaskOptions,
        ): PhonemePredictionResult;

        predictDuration(
            context: SynthesisContextSource,
            score: DurationScoreInput,
            options?: InferenceTaskOptions,
        ): DurationPredictionResult;

        predictParameters(
            context: SynthesisContextSource,
            score: ParameterScoreInput,
            options?: InferenceTaskOptions,
        ): ParameterPredictionResult;

        synthesizeAudio(
            context: SynthesisContextSource,
            score: AudioScoreInput,
            options?: InferenceTaskOptions,
        ): AudioSynthesisResult;
    }

    export const inference: Readonly<SynthesisInferenceService>;

    export type AudioExtractionType = "note" | "tempo" | "pitch" | "separation";

    export interface ExtractorAudioInputCapabilities {
        readonly preferredSampleRate: number;
        readonly preferredChannelCount: number | null;
        readonly acceptableFormats: readonly string[];
        readonly acceptableSchemes: readonly string[];
        readonly acceptableSampleRates: readonly number[];
        readonly acceptableChannelCounts: readonly number[];
        /** Maximum input duration in seconds, or null if unbounded. */
        readonly maxDurationSeconds: number | null;
    }

    export interface AudioExtractorBase {
        readonly type: AudioExtractionType;
        readonly id: string;
        readonly name: string;
        readonly serviceId: ServiceInstanceId;
        readonly serviceName: string;
        readonly inputAudio: ExtractorAudioInputCapabilities;
    }

    export interface NoteExtractorInfo extends AudioExtractorBase {
        readonly type: "note";
    }

    export interface TempoExtractorInfo extends AudioExtractorBase {
        readonly type: "tempo";
    }

    export interface PitchExtractorInfo extends AudioExtractorBase {
        readonly type: "pitch";
    }

    export interface SeparationExtractorInfo extends AudioExtractorBase {
        readonly type: "separation";
        /** Ordered stem names produced by this extractor. */
        readonly tracks: readonly string[];
    }

    export type AudioExtractorInfo =
        | NoteExtractorInfo
        | TempoExtractorInfo
        | PitchExtractorInfo
        | SeparationExtractorInfo;

    export interface ExtractorQueryOptions {
        readonly serviceId?: ServiceInstanceId;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export interface ExtractorSelector {
        readonly extractorId: string;
        readonly serviceId?: ServiceInstanceId;
    }

    /** Half-open audio slice in seconds for non-clip sources. */
    export interface AudioTimeRegion {
        /** Non-negative offset in seconds. */
        readonly offsetSeconds: number;
        /** Positive duration in seconds. */
        readonly durationSeconds: number;
    }

    /** AudioClip uses its visible range [position, position + clipLength). */
    export type AudioExtractionSource = AudioClip | EncodedAudioSource | AudioBuffer;

    export interface ExtractionOptionsBase<TExtractor extends AudioExtractorInfo> {
        /** Defaults to the first available extractor for the operation. */
        readonly extractor?: TExtractor | ExtractorSelector;
        /** Optional slice for EncodedAudioSource or AudioBuffer. Unsupported for AudioClip. */
        readonly region?: AudioTimeRegion;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export type NoteExtractionOptions = ExtractionOptionsBase<NoteExtractorInfo>;
    export type TempoExtractionOptions = ExtractionOptionsBase<TempoExtractorInfo>;
    export type PitchExtractionOptions = ExtractionOptionsBase<PitchExtractorInfo>;

    export interface SeparationRoutingOptions {
        /** Integer in [1, extractor.tracks.length]. Defaults to extractor.tracks.length. */
        readonly outputTrackCount?: number;
        /**
         * Length extractor.tracks.length. Each element is -1 (omit) or an integer in
         * [0, outputTrackCount - 1]. Every output index must receive at least one stem.
         * Defaults to [0, 1, ..., n - 1].
         */
        readonly outputRoutes?: readonly number[];
    }

    export interface AudioSeparationOptions
        extends ExtractionOptionsBase<SeparationExtractorInfo>,
            SeparationRoutingOptions {}

    export interface ExtractedNote {
        /** Start offset in seconds relative to extracted region start. */
        readonly startSeconds: number;
        /** Positive duration in seconds. */
        readonly durationSeconds: number;
        /** Integer MIDI cents (C4 = 6000). */
        readonly cent: number;
    }

    export interface NoteExtractionResult {
        readonly extractor: NoteExtractorInfo;
        readonly notes: readonly ExtractedNote[];
    }

    export interface ExtractedBeat {
        /** Beat time in seconds relative to extracted region start. */
        readonly seconds: number;
        readonly downbeat: boolean;
    }

    export interface TempoExtractionResult {
        readonly extractor: TempoExtractorInfo;
        readonly beats: readonly ExtractedBeat[];
    }

    export interface ExtractedPitchSegment {
        /** Segment start in seconds relative to extracted region start. */
        readonly startSeconds: number;
        /** Continuous MIDI cent values sampled at PitchExtractionResult.sampleRate. */
        readonly cents: readonly number[];
    }

    export interface PitchExtractionResult {
        readonly extractor: PitchExtractorInfo;
        readonly sampleRate: number;
        readonly segments: readonly ExtractedPitchSegment[];
    }

    export interface SeparatedStem {
        readonly name: string;
        readonly fileNameSuffix: string;
        readonly audio: AudioBuffer;
    }

    export interface AudioSeparationResult {
        readonly extractor: SeparationExtractorInfo;
        readonly stems: readonly SeparatedStem[];
    }

    export interface TempoPlanOptions {
        /** Fits piecewise-variable tempi if true, or fixed BPM if false. Defaults to false. */
        readonly variable?: boolean;
        /** Estimates fixed BPM automatically if true, or uses bpm if false. Defaults to true. */
        readonly automatic?: boolean;
        /** Chooses alignment reference automatically if true, or uses referenceBeat and referenceTick. Defaults to true. */
        readonly automaticReference?: boolean;
        /** Shifts clip position if true, or attempts a lead-in tempo if false. Defaults to true. */
        readonly moveAudio?: boolean;
        /** Fixed tempo in [10, 1000] BPM when variable and automatic are false. Defaults to 120. */
        readonly bpm?: number;
        /** Smoothing factor in [0, 100] when variable is true. Defaults to 75. */
        readonly smoothing?: number;
        /** Minimum beats per segment, integer in [1, 64] when variable is true. Defaults to 4. */
        readonly minimumSegmentBeats?: number;
        /** Zero-based beat index when automaticReference is false. Defaults to 0. */
        readonly referenceBeat?: number;
        /** Non-negative project tick when automaticReference is false. Defaults to 0. */
        readonly referenceTick?: Tick;
    }

    export interface TempoPoint {
        readonly position: Tick;
        /** Quarter notes per minute in [10, 1000]. */
        readonly value: number;
    }

    export interface TempoPlan {
        readonly valid: boolean;
        readonly error: string | null;
        readonly canKeepAudioPosition: boolean;
        readonly keepAudioPositionError: string | null;
        /** Planned tempo points replacing [begin, end] on the project tempo map. */
        readonly tempi: readonly TempoPoint[];
        readonly beatTicks: readonly Tick[];
        readonly referenceTick: Tick;
        /** Inclusive start tick of the replaced tempo interval. */
        readonly begin: Tick;
        /** Inclusive end tick of the replaced tempo interval. */
        readonly end: Tick;
        readonly clipPosition: Tick;
        readonly clipStart: Tick;
        readonly clipLength: Tick;
        readonly clipContentLength: Tick;
        readonly fittedCount: number;
        readonly moveAudio: boolean;
        readonly bpm: number;
        readonly maxErrorMilliseconds: number;
        readonly audioShiftMilliseconds: number;
    }

    export interface ExtractedTrackResult<TClip extends SingingClip | AudioClip, TResult> {
        readonly track: Track;
        readonly clip: TClip;
        readonly result: TResult;
    }

    export interface ClipExtractionOptionsBase<TExtractor extends AudioExtractorInfo> {
        /** Defaults to the first available extractor for the operation. */
        readonly extractor?: TExtractor | ExtractorSelector;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export type SeparateToLinkedTracksOptions = ClipExtractionOptionsBase<SeparationExtractorInfo> &
        SeparationRoutingOptions &
        AudioFileWriteOptions & {
            readonly outputMode: "linkToFile";
            /** Writable diffscope:fs directory handle for generated WAV files. */
            readonly directory: DirectoryHandle;
        };

    export type SeparateToEmbeddedTracksOptions = ClipExtractionOptionsBase<SeparationExtractorInfo> &
        SeparationRoutingOptions & {
            readonly outputMode: "embed";
            /** Defaults to "lossless". */
            readonly compression?: AudioCompression;
            /** Allows lossy content to replace a shared lossless copy in the project. Defaults to false. */
            readonly allowDowngrade?: boolean;
        };

    export type SeparateAudioToTracksOptions =
        | SeparateToLinkedTracksOptions
        | SeparateToEmbeddedTracksOptions;

    export interface SeparatedTrackOutput {
        readonly name: string;
        readonly track: Track;
        readonly clip: AudioClip;
        /** Written WAV file path for "linkToFile", or null for "embed". */
        readonly path: string | null;
    }

    export interface SeparateAudioToTracksResult {
        readonly extractor: SeparationExtractorInfo;
        readonly outputs: readonly SeparatedTrackOutput[];
    }

    export interface AudioExtractionService {
        /** Queries audio extractors across enabled services. */
        getExtractors(options?: ExtractorQueryOptions): readonly AudioExtractorInfo[];
        getExtractors(type: "note", options?: ExtractorQueryOptions): readonly NoteExtractorInfo[];
        getExtractors(type: "tempo", options?: ExtractorQueryOptions): readonly TempoExtractorInfo[];
        getExtractors(type: "pitch", options?: ExtractorQueryOptions): readonly PitchExtractorInfo[];
        getExtractors(type: "separation", options?: ExtractorQueryOptions): readonly SeparationExtractorInfo[];
        getExtractors(type?: AudioExtractionType, options?: ExtractorQueryOptions): readonly AudioExtractorInfo[];

        extractNotes(source: AudioExtractionSource, options?: NoteExtractionOptions): NoteExtractionResult;

        extractTempo(source: AudioExtractionSource, options?: TempoExtractionOptions): TempoExtractionResult;

        extractPitch(source: AudioExtractionSource, options?: PitchExtractionOptions): PitchExtractionResult;

        separateAudio(source: AudioExtractionSource, options?: AudioSeparationOptions): AudioSeparationResult;

        /** Computes a tempo-map and clip-alignment plan from extracted beats without modifying the document. */
        planTempo(clip: AudioClip, beats: readonly ExtractedBeat[], options?: TempoPlanOptions): TempoPlan;

        /** Extracts notes from clip and inserts a singing track and clip in one undo step. Requires no active document transaction. */
        extractNotesToTrack(
            clip: AudioClip,
            options?: ClipExtractionOptionsBase<NoteExtractorInfo>,
        ): ExtractedTrackResult<SingingClip, NoteExtractionResult>;

        /** Extracts pitch from clip and inserts a singing track with edited pitch in one undo step. Requires no active document transaction. */
        extractPitchToTrack(
            clip: AudioClip,
            options?: ClipExtractionOptionsBase<PitchExtractorInfo>,
        ): ExtractedTrackResult<SingingClip, PitchExtractionResult>;

        /**
         * Applies a valid TempoPlan to clip and its project tempo map in one undo step.
         * Returns whether the document changed. Requires no active document transaction.
         * @throws {SynthError} With code tempoPlanFailed if plan is invalid or cannot be applied.
         */
        applyTempoPlan(clip: AudioClip, plan: TempoPlan): boolean;

        /** Separates clip into routed tracks with linked or embedded audio clips in one undo step. Requires no active document transaction. */
        separateAudioToTracks(clip: AudioClip, options: SeparateAudioToTracksOptions): SeparateAudioToTracksResult;
    }

    export const extraction: Readonly<AudioExtractionService>;

    export interface SynthesisTaskDiagnosticExchange {
        readonly requestId: string;
        readonly serviceInstanceId: ServiceInstanceId;
        readonly method: string;
        readonly url: string;
        readonly attempt: number;
        readonly statusCode: number;
        readonly networkErrorCode: number;
        readonly startedAt: Date | null;
        readonly finishedAt: Date | null;
        readonly requestBody: string;
        readonly responseBody: string;
        readonly errorMessage: string;
    }

    export interface SynthesisTaskInfo {
        readonly id: SynthesisTaskId;
        readonly type: SynthesisStage;
        readonly state: SynthesisTaskState;
        readonly active: boolean;
        readonly queued: boolean;
        readonly finished: boolean;
        /** Normalized progress in [0, 1]. */
        readonly progress: number;
        readonly displayName: string;
        readonly serviceInstanceId: ServiceInstanceId | null;
        readonly serviceInstanceName: string | null;
        readonly priority: number;
        readonly createdAt: Date;
        readonly startedAt: Date | null;
        readonly finishedAt: Date | null;
        readonly errorMessage: string | null;
        readonly errorPayload: JsonValue | null;
        readonly hasDiagnostics: boolean;
    }

    export interface TaskQueryFilter {
        readonly serviceId?: ServiceInstanceId;
        readonly types?: readonly SynthesisStage[];
        readonly states?: readonly SynthesisTaskState[];
    }

    export interface SynthesisTaskService {
        readonly runningTaskCount: number;
        readonly queuedTaskCount: number;

        getTasks(filter?: TaskQueryFilter): readonly SynthesisTaskInfo[];

        getTask(taskId: SynthesisTaskId): SynthesisTaskInfo | null;

        /**
         * Returns recorded HTTP diagnostic exchanges for taskId without exposing local log paths.
         * @throws {SynthError} With code unknownTask if taskId is absent.
         */
        getTaskDiagnostics(taskId: SynthesisTaskId): readonly SynthesisTaskDiagnosticExchange[];

        /** Updates priority of a queued task. Returns false if absent or no longer queued. */
        setPriority(taskId: SynthesisTaskId, priority: number): boolean;

        cancel(taskId: SynthesisTaskId): boolean;

        removeFinished(taskId: SynthesisTaskId): boolean;

        clearFinished(): void;

        clearFailed(): void;

        /** Returns disk cache usage in bytes keyed by synthesis stage. */
        getCacheSizes(): Readonly<Record<SynthesisStage, number>>;

        /** Clears caches for stages, or all stages if omitted. */
        clearCache(stages?: readonly SynthesisStage[]): void;

        clearDiagnostics(): void;
    }

    export const tasks: Readonly<SynthesisTaskService>;

    export interface LocalDsspServerStatus {
        readonly running: boolean;
        readonly canStart: boolean;
        readonly canStop: boolean;
        readonly canRestart: boolean;
        readonly packageOperationActive: boolean;
        readonly statusText: string;
        readonly host: string;
        readonly port: number;
        readonly autoStart: boolean;
        readonly logLevel: string;
        readonly useDefaultDevice: boolean;
        readonly executionProvider: string;
        readonly deviceId: string;
        readonly lastErrorMessage: string | null;
    }

    export interface ExecutionProviderInfo {
        readonly id: string;
        readonly name: string;
    }

    export interface ExecutionDeviceInfo {
        readonly id: string;
        readonly executionProvider: string;
        readonly description: string;
        readonly index: number;
    }

    export interface ExecutionDeviceCatalog {
        readonly providers: readonly ExecutionProviderInfo[];
        readonly devicesByProvider: Readonly<Record<string, readonly ExecutionDeviceInfo[]>>;
        readonly defaultDevice: ExecutionDeviceInfo | null;
    }

    export interface LocalServerQueryOptions {
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export interface LocalServerControlOptions {
        /**
         * Waits until the process transition finishes if true. Defaults to true.
         * For start and restart, completion indicates that the server process is running
         * rather than that service metadata has refreshed. Call services.refresh() to update metadata.
         */
        readonly wait?: boolean;
        /** Positive safe integer timeout in milliseconds when wait is true. */
        readonly timeoutMs?: number;
    }

    export interface LocalDsspServerService {
        /** Returns sanitized local DSSP server status without executable paths or raw arguments. */
        getStatus(): LocalDsspServerStatus;

        /** @throws {SynthError} With code localServerUnavailable, localServerFailed, timeout, or canceled. */
        getDevices(options?: LocalServerQueryOptions): ExecutionDeviceCatalog;

        /** @throws {SynthError} With code localServerUnavailable, localServerFailed, timeout, or canceled. */
        start(options?: LocalServerControlOptions): LocalDsspServerStatus;

        /** @throws {SynthError} With code localServerFailed, timeout, or canceled. */
        stop(options?: LocalServerControlOptions): LocalDsspServerStatus;

        /** @throws {SynthError} With code localServerUnavailable, localServerFailed, timeout, or canceled. */
        restart(options?: LocalServerControlOptions): LocalDsspServerStatus;
    }

    export const localServer: Readonly<LocalDsspServerService>;

    export interface PackageSummary {
        readonly id: string;
        readonly version: string;
        readonly name: string;
        readonly description: string;
        readonly vendor: string;
        readonly installedAt: Date | null;
    }

    export interface PackageDependency {
        readonly id: string;
        readonly version: string;
    }

    export interface PackageContribution {
        readonly id: string;
        readonly category: string;
    }

    export interface PackageSingerContribution extends PackageContribution {
        readonly category: "singer";
        readonly name: string;
        readonly interface: string;
        readonly level: number | null;
        readonly variant: string;
        readonly metadataError: string | null;
        readonly hasAvatar: boolean;
        readonly hasBackground: boolean;
        readonly hasDemoAudio: boolean;
    }

    export interface PackageDetails extends PackageSummary {
        readonly url: string | null;
        readonly hasReadme: boolean;
        readonly hasLicense: boolean;
        readonly dependencies: readonly PackageDependency[];
        readonly singers: readonly PackageSingerContribution[];
        readonly otherContributions: readonly PackageContribution[];
    }

    export interface PackageQueryOptions {
        /** Queries DSPM directly instead of returning cached summaries if true. Defaults to false. */
        readonly refresh?: boolean;
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export interface PackageDetailQueryOptions {
        /** Positive safe integer timeout in milliseconds. */
        readonly timeoutMs?: number;
    }

    export interface PackageManagerService {
        /** True while a package install or uninstall operation is active. */
        readonly operationActive: boolean;

        /** @throws {SynthError} With code packageManagerUnavailable, packageManagerFailed, timeout, or canceled. */
        getPackages(options?: PackageQueryOptions): readonly PackageSummary[];

        /**
         * Returns package details or null if not installed.
         * @throws {SynthError} With code packageManagerUnavailable, packageManagerFailed, timeout, or canceled.
         */
        getPackageDetails(
            id: string,
            version: string,
            options?: PackageDetailQueryOptions,
        ): PackageDetails | null;
    }

    export const packages: Readonly<PackageManagerService>;
}
