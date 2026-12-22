const core = require("diffscope:core");
const runtime = require("diffscope:runtime");

const pitchNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];

const readOnlyAnnotations = {
    readOnlyHint: true,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: false,
};

const historyMutationAnnotations = {
    readOnlyHint: false,
    destructiveHint: false,
    idempotentHint: false,
    openWorldHint: false,
};

const projectIdParameter = {
    name: "projectId",
    description: "Optional project ID from `list_projects`. Defaults to the active project.",
    schema: { type: "string" },
    required: false,
};

const musicalPositionSchema = {
    type: ["object", "null"],
    properties: {
        measure: { type: "integer", minimum: 0 },
        beat: { type: "integer", minimum: 0 },
        tick: { type: "integer", minimum: 0 },
    },
    required: ["measure", "beat", "tick"],
};

const projectRefSchema = {
    type: "object",
    properties: {
        id: { type: "string" },
        displayName: { type: "string" },
    },
    required: ["id", "displayName"],
};

const historyStepRefSchema = {
    type: "object",
    properties: {
        index: { type: "integer", minimum: 0 },
        name: { type: "string" },
    },
    required: ["index", "name"],
};

const historyStateSchema = {
    type: "object",
    properties: {
        position: { type: "integer", minimum: 0 },
        length: { type: "integer", minimum: 0 },
        cleanPosition: { type: "integer", minimum: -1 },
        canUndo: { type: "boolean" },
        canRedo: { type: "boolean" },
        undoName: { type: ["string", "null"] },
        redoName: { type: ["string", "null"] },
    },
    required: ["position", "length", "cleanPosition", "canUndo", "canRedo", "undoName", "redoName"],
};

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

function optionalBoolean(value, defaultValue, name) {
    if (value === undefined) {
        return defaultValue;
    }
    if (typeof value !== "boolean") {
        throw new TypeError(`Parameter "${name}" must be a boolean.`);
    }
    return value;
}

