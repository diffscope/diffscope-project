// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

const core = require("diffscope:core");
const runtime = require("diffscope:runtime");
const synth = require("diffscope:synth");
const audio = require("diffscope:audio");
const fs = require("diffscope:fs");

const stages = ["pronunciation", "phoneme", "duration", "parameter", "audio"];
const pieceStates = ["idle", "stale", "queued", "awaitingResponse", "streamingQueued", "synthesizing", "ready", "failed"];
const taskStates = ["queued", "awaitingResponse", "streamingQueued", "synthesizing", "succeeded", "failed", "canceled"];
const extractionTypes = ["note", "tempo", "pitch", "separation"];
const maxTick = 2147483647;

const readOnlyAnnotations = {
    readOnlyHint: true,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: false,
};

const queryAnnotations = {
    readOnlyHint: true,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: true,
};

const synthesisAnnotations = {
    readOnlyHint: false,
    destructiveHint: false,
    idempotentHint: false,
    openWorldHint: true,
};

const editAnnotations = {
    readOnlyHint: false,
    destructiveHint: true,
    idempotentHint: false,
    openWorldHint: true,
};

function objectSchema(properties, required = Object.keys(properties)) {
    return { type: "object", properties, required };
}

function parameter(name, description, schema, required = false) {
    return { name, description, schema, required };
}

const stringSchema = { type: "string" };
const nullableStringSchema = { type: ["string", "null"] };
const booleanSchema = { type: "boolean" };
const numberSchema = { type: "number" };
const integerSchema = { type: "integer" };
const countSchema = { type: "integer", minimum: 0 };
const stringListSchema = { type: "array", items: stringSchema };
const targetListSchema = { type: "array", items: stringSchema, minItems: 1, uniqueItems: true };
const stageSchema = { type: "string", enum: stages };
const pieceStateSchema = { type: "string", enum: pieceStates };
const taskStateSchema = { type: "string", enum: taskStates };
const extractionTypeSchema = { type: "string", enum: extractionTypes };
const timeoutSchema = { type: "integer", minimum: 1, maximum: Number.MAX_SAFE_INTEGER };

const projectIdParameter = parameter("projectId", "Optional project ID from `list_projects`. Defaults to the active project.", stringSchema);
const clipHandlesParameter = parameter("clipHandles", "Non-empty list of distinct singing clip handles from `get_project_overview`. Mutually exclusive with pieceIds.", targetListSchema);
const pieceIdsParameter = parameter("pieceIds", "Non-empty list of distinct synthesis piece IDs from `get_synthesis_state`. Mutually exclusive with clipHandles.", targetListSchema);
const pieceIdParameter = parameter("pieceId", "Synthesis piece ID from `get_synthesis_state`.", stringSchema, true);
const singingClipParameter = parameter("clipHandle", "Singing clip handle from `get_project_overview` or `get_selection`.", stringSchema, true);
const audioClipParameter = parameter("clipHandle", "Audio clip handle from `get_project_overview` or `get_selection`.", stringSchema, true);
const serviceIdParameter = parameter("serviceId", "Optional synthesis service ID from `list_synthesis_services`.", stringSchema);
const extractorIdParameter = parameter("extractorId", "Optional extractor ID from `list_audio_extractors`. Defaults to the first available extractor for the operation.", stringSchema);
const extractorServiceParameter = parameter("serviceId", "Optional service ID advertising the specified extractor. Requires extractorId.", stringSchema);
const timeoutParameter = parameter("timeoutMs", "Optional positive timeout in milliseconds.", timeoutSchema);
const waitParameter = parameter("wait", "Whether to wait for completion. Defaults to true.", booleanSchema);
const offsetParameter = parameter("offset", "Optional zero-based offset for pagination. Defaults to 0.", countSchema);
const limitParameter = parameter("limit", "Optional maximum number of entries returned. Defaults to 100.", { type: "integer", minimum: 1 });

const projectRefSchema = objectSchema({
    id: stringSchema,
    displayName: stringSchema,
});

const trackRefSchema = objectSchema({
    handle: stringSchema,
    name: stringSchema,
});

const clipRefSchema = objectSchema({
    handle: stringSchema,
    kind: { type: "string", enum: ["singing", "audio"] },
    name: stringSchema,
    position: integerSchema,
    clipStart: integerSchema,
    clipLength: integerSchema,
});

const pieceSchema = objectSchema({
    id: stringSchema,
    clipHandle: stringSchema,
    clipName: stringSchema,
    trackHandle: nullableStringSchema,
    trackName: nullableStringSchema,
    position: numberSchema,
    length: numberSchema,
    projectStartTick: numberSchema,
    projectEndTick: numberSchema,
    inVisibleRange: booleanSchema,
    state: pieceStateSchema,
    progress: { type: "number", minimum: 0, maximum: 1 },
    currentStage: stageSchema,
    hasAudio: booleanSchema,
    errorMessage: nullableStringSchema,
});

const pieceListSchema = { type: "array", items: pieceSchema };
const targetSchema = objectSchema({
    scope: { type: "string", enum: ["project", "clips", "pieces"] },
    clipHandles: stringListSchema,
    pieceIds: stringListSchema,
});

const serviceSchema = objectSchema({
    id: stringSchema,
    enabled: booleanSchema,
    name: stringSchema,
    baseUrl: stringSchema,
    host: stringSchema,
    port: integerSchema,
    useSsl: booleanSchema,
    endpointPrefix: stringSchema,
    authenticationEnabled: booleanSchema,
    requestTimeoutSeconds: numberSchema,
    retryCount: integerSchema,
    taskConcurrency: integerSchema,
    globalConcurrency: integerSchema,
    healthCheckIntervalSeconds: numberSchema,
    healthStatus: { type: "string", enum: ["disabled", "unknown", "checking", "healthy", "error"] },
    maximumApiVersion: integerSchema,
    selectedApiVersion: integerSchema,
    lastHealthCheck: nullableStringSchema,
    lastMetadataRefresh: nullableStringSchema,
    metadataStale: booleanSchema,
    errorMessage: nullableStringSchema,
    runningTaskCount: countSchema,
    queuedTaskCount: countSchema,
});

const serviceStateSchema = objectSchema({
    refreshing: booleanSchema,
    services: { type: "array", items: serviceSchema },
});

