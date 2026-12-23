const core = require("diffscope:core");
const runtime = require("diffscope:runtime");
const audio = require("diffscope:audio");
const fs = require("diffscope:fs");

const readOnlyAnnotations = {
    readOnlyHint: true,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: false,
};

const artifactWriteAnnotations = {
    readOnlyHint: false,
    destructiveHint: false,
    idempotentHint: false,
    openWorldHint: false,
};

const playbackControlAnnotations = {
    readOnlyHint: false,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: false,
};

const projectIdParameter = {
    name: "projectId",
    description: "Optional project ID from `list_projects`. Defaults to the active project.",
    schema: { type: "string" },
    required: false,
};

const projectRefSchema = {
    type: "object",
    properties: {
        id: { type: "string" },
        displayName: { type: "string" },
    },
    required: ["id", "displayName"],
};

const encodingFormatSchema = {
    type: "object",
    description: "Encoded audio format. Defaults to WAV with 32-bit float samples.",
    oneOf: [
        {
            type: "object",
            properties: {
                type: { const: "wav" },
                sampleFormat: { type: "string", enum: ["float32", "int24", "int16", "uint8"] },
            },
            required: ["type", "sampleFormat"],
            additionalProperties: false,
        },
        {
            type: "object",
            properties: {
                type: { const: "flac" },
                sampleFormat: { type: "string", enum: ["int24", "int16", "int8"] },
            },
            required: ["type", "sampleFormat"],
            additionalProperties: false,
        },
        {
            type: "object",
            properties: {
                type: { const: "ogg" },
                codec: { type: "string", enum: ["vorbis", "opus"] },
                quality: { type: "integer", minimum: 0, maximum: 100 },
            },
            required: ["type", "codec"],
            additionalProperties: false,
        },
        {
            type: "object",
            properties: {
                type: { const: "mp3" },
                quality: { type: "integer", minimum: 0, maximum: 100 },
            },
            required: ["type"],
            additionalProperties: false,
        },
    ],
};

const outputFormatSchema = {
    type: "object",
    properties: {
        type: { type: "string", enum: ["wav", "flac", "ogg", "mp3"] },
        sampleFormat: { type: "string" },
        codec: { type: "string" },
        quality: { type: "integer", minimum: 0, maximum: 100 },
    },
    required: ["type"],
};

const defaultOutputFormat = { type: "wav", sampleFormat: "float32" };

const playbackActionSchema = { type: "string", enum: ["play", "pause", "stop"] };

const playbackStateProperties = {
    status: {
        type: "string",
        enum: ["stopped", "playing", "paused", "recording", "recordingPaused"],
    },
    sampleRate: { type: "number", exclusiveMinimum: 0 },
    buffering: { type: "boolean" },
    externallyControlled: { type: "boolean" },
};

const playbackStateRequired = ["project", "status", "sampleRate", "buffering", "externallyControlled"];

function requireParamsObject(params) {
    if (params === undefined || params === null) {
        return {};
    }
    if (typeof params !== "object" || Array.isArray(params)) {
        throw new TypeError("Method parameters must be an object.");
    }
    return params;
}

function optionalString(value, name) {
    if (value === undefined) {
        return undefined;
    }
    if (typeof value !== "string") {
        throw new TypeError(`Parameter "${name}" must be a string.`);
    }
    return value;
}

function requireEnum(value, name, values) {
    if (!values.includes(value)) {
        throw new TypeError(`Parameter "${name}" must be one of ${values.join(", ")}.`);
    }
    return value;
}

function resolveProject(projectId) {
    const openProjects = core.application.projects;
    if (projectId !== undefined) {
        if (projectId.length === 0) {
            throw new runtime.MethodLogicError("Parameter \"projectId\" must not be empty.");
        }
        for (const project of openProjects) {
            if (project.id === projectId) {
                return project;
            }
        }
        throw new runtime.MethodLogicError(`No open project matches id "${projectId}".`);
    }

    const active = core.application.project;
    if (active !== null && !active.closed) {
        return active;
    }
    if (openProjects.length === 1) {
        return openProjects[0];
    }
    if (openProjects.length === 0) {
        throw new runtime.MethodLogicError("No project is currently open.");
    }
    throw new runtime.MethodLogicError("No active project window is selected. Call `list_projects` and pass `projectId`.");
}