function optionalInteger(value, name, minimum, maximum = Number.MAX_SAFE_INTEGER) {
    if (value === undefined) {
        return undefined;
    }
    if (typeof value !== "number") {
        throw new TypeError(`Parameter "${name}" must be an integer.`);
    }
    if (!Number.isSafeInteger(value) || value < minimum || value > maximum) {
        throw new RangeError(`Parameter "${name}" must be an integer from ${minimum} through ${maximum}.`);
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

function formatKeyName(keyNumber) {
    return `${pitchNames[keyNumber % 12]}${Math.floor(keyNumber / 12) - 1}`;
}

function safeMusicalPosition(timeline, projectTick) {
    if (projectTick < 0) {
        return null;
    }
    const position = timeline.toMusicalPosition(projectTick);
    return {
        measure: position.measure,
        beat: position.beat,
        tick: position.tick,
    };
}

function summarizeAudioDSP(audioDSP) {
    return {
        handle: audioDSP.handle,
        id: audioDSP.id,
        enabled: audioDSP.enabled,
    };
}

function summarizeSinger(singer) {
    if (singer.kind === "single") {
        return {
            handle: singer.handle,
            kind: "single",
            id: singer.id,
        };
    }
    return {
        handle: singer.handle,
        kind: "mixed",
        ratio: Array.from(singer.ratio),
        singers: summarizeSingerList(singer.singers),
    };
}

function summarizeSingerList(singerList) {
    return singerList.toArray().map(summarizeSinger);
}

function summarizeSources(sources) {
    if (sources === null) {
        return null;
    }
    return {
        handle: sources.handle,
        category: sources.category,
        singers: summarizeSingerList(sources.singers),
        dynamicMixingAnchorCount: sources.dynamicMixingAnchors.length,
    };
}

function summarizeClip(clip, timeline, includeTrackInfo = false) {
    const summary = {
        handle: clip.handle,
        kind: clip.kind,
        name: clip.name,
        position: clip.position,
        positionMusicalPosition: safeMusicalPosition(timeline, clip.position),
        length: clip.length,
        clipStart: clip.clipStart,
        clipLength: clip.clipLength,
        start: clip.start,
        overlapped: clip.overlapped,
        gain: clip.gain,
        pan: clip.pan,
        mute: clip.mute,
    };
    if (includeTrackInfo) {
        const track = clip.clipSequence !== null ? clip.clipSequence.track : null;
        summary.trackHandle = track !== null ? track.handle : null;
        summary.trackName = track !== null ? track.name : null;
    }
    if (clip.kind === "singing") {
        summary.defaultLanguage = clip.defaultLanguage;
        summary.noteCount = clip.notes.length;
        summary.parameterIds = Array.from(clip.parameters.keys);
        summary.sources = summarizeSources(clip.sources);
    } else {
        summary.path = clip.path;
    }
    return summary;
}

function summarizePhoneme(phoneme) {
    return {
        handle: phoneme.handle,
        language: phoneme.language,
        start: phoneme.start,
        token: phoneme.token,
        onset: phoneme.onset,
    };
}

function summarizeNote(note, clip, timeline, includePhonemes, includeVibrato) {
    const projectPosition = clip !== null ? clip.toProjectTick(note.position) : null;
    const summary = {
        handle: note.handle,
        position: note.position,
        projectPosition,
        musicalPosition: projectPosition !== null ? safeMusicalPosition(timeline, projectPosition) : null,
        length: note.length,
        keyNumber: note.keyNumber,
        keyName: formatKeyName(note.keyNumber),
        centShift: note.centShift,
        lyric: note.lyric,
        language: note.language,
        originalPronunciation: note.originalPronunciation,
        editedPronunciation: note.editedPronunciation,
        overlapped: note.overlapped,
    };
    if (includePhonemes) {
        summary.originalPhonemes = note.originalPhonemes.toArray().map(summarizePhoneme);
        summary.editedPhonemes = note.editedPhonemes.toArray().map(summarizePhoneme);
    }
    if (includeVibrato) {
        summary.vibrato = {
            start: note.vibratoStart,
            end: note.vibratoEnd,
            amplitude: note.vibratoAmplitude,
            frequency: note.vibratoFrequency,
            phase: note.vibratoPhase,
            offset: note.vibratoOffset,
            amplitudeControlPoints: note.vibratoAmplitudeControlPoints.toArray().map(point => ({ x: point.x, y: point.y })),
            frequencyControlPoints: note.vibratoFrequencyControlPoints.toArray().map(point => ({ x: point.x, y: point.y })),
        };
    }
    return summary;
}

function summarizeTrackRef(track, index) {
    return {
        index,
        handle: track.handle,
        name: track.name,
        colorId: track.colorId,
        gain: track.gain,
        pan: track.pan,
        mute: track.mute,
        solo: track.solo,
        clipCount: track.clips.length,
    };
}

function summarizeParameterDescriptor(parameter) {
    return {
        id: parameter.id,
        transform: parameter.transform,
        displayName: parameter.displayName,
        defaultValue: parameter.defaultValue,
        baselineValue: parameter.baselineValue,
        valueType: parameter.valueType,
        fillMode: parameter.fillMode,
        showDefaultValue: parameter.showDefaultValue,
    };
}

function summarizeSingerDescriptor(singer) {
    return {
        architectureId: singer.architectureId,
        singerId: singer.singerId,
        name: singer.name,
        defaultLanguage: singer.defaultLanguage,
        languages: singer.languages.map(language => ({
            id: language.id,
            name: language.name,
            defaultLyric: language.defaultLyric,
        })),
        supportedParameters: Array.from(singer.supportedParameters),
        mixGroup: singer.mixGroup,
        defaultExtra: singer.defaultExtra,
    };
}

function summarizeHistoryState(history) {
    return {
        position: history.position,
        length: history.length,
        cleanPosition: history.cleanPosition,
        canUndo: history.canUndo,
        canRedo: history.canRedo,
        undoName: history.undoName,
        redoName: history.redoName,
    };
}

function summarizeArchitecture(architecture, includeParameters) {
    const result = {
        id: architecture.id,
        name: architecture.name,
        defaultExtra: architecture.defaultExtra,
        singers: core.singers.getSingers(architecture.id).map(summarizeSingerDescriptor),
    };
    if (includeParameters) {
        result.parameters = architecture.parameters.map(summarizeParameterDescriptor);
    }
    return result;
}

module.exports = defineScript({
    id: "org.diffscope.core-mcp-helpers",
    name: "Core MCP Helpers",
    version: "1.0.0",
    description: "Provides inspection and undo history helpers for DiffScope projects, selections, notes, singers, and windows.",
    actions: [],
    methods: [
        {
            name: "list_projects",
            description: "Returns all open DiffScope projects and identifies the currently active project.",
            params: [],
            result: {
                name: "projects",
                schema: {
                    type: "object",
                    properties: {
                        activeProjectId: { type: ["string", "null"] },
                        projects: {
                            type: "array",
                            items: {
                                type: "object",
                                properties: {
                                    id: { type: "string" },
                                    displayName: { type: "string" },
                                    filePath: { type: ["string", "null"] },
                                    modified: { type: "boolean" },
                                    active: { type: "boolean" },
                                    windowActive: { type: "boolean" },
                                },
                                required: ["id", "displayName", "filePath", "modified", "active", "windowActive"],
                            },
                        },
                    },
                    required: ["activeProjectId", "projects"],
                },
            },
            annotations: readOnlyAnnotations,
            execute() {
                const active = core.application.project;
                const activeProjectId = active !== null && !active.closed ? active.id : null;
                const projects = core.application.projects.map(project => ({
                    id: project.id,
                    displayName: project.displayName,
                    filePath: project.filePath,
                    modified: project.modified,
                    active: activeProjectId !== null && project.id === activeProjectId,
                    windowActive: project.window.active,
                }));
                return {
                    activeProjectId,
                    projects,
                };
            },
        },
        {
            name: "get_project_overview",
            description: "Returns a compact structural overview of a DiffScope project, including metadata, timeline markers, playhead, tracks, and clip summaries without full note lists or parameter sample arrays.",
            params: [projectIdParameter],
            result: {
                name: "overview",
                schema: {
                    type: "object",
                    properties: {
                        project: {
                            type: "object",
                            properties: {
                                id: { type: "string" },
                                displayName: { type: "string" },
                                filePath: { type: ["string", "null"] },
                                modified: { type: "boolean" },
                            },
                            required: ["id", "displayName", "filePath", "modified"],
                        },
                        metadata: { type: "object" },
                        timeline: { type: "object" },
                        tracks: { type: "array", items: { type: "object" } },
                        selectionSummary: { type: "object" },
                        historySummary: { type: "object" },
                    },
                    required: ["project", "metadata", "timeline", "tracks", "selectionSummary", "historySummary"],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const document = project.document;
                const model = document.model;
                const timeline = project.timeline;
                const selection = document.selection;
                const history = document.history;

                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                        filePath: project.filePath,
                        modified: project.modified,
                    },
                    metadata: {
                        projectName: model.projectName,
                        projectAuthor: model.projectAuthor,
                        globalCentShift: model.globalCentShift,
                        multiChannelOutput: model.multiChannelOutput,
                        master: {
                            gain: model.gain,
                            pan: model.pan,
                            mute: model.mute,
                        },
                        masterAudioDSPs: model.audioDSPs.toArray().map(summarizeAudioDSP),
                    },
                    timeline: {
                        ticksPerQuarter: timeline.ticksPerQuarter,
                        playhead: timeline.playhead,
                        playheadMusicalPosition: safeMusicalPosition(timeline, timeline.playhead),
                        contentEndHint: timeline.contentEndHint,
                        loop: {
                            enabled: model.loopEnabled,
                            start: model.loopStart,
                            length: model.loopLength,
                        },
                        tempos: model.tempos.toArray().map(tempo => ({
                            handle: tempo.handle,
                            position: tempo.position,
                            value: tempo.value,
                        })),
                        timeSignatures: model.timeSignatures.toArray().map(timeSignature => ({
                            handle: timeSignature.handle,
                            index: timeSignature.index,
                            numerator: timeSignature.numerator,
                            denominator: timeSignature.denominator,
                        })),
                        keySignatures: model.keySignatures.toArray().map(keySignature => ({
                            handle: keySignature.handle,
                            position: keySignature.position,
                            tonality: keySignature.tonality,
                            mode: keySignature.mode,
                            accidentalType: keySignature.accidentalType,
                        })),
                        labels: model.labels.toArray().map(label => ({
                            handle: label.handle,
                            position: label.position,
                            text: label.text,
                        })),
                    },
                    tracks: model.tracks.toArray().map((track, index) => ({
                        index,
                        handle: track.handle,
                        name: track.name,
                        colorId: track.colorId,
                        gain: track.gain,
                        pan: track.pan,
                        mute: track.mute,
                        solo: track.solo,
                        audioDSPs: track.audioDSPs.toArray().map(summarizeAudioDSP),
                        clips: track.clips.toArray().map(clip => summarizeClip(clip, timeline)),
                    })),
                    selectionSummary: {
                        type: selection.type,
                        count: selection.count,
                        hasSelection: selection.hasSelection,
                    },
                    historySummary: summarizeHistoryState(history),
                };
            },
        },
        {
            name: "get_selection",
            description: "Returns the current selection state of a DiffScope project, including the active selection type, owning context, and summaries of selected items or the selected free-parameter range.",
            params: [
                projectIdParameter,
                {
                    name: "maxItems",
                    description: "Optional maximum number of selected items to include in the response. Defaults to 200.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
                {
                    name: "includePhonemes",
                    description: "Whether to include original and edited phonemes for selected notes. Defaults to false.",
                    schema: { type: "boolean" },
                    required: false,
                },
            ],
            result: {
                name: "selection",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        type: { type: ["string", "null"] },
                        hasSelection: { type: "boolean" },
                        count: { type: "integer", minimum: 0 },
                        currentHandle: { type: ["string", "null"] },
                        context: { type: ["object", "null"] },
                        freeParameterRange: { type: ["object", "null"] },
                        truncated: { type: "boolean" },
                        items: { type: "array", items: { type: "object" } },
                    },
                    required: ["project", "type", "hasSelection", "count", "currentHandle", "context", "freeParameterRange", "truncated", "items"],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const maxItems = optionalInteger(params.maxItems, "maxItems", 1) ?? 200;
                const includePhonemes = optionalBoolean(params.includePhonemes, false, "includePhonemes");

                const document = project.document;
                const timeline = project.timeline;
                const selection = document.selection;
                const selectionType = selection.type;

                let context = null;
                let freeParameterRange = null;
                let items = [];
                let truncated = false;

                if (selectionType === "note") {
                    const noteView = selection.notes;
                    const clip = noteView.context !== null ? noteView.context.clip : null;
                    if (clip !== null) {
                        const track = clip.clipSequence !== null ? clip.clipSequence.track : null;
                        context = {
                            clipHandle: clip.handle,
                            clipName: clip.name,
                            trackHandle: track !== null ? track.handle : null,
                            trackName: track !== null ? track.name : null,
                        };
                    }
                    const sorted = Array.from(noteView.items).sort((left, right) =>
                        left.position - right.position || left.keyNumber - right.keyNumber
                    );
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(note => {
                        const noteClip = note.noteSequence !== null ? note.noteSequence.clip : clip;
                        return summarizeNote(note, noteClip, timeline, includePhonemes, false);
                    });
                } else if (selectionType === "clip") {
                    const sorted = Array.from(selection.clips.items).sort((left, right) => left.position - right.position);
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(clip => summarizeClip(clip, timeline, true));
                } else if (selectionType === "track") {
                    const trackIndexByHandle = new Map();
                    document.model.tracks.toArray().forEach((track, index) => {
                        trackIndexByHandle.set(track.handle, index);
                    });
                    const sorted = Array.from(selection.tracks.items).sort((left, right) =>
                        (trackIndexByHandle.get(left.handle) ?? 0) - (trackIndexByHandle.get(right.handle) ?? 0)
                    );
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(track =>
                        summarizeTrackRef(track, trackIndexByHandle.get(track.handle) ?? -1)
                    );
                } else if (selectionType === "anchorNode") {
                    const anchorView = selection.anchorNodes;
                    if (anchorView.context !== null) {
                        const parameter = anchorView.context.parameter;
                        const clip = parameter.parameterMap !== null ? parameter.parameterMap.clip : null;
                        context = {
                            clipHandle: clip !== null ? clip.handle : null,
                            clipName: clip !== null ? clip.name : null,
                            parameterId: parameter.parameterId,
                            role: anchorView.context.role,
                        };
                    }
                    const sorted = Array.from(anchorView.items).sort((left, right) => left.x - right.x);
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(node => ({
                        handle: node.handle,
                        x: node.x,
                        y: node.y,
                        interpolationMode: node.interpolationMode,
                    }));
                } else if (selectionType === "dynamicMixingAnchor") {
                    const mixView = selection.dynamicMixingAnchors;
                    if (mixView.context !== null) {
                        const sources = mixView.context.sources;
                        const clip = sources.clip;
                        context = {
                            clipHandle: clip !== null ? clip.handle : null,
                            clipName: clip !== null ? clip.name : null,
                            sourcesHandle: sources.handle,
                        };
                    }
                    const sorted = Array.from(mixView.items).sort((left, right) => left.position - right.position);
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(anchor => ({
                        handle: anchor.handle,
                        position: anchor.position,
                        ratio: Array.from(anchor.ratio),
                    }));
                } else if (selectionType === "tempo") {
                    const sorted = Array.from(selection.tempos.items).sort((left, right) => left.position - right.position);
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(tempo => ({
                        handle: tempo.handle,
                        position: tempo.position,
                        value: tempo.value,
                    }));
                } else if (selectionType === "label") {
                    const sorted = Array.from(selection.labels.items).sort((left, right) => left.position - right.position);
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(label => ({
                        handle: label.handle,
                        position: label.position,
                        text: label.text,
                    }));
                } else if (selectionType === "keySignature") {
                    const sorted = Array.from(selection.keySignatures.items).sort((left, right) => left.position - right.position);
                    truncated = sorted.length > maxItems;
                    items = sorted.slice(0, maxItems).map(keySignature => ({
                        handle: keySignature.handle,
                        position: keySignature.position,
                        tonality: keySignature.tonality,
                        mode: keySignature.mode,
                        accidentalType: keySignature.accidentalType,
                    }));
                } else if (selectionType === "freeParameter") {
                    const freeParameter = selection.freeParameter;
                    if (freeParameter.clip !== null) {
                        context = {
                            clipHandle: freeParameter.clip.handle,
                            clipName: freeParameter.clip.name,
                            parameterId: freeParameter.parameterId,
                            layer: freeParameter.layer,
                        };
                    }
                    freeParameterRange = {
                        hasRange: freeParameter.hasRange,
                        start: freeParameter.start,
                        end: freeParameter.end,
                    };
                }

                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    type: selectionType,
                    hasSelection: selection.hasSelection,
                    count: selection.count,
                    currentHandle: selection.current !== null ? selection.current.handle : null,
                    context,
                    freeParameterRange,
                    truncated,
                    items,
                };
            },
        },
        {
            name: "get_clip_notes",
            description: "Returns notes from a singing clip, optionally filtered by tick range and paginated.",
            params: [
                {
                    name: "clipHandle",
                    description: "Entity handle of a singing clip from `get_project_overview` or `get_selection`.",
                    schema: { type: "string" },
                    required: true,
                },
                projectIdParameter,
                {
                    name: "startTick",
                    description: "Optional inclusive range start tick in the selected coordinate space.",
                    schema: { type: "integer", minimum: 0 },
                    required: false,
                },
                {
                    name: "endTick",
                    description: "Optional exclusive range end tick in the selected coordinate space.",
                    schema: { type: "integer", minimum: 0 },
                    required: false,
                },
                {
                    name: "coordinateSpace",
                    description: "Coordinate space for `startTick` and `endTick`. Use \"clip\" for clip-local content ticks or \"project\" for project timeline ticks. Defaults to \"clip\".",
                    schema: { type: "string", enum: ["clip", "project"] },
                    required: false,
                },
                {
                    name: "includePhonemes",
                    description: "Whether to include original and edited phonemes for each note. Defaults to false.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "includeVibrato",
                    description: "Whether to include vibrato properties and control points for each note. Defaults to false.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "offset",
                    description: "Optional zero-based note offset for pagination. Defaults to 0.",
                    schema: { type: "integer", minimum: 0 },
                    required: false,
                },
                {
                    name: "limit",
                    description: "Optional maximum number of notes to return. Defaults to 200.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
            ],
            result: {
                name: "clipNotes",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        clip: {
                            type: "object",
                            properties: {
                                handle: { type: "string" },
                                name: { type: "string" },
                                position: { type: "integer" },
                                clipStart: { type: "integer" },
                                clipLength: { type: "integer" },
                                start: { type: "integer" },
                                defaultLanguage: { type: "string" },
                            },
                            required: ["handle", "name", "position", "clipStart", "clipLength", "start", "defaultLanguage"],
                        },
                        totalClipNotes: { type: "integer", minimum: 0 },
                        matchedCount: { type: "integer", minimum: 0 },
                        offset: { type: "integer", minimum: 0 },
                        limit: { type: "integer", minimum: 1 },
                        truncated: { type: "boolean" },
                        notes: {
                            type: "array",
                            items: {
                                type: "object",
                                properties: {
                                    handle: { type: "string" },
                                    position: { type: "integer" },
                                    projectPosition: { type: ["integer", "null"] },
                                    musicalPosition: musicalPositionSchema,
                                    length: { type: "integer" },
                                    keyNumber: { type: "integer" },
                                    keyName: { type: "string" },
                                    centShift: { type: "integer" },
                                    lyric: { type: "string" },
                                    language: { type: "string" },
                                    originalPronunciation: { type: "string" },
                                    editedPronunciation: { type: "string" },
                                    overlapped: { type: "boolean" },
                                },
                                required: [
                                    "handle",
                                    "position",
                                    "projectPosition",
                                    "musicalPosition",
                                    "length",
                                    "keyNumber",
                                    "keyName",
                                    "centShift",
                                    "lyric",
                                    "language",
                                    "originalPronunciation",
                                    "editedPronunciation",
                                    "overlapped",
                                ],
                            },
                        },
                    },
                    required: ["project", "clip", "totalClipNotes", "matchedCount", "offset", "limit", "truncated", "notes"],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const clipHandle = optionalString(params.clipHandle, "clipHandle");
                if (clipHandle === undefined || clipHandle.length === 0) {
                    throw new TypeError("Parameter \"clipHandle\" must be a non-empty string.");
                }
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const startTick = optionalInteger(params.startTick, "startTick", 0, 2147483647);
                const endTick = optionalInteger(params.endTick, "endTick", 0, 2147483647);
                if (startTick !== undefined && endTick !== undefined && startTick > endTick) {
                    throw new RangeError("Parameter \"startTick\" must not exceed \"endTick\".");
                }
                const coordinateSpace = optionalString(params.coordinateSpace, "coordinateSpace") ?? "clip";
                if (coordinateSpace !== "clip" && coordinateSpace !== "project") {
                    throw new TypeError("Parameter \"coordinateSpace\" must be \"clip\" or \"project\".");
                }
                const includePhonemes = optionalBoolean(params.includePhonemes, false, "includePhonemes");
                const includeVibrato = optionalBoolean(params.includeVibrato, false, "includeVibrato");
                const offset = optionalInteger(params.offset, "offset", 0) ?? 0;
                const limit = optionalInteger(params.limit, "limit", 1) ?? 200;

                let entity = null;
                try {
                    entity = project.document.model.findEntity(clipHandle);
                } catch (error) {
                    if (error instanceof RangeError) {
                        throw new runtime.MethodLogicError(`No clip matches handle "${clipHandle}".`);
                    }
                    throw error;
                }
                if (entity === null) {
                    throw new runtime.MethodLogicError(`No clip matches handle "${clipHandle}".`);
                }
                if (entity.entityType !== "clip" || entity.kind !== "singing") {
                    throw new runtime.MethodLogicError(`Entity "${clipHandle}" is not a singing clip.`);
                }

                const clip = entity;
                const timeline = project.timeline;
                const localStart = startTick !== undefined
                    ? (coordinateSpace === "project" ? clip.toLocalTick(startTick) : startTick)
                    : undefined;
                const localEnd = endTick !== undefined
                    ? (coordinateSpace === "project" ? clip.toLocalTick(endTick) : endTick)
                    : undefined;

                let filtered;
                if (localStart !== undefined && localEnd !== undefined && localStart === localEnd) {
                    filtered = [];
                } else {
                    filtered = clip.notes.toArray().filter(note => {
                        const noteStart = note.position;
                        const noteEnd = note.position + note.length;
                        if (localStart !== undefined && noteEnd <= localStart && !(note.length === 0 && noteStart === localStart)) {
                            return false;
                        }
                        if (localEnd !== undefined && noteStart >= localEnd) {
                            return false;
                        }
                        return true;
                    });
                }

                const sliced = filtered.slice(offset, offset + limit);
                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    clip: {
                        handle: clip.handle,
                        name: clip.name,
                        position: clip.position,
                        clipStart: clip.clipStart,
                        clipLength: clip.clipLength,
                        start: clip.start,
                        defaultLanguage: clip.defaultLanguage,
                    },
                    totalClipNotes: clip.notes.length,
                    matchedCount: filtered.length,
                    offset,
                    limit,
                    truncated: offset + sliced.length < filtered.length,
                    notes: sliced.map(note => summarizeNote(note, clip, timeline, includePhonemes, includeVibrato)),
                };
            },
        },
        {
            name: "list_singers",
            description: "Returns registered singer architectures, installed singers, supported languages, parameter descriptors, and configured default sources.",
            params: [
                {
                    name: "architectureId",
                    description: "Optional architecture ID to filter results.",
                    schema: { type: "string" },
                    required: false,
                },
                {
                    name: "includeParameters",
                    description: "Whether to include architecture parameter descriptors. Defaults to true.",
                    schema: { type: "boolean" },
                    required: false,
                },
            ],
            result: {
                name: "singers",
                schema: {
                    type: "object",
                    properties: {
                        defaultSources: { type: ["object", "null"] },
                        architectures: {
                            type: "array",
                            items: {
                                type: "object",
                                properties: {
                                    id: { type: "string" },
                                    name: { type: "string" },
                                    defaultExtra: {},
                                    parameters: { type: "array", items: { type: "object" } },
                                    singers: { type: "array", items: { type: "object" } },
                                },
                                required: ["id", "name", "defaultExtra", "singers"],
                            },
                        },
                    },
                    required: ["defaultSources", "architectures"],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const architectureId = optionalString(params.architectureId, "architectureId");
                const includeParameters = optionalBoolean(params.includeParameters, true, "includeParameters");

                let architectures;
                if (architectureId !== undefined) {
                    const architecture = core.singers.getArchitecture(architectureId);
                    architectures = architecture !== null ? [summarizeArchitecture(architecture, includeParameters)] : [];
                } else {
                    architectures = core.singers.architectures.map(architecture =>
                        summarizeArchitecture(architecture, includeParameters)
                    );
                }

                return {
                    defaultSources: core.singers.defaultSources,
                    architectures,
                };
            },
        },
        {
            name: "get_window_screenshot",
            description: "Captures a DiffScope project window or the home window as a PNG image attachment.",
            params: [
                projectIdParameter,
                {
                    name: "target",
                    description: "Window target to capture. Use \"project\" for a project window or \"home\" for the home window. Defaults to \"project\".",
                    schema: { type: "string", enum: ["project", "home"] },
                    required: false,
                },
            ],
            result: {
                name: "screenshot",
                schema: {
                    type: "object",
                    properties: {
                        target: { type: "string", enum: ["project", "home"] },
                        project: projectRefSchema,
                        mimeType: { type: "string" },
                        byteLength: { type: "integer", minimum: 0 },
                        windowActive: { type: "boolean" },
                    },
                    required: ["target", "mimeType", "byteLength", "windowActive"],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const projectId = optionalString(params.projectId, "projectId");
                const target = optionalString(params.target, "target") ?? "project";
                if (target !== "project" && target !== "home") {
                    throw new TypeError("Parameter \"target\" must be \"project\" or \"home\".");
                }

                if (target === "home") {
                    if (projectId !== undefined) {
                        throw new runtime.MethodLogicError("Parameter \"projectId\" cannot be used when \"target\" is \"home\".");
                    }
                    const homeWindow = core.application.homeWindow;
                    if (homeWindow === null) {
                        throw new runtime.MethodLogicError("The home window is not currently open.");
                    }
                    const bytes = homeWindow.getScreenshot();
                    runtime.addMediaContentResult("image", bytes, "image/png");
                    return {
                        target: "home",
                        mimeType: "image/png",
                        byteLength: bytes.byteLength,
                        windowActive: homeWindow.active,
                    };
                }

                const project = resolveProject(projectId);
                const bytes = project.window.getScreenshot();
                runtime.addMediaContentResult("image", bytes, "image/png");
                return {
                    target: "project",
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    mimeType: "image/png",
                    byteLength: bytes.byteLength,
                    windowActive: project.window.active,
                };
            },
        },
        {
            name: "get_history",
            description: "Returns the undo history state and committed steps of a DiffScope project. Position ranges from 0 through length, where steps with index < position are currently applied and steps with index >= position are available to redo.",
            params: [
                projectIdParameter,
                {
                    name: "offset",
                    description: "Optional zero-based step offset for pagination. Defaults to 0.",
                    schema: { type: "integer", minimum: 0 },
                    required: false,
                },
                {
                    name: "limit",
                    description: "Optional maximum number of steps to return. Defaults to 200.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
            ],
            result: {
                name: "history",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        position: { type: "integer", minimum: 0 },
                        length: { type: "integer", minimum: 0 },
                        cleanPosition: { type: "integer", minimum: -1 },
                        canUndo: { type: "boolean" },
                        canRedo: { type: "boolean" },
                        undoName: { type: ["string", "null"] },
                        redoName: { type: ["string", "null"] },
                        offset: { type: "integer", minimum: 0 },
                        limit: { type: "integer", minimum: 1 },
                        truncated: { type: "boolean" },
                        steps: {
                            type: "array",
                            items: {
                                type: "object",
                                properties: {
                                    index: { type: "integer", minimum: 0 },
                                    name: { type: "string" },
                                    applied: { type: "boolean" },
                                },
                                required: ["index", "name", "applied"],
                            },
                        },
                    },
                    required: [
                        "project",
                        "position",
                        "length",
                        "cleanPosition",
                        "canUndo",
                        "canRedo",
                        "undoName",
                        "redoName",
                        "offset",
                        "limit",
                        "truncated",
                        "steps",
                    ],
                },
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const offset = optionalInteger(params.offset, "offset", 0) ?? 0;
                const limit = optionalInteger(params.limit, "limit", 1) ?? 200;

                const history = project.document.history;
                const position = history.position;
                const allSteps = history.steps;
                const sliced = allSteps.slice(offset, offset + limit);

                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    position,
                    length: history.length,
                    cleanPosition: history.cleanPosition,
                    canUndo: history.canUndo,
                    canRedo: history.canRedo,
                    undoName: history.undoName,
                    redoName: history.redoName,
                    offset,
                    limit,
                    truncated: offset + sliced.length < allSteps.length,
                    steps: sliced.map(step => ({
                        index: step.index,
                        name: step.name,
                        applied: step.index < position,
                    })),
                };
            },
        },
        {
            name: "undo",
            description: "Undoes one or more committed steps in a DiffScope project's undo history.",
            params: [
                projectIdParameter,
                {
                    name: "steps",
                    description: "Optional number of steps to undo. Defaults to 1.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
            ],
            result: {
                name: "undoResult",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        undoneCount: { type: "integer", minimum: 0 },
                        undoneSteps: { type: "array", items: historyStepRefSchema },
                        history: historyStateSchema,
                    },
                    required: ["project", "undoneCount", "undoneSteps", "history"],
                },
            },
            annotations: historyMutationAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const steps = optionalInteger(params.steps, "steps", 1) ?? 1;

                const history = project.document.history;
                const previousPosition = history.position;
                if (previousPosition === 0) {
                    return {
                        project: {
                            id: project.id,
                            displayName: project.displayName,
                        },
                        undoneCount: 0,
                        undoneSteps: [],
                        history: summarizeHistoryState(history),
                    };
                }

                const allSteps = history.steps;
                if (steps === 1) {
                    history.undo();
                } else {
                    history.goTo(Math.max(0, previousPosition - steps));
                }

                const currentPosition = history.position;
                const undoneSteps = currentPosition < previousPosition
                    ? allSteps.slice(currentPosition, previousPosition).reverse().map(step => ({
                        index: step.index,
                        name: step.name,
                    }))
                    : [];

                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    undoneCount: undoneSteps.length,
                    undoneSteps,
                    history: summarizeHistoryState(history),
                };
            },
        },
        {
            name: "redo",
            description: "Redoes one or more undone steps in a DiffScope project's undo history.",
            params: [
                projectIdParameter,
                {
                    name: "steps",
                    description: "Optional number of steps to redo. Defaults to 1.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
            ],
            result: {
                name: "redoResult",
                schema: {
                    type: "object",
                    properties: {
                        project: projectRefSchema,
                        redoneCount: { type: "integer", minimum: 0 },
                        redoneSteps: { type: "array", items: historyStepRefSchema },
                        history: historyStateSchema,
                    },
                    required: ["project", "redoneCount", "redoneSteps", "history"],
                },
            },
            annotations: historyMutationAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const steps = optionalInteger(params.steps, "steps", 1) ?? 1;

                const history = project.document.history;
                const previousPosition = history.position;
                if (previousPosition >= history.length) {
                    return {
                        project: {
                            id: project.id,
                            displayName: project.displayName,
                        },
                        redoneCount: 0,
                        redoneSteps: [],
                        history: summarizeHistoryState(history),
                    };
                }

                const allSteps = history.steps;
                if (steps === 1) {
                    history.redo();
                } else {
                    history.goTo(Math.min(history.length, previousPosition + steps));
                }

                const currentPosition = history.position;
                const redoneSteps = currentPosition > previousPosition
                    ? allSteps.slice(previousPosition, currentPosition).map(step => ({
                        index: step.index,
                        name: step.name,
                    }))
                    : [];

                return {
                    project: {
                        id: project.id,
                        displayName: project.displayName,
                    },
                    redoneCount: redoneSteps.length,
                    redoneSteps,
                    history: summarizeHistoryState(history),
                };
            },
        },
    ],
});