const pipelineSchema = objectSchema({
    serviceId: stringSchema,
    architecture: objectSchema({
        id: stringSchema,
        name: stringSchema,
        managed: booleanSchema,
        serviceIds: stringListSchema,
        parameterIds: stringListSchema,
        defaultExtra: {},
        extraSchema: {},
        configuredExtra: {},
    }),
    group: objectSchema({
        id: stringSchema,
        architectureId: stringSchema,
        serviceId: stringSchema,
        languages: {
            type: "object",
            additionalProperties: objectSchema({
                id: stringSchema,
                name: stringSchema,
                defaultLyric: stringSchema,
                pronunciationMode: { type: "string", enum: ["full", "skip"] },
                phonemeMode: { type: "string", enum: ["full", "tokenOnly", "skip"] },
            }),
        },
        durationMode: { type: "string", enum: ["full", "skip"] },
        parameterPipeline: {
            type: "object",
            additionalProperties: objectSchema({
                type: { type: "string", enum: ["direct", "indirect"] },
                dependsOn: stringListSchema,
                retakeMode: { enum: ["full", "range", null] },
            }),
        },
        audioDependencies: stringListSchema,
        mixable: booleanSchema,
        architectureSpecificInfo: {},
        outputAudio: {},
    }),
    defaultLanguage: stringSchema,
    supportedParameters: stringListSchema,
    predictableParameters: stringListSchema,
});

const extractorSchema = objectSchema({
    type: extractionTypeSchema,
    id: stringSchema,
    name: stringSchema,
    serviceId: stringSchema,
    serviceName: stringSchema,
    inputAudio: objectSchema({
        preferredSampleRate: numberSchema,
        preferredChannelCount: { type: ["integer", "null"] },
        acceptableFormats: stringListSchema,
        acceptableSchemes: stringListSchema,
        acceptableSampleRates: { type: "array", items: numberSchema },
        acceptableChannelCounts: { type: "array", items: integerSchema },
        maxDurationSeconds: { type: ["number", "null"] },
    }),
    tracks: stringListSchema,
}, ["type", "id", "name", "serviceId", "serviceName", "inputAudio"]);

const tempoPlanOptionsSchema = objectSchema({
    variable: { type: "boolean", description: "Fit variable tempi. Defaults to false." },
    automatic: { type: "boolean", description: "Estimate fixed BPM automatically. Defaults to true." },
    automaticReference: { type: "boolean", description: "Choose the alignment reference automatically. Defaults to true." },
    moveAudio: { type: "boolean", description: "Shift the clip position if needed. Defaults to true." },
    bpm: { type: "number", minimum: 10, maximum: 1000, description: "Fixed BPM when variable and automatic are false. Defaults to 120." },
    smoothing: { type: "number", minimum: 0, maximum: 100, description: "Smoothing factor for variable tempo fitting. Defaults to 75." },
    minimumSegmentBeats: { type: "integer", minimum: 1, maximum: 64, description: "Minimum beats per variable tempo segment. Defaults to 4." },
    referenceBeat: { type: "integer", minimum: 0, description: "Zero-based reference beat index when automaticReference is false. Defaults to 0." },
    referenceTick: { type: "integer", minimum: 0, maximum: maxTick, description: "Reference project tick when automaticReference is false. Defaults to 0." },
}, []);

const tempoPlanSchema = objectSchema({
    valid: booleanSchema,
    error: nullableStringSchema,
    canKeepAudioPosition: booleanSchema,
    keepAudioPositionError: nullableStringSchema,
    tempi: {
        type: "array",
        items: objectSchema({
            position: integerSchema,
            value: numberSchema,
        }),
    },
    beatTicks: { type: "array", items: integerSchema },
    referenceTick: integerSchema,
    begin: integerSchema,
    end: integerSchema,
    clipPosition: integerSchema,
    clipStart: integerSchema,
    clipLength: integerSchema,
    clipContentLength: integerSchema,
    fittedCount: countSchema,
    moveAudio: booleanSchema,
    bpm: numberSchema,
    maxErrorMilliseconds: numberSchema,
    audioShiftMilliseconds: numberSchema,
});

const singleSingerSchema = objectSchema({
    kind: { const: "single" },
    id: stringSchema,
    extra: {},
    workspace: { type: "object" },
}, ["kind", "id"]);

const mixedSingerSchema = objectSchema({
    kind: { const: "mixed" },
    ratio: { type: "array", items: numberSchema, description: "Weights of all child singers except the last, following the DSPX singer ratio constraints." },
    singers: {
        type: "array",
        items: { type: "object", description: "Nested single or mixed SingerInit with an explicit kind." },
    },
    extra: {},
    workspace: { type: "object" },
}, ["kind"]);

const otherSingerSourceSchema = {
    oneOf: [
        { const: "current" },
        objectSchema({
            category: { type: "string", description: "Singer architecture ID, as used in Sources.category." },
            singers: { type: "array", minItems: 1, items: { oneOf: [singleSingerSchema, mixedSingerSchema] } },
        }),
    ],
};

const otherSingersPlanSchema = objectSchema({
    pronunciation: otherSingerSourceSchema,
    phoneme: otherSingerSourceSchema,
    duration: otherSingerSourceSchema,
    parameters: {
        type: "array",
        items: objectSchema({
            targetParameterId: stringSchema,
            source: otherSingerSourceSchema,
            sourceParameterId: { type: "string", description: "Predictable parameter ID on the prediction source. Defaults to targetParameterId." },
        }, ["targetParameterId", "source"]),
    },
    readCache: booleanSchema,
    writeCache: booleanSchema,
    timeoutMs: timeoutSchema,
}, []);

const otherSingersPlanParameter = parameter("plan", "Prediction sources for pronunciation, phonemes, duration and parameter mappings. Use current for the clip's own singer or an explicit singer tree. Omitted stages are skipped.", otherSingersPlanSchema, true);

const taskSchema = objectSchema({
    id: stringSchema,
    type: stageSchema,
    state: taskStateSchema,
    active: booleanSchema,
    queued: booleanSchema,
    finished: booleanSchema,
    progress: { type: "number", minimum: 0, maximum: 1 },
    displayName: stringSchema,
    serviceInstanceId: nullableStringSchema,
    serviceInstanceName: nullableStringSchema,
    priority: integerSchema,
    createdAt: stringSchema,
    startedAt: nullableStringSchema,
    finishedAt: nullableStringSchema,
    errorMessage: nullableStringSchema,
    errorPayload: {},
    hasDiagnostics: booleanSchema,
});

const exchangeSchema = objectSchema({
    requestId: stringSchema,
    serviceInstanceId: stringSchema,
    method: stringSchema,
    url: stringSchema,
    attempt: integerSchema,
    statusCode: integerSchema,
    networkErrorCode: integerSchema,
    startedAt: nullableStringSchema,
    finishedAt: nullableStringSchema,
    errorMessage: stringSchema,
    requestBody: stringSchema,
    responseBody: stringSchema,
}, ["requestId", "serviceInstanceId", "method", "url", "attempt", "statusCode", "networkErrorCode", "startedAt", "finishedAt", "errorMessage"]);