function resolveTrack(project, handle) {
    let entity = null;
    try {
        entity = project.document.model.findEntity(handle);
    } catch (error) {
        if (error instanceof RangeError) {
            throw new runtime.MethodLogicError(`No track matches handle "${handle}".`);
        }
        throw error;
    }
    if (entity === null) {
        throw new runtime.MethodLogicError(`No track matches handle "${handle}".`);
    }
    if (entity.entityType !== "track") {
        throw new runtime.MethodLogicError(`Entity "${handle}" is not a track.`);
    }
    return entity;
}

function resolveTracks(project, handles) {
    if (!Array.isArray(handles)) {
        throw new TypeError("Parameter \"tracks\" must be an array.");
    }
    if (handles.length === 0) {
        throw new RangeError("Parameter \"tracks\" must not be empty.");
    }
    return handles.map(handle => {
        if (typeof handle !== "string") {
            throw new TypeError("Track handles must be strings.");
        }
        return resolveTrack(project, handle);
    });
}

function exportFormatInfo(formatType) {
    for (const info of audio.getExportFormats()) {
        if (info.format.type === formatType) {
            return info;
        }
    }
    throw new TypeError("Parameter \"format.type\" must be \"wav\", \"flac\", \"ogg\", or \"mp3\".");
}

function mimeTypeForFormat(formatType) {
    return exportFormatInfo(formatType).mimeType;
}

function buildMixOptions(params) {
    const options = {};
    if (params.range !== undefined) {
        options.range = params.range;
    }
    if (params.sampleRate !== undefined) {
        options.sampleRate = params.sampleRate;
    }
    if (params.channelCount !== undefined) {
        options.channelCount = params.channelCount;
    }
    if (params.respectMuteSolo !== undefined) {
        options.respectMuteSolo = params.respectMuteSolo;
    }
    if (params.effectsEnabled !== undefined) {
        options.effectsEnabled = params.effectsEnabled;
    }
    return options;
}

function summarizeFormat(format) {
    const result = { type: format.type };
    if (format.sampleFormat !== undefined) {
        result.sampleFormat = format.sampleFormat;
    }
    if (format.codec !== undefined) {
        result.codec = format.codec;
    }
    if (format.quality !== undefined) {
        result.quality = format.quality;
    }
    return result;
}

function summarizePlaybackState(project, state) {
    return {
        project: {
            id: project.id,
            displayName: project.displayName,
        },
        status: state.status,
        sampleRate: state.sampleRate,
        buffering: state.buffering,
        externallyControlled: state.externallyControlled,
    };
}

