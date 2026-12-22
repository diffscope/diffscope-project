// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: Apache-2.0

/**
 * Synchronous audio processing services for DiffScope batch script handlers.
 * Operations complete before returning. External file access is authorized through diffscope:fs.
 * Access to a project audio resource is scoped to the owning project.
 * Assigning a path to an audio clip does not authorize script access to that file.
 * Processing linked audio requires read permission or a readable handle used by the audio module in the current execution.
 * Project and file handles must be valid for the executing handler.
 * Invalid argument types and numeric ranges cause TypeError and RangeError, respectively.
 * Document and permission errors use the existing diffscope:core and diffscope:fs error types.
 */
declare module "diffscope:audio" {
    import type { AudioClip, JsonValue, Project, Tick, Track } from "diffscope:core";
    import type { FileHandle } from "diffscope:fs";

    export type AudioErrorCode =
        | "unsupportedFormat"
        | "sourceUnavailable"
        | "contentMismatch"
        | "decodeFailed"
        | "encodeFailed"
        | "compressionConflict"
        | "renderFailed"
        | "exportFailed"
        | "playbackUnavailable"
        | "unknownEffectType"
        | "effectSchemaUnavailable"
        | "cancelled"
        | "unknown";

    export class AudioError extends Error {
        private constructor();

        readonly name: "AudioError";
        readonly code: AudioErrorCode;
        readonly operation: string;
    }

    /** A half-open interval in source PCM frames. Both fields are non-negative safe integers. */
    export interface FrameRange {
        readonly start: number;
        readonly length: number;
    }

    /** A half-open interval in non-negative project ticks. Both endpoints must fit in the project tick range. */
    export interface TickRange {
        readonly start: Tick;
        readonly length: Tick;
    }

    /** Encoded audio in a readable file or a byte array. The format is detected automatically. */
    export type EncodedAudioSource = FileHandle | Uint8Array;

    export interface AudioFileInfo {
        /** The sample rate in Hz. */
        readonly sampleRate: number;
        readonly channelCount: number;
        /** The number of PCM frames per channel. */
        readonly frameCount: number;
        readonly durationMilliseconds: number;
        readonly format: string;
        /** The encoded sample format, or null if the encoding has no fixed PCM sample format. */
        readonly sampleFormat: string | null;
    }

    export type AudioClipStatus =
        | "unknown"
        | "ready"
        | "fileNotFound"
        | "fileLoadFailed"
        | "fileMoved"
        | "fileContentChanged"
        | "embeddedAudioUnavailable";

    export type AudioCompression = "lossless" | "lossy";

    /** A snapshot of the audio source associated with a clip. */
    export interface AudioClipInfo {
        readonly status: AudioClipStatus;
        /** The resolved external file path, or null for embedded or unresolved audio. */
        readonly resolvedPath: string | null;
        readonly embedded: boolean;
        /** Null for linked audio or unavailable embedded audio. */
        readonly embeddedCompression: AudioCompression | null;
        /** Null if the source metadata is unavailable. */
        readonly sourceInfo: AudioFileInfo | null;
    }

    /** Returns the metadata of the encoded audio source. */
    export function getFileInfo(source: EncodedAudioSource): AudioFileInfo;

    /** Returns the clip's current source information, independently of its visible duration. */
    export function getClipInfo(clip: AudioClip): AudioClipInfo;

    export interface AudioImportOptions {
        readonly position: Tick;
        /** Defaults to the file's base name without its extension. */
        readonly name?: string;
    }

    /**
     * Creates a linked audio clip using the source metadata and the project tempo map.
     * Requires the target document's active script transaction and a readable file handle.
     */
    export function importAudioClip(track: Track, file: FileHandle, options: AudioImportOptions): AudioClip;

    /**
     * Replaces the source with a linked file, preserving clip timing and mixing properties.
     * Requires the clip's active script transaction and a readable file handle.
     * Returns whether the document changed.
     */
    export function replaceAudioClip(clip: AudioClip, file: FileHandle): boolean;

    /**
     * Updates the location of a linked source whose content matches the recorded digest.
     * Requires the clip's active script transaction and a readable file handle.
     * Returns whether the document changed.
     * @throws {AudioError} With code contentMismatch if the content cannot be verified against the digest.
     */
    export function relinkAudioClip(clip: AudioClip, file: FileHandle): boolean;

    /**
     * Accepts the current contents of the linked source by updating its recorded digest.
     * Requires the clip's active script transaction and a readable handle for its current linked file.
     * Returns whether the document changed.
     */
    export function updateAudioClipDigest(clip: AudioClip, file: FileHandle): boolean;