const localServerStatusSchema = objectSchema({
    running: booleanSchema,
    canStart: booleanSchema,
    canStop: booleanSchema,
    canRestart: booleanSchema,
    packageOperationActive: booleanSchema,
    statusText: stringSchema,
    host: stringSchema,
    port: integerSchema,
    autoStart: booleanSchema,
    logLevel: stringSchema,
    useDefaultDevice: booleanSchema,
    executionProvider: stringSchema,
    deviceId: stringSchema,
    lastErrorMessage: nullableStringSchema,
});

function requireObject(value, name) {
    if (value === null || typeof value !== "object" || Array.isArray(value)) {
        throw new TypeError(`${name} must be an object.`);
    }
    return value;
}

function requireParamsObject(params) {
    if (params === undefined || params === null) {
        return {};
    }
    return requireObject(params, "Method parameters");
}

function requireString(value, name) {
    if (typeof value !== "string") {
        throw new TypeError(`Parameter "${name}" must be a string.`);
    }
    return value;
}

function optionalString(value, name) {
    return value === undefined ? undefined : requireString(value, name);
}

function requireBoolean(value, name) {
    if (typeof value !== "boolean") {
        throw new TypeError(`Parameter "${name}" must be a boolean.`);
    }
    return value;
}

function optionalBoolean(value, defaultValue, name) {
    return value === undefined ? defaultValue : requireBoolean(value, name);
}

function requireNumber(value, name, minimum, maximum) {
    if (typeof value !== "number") {
        throw new TypeError(`Parameter "${name}" must be a number.`);
    }
    if (!Number.isFinite(value) || value < minimum || value > maximum) {
        throw new RangeError(`Parameter "${name}" must be from ${minimum} through ${maximum}.`);
    }
    return value;
}

function requireInteger(value, name, minimum, maximum = Number.MAX_SAFE_INTEGER) {
    if (typeof value !== "number") {
        throw new TypeError(`Parameter "${name}" must be an integer.`);
    }
    if (!Number.isSafeInteger(value) || value < minimum || value > maximum) {
        throw new RangeError(`Parameter "${name}" must be an integer from ${minimum} through ${maximum}.`);
    }
    return value;
}

function optionalInteger(value, name, minimum, maximum = Number.MAX_SAFE_INTEGER) {
    return value === undefined ? undefined : requireInteger(value, name, minimum, maximum);
}

function requireEnum(value, name, values) {
    if (!values.includes(value)) {
        throw new TypeError(`Parameter "${name}" must be one of ${values.join(", ")}.`);
    }
    return value;
}

function requireArray(value, name) {
    if (!Array.isArray(value)) {
        throw new TypeError(`Parameter "${name}" must be an array.`);
    }
    return value;
}

function requireTargetIds(value, name) {
    const ids = requireArray(value, name).map(id => requireString(id, name));
    if (ids.length === 0 || new Set(ids).size !== ids.length) {
        throw new RangeError(`Parameter "${name}" must be non-empty and contain distinct entries.`);
    }
    return ids;
}