module.exports = defineScript({
    id: "org.diffscope.audio-mcp-helpers",
    name: "Audio MCP Helpers",
    version: "1.0.0",
    description: "Provides audio rendering and playback helpers for DiffScope projects.",
    actions: [],
    methods: [
        {
            name: "render_audio",
            description: "Renders project audio with and attaches the encoded result as an audio content item. Audio content should be returned via MCP. If the calling harness does not support this, please export the audio to an external file and reading it from there.",
            params: [
                projectIdParameter,
                {
                    name: "range",
                    description: "Optional project-tick range to render. Defaults to the interval from tick zero through the end of the last clip.",
                    schema: {
                        type: "object",
                        properties: {
                            start: { type: "integer", minimum: 0, maximum: 2147483647 },
                            length: { type: "integer", minimum: 0, maximum: 2147483647 },
                        },
                        required: ["start", "length"],
                    },
                    required: false,
                },
                {
                    name: "sampleRate",
                    description: "Optional positive integer sample rate in Hz. Defaults to 48000.",
                    schema: { type: "integer", minimum: 1, maximum: 2147483647 },
                    required: false,
                },
                {
                    name: "channelCount",
                    description: "Optional output channel count. Defaults to 2.",
                    schema: { type: "integer", enum: [1, 2] },
                    required: false,
                },
                {
                    name: "respectMuteSolo",
                    description: "Whether to apply track mute, track solo, and master mute. Clip mute remains effective. Defaults to true.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "effectsEnabled",
                    description: "Whether to enable configured effects. Defaults to true.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "throughMaster",
                    description: "Whether to route the track mix through master processing. Defaults to true.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "tracks",
                    description: "Optional non-empty array of track entity handles from `get_project_overview`. Defaults to all project tracks.",
                    schema: {
                        type: "array",
                        items: { type: "string" },
                        minItems: 1,
                        uniqueItems: true,
                    },
                    required: false,
                },
                {
                    name: "format",
                    description: "Optional encoded audio format for the attached media. Defaults to WAV with 32-bit float samples.",
                    schema: encodingFormatSchema,
                    required: false,
                },
            ],
            result: {
                name: "renderedAudio",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        sampleRate: { type: "number", exclusiveMinimum: 0 },
                        channelCount: { type: "integer", minimum: 1 },
                        frameCount: { type: "integer", minimum: 0 },
                        durationMilliseconds: { type: "number", minimum: 0 },
                        format: outputFormatSchema,
                        mimeType: { type: "string" },
                        byteLength: { type: "integer", minimum: 0 },
                    },
                    required: [
                        "project",
                        "sampleRate",
                        "channelCount",
                        "frameCount",
                        "durationMilliseconds",
                        "format",
                        "mimeType",
                        "byteLength",
                    ],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const format = params.format === undefined ? defaultOutputFormat : params.format;

                const options = buildMixOptions(params);
                if (params.throughMaster !== undefined) {
                    options.throughMaster = params.throughMaster;
                }
                if (params.tracks !== undefined) {
                    options.tracks = resolveTracks(project, params.tracks);
                }

                const buffer = audio.renderAudio(project, options);
                const encoded = audio.encodeAudio(buffer, format);
                const mimeType = mimeTypeForFormat(format.type);
                runtime.addMediaContentResult("audio", encoded, mimeType);

                const channelCount = buffer.channels.length;
                const frameCount = buffer.channels[0].length;
                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    sampleRate: buffer.sampleRate,
                    channelCount,
                    frameCount,
                    durationMilliseconds: frameCount * 1000 / buffer.sampleRate,
                    format: summarizeFormat(format),
                    mimeType,
                    byteLength: encoded.byteLength,
                };
            },
        },
        {
            name: "export_audio",
            description: "Exports project audio to a new session temporary directory and returns the output file paths.",
            params: [
                projectIdParameter,
                {
                    name: "mixingMode",
                    description: "Optional export mode. Use \"mixed\" for one combined file, or \"separated\" and \"separatedThroughMaster\" for one file per track. Defaults to \"mixed\".",
                    schema: { type: "string", enum: ["mixed", "separated", "separatedThroughMaster"] },
                    required: false,
                },
                {
                    name: "range",
                    description: "Optional project-tick range to export. Defaults to the interval from tick zero through the end of the last clip.",
                    schema: {
                        type: "object",
                        properties: {
                            start: { type: "integer", minimum: 0, maximum: 2147483647 },
                            length: { type: "integer", minimum: 0, maximum: 2147483647 },
                        },
                        required: ["start", "length"],
                    },
                    required: false,
                },
                {
                    name: "sampleRate",
                    description: "Optional positive integer sample rate in Hz. Defaults to 48000.",
                    schema: { type: "integer", minimum: 1, maximum: 2147483647 },
                    required: false,
                },
                {
                    name: "channelCount",
                    description: "Optional output channel count. Defaults to 2.",
                    schema: { type: "integer", enum: [1, 2] },
                    required: false,
                },
                {
                    name: "respectMuteSolo",
                    description: "Whether to apply track mute, track solo, and master mute. Clip mute remains effective. Defaults to true.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "effectsEnabled",
                    description: "Whether to enable configured effects. Defaults to true.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "tracks",
                    description: "Optional non-empty array of track entity handles from `get_project_overview`. Defaults to all project tracks.",
                    schema: {
                        type: "array",
                        items: { type: "string" },
                        minItems: 1,
                        uniqueItems: true,
                    },
                    required: false,
                },
                {
                    name: "format",
                    description: "Encoded audio format for the exported files.",
                    schema: encodingFormatSchema,
                    required: true,
                },
            ],
            result: {
                name: "exportedAudio",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        directory: { type: "string" },
                        mixingMode: { type: "string", enum: ["mixed", "separated", "separatedThroughMaster"] },
                        format: outputFormatSchema,
                        files: {
                            type: "array",
                            items: {
                                type: "object",
                                properties: {
                                    track: {
                                        type: ["object", "null"],
                                        properties: {
                                            handle: { type: "string" },
                                            name: { type: "string" },
                                        },
                                        required: ["handle", "name"],
                                    },
                                    path: { type: "string" },
                                    clippingDetected: { type: "boolean" },
                                },
                                required: ["track", "path", "clippingDetected"],
                            },
                        },
                        warnings: { type: "array", items: { type: "string" } },
                    },
                    required: ["project", "directory", "mixingMode", "format", "files", "warnings"],
                },
            },
            annotations: artifactWriteAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const format = params.format;
                if (format === undefined) {
                    throw new TypeError("Parameter \"format\" is required.");
                }
                if (format === null || typeof format !== "object" || Array.isArray(format)) {
                    throw new TypeError("Parameter \"format\" must be an object.");
                }
                const formatInfo = exportFormatInfo(format.type);
                const mixingMode = optionalString(params.mixingMode, "mixingMode") ?? "mixed";
                if (mixingMode !== "mixed" && mixingMode !== "separated" && mixingMode !== "separatedThroughMaster") {
                    throw new TypeError("Parameter \"mixingMode\" must be \"mixed\", \"separated\", or \"separatedThroughMaster\".");
                }

                const directory = fs.createSessionTemporaryDirectory();
                const options = buildMixOptions(params);
                options.mixingMode = mixingMode;
                options.format = format;

                if (mixingMode === "mixed") {
                    options.destination = directory.getFile(`audio.${formatInfo.extension}`, "write");
                    if (params.tracks !== undefined) {
                        options.tracks = resolveTracks(project, params.tracks);
                    }
                } else {
                    const tracks = params.tracks === undefined
                        ? project.document.model.tracks.toArray()
                        : resolveTracks(project, params.tracks);
                    options.outputs = tracks.map((track, index) => {
                        const name = tracks.length === 1 ? "audio" : `audio_${index + 1}`;
                        return {
                            track,
                            destination: directory.getFile(`${name}.${formatInfo.extension}`, "write"),
                        };
                    });
                }

                const result = audio.exportAudio(project, options);
                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    directory: directory.path,
                    mixingMode,
                    format: summarizeFormat(format),
                    files: result.files.map(file => ({
                        track: file.track === null ? null : {
                            handle: file.track.handle,
                            name: file.track.name,
                        },
                        path: file.path,
                        clippingDetected: file.clippingDetected,
                    })),
                    warnings: Array.from(result.warnings),
                };
            },
        },
        {
            name: "get_playback_status",
            description: "Returns the current playback status, project mix sample rate, buffering state, and whether playback is externally controlled.",
            params: [
                projectIdParameter,
            ],
            result: {
                name: "playbackStatus",
                schema: {
                    type: "object",
                    properties: Object.assign({ project: projectRefSchema }, playbackStateProperties),
                    required: playbackStateRequired,
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                return summarizePlaybackState(project, audio.getPlaybackState(project));
            },
        },
        {
            name: "control_playback",
            description: "Controls project playback. \"play\" starts or resumes playback, \"pause\" retains the current playhead position, and \"stop\" uses the project's normal transport stop behavior. Returns the resulting playback status. Requires local playback control, no active recording, and no active document transaction.",
            params: [
                projectIdParameter,
                {
                    name: "action",
                    description: "Playback action to perform.",
                    schema: playbackActionSchema,
                    required: true,
                },
            ],
            result: {
                name: "controlledPlaybackStatus",
                schema: {
                    type: "object",
                    properties: Object.assign({
                        project: projectRefSchema,
                        action: playbackActionSchema,
                    }, playbackStateProperties),
                    required: ["action"].concat(playbackStateRequired),
                },
            },
            annotations: playbackControlAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const action = requireEnum(params.action, "action", playbackActionSchema.enum);
                switch (action) {
                    case "play":
                        audio.play(project);
                        break;
                    case "pause":
                        audio.pause(project);
                        break;
                    case "stop":
                        audio.stop(project);
                        break;
                }
                const state = summarizePlaybackState(project, audio.getPlaybackState(project));
                return {
                    project: state.project,
                    action,
                    status: state.status,
                    sampleRate: state.sampleRate,
                    buffering: state.buffering,
                    externallyControlled: state.externallyControlled,
                };
            },
        },
    ],
});