    export interface AudioEmbedOptions {
        /** Defaults to lossless. */
        readonly compression?: AudioCompression;
        /** Allows lossy content to replace a shared lossless copy, affecting other references to it. Defaults to false. */
        readonly allowDowngrade?: boolean;
    }

    export interface AudioFileWriteOptions {
        /** Allows replacement of an existing destination file. Defaults to false. */
        readonly overwrite?: boolean;
    }

    /**
     * Embeds linked audio clips from the same document in one undo step. Embedded clips are skipped.
     * Requires no active document transaction. Returns whether the document changed.
     */
    export function embedAudioClips(clips: readonly AudioClip[], options?: AudioEmbedOptions): boolean;

    /**
     * Extracts available embedded audio as WAV for lossless content or Ogg for lossy content.
     * Requires a writable destination with the corresponding extension and no active document transaction.
     */
    export function extractEmbeddedAudio(clip: AudioClip, destination: FileHandle, options?: AudioFileWriteOptions): void;

    /**
     * Extracts embedded audio and converts the clip to a linked reference in one undo step.
     * Requires a writable destination with the corresponding extension and no active document transaction.
     * The external file persists after document undo.
     */
    export function linkEmbeddedAudioToFile(clip: AudioClip, destination: FileHandle, options?: AudioFileWriteOptions): void;

    /**
     * Planar floating-point PCM data owned by the script. The channel list is non-empty,
     * and all arrays contain the same number of frames. Samples must be finite.
     * Full-scale amplitude is 1. Samples may exceed full scale.
     */
    export interface AudioBuffer {
        /** A positive sample rate in Hz. */
        readonly sampleRate: number;
        readonly channels: readonly Float32Array[];
    }

    export interface AudioReadOptions {
        /** In original source frames. Defaults to the complete source. Must fit within the source. */
        readonly range?: FrameRange;
    }

    /** Decodes the requested source range at its original sample rate and channel count. */
    export function decodeAudio(source: EncodedAudioSource, options?: AudioReadOptions): AudioBuffer;

    /**
     * Reads the clip's available project audio resource, including audio outside the visible clip range.
     * Uses the source's original sample rate and channel count, independently of project mixing.
     * Requires no active document transaction.
     */
    export function readClipAudio(clip: AudioClip, options?: AudioReadOptions): AudioBuffer;

    /** Lossy format quality is an integer from 0 to 100 and defaults to 100. */
    export type AudioEncodingFormat =
        | { readonly type: "wav"; readonly sampleFormat: "float32" | "int24" | "int16" | "uint8" }
        | { readonly type: "flac"; readonly sampleFormat: "int24" | "int16" | "int8" }
        | { readonly type: "ogg"; readonly codec: "vorbis" | "opus"; readonly quality?: number }
        | { readonly type: "mp3"; readonly quality?: number };

    export interface AudioFormatInfo {
        readonly format: AudioEncodingFormat;
        readonly name: string;
        /** The conventional file extension without a leading dot. */
        readonly extension: string;
        readonly mimeType: string;
        readonly lossless: boolean;
    }

    /** Returns the supported output encodings, with one entry per format and sample format or codec. */
    export function getExportFormats(): readonly AudioFormatInfo[];

    /** Encodes PCM using the supplied format. The buffer's sample rate must be an integer. */
    export function encodeAudio(buffer: AudioBuffer, format: AudioEncodingFormat): Uint8Array;

    export interface AudioMixOptions {
        /** Defaults to the project interval from tick zero through the end of its last clip. */
        readonly range?: TickRange;
        /** A positive sample rate in Hz. Defaults to 48000. */
        readonly sampleRate?: number;
        /** Defaults to stereo. */
        readonly channelCount?: 1 | 2;
        /** Whether to apply track mute, track solo, and master mute. Clip mute remains effective. Defaults to true. */
        readonly respectMuteSolo?: boolean;
        /** Whether to enable the configured effects. Defaults to true. */
        readonly effectsEnabled?: boolean;
    }

    export interface AudioRenderOptions extends AudioMixOptions {
        /** Defaults to all project tracks. Explicit track lists must be non-empty and contain distinct tracks from the project. */
        readonly tracks?: readonly Track[];
        /** Whether to route the track mix through the master processing. Defaults to true. */
        readonly throughMaster?: boolean;
    }

    /**
     * Prepares project audio sources and renders the requested mix to PCM without the metronome.
     * The result is independent of the current playback position. Requires no active document transaction.
     */
    export function renderAudio(project: Project, options?: AudioRenderOptions): AudioBuffer;