function optionalEnumList(value, name, values) {
    if (value === undefined) {
        return undefined;
    }
    const list = requireArray(value, name).map(item => requireEnum(item, name, values));
    if (new Set(list).size !== list.length) {
        throw new RangeError(`Parameter "${name}" must contain distinct entries.`);
    }
    return list;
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

function resolveClip(project, handle, kind) {
    let entity = null;
    try {
        entity = project.document.model.findEntity(handle);
    } catch (error) {
        if (error instanceof RangeError) {
            throw new runtime.MethodLogicError(`No clip matches handle "${handle}".`);
        }
        throw error;
    }
    if (entity === null) {
        throw new runtime.MethodLogicError(`No clip matches handle "${handle}".`);
    }
    if (entity.entityType !== "clip" || entity.kind !== kind) {
        throw new runtime.MethodLogicError(`Entity "${handle}" is not a ${kind} clip.`);
    }
    return entity;
}

function resolvePiece(synthesis, id) {
    const piece = synthesis.getPiece(id);
    if (piece === null) {
        throw new runtime.MethodLogicError(`No synthesis piece matches id "${id}" in this project.`);
    }
    return piece;
}

function resolveTarget(project, synthesis, params, required = false) {
    if (params.clipHandles !== undefined && params.pieceIds !== undefined) {
        throw new TypeError("Parameters \"clipHandles\" and \"pieceIds\" are mutually exclusive.");
    }
    if (params.clipHandles !== undefined) {
        const handles = requireTargetIds(params.clipHandles, "clipHandles");
        return { clips: handles.map(handle => resolveClip(project, handle, "singing")) };
    }
    if (params.pieceIds !== undefined) {
        const ids = requireTargetIds(params.pieceIds, "pieceIds");
        for (const id of ids) {
            resolvePiece(synthesis, id);
        }
        return { pieces: ids };
    }
    if (required) {
        throw new TypeError("Specify either \"clipHandles\" or \"pieceIds\".");
    }
    return {};
}

function summarizeTarget(target) {
    return {
        scope: target.clips !== undefined ? "clips" : target.pieces !== undefined ? "pieces" : "project",
        clipHandles: target.clips !== undefined ? target.clips.map(clip => clip.handle) : [],
        pieceIds: target.pieces !== undefined ? target.pieces : [],
    };
}

function summarizeProject(project) {
    return { id: project.id, displayName: project.displayName };
}

function summarizeTrack(track) {
    return { handle: track.handle, name: track.name };
}

function summarizeClip(clip) {
    return {
        handle: clip.handle,
        kind: clip.kind,
        name: clip.name,
        position: clip.position,
        clipStart: clip.clipStart,
        clipLength: clip.clipLength,
    };
}

function summarizePiece(piece) {
    const clip = piece.clip;
    const track = clip.clipSequence !== null ? clip.clipSequence.track : null;
    const projectStartTick = clip.start + piece.position;
    return {
        id: piece.id,
        clipHandle: clip.handle,
        clipName: clip.name,
        trackHandle: track !== null ? track.handle : null,
        trackName: track !== null ? track.name : null,
        position: piece.position,
        length: piece.length,
        projectStartTick,
        projectEndTick: projectStartTick + piece.length,
        inVisibleRange: piece.inVisibleRange,
        state: piece.state,
        progress: piece.progress,
        currentStage: piece.currentStage,
        hasAudio: piece.hasAudio,
        errorMessage: piece.errorMessage,
    };
}

function getTargetPieces(synthesis, target) {
    const pieces = Array.from(synthesis.getPieces());
    if (target.clips !== undefined) {
        const handles = new Set(target.clips.map(clip => clip.handle));
        return pieces.filter(piece => handles.has(piece.clip.handle));
    }
    if (target.pieces !== undefined) {
        const ids = new Set(target.pieces);
        return pieces.filter(piece => ids.has(piece.id));
    }
    return pieces;
}

function paginate(entries, params) {
    const offset = optionalInteger(params.offset, "offset", 0) ?? 0;
    const limit = optionalInteger(params.limit, "limit", 1) ?? 100;
    const items = entries.slice(offset, offset + limit);
    return { offset, limit, totalCount: entries.length, truncated: offset + items.length < entries.length, items };
}

function buildExtractionOptions(params) {
    const extractorId = optionalString(params.extractorId, "extractorId");
    const serviceId = optionalString(params.serviceId, "serviceId");
    const timeoutMs = optionalInteger(params.timeoutMs, "timeoutMs", 1);
    const options = {};
    if (timeoutMs !== undefined) {
        options.timeoutMs = timeoutMs;
    }
    if (extractorId !== undefined) {
        options.extractor = { extractorId };
        if (serviceId !== undefined) {
            options.extractor.serviceId = serviceId;
        }
    } else if (serviceId !== undefined) {
        throw new TypeError("Parameter \"serviceId\" requires \"extractorId\".");
    }
    return options;
}

function buildWaitControlOptions(params) {
    const options = { wait: optionalBoolean(params.wait, true, "wait") };
    const timeoutMs = optionalInteger(params.timeoutMs, "timeoutMs", 1);
    if (timeoutMs !== undefined) {
        options.timeoutMs = timeoutMs;
    }
    return options;
}

function buildTempoPlanOptions(value) {
    const options = value === undefined ? {} : requireObject(value, 'Parameter "options"');
    for (const name of ["variable", "automatic", "automaticReference", "moveAudio"]) {
        if (options[name] !== undefined) {
            requireBoolean(options[name], `options.${name}`);
        }
    }
    if (options.bpm !== undefined) {
        requireNumber(options.bpm, "options.bpm", 10, 1000);
    }
    if (options.smoothing !== undefined) {
        requireNumber(options.smoothing, "options.smoothing", 0, 100);
    }
    optionalInteger(options.minimumSegmentBeats, "options.minimumSegmentBeats", 1, 64);
    optionalInteger(options.referenceBeat, "options.referenceBeat", 0);
    optionalInteger(options.referenceTick, "options.referenceTick", 0, maxTick);
    return options;
}

function resolveOutputDirectory(path) {
    if (!fs.isAbsolute(path)) {
        throw new RangeError("Parameter \"directory\" must be an absolute directory path.");
    }
    try {
        return fs.getDirectory(path, { access: "write" });
    } catch (error) {
        if (!(error instanceof fs.PermissionDeniedError)) {
            throw error;
        }
    }
    const pathPattern = fs.normalize(path).replace(/[\[\]*?]/g, character => `[${character}]`);
    if (!fs.requestPermission({ pathPattern, access: "write", reason: "Write separated audio tracks to the output directory." })) {
        throw new runtime.MethodLogicError("Write access to the output directory was denied.");
    }
    return fs.getDirectory(path, { access: "write" });
}

function summarizeExchange(exchange, includeBodies) {
    const result = {
        requestId: exchange.requestId,
        serviceInstanceId: exchange.serviceInstanceId,
        method: exchange.method,
        url: exchange.url,
        attempt: exchange.attempt,
        statusCode: exchange.statusCode,
        networkErrorCode: exchange.networkErrorCode,
        startedAt: exchange.startedAt,
        finishedAt: exchange.finishedAt,
        errorMessage: exchange.errorMessage,
    };
    if (includeBodies) {
        result.requestBody = exchange.requestBody;
        result.responseBody = exchange.responseBody;
    }
    return result;
}

module.exports = defineScript({
    id: "org.diffscope.synth-mcp-helpers",
    name: "Synth MCP Helpers",
    version: "1.0.0",
    description: "Provides project synthesis control, audio extraction, service inspection, and synthesis diagnostics for DiffScope projects.",
    actions: [],
    methods: [
        {
            name: "get_synthesis_state",
            description: "Returns project synthesis piece states, progress, pipeline stages, audio availability, and errors. Optionally filters by singing clip handles, piece IDs, states, and visibility. Piece positions and lengths are clip-local ticks and projectStartTick and projectEndTick are project ticks. Coordinates may be fractional.",
            params: [
                projectIdParameter,
                clipHandlesParameter,
                pieceIdsParameter,
                parameter("states", "Optional list of distinct synthesis piece states to include.", { type: "array", items: pieceStateSchema, uniqueItems: true }),
                parameter("includeOutOfRange", "Whether to include pieces outside the visible clip interval. Defaults to true.", booleanSchema),
                offsetParameter,
                limitParameter,
            ],
            result: {
                name: "synthesisState",
                schema: objectSchema({
                    project: projectRefSchema,
                    synthesizingPieceCount: countSchema,
                    queuedPieceCount: countSchema,
                    offset: countSchema,
                    limit: countSchema,
                    totalCount: countSchema,
                    truncated: booleanSchema,
                    pieces: pieceListSchema,
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const target = resolveTarget(project, synthesis, params);
                const states = optionalEnumList(params.states, "states", pieceStates);
                const includeOutOfRange = optionalBoolean(params.includeOutOfRange, true, "includeOutOfRange");
                let pieces = getTargetPieces(synthesis, target);
                if (!includeOutOfRange) {
                    pieces = pieces.filter(piece => piece.inVisibleRange);
                }
                if (states !== undefined) {
                    pieces = pieces.filter(piece => states.includes(piece.state));
                }
                const page = paginate(pieces, params);

                return {
                    project: summarizeProject(project),
                    synthesizingPieceCount: synthesis.synthesizingPieceCount,
                    queuedPieceCount: synthesis.queuedPieceCount,
                    offset: page.offset,
                    limit: page.limit,
                    totalCount: page.totalCount,
                    truncated: page.truncated,
                    pieces: page.items.map(summarizePiece),
                };
            },
        },
        {
            name: "wait_for_synthesis",
            description: "Synchronizes committed project edits and waits for all targeted visible-range synthesis pieces to complete a pipeline stage or settle. Defaults to the entire project and the audio stage. Use an earlier stage to wait for generated pronunciation, phonemes, duration or parameters before inspecting or editing their values. Returns completed, timedOut and failedPieces.",
            params: [
                projectIdParameter,
                clipHandlesParameter,
                pieceIdsParameter,
                parameter("untilStage", "Pipeline stage to wait for. Defaults to audio. Skipped stages count as satisfied when the pipeline advances past them.", stageSchema),
                timeoutParameter,
                parameter("throwOnFailure", "Whether to throw if any targeted piece fails. Defaults to false, which returns failure details.", booleanSchema),
            ],
            result: {
                name: "waitResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    untilStage: stageSchema,
                    completed: booleanSchema,
                    timedOut: booleanSchema,
                    pieces: pieceListSchema,
                    failedPieces: pieceListSchema,
                }),
            },
            annotations: synthesisAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const options = resolveTarget(project, synthesis, params);
                options.untilStage = params.untilStage === undefined ? "audio" : requireEnum(params.untilStage, "untilStage", stages);
                options.throwOnFailure = optionalBoolean(params.throwOnFailure, false, "throwOnFailure");
                const timeoutMs = optionalInteger(params.timeoutMs, "timeoutMs", 1);
                if (timeoutMs !== undefined) {
                    options.timeoutMs = timeoutMs;
                }
                const result = synthesis.waitForSynthesis(options);

                return {
                    project: summarizeProject(project),
                    untilStage: options.untilStage,
                    completed: result.completed,
                    timedOut: result.timedOut,
                    pieces: result.pieces.map(summarizePiece),
                    failedPieces: result.failedPieces.map(summarizePiece),
                };
            },
        },
        {
            name: "resynthesize",
            description: "Schedules cascading resynthesis for a project, specified singing clips, or specified synthesis pieces. The operation starts at fromStage and returns after scheduling. Call `wait_for_synthesis` to wait for the generated results. Defaults to the entire project and the pronunciation stage.",
            params: [
                projectIdParameter,
                clipHandlesParameter,
                pieceIdsParameter,
                parameter("fromStage", "Pipeline stage from which to start cascading resynthesis. Defaults to pronunciation.", stageSchema),
                parameter("readCache", "Whether to reuse cached synthesis results. Defaults to true.", booleanSchema),
                parameter("writeCache", "Whether to store generated results in the synthesis cache. Defaults to true.", booleanSchema),
            ],
            result: {
                name: "resynthesisResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    target: targetSchema,
                    fromStage: stageSchema,
                    readCache: booleanSchema,
                    writeCache: booleanSchema,
                    synthesizingPieceCount: countSchema,
                    queuedPieceCount: countSchema,
                }),
            },
            annotations: synthesisAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const target = resolveTarget(project, synthesis, params);
                const targetSummary = summarizeTarget(target);
                const options = {
                    fromStage: params.fromStage === undefined ? "pronunciation" : requireEnum(params.fromStage, "fromStage", stages),
                    readCache: optionalBoolean(params.readCache, true, "readCache"),
                    writeCache: optionalBoolean(params.writeCache, true, "writeCache"),
                };
                if (target.clips !== undefined) {
                    for (const clip of target.clips) {
                        synthesis.resynthesizeClip(clip, options);
                    }
                } else if (target.pieces !== undefined) {
                    for (const pieceId of target.pieces) {
                        synthesis.resynthesizePiece(pieceId, options);
                    }
                } else {
                    synthesis.resynthesize(options);
                }

                return {
                    project: summarizeProject(project),
                    target: targetSummary,
                    fromStage: options.fromStage,
                    readCache: options.readCache,
                    writeCache: options.writeCache,
                    synthesizingPieceCount: synthesis.synthesizingPieceCount,
                    queuedPieceCount: synthesis.queuedPieceCount,
                };
            },
        },
        {
            name: "cancel_synthesis",
            description: "Cancels synthesis for specified singing clips or pieces, or all pending and active synthesis in the project if both target lists are omitted. For individual pieces, currentTaskOnly can cancel only the active task.",
            params: [
                projectIdParameter,
                clipHandlesParameter,
                pieceIdsParameter,
                parameter("currentTaskOnly", "Whether to cancel only the active task for each targeted piece. Requires pieceIds if true. Defaults to false.", booleanSchema),
            ],
            result: {
                name: "cancelResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    target: targetSchema,
                    canceledTargetCount: { type: ["integer", "null"], description: "Number of specified clips or pieces whose work was canceled. Null for project-wide cancellation." },
                    synthesizingPieceCount: countSchema,
                    queuedPieceCount: countSchema,
                }),
            },
            annotations: synthesisAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const target = resolveTarget(project, synthesis, params);
                const targetSummary = summarizeTarget(target);
                const currentTaskOnly = optionalBoolean(params.currentTaskOnly, false, "currentTaskOnly");
                if (currentTaskOnly && target.pieces === undefined) {
                    throw new TypeError("Parameter \"currentTaskOnly\" requires \"pieceIds\" when true.");
                }
                let canceledTargetCount = 0;
                if (target.clips !== undefined) {
                    for (const clip of target.clips) {
                        if (synthesis.cancelClip(clip)) {
                            ++canceledTargetCount;
                        }
                    }
                } else if (target.pieces !== undefined) {
                    for (const pieceId of target.pieces) {
                        if (synthesis.cancelPiece(pieceId, { currentTaskOnly })) {
                            ++canceledTargetCount;
                        }
                    }
                } else {
                    synthesis.cancelAll();
                    canceledTargetCount = null;
                }

                return {
                    project: summarizeProject(project),
                    target: targetSummary,
                    canceledTargetCount,
                    synthesizingPieceCount: synthesis.synthesizingPieceCount,
                    queuedPieceCount: synthesis.queuedPieceCount,
                };
            },
        },
        {
            name: "list_audio_extractors",
            description: "Lists available note, tempo, pitch, and audio separation extractors advertised by enabled synthesis services, including their input audio capabilities and the ordered stem names of separation extractors.",
            params: [
                parameter("type", "Optional extraction type. Defaults to all types.", extractionTypeSchema),
                serviceIdParameter,
                timeoutParameter,
            ],
            result: {
                name: "extractors",
                schema: objectSchema({ extractors: { type: "array", items: extractorSchema } }),
            },
            annotations: queryAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const type = params.type === undefined ? undefined : requireEnum(params.type, "type", extractionTypes);
                const serviceId = optionalString(params.serviceId, "serviceId");
                const timeoutMs = optionalInteger(params.timeoutMs, "timeoutMs", 1);
                const options = {};
                if (serviceId !== undefined) {
                    options.serviceId = serviceId;
                }
                if (timeoutMs !== undefined) {
                    options.timeoutMs = timeoutMs;
                }
                const extractors = type === undefined ? synth.extraction.getExtractors(options) : synth.extraction.getExtractors(type, options);
                return { extractors };
            },
        },
        {
            name: "extract_notes_to_track",
            description: "Extracts the melody notes of an audio clip's visible range and inserts a singing track and clip in one undo step. Returns the new track and clip handles and the number of extracted notes. Use `get_clip_notes` to inspect the resulting notes.",
            params: [projectIdParameter, audioClipParameter, extractorIdParameter, extractorServiceParameter, timeoutParameter],
            result: {
                name: "noteExtractionResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    sourceClipHandle: stringSchema,
                    track: trackRefSchema,
                    clip: clipRefSchema,
                    extractor: extractorSchema,
                    extractedNoteCount: countSchema,
                }),
            },
            annotations: synthesisAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const clip = resolveClip(project, requireString(params.clipHandle, "clipHandle"), "audio");
                const result = synth.extraction.extractNotesToTrack(clip, buildExtractionOptions(params));

                return {
                    project: summarizeProject(project),
                    sourceClipHandle: clip.handle,
                    track: summarizeTrack(result.track),
                    clip: summarizeClip(result.clip),
                    extractor: result.result.extractor,
                    extractedNoteCount: result.result.notes.length,
                };
            },
        },
        {
            name: "extract_pitch_to_track",
            description: "Extracts a continuous pitch curve from the visible range of an audio clip and inserts a singing track with edited pitch in one undo step. Returns the new track and clip handles and a compact summary of the pitch samples.",
            params: [projectIdParameter, audioClipParameter, extractorIdParameter, extractorServiceParameter, timeoutParameter],
            result: {
                name: "pitchExtractionResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    sourceClipHandle: stringSchema,
                    track: trackRefSchema,
                    clip: clipRefSchema,
                    extractor: extractorSchema,
                    sampleRate: numberSchema,
                    segmentCount: countSchema,
                    sampleCount: countSchema,
                }),
            },
            annotations: synthesisAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const clip = resolveClip(project, requireString(params.clipHandle, "clipHandle"), "audio");
                const result = synth.extraction.extractPitchToTrack(clip, buildExtractionOptions(params));
                const pitch = result.result;

                return {
                    project: summarizeProject(project),
                    sourceClipHandle: clip.handle,
                    track: summarizeTrack(result.track),
                    clip: summarizeClip(result.clip),
                    extractor: pitch.extractor,
                    sampleRate: pitch.sampleRate,
                    segmentCount: pitch.segments.length,
                    sampleCount: pitch.segments.reduce((count, segment) => count + segment.cents.length, 0),
                };
            },
        },
        {
            name: "preview_tempo_plan",
            description: "Extracts beats from the visible range of an audio clip and computes a tempo-map and clip-alignment plan without editing the project. Returns the complete plan, including tempo points, aligned beat ticks, fitted count, BPM, timing error and proposed audio shift. Pass the returned plan and the same clip handle to `apply_tempo_plan` to apply it.",
            params: [
                projectIdParameter,
                audioClipParameter,
                extractorIdParameter,
                extractorServiceParameter,
                timeoutParameter,
                parameter("options", "Optional tempo fitting and alignment settings. Defaults to automatic fixed BPM and automatic reference selection with audio position adjustment.", tempoPlanOptionsSchema),
            ],
            result: {
                name: "tempoPlanPreview",
                schema: objectSchema({
                    project: projectRefSchema,
                    clipHandle: stringSchema,
                    extractor: extractorSchema,
                    beatCount: countSchema,
                    downbeatCount: countSchema,
                    plan: tempoPlanSchema,
                }),
            },
            annotations: queryAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const clip = resolveClip(project, requireString(params.clipHandle, "clipHandle"), "audio");
                const options = buildTempoPlanOptions(params.options);
                const extractionOptions = buildExtractionOptions(params);
                const readLock = project.document.mustAcquireReadLock();
                try {
                    const result = synth.extraction.extractTempo(clip, extractionOptions);
                    const plan = synth.extraction.planTempo(clip, result.beats, options);

                    return {
                        project: summarizeProject(project),
                        clipHandle: clip.handle,
                        extractor: result.extractor,
                        beatCount: result.beats.length,
                        downbeatCount: result.beats.filter(beat => beat.downbeat).length,
                        plan,
                    };
                } finally {
                    readLock.release();
                }
            },
        },
        {
            name: "apply_tempo_plan",
            description: "Applies a valid tempo-map and clip-alignment plan returned by `preview_tempo_plan` to the same audio clip in one undo step. Replaces the planned tempo interval and adjusts the clip according to the plan. Returns whether the document changed.",
            params: [
                projectIdParameter,
                audioClipParameter,
                parameter("plan", "Complete TempoPlan returned by `preview_tempo_plan`.", tempoPlanSchema, true),
            ],
            result: {
                name: "tempoPlanResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    clip: clipRefSchema,
                    changed: booleanSchema,
                }),
            },
            annotations: Object.assign({}, editAnnotations, { openWorldHint: false }),
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const clip = resolveClip(project, requireString(params.clipHandle, "clipHandle"), "audio");
                const plan = requireObject(params.plan, 'Parameter "plan"');
                const changed = synth.extraction.applyTempoPlan(clip, plan);

                return {
                    project: summarizeProject(project),
                    clip: summarizeClip(clip),
                    changed,
                };
            },
        },
        {
            name: "separate_audio_to_tracks",
            description: "Separates the visible range of an audio clip and inserts the routed outputs as audio tracks and clips in one undo step. Defaults to embedded lossless audio. Can also write linked WAV files to an authorized output directory. Discover ordered stem names with `list_audio_extractors` before specifying output routes.",
            params: [
                projectIdParameter,
                audioClipParameter,
                extractorIdParameter,
                extractorServiceParameter,
                timeoutParameter,
                parameter("outputTrackCount", "Number of output tracks. Defaults to the extractor's stem count.", { type: "integer", minimum: 1 }),
                parameter("outputRoutes", "One output index per stem in extractor order. Use -1 to omit a stem or the same output index to combine stems. Every output track must receive at least one stem.", { type: "array", items: { type: "integer", minimum: -1 } }),
                parameter("outputMode", "Use embed for embedded audio or linkToFile for linked WAV files. Defaults to embed.", { type: "string", enum: ["embed", "linkToFile"] }),
                parameter("directory", "Absolute existing output directory for linkToFile mode. Requires file-system write permission.", stringSchema),
                parameter("overwrite", "Whether to replace existing output WAV files in linkToFile mode. Defaults to false.", booleanSchema),
                parameter("compression", "Embedded audio compression. Defaults to lossless.", { type: "string", enum: ["lossless", "lossy"] }),
                parameter("allowDowngrade", "Whether lossy embedded audio may replace existing shared lossless audio. Defaults to false.", booleanSchema),
            ],
            result: {
                name: "separationResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    sourceClipHandle: stringSchema,
                    extractor: extractorSchema,
                    outputMode: { type: "string", enum: ["embed", "linkToFile"] },
                    outputs: {
                        type: "array",
                        items: objectSchema({
                            name: stringSchema,
                            track: trackRefSchema,
                            clip: clipRefSchema,
                            path: nullableStringSchema,
                        }),
                    },
                }),
            },
            annotations: editAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const clip = resolveClip(project, requireString(params.clipHandle, "clipHandle"), "audio");
                const options = buildExtractionOptions(params);
                options.outputMode = params.outputMode === undefined ? "embed" : requireEnum(params.outputMode, "outputMode", ["embed", "linkToFile"]);
                const outputTrackCount = optionalInteger(params.outputTrackCount, "outputTrackCount", 1);
                if (outputTrackCount !== undefined) {
                    options.outputTrackCount = outputTrackCount;
                }
                if (params.outputRoutes !== undefined) {
                    options.outputRoutes = requireArray(params.outputRoutes, "outputRoutes").map(route => requireInteger(route, "outputRoutes", -1));
                }
                if (options.outputMode === "linkToFile") {
                    if (params.compression !== undefined || params.allowDowngrade !== undefined) {
                        throw new TypeError("Parameters \"compression\" and \"allowDowngrade\" require embed mode.");
                    }
                    options.overwrite = optionalBoolean(params.overwrite, false, "overwrite");
                    options.directory = resolveOutputDirectory(requireString(params.directory, "directory"));
                } else {
                    if (params.directory !== undefined || params.overwrite !== undefined) {
                        throw new TypeError("Parameters \"directory\" and \"overwrite\" require linkToFile mode.");
                    }
                    options.compression = params.compression === undefined ? "lossless" : requireEnum(params.compression, "compression", ["lossless", "lossy"]);
                    options.allowDowngrade = optionalBoolean(params.allowDowngrade, false, "allowDowngrade");
                }
                const result = synth.extraction.separateAudioToTracks(clip, options);

                return {
                    project: summarizeProject(project),
                    sourceClipHandle: clip.handle,
                    extractor: result.extractor,
                    outputMode: options.outputMode,
                    outputs: result.outputs.map(output => ({
                        name: output.name,
                        track: summarizeTrack(output.track),
                        clip: summarizeClip(output.clip),
                        path: output.path,
                    })),
                };
            },
        },
        {
            name: "list_synthesis_services",
            description: "Lists configured synthesis services in priority order, including health, metadata freshness, connection errors, API versions, and running and queued task counts. Credentials and custom headers are excluded.",
            params: [],
            result: {
                name: "serviceState",
                schema: serviceStateSchema,
            },
            annotations: readOnlyAnnotations,
            execute() {
                return {
                    refreshing: synth.services.refreshing,
                    services: synth.services.getServices(),
                };
            },
        },
        {
            name: "get_synthesis_pipeline",
            description: "Resolves the actual DSSP synthesis pipeline for a singing clip, including its selected service, architecture, group, language modes, duration mode, parameter dependencies and predictable parameters. Returns null as the pipeline if the clip is unsupported.",
            params: [projectIdParameter, singingClipParameter],
            result: {
                name: "pipelineResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    clip: clipRefSchema,
                    pipeline: { anyOf: [pipelineSchema, { type: "null" }] },
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const clip = resolveClip(project, requireString(params.clipHandle, "clipHandle"), "singing");
                return {
                    project: summarizeProject(project),
                    clip: summarizeClip(clip),
                    pipeline: synth.services.resolvePipeline(clip),
                };
            },
        },
        {
            name: "refresh_synthesis_services",
            description: "Refreshes the health and metadata of all enabled synthesis services. Use after changes to the service or singer availability and to recheck service errors.",
            params: [waitParameter, timeoutParameter],
            result: {
                name: "serviceState",
                schema: serviceStateSchema,
            },
            annotations: synthesisAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const services = synth.services.refresh(buildWaitControlOptions(params));
                return {
                    refreshing: synth.services.refreshing,
                    services,
                };
            },
        },
        {
            name: "preview_resynthesize_with_other_singers",
            description: "Validates a cross-singer prediction plan for specified singing clips or synthesis pieces without running inference or editing the document. Returns runnable pieces, warnings, skipped predictions, parameter fallbacks, and counts of edited pronunciation, phoneme and parameter data that would be replaced. Specify exactly one of clipHandles and pieceIds.",
            params: [projectIdParameter, clipHandlesParameter, pieceIdsParameter, otherSingersPlanParameter],
            result: {
                name: "otherSingersPreview",
                schema: objectSchema({
                    project: projectRefSchema,
                    ready: booleanSchema,
                    error: nullableStringSchema,
                    warnings: stringListSchema,
                    pieces: pieceListSchema,
                    skippedPronunciationNoteCount: countSchema,
                    skippedPhonemeNoteCount: countSchema,
                    replacedEditedPronunciationNoteCount: countSchema,
                    replacedEditedPhonemeNoteCount: countSchema,
                    replacedEditedParameters: stringListSchema,
                    fallbackParameters: stringListSchema,
                    skippedParameters: stringListSchema,
                    automaticDuration: booleanSchema,
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const target = resolveTarget(project, synthesis, params, true);
                const plan = requireObject(params.plan, 'Parameter "plan"');
                const result = synthesis.previewResynthesizeWithOtherSingers(target, plan);

                return {
                    project: summarizeProject(project),
                    ready: result.ready,
                    error: result.error,
                    warnings: result.warnings,
                    pieces: result.pieces.map(summarizePiece),
                    skippedPronunciationNoteCount: result.skippedPronunciationNoteCount,
                    skippedPhonemeNoteCount: result.skippedPhonemeNoteCount,
                    replacedEditedPronunciationNoteCount: result.replacedEditedPronunciationNoteCount,
                    replacedEditedPhonemeNoteCount: result.replacedEditedPhonemeNoteCount,
                    replacedEditedParameters: result.replacedEditedParameters,
                    fallbackParameters: result.fallbackParameters,
                    skippedParameters: result.skippedParameters,
                    automaticDuration: result.automaticDuration,
                };
            },
        },
        {
            name: "resynthesize_with_other_singers",
            description: "Runs cross-singer pronunciation, phoneme, duration or parameter prediction for specified singing clips or synthesis pieces, commits predictions to the edited layer in one undo step and schedules downstream audio synthesis. Use `preview_resynthesize_with_other_singers` to inspect the plan before running it. Specify exactly one of clipHandles and pieceIds.",
            params: [projectIdParameter, clipHandlesParameter, pieceIdsParameter, otherSingersPlanParameter],
            result: {
                name: "otherSingersResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    changed: booleanSchema,
                    succeededPieceCount: countSchema,
                    failedPieceCount: countSchema,
                    canceledPieceCount: countSchema,
                    pieces: {
                        type: "array",
                        items: objectSchema({
                            pieceId: stringSchema,
                            clipHandle: stringSchema,
                            status: { type: "string", enum: ["succeeded", "failed", "canceled", "skipped"] },
                            appliedResults: booleanSchema,
                            errorMessage: nullableStringSchema,
                            errorPayload: {},
                        }),
                    },
                }),
            },
            annotations: editAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const target = resolveTarget(project, synthesis, params, true);
                const plan = requireObject(params.plan, 'Parameter "plan"');
                const result = synthesis.resynthesizeWithOtherSingers(target, plan);

                return {
                    project: summarizeProject(project),
                    changed: result.changed,
                    succeededPieceCount: result.succeededPieceCount,
                    failedPieceCount: result.failedPieceCount,
                    canceledPieceCount: result.canceledPieceCount,
                    pieces: result.pieces.map(piece => ({
                        pieceId: piece.pieceId,
                        clipHandle: piece.clip.handle,
                        status: piece.status,
                        appliedResults: piece.appliedResults,
                        errorMessage: piece.errorMessage,
                        errorPayload: piece.errorPayload,
                    })),
                };
            },
        },
        {
            name: "list_synthesis_tasks",
            description: "Returns synthesis tasks across the application with their state, stage, progress, service, priority, timestamps and error details. Optionally filters by service, stages and states. Supports pagination for finished task history.",
            params: [
                serviceIdParameter,
                parameter("types", "Optional list of distinct synthesis stages.", { type: "array", items: stageSchema, uniqueItems: true }),
                parameter("states", "Optional list of distinct task states.", { type: "array", items: taskStateSchema, uniqueItems: true }),
                offsetParameter,
                limitParameter,
            ],
            result: {
                name: "taskList",
                schema: objectSchema({
                    runningTaskCount: countSchema,
                    queuedTaskCount: countSchema,
                    offset: countSchema,
                    limit: countSchema,
                    totalCount: countSchema,
                    truncated: booleanSchema,
                    tasks: { type: "array", items: taskSchema },
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const serviceId = optionalString(params.serviceId, "serviceId");
                const types = optionalEnumList(params.types, "types", stages);
                const states = optionalEnumList(params.states, "states", taskStates);
                const filter = {};
                if (serviceId !== undefined) {
                    filter.serviceId = serviceId;
                }
                if (types !== undefined) {
                    filter.types = types;
                }
                if (states !== undefined) {
                    filter.states = states;
                }
                const page = paginate(synth.tasks.getTasks(filter), params);

                return {
                    runningTaskCount: synth.tasks.runningTaskCount,
                    queuedTaskCount: synth.tasks.queuedTaskCount,
                    offset: page.offset,
                    limit: page.limit,
                    totalCount: page.totalCount,
                    truncated: page.truncated,
                    tasks: page.items,
                };
            },
        },
        {
            name: "get_synthesis_task_diagnostics",
            description: "Returns a synthesis task and recorded HTTP diagnostic exchanges, including request IDs, endpoints, attempts, status codes, network errors and timestamps. Request and response bodies can be included explicitly. Supports pagination of exchanges.",
            params: [
                parameter("taskId", "Synthesis task ID from `list_synthesis_tasks`.", stringSchema, true),
                parameter("includeBodies", "Whether to include full recorded request and response bodies. Defaults to false.", booleanSchema),
                offsetParameter,
                limitParameter,
            ],
            result: {
                name: "taskDiagnostics",
                schema: objectSchema({
                    task: taskSchema,
                    offset: countSchema,
                    limit: countSchema,
                    totalCount: countSchema,
                    truncated: booleanSchema,
                    exchanges: { type: "array", items: exchangeSchema },
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const taskId = requireString(params.taskId, "taskId");
                const includeBodies = optionalBoolean(params.includeBodies, false, "includeBodies");
                const task = synth.tasks.getTask(taskId);
                if (task === null) {
                    throw new runtime.MethodLogicError(`No synthesis task matches id "${taskId}".`);
                }
                const page = paginate(synth.tasks.getTaskDiagnostics(taskId), params);

                return {
                    task,
                    offset: page.offset,
                    limit: page.limit,
                    totalCount: page.totalCount,
                    truncated: page.truncated,
                    exchanges: page.items.map(exchange => summarizeExchange(exchange, includeBodies)),
                };
            },
        },
        {
            name: "get_synthesis_piece_audio",
            description: "Reads ready synthesized audio of an individual synthesis piece and attaches it as WAV audio with 32-bit floating-point samples. Returns the piece metadata and audio format information. Use `render_audio` for mixed project audio.",
            params: [projectIdParameter, pieceIdParameter],
            result: {
                name: "pieceAudio",
                schema: objectSchema({
                    project: projectRefSchema,
                    piece: pieceSchema,
                    mimeType: stringSchema,
                    byteLength: countSchema,
                    sampleRate: numberSchema,
                    channelCount: countSchema,
                    frameCount: countSchema,
                    durationMilliseconds: numberSchema,
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const synthesis = synth.getProjectSynthesis(project);
                const pieceId = requireString(params.pieceId, "pieceId");
                const piece = resolvePiece(synthesis, pieceId);
                const buffer = synthesis.readPieceAudio(pieceId);
                const bytes = audio.encodeAudio(buffer, { type: "wav", sampleFormat: "float32" });
                const frameCount = buffer.channels[0].length;
                runtime.addMediaContentResult("audio", bytes, "audio/wav");

                return {
                    project: summarizeProject(project),
                    piece: summarizePiece(piece),
                    mimeType: "audio/wav",
                    byteLength: bytes.byteLength,
                    sampleRate: buffer.sampleRate,
                    channelCount: buffer.channels.length,
                    frameCount,
                    durationMilliseconds: frameCount * 1000 / buffer.sampleRate,
                };
            },
        },
        {
            name: "get_local_dssp_server_status",
            description: "Returns the local DSSP server process status, available control operations, host and port, configured execution provider and device, and the last error message.",
            params: [],
            result: {
                name: "localServerStatus",
                schema: localServerStatusSchema,
            },
            annotations: readOnlyAnnotations,
            execute() {
                return synth.localServer.getStatus();
            },
        },
        {
            name: "control_local_dssp_server",
            description: "Starts, stops, or restarts the local DSSP server process. When waiting for start or restart, completion indicates that the process is running. Call `refresh_synthesis_services` afterward to refresh service metadata if needed.",
            params: [
                parameter("action", "Local DSSP server process operation.", { type: "string", enum: ["start", "stop", "restart"] }, true),
                waitParameter,
                timeoutParameter,
            ],
            result: {
                name: "localServerStatus",
                schema: localServerStatusSchema,
            },
            annotations: editAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const action = requireEnum(params.action, "action", ["start", "stop", "restart"]);
                return synth.localServer[action](buildWaitControlOptions(params));
            },
        },
    ],
});