    export interface AudioExportOptionsBase extends AudioMixOptions, AudioFileWriteOptions {
        /** A positive integer sample rate in Hz. Defaults to 48000. */
        readonly sampleRate?: number;
        readonly format: AudioEncodingFormat;
    }

    export interface MixedAudioExportOptions extends AudioExportOptionsBase {
        /** Mixes the tracks into one output through the master processing. */
        readonly mixingMode?: "mixed";
        readonly destination: FileHandle;
        /** Defaults to all project tracks. Explicit track lists must be non-empty and contain distinct tracks from the project. */
        readonly tracks?: readonly Track[];
    }

    export interface TrackExportDestination {
        readonly track: Track;
        readonly destination: FileHandle;
    }

    export interface SeparatedAudioExportOptions extends AudioExportOptionsBase {
        /** The separatedThroughMaster mode includes the master processing for each track individually. */
        readonly mixingMode: "separated" | "separatedThroughMaster";
        /** A non-empty list with distinct project tracks and distinct writable destination files. */
        readonly outputs: readonly TrackExportDestination[];
    }

    export type AudioExportOptions = MixedAudioExportOptions | SeparatedAudioExportOptions;

    export interface AudioExportFilePlan {
        /** Null for a mixed output. */
        readonly track: Track | null;
        readonly path: string;
        readonly exists: boolean;
    }

    export interface AudioExportPlan {
        readonly range: TickRange;
        readonly files: readonly AudioExportFilePlan[];
    }

    export interface AudioExportedFile {
        /** Null for a mixed output. */
        readonly track: Track | null;
        readonly path: string;
        readonly clippingDetected: boolean;
    }

    export interface AudioExportResult {
        readonly files: readonly AudioExportedFile[];
        readonly warnings: readonly string[];
    }

    /** Returns the effective export range and destination information without rendering or writing files. */
    export function previewExport(project: Project, options: AudioExportOptions): AudioExportPlan;

    /**
     * Renders and encodes the requested outputs directly to writable file handles.
     * Requires no active document transaction. Existing destinations fail preflight unless overwrite is enabled.
     * Returns after all outputs are written. Files already written may remain if a later output fails.
     */
    export function exportAudio(project: Project, options: AudioExportOptions): AudioExportResult;

    export interface EffectTypeInfo {
        /** The ID used in diffscope:core AudioDSP objects. */
        readonly id: string;
        readonly name: string;
        readonly description?: string;
        /** The registered JSON Schema for AudioDSP.data, or null if unavailable. */
        readonly dataSchema: import("json-schema-2020-12").JSONSchema | null;
    }

    /** Returns the effect types registered by loaded plugins. */
    export function getEffectTypes(): readonly EffectTypeInfo[];

    /** Returns null if the effect type is unavailable. */
    export function getEffectType(id: string): EffectTypeInfo | null;

    /**
     * Returns an independently mutable copy of the effect type's initial serialized configuration.
     * @throws {AudioError} With code unknownEffectType if the effect type is unavailable.
     */
    export function getDefaultEffectData(id: string): JsonValue;

    export interface EffectValidationError {
        /** A JSON Pointer relative to the effect configuration. The empty string identifies the root. */
        readonly path: string;
        readonly message: string;
    }

    export interface EffectValidationResult {
        readonly valid: boolean;
        /** Empty if the configuration is valid. */
        readonly errors: readonly EffectValidationError[];
    }

    /**
     * Validates the supplied configuration against the registered schema without modifying the configuration or document.
     * @throws {AudioError} With code unknownEffectType if the effect type is unavailable, or effectSchemaUnavailable if the schema is absent or uses unsupported assertions.
     */
    export function validateEffectData(id: string, data: JsonValue): EffectValidationResult;

    export type PlaybackStatus = "stopped" | "playing" | "paused" | "recording" | "recordingPaused";

    export interface PlaybackState {
        readonly status: PlaybackStatus;
        /** The current project mix sample rate in Hz. */
        readonly sampleRate: number;
        /** Whether playback is waiting for audio sources to become ready. */
        readonly buffering: boolean;
        readonly externallyControlled: boolean;
    }

    export function getPlaybackState(project: Project): PlaybackState;

    /**
     * Starts or resumes playback according to the project's playback settings. Returns after the transport state changes.
     * Requires local playback control, no active recording, and no active document transaction.
     */
    export function play(project: Project): void;

    /**
     * Pauses playback, retaining the current playhead position.
     * Requires local playback control, no active recording, and no active document transaction.
     */
    export function pause(project: Project): void;

    /**
     * Stops playback using the project's normal transport stop behavior.
     * Requires local playback control, no active recording, and no active document transaction.
     */
    export function stop(project: Project): void;
}
