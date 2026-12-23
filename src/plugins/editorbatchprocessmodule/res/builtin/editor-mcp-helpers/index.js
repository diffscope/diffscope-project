const core = require("diffscope:core");
const runtime = require("diffscope:runtime");
const editorModule = require("diffscope:editor");

const maxTick = 2147483647;
const panelIds = ["arrangement", "pianoRoll", "mixer"];
const timelinePanelIds = ["arrangement", "pianoRoll"];
const noteTools = ["pointer", "pencil", "scissor", "select", "hand"];
const panelTools = {
    arrangement: noteTools,
    pianoRoll: noteTools.concat([
        "pitchPencil", "pitchLine", "pitchFixing", "pitchTransform", "pitchEraser",
        "pitchRangeSelect", "pitchPointer", "pitchPen", "pitchConvert", "pitchAnchorSelect",
    ]),
    mixer: ["pointer", "hand"],
};

const readOnlyAnnotations = {
    readOnlyHint: true,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: false,
};

const navigationAnnotations = {
    readOnlyHint: false,
    destructiveHint: false,
    idempotentHint: false,
    openWorldHint: false,
};

const stateUpdateAnnotations = {
    readOnlyHint: false,
    destructiveHint: false,
    idempotentHint: true,
    openWorldHint: false,
};

function objectSchema(properties, required = Object.keys(properties)) {
    return { type: "object", properties, required };
}

const projectIdParameter = {
    name: "projectId",
    description: "Optional project ID from `list_projects`. Defaults to the active project.",
    schema: { type: "string" },
    required: false,
};

const projectRefSchema = objectSchema({
    id: { type: "string" },
    displayName: { type: "string" },
});

const panelIdSchema = { type: "string", enum: panelIds };
const timelinePanelIdSchema = { type: "string", enum: timelinePanelIds };

const trackRefSchema = objectSchema({
    handle: { type: "string" },
    name: { type: "string" },
});

const editingClipSchema = {
    type: ["object", "null"],
    properties: {
        handle: { type: "string" },
        name: { type: "string" },
        trackHandle: { type: ["string", "null"] },
        trackName: { type: ["string", "null"] },
        position: { type: "integer" },
        clipLength: { type: "integer" },
    },
    required: ["handle", "name", "trackHandle", "trackName", "position", "clipLength"],
};

const timeViewportProperties = {
    startTick: { type: "number" },
    visibleTicks: { type: "number" },
    endTick: { type: "number" },
    pixelDensity: { type: "number" },
    minPixelDensity: { type: "number" },
    maxPixelDensity: { type: "number" },
    viewportWidth: { type: "number" },
    viewportHeight: { type: "number" },
};

const arrangementViewportSchema = objectSchema(Object.assign({}, timeViewportProperties, {
    trackScrollOffset: { type: "number" },
    totalTrackHeight: { type: "number" },
    visibleTracks: { type: "array", items: trackRefSchema },
}));

const pianoRollViewportSchema = objectSchema(Object.assign({}, timeViewportProperties, {
    topKey: { type: "number" },
    bottomKey: { type: "number" },
    visibleKeys: { type: "number" },
    keyPixelDensity: { type: "number" },
    minKeyPixelDensity: { type: "number" },
    maxKeyPixelDensity: { type: "number" },
}));

const mixerViewportSchema = objectSchema({
    scrollOffset: { type: "number" },
    contentWidth: { type: "number" },
    viewportWidth: { type: "number" },
    viewportHeight: { type: "number" },
    visibleTracks: { type: "array", items: trackRefSchema },
});

const viewportSchema = {
    oneOf: [arrangementViewportSchema, pianoRollViewportSchema, mixerViewportSchema],
};

const snapSchema = objectSchema({
    duration: { type: "string" },
    resolvedDuration: { type: "string" },
    tuplet: { type: "string", enum: ["none", "triplet", "quintuplet"] },
    ticks: { type: "integer" },
    effectiveTicks: { type: "integer" },
    temporarilyDisabled: { type: "boolean" },
});

const additionalTracksSchema = objectSchema({
    available: {
        type: "array",
        items: objectSchema({
            id: { type: "string" },
            name: { type: "string" },
            visible: { type: "boolean" },
        }),
    },
    visibleIds: { type: "array", items: { type: "string" } },
});

const parameterRowSchema = objectSchema({
    index: { type: "integer", minimum: 0 },
    editingParameterId: { type: "string" },
    referenceParameterId: { type: "string" },
    editingParameterDisplayName: { type: "string" },
    referenceParameterDisplayName: { type: "string" },
    editingSupported: { type: "boolean" },
    editingAvailable: { type: "boolean" },
    editingParameterExists: { type: "boolean" },
    referenceSupported: { type: "boolean" },
    referenceAvailable: { type: "boolean" },
    referenceParameterExists: { type: "boolean" },
});

const parameterEditorSchema = objectSchema({
    rowCount: { type: "integer", minimum: 1 },
    currentRowIndex: { type: "integer", minimum: 0 },
    transformEditing: { type: "boolean" },
    rows: { type: "array", items: parameterRowSchema },
    availableParameters: {
        type: "array",
        items: objectSchema({
            parameterId: { type: "string" },
            displayName: { type: "string" },
            supported: { type: "boolean" },
            exists: { type: "boolean" },
        }),
    },
});

const panelStateProperties = {
    shown: { type: "boolean" },
    active: { type: "boolean" },
};

const arrangementStateSchema = objectSchema(Object.assign({}, panelStateProperties, {
    tool: { type: "string", enum: panelTools.arrangement },
    viewport: arrangementViewportSchema,
    snap: snapSchema,
    autoPageScrolling: { type: "boolean" },
    trackListWidth: { type: "number" },
    additionalTracks: additionalTracksSchema,
}), ["shown", "active", "tool"]);

const pianoRollStateSchema = objectSchema(Object.assign({}, panelStateProperties, {
    tool: { type: "string", enum: panelTools.pianoRoll },
    viewport: pianoRollViewportSchema,
    snap: snapSchema,
    pitchToolActive: { type: "boolean" },
    autoPageScrolling: { type: "boolean" },
    scaleHighlightEnabled: { type: "boolean" },
    implicitNoteLength: { type: "integer" },
    trackSelectorVisible: { type: "boolean" },
    trackSelectorWidth: { type: "number" },
    visibleOverlayTracks: { type: "array", items: trackRefSchema },
    additionalTracks: additionalTracksSchema,
    bottomAdditionalTracks: additionalTracksSchema,
    parameterEditor: parameterEditorSchema,
    dynamicMixingAvailable: { type: "boolean" },
}), ["shown", "active", "tool"]);

const mixerStateSchema = objectSchema(Object.assign({}, panelStateProperties, {
    tool: { type: "string", enum: panelTools.mixer },
    viewport: mixerViewportSchema,
}), ["shown", "active", "tool"]);

const selectionSummarySchema = objectSchema({
    type: { type: ["string", "null"] },
    currentHandle: { type: ["string", "null"] },
    count: { type: "integer", minimum: 0 },
    hasSelection: { type: "boolean" },
});

function requireParamsObject(params) {
    if (params === undefined || params === null) {
        return {};
    }
    return requireObject(params, "Method parameters");
}

function requireObject(value, name) {
    if (value === null || typeof value !== "object" || Array.isArray(value)) {
        throw new TypeError(`${name} must be an object.`);
    }
    return value;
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

function requireInteger(value, name, minimum, maximum) {
    if (typeof value !== "number") {
        throw new TypeError(`Parameter "${name}" must be an integer.`);
    }
    if (!Number.isSafeInteger(value) || value < minimum || value > maximum) {
        throw new RangeError(`Parameter "${name}" must be an integer from ${minimum} through ${maximum}.`);
    }
    return value;
}

function requireEnum(value, name, values) {
    if (!values.includes(value)) {
        throw new TypeError(`Parameter "${name}" must be one of ${values.join(", ")}.`);
    }
    return value;
}

function requireDistinctStrings(value, name) {
    if (!Array.isArray(value)) {
        throw new TypeError(`Parameter "${name}" must be an array of strings.`);
    }
    const strings = value.map(item => requireString(item, name));
    if (new Set(strings).size !== strings.length) {
        throw new RangeError(`Parameter "${name}" must not contain duplicate entries.`);
    }
    return strings;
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

function resolveEntity(project, handle) {
    let entity = null;
    try {
        entity = project.document.model.findEntity(handle);
    } catch (error) {
        if (error instanceof RangeError) {
            throw new runtime.MethodLogicError(`No entity matches handle "${handle}".`);
        }
        throw error;
    }
    if (entity === null) {
        throw new runtime.MethodLogicError(`No entity matches handle "${handle}".`);
    }
    return entity;
}

function resolveTrack(project, handle) {
    const entity = resolveEntity(project, handle);
    if (entity.entityType !== "track") {
        throw new runtime.MethodLogicError(`Entity "${handle}" is not a track.`);
    }
    return entity;
}

function resolveRevealPanel(editor, entity, panelId) {
    const clipScopedTypes = ["note", "phoneme", "parameter", "anchorNode", "dynamicMixingAnchor"];
    const timelineTypes = ["tempo", "keySignature", "label", "timeSignature"];
    const type = entity.entityType;
    if (!["track", "clip"].includes(type) && !clipScopedTypes.includes(type) && !timelineTypes.includes(type)) {
        throw new runtime.MethodLogicError(`Entity "${entity.handle}" cannot be revealed in an editor panel.`);
    }
    if (panelId !== "auto") {
        return panelId;
    }
    if (clipScopedTypes.includes(type)) {
        return "pianoRoll";
    }
    if (timelineTypes.includes(type) && editor.activeEditingArea === "pianoRoll" && editor.pianoRoll.getViewport().viewportWidth > 0) {
        return "pianoRoll";
    }
    return "arrangement";
}

function parseTimeRange(value, fit) {
    const range = requireObject(value, 'Parameter "time"');
    const start = requireInteger(range.start, "time.start", 0, maxTick);
    const length = range.length === undefined && !fit ? 0 : requireInteger(range.length, "time.length", fit ? 1 : 0, maxTick);
    if (start + length > maxTick) {
        throw new RangeError("The end of the time range exceeds the maximum project tick.");
    }
    return { start, length };
}

function parsePitchRange(value) {
    const range = requireObject(value, 'Parameter "pitch"');
    const minKey = requireInteger(range.minKey, "pitch.minKey", 0, 127);
    const maxKey = requireInteger(range.maxKey === undefined ? minKey : range.maxKey, "pitch.maxKey", minKey, 127);
    return { minKey, maxKey };
}

function summarizeProject(project) {
    return { id: project.id, displayName: project.displayName };
}

function summarizeTrack(track) {
    return { handle: track.handle, name: track.name };
}

function summarizeEditingClip(clip) {
    if (clip === null) {
        return null;
    }
    const track = clip.clipSequence !== null ? clip.clipSequence.track : null;
    return {
        handle: clip.handle,
        name: clip.name,
        trackHandle: track !== null ? track.handle : null,
        trackName: track !== null ? track.name : null,
        position: clip.position,
        clipLength: clip.clipLength,
    };
}

function summarizeViewport(panel) {
    const viewport = panel.getViewport();
    if (panel.id === "mixer") {
        return {
            scrollOffset: viewport.scrollOffset,
            contentWidth: viewport.contentWidth,
            viewportWidth: viewport.viewportWidth,
            viewportHeight: viewport.viewportHeight,
            visibleTracks: viewport.visibleTracks.map(summarizeTrack),
        };
    }

    const result = {
        startTick: viewport.startTick,
        visibleTicks: viewport.visibleTicks,
        endTick: viewport.endTick,
        pixelDensity: viewport.pixelDensity,
        minPixelDensity: viewport.minPixelDensity,
        maxPixelDensity: viewport.maxPixelDensity,
        viewportWidth: viewport.viewportWidth,
        viewportHeight: viewport.viewportHeight,
    };
    if (panel.id === "arrangement") {
        return Object.assign(result, {
            trackScrollOffset: viewport.trackScrollOffset,
            totalTrackHeight: viewport.totalTrackHeight,
            visibleTracks: viewport.visibleTracks.map(summarizeTrack),
        });
    }
    return Object.assign(result, {
        topKey: viewport.topKey,
        bottomKey: viewport.bottomKey,
        visibleKeys: viewport.visibleKeys,
        keyPixelDensity: viewport.keyPixelDensity,
        minKeyPixelDensity: viewport.minKeyPixelDensity,
        maxKeyPixelDensity: viewport.maxKeyPixelDensity,
    });
}

function summarizeAdditionalTracks(lanes) {
    return {
        available: lanes.getAvailable(),
        visibleIds: lanes.getVisibleIds(),
    };
}

function summarizeParameterRow(row) {
    return {
        index: row.index,
        editingParameterId: row.editingParameterId,
        referenceParameterId: row.referenceParameterId,
        editingParameterDisplayName: row.editingParameterDisplayName,
        referenceParameterDisplayName: row.referenceParameterDisplayName,
        editingSupported: row.editingSupported,
        editingAvailable: row.editingAvailable,
        editingParameterExists: row.editingParameterExists,
        referenceSupported: row.referenceSupported,
        referenceAvailable: row.referenceAvailable,
        referenceParameterExists: row.referenceParameterExists,
    };
}

function summarizeParameterEditor(parameterEditor) {
    return {
        rowCount: parameterEditor.rowCount,
        currentRowIndex: parameterEditor.currentRowIndex,
        transformEditing: parameterEditor.transformEditing,
        rows: parameterEditor.rows.map(summarizeParameterRow),
        availableParameters: parameterEditor.getAvailableParameters(),
    };
}

function summarizePanel(panel, detail) {
    const result = {
        shown: panel.shown,
        active: panel.active,
        tool: panel.tool,
    };
    if (!detail) {
        return result;
    }

    result.viewport = summarizeViewport(panel);
    if (panel.id === "arrangement") {
        Object.assign(result, {
            snap: panel.getSnap(),
            autoPageScrolling: panel.autoPageScrolling,
            trackListWidth: panel.trackListWidth,
            additionalTracks: summarizeAdditionalTracks(panel.additionalTracks),
        });
    } else if (panel.id === "pianoRoll") {
        Object.assign(result, {
            snap: panel.getSnap(),
            pitchToolActive: panel.pitchToolActive,
            autoPageScrolling: panel.autoPageScrolling,
            scaleHighlightEnabled: panel.scaleHighlightEnabled,
            implicitNoteLength: panel.implicitNoteLength,
            trackSelectorVisible: panel.trackSelectorVisible,
            trackSelectorWidth: panel.trackSelectorWidth,
            visibleOverlayTracks: panel.getVisibleOverlayTracks().map(summarizeTrack),
            additionalTracks: summarizeAdditionalTracks(panel.additionalTracks),
            bottomAdditionalTracks: summarizeAdditionalTracks(panel.bottomAdditionalTracks),
            parameterEditor: summarizeParameterEditor(panel.parameterEditor),
            dynamicMixingAvailable: panel.dynamicMixing.available,
        });
    }
    return result;
}

function summarizeSelection(selection) {
    return {
        type: selection.type,
        currentHandle: selection.current !== null ? selection.current.handle : null,
        count: selection.count,
        hasSelection: selection.hasSelection,
    };
}

module.exports = defineScript({
    id: "org.diffscope.editor-mcp-helpers",
    name: "Editor MCP Helpers",
    version: "1.0.0",
    description: "Provides visual editor inspection, navigation, screenshots, and editing context controls for DiffScope projects.",
    actions: [],
    methods: [
        {
            name: "get_editor_state",
            description: "Returns the active editing area, current singing clip, and visual editor panel states. Detailed states include viewports, snap settings, available additional tracks and parameters, and track overlays as applicable. All time coordinates in the viewports use project ticks.",
            params: [
                projectIdParameter,
                {
                    name: "panel",
                    description: "Optional panel for detailed inspection. If omitted, returns detailed states for all three panels. Basic visibility, activation, and tool state are always returned for every panel.",
                    schema: panelIdSchema,
                    required: false,
                },
            ],
            result: {
                name: "editorState",
                schema: objectSchema({
                    project: projectRefSchema,
                    activeEditingArea: panelIdSchema,
                    editingClip: editingClipSchema,
                    panels: objectSchema({
                        arrangement: arrangementStateSchema,
                        pianoRoll: pianoRollStateSchema,
                        mixer: mixerStateSchema,
                    }),
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const panelId = params.panel === undefined ? undefined : requireEnum(params.panel, "panel", panelIds);
                const editor = editorModule.getEditor(project);

                return {
                    project: summarizeProject(project),
                    activeEditingArea: editor.activeEditingArea,
                    editingClip: summarizeEditingClip(editor.pianoRoll.editingClip),
                    panels: {
                        arrangement: summarizePanel(editor.arrangement, panelId === undefined || panelId === "arrangement"),
                        pianoRoll: summarizePanel(editor.pianoRoll, panelId === undefined || panelId === "pianoRoll"),
                        mixer: summarizePanel(editor.mixer, panelId === undefined || panelId === "mixer"),
                    },
                };
            },
        },
        {
            name: "reveal_entity",
            description: "Navigates the visual editor to a track, clip, note, phoneme, parameter, anchor, or timeline entity. Can open a singing clip in the piano roll, select the target or its selectable ancestor, and fit the viewport to the entity. Switching the editing clip may clear the selection.",
            params: [
                projectIdParameter,
                {
                    name: "entityHandle",
                    description: "Entity handle from a project inspection tool such as `get_project_overview`, `get_selection`, or `get_clip_notes`, or from a script.",
                    schema: { type: "string" },
                    required: true,
                },
                {
                    name: "panel",
                    description: "Optional target panel. Defaults to auto, which uses the arrangement for tracks and clips, the piano roll for clip-scoped entities, and an available active piano roll or the arrangement for timeline entities. Use pianoRoll explicitly to open a singing clip or mixer to locate a track.",
                    schema: { type: "string", enum: ["auto"].concat(panelIds) },
                    required: false,
                },
                {
                    name: "select",
                    description: "Whether to select the entity or its nearest selectable ancestor and set it as current. Ignored for time signatures. Defaults to false.",
                    schema: { type: "boolean" },
                    required: false,
                },
                {
                    name: "fit",
                    description: "Whether to adjust zoom to fit the entity's time or pitch span if applicable. In the piano roll, fits the time span of a singing clip and the pitch range of its visible notes. Defaults to false.",
                    schema: { type: "boolean" },
                    required: false,
                },
            ],
            result: {
                name: "revealResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    entityHandle: { type: "string" },
                    entityType: { type: "string" },
                    panel: panelIdSchema,
                    revealed: { type: "boolean", description: "Whether the target panel had positive viewport size on at least one scrolled axis." },
                    viewport: viewportSchema,
                    editingClip: editingClipSchema,
                    selection: selectionSummarySchema,
                }),
            },
            annotations: navigationAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const entity = resolveEntity(project, requireString(params.entityHandle, "entityHandle"));
                const requestedPanel = params.panel === undefined ? "auto" : requireEnum(params.panel, "panel", ["auto"].concat(panelIds));
                const select = optionalBoolean(params.select, false, "select");
                const fit = optionalBoolean(params.fit, false, "fit");
                const editor = editorModule.getEditor(project);
                const panelId = resolveRevealPanel(editor, entity, requestedPanel);
                const revealed = editor.revealEntity(entity, { panel: panelId, select, fit });

                return {
                    project: summarizeProject(project),
                    entityHandle: entity.handle,
                    entityType: entity.entityType,
                    panel: panelId,
                    revealed,
                    viewport: summarizeViewport(editor[panelId]),
                    editingClip: summarizeEditingClip(editor.pianoRoll.editingClip),
                    selection: summarizeSelection(project.document.selection),
                };
            },
        },
        {
            name: "reveal_range",
            description: "Scrolls or zooms the arrangement or piano roll to reveal a project time range, a MIDI pitch range, or both. The arrangement requires a time range. Pitch ranges are available in the piano roll.",
            params: [
                projectIdParameter,
                {
                    name: "panel",
                    description: "Target timeline panel.",
                    schema: timelinePanelIdSchema,
                    required: true,
                },
                {
                    name: "time",
                    description: "Project-tick interval. Length defaults to zero for reveal operations and must be positive when fit is true. The end tick must not exceed 2147483647.",
                    schema: objectSchema({
                        start: { type: "integer", minimum: 0, maximum: maxTick },
                        length: { type: "integer", minimum: 0, maximum: maxTick },
                    }, ["start"]),
                    required: false,
                },
                {
                    name: "pitch",
                    description: "Inclusive MIDI key interval from 0 through 127. The upper key defaults to minKey.",
                    schema: objectSchema({
                        minKey: { type: "integer", minimum: 0, maximum: 127 },
                        maxKey: { type: "integer", minimum: 0, maximum: 127 },
                    }, ["minKey"]),
                    required: false,
                },
                {
                    name: "fit",
                    description: "Whether to adjust zoom within the allowed scale limits. Defaults to false, which scrolls without changing zoom.",
                    schema: { type: "boolean" },
                    required: false,
                },
            ],
            result: {
                name: "rangeResult",
                schema: objectSchema({
                    project: projectRefSchema,
                    panel: timelinePanelIdSchema,
                    revealed: { type: "boolean", description: "Whether at least one requested axis had positive viewport size." },
                    viewport: { oneOf: [arrangementViewportSchema, pianoRollViewportSchema] },
                    editingClip: editingClipSchema,
                }),
            },
            annotations: navigationAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const panelId = requireEnum(params.panel, "panel", timelinePanelIds);
                const fit = optionalBoolean(params.fit, false, "fit");
                const time = params.time === undefined ? undefined : parseTimeRange(params.time, fit);
                const pitch = params.pitch === undefined ? undefined : parsePitchRange(params.pitch);
                if (time === undefined && pitch === undefined) {
                    throw new runtime.MethodLogicError("Specify at least one of \"time\" or \"pitch\".");
                }
                if (panelId === "arrangement" && pitch !== undefined) {
                    throw new runtime.MethodLogicError("Pitch ranges require the piano roll.");
                }

                const editor = editorModule.getEditor(project);
                const panel = editor[panelId];
                let revealed;
                if (panelId === "arrangement") {
                    revealed = fit ? panel.fitTimeRange(time.start, time.length) : panel.revealTimeRange(time.start, time.length);
                } else {
                    const target = {};
                    if (time !== undefined) {
                        target.time = time;
                    }
                    if (pitch !== undefined) {
                        target.pitch = pitch;
                    }
                    revealed = fit ? panel.fitRange(target) : panel.revealRange(target);
                }

                return {
                    project: summarizeProject(project),
                    panel: panelId,
                    revealed,
                    viewport: summarizeViewport(panel),
                    editingClip: summarizeEditingClip(editor.pianoRoll.editingClip),
                };
            },
        },
        {
            name: "get_editor_screenshot",
            description: "Captures the contents of a visual editor panel as a PNG image attachment, excluding docking chrome and the header toolbar. The result includes the panel viewport for interpreting the visible timeline and pitch coordinates. The panel must be visible and have positive capture area.",
            params: [
                projectIdParameter,
                {
                    name: "panel",
                    description: "Optional panel to capture. Defaults to the active editing area.",
                    schema: panelIdSchema,
                    required: false,
                },
            ],
            result: {
                name: "screenshot",
                schema: objectSchema({
                    project: projectRefSchema,
                    panel: panelIdSchema,
                    mimeType: { type: "string" },
                    byteLength: { type: "integer", minimum: 0 },
                    viewport: viewportSchema,
                    editingClip: editingClipSchema,
                }),
            },
            annotations: readOnlyAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const editor = editorModule.getEditor(project);
                const panelId = params.panel === undefined ? editor.activeEditingArea : requireEnum(params.panel, "panel", panelIds);
                const panel = editor[panelId];
                const viewport = summarizeViewport(panel);
                const bytes = panel.getScreenshot();
                runtime.addMediaContentResult("image", bytes, "image/png");

                return {
                    project: summarizeProject(project),
                    panel: panelId,
                    mimeType: "image/png",
                    byteLength: bytes.byteLength,
                    viewport,
                    editingClip: summarizeEditingClip(editor.pianoRoll.editingClip),
                };
            },
        },
        {
            name: "set_piano_roll_parameter",
            description: "Configures a piano roll parameter editor row for the current editing clip, including its edited parameter, reference parameter, and edited or transform layer. Makes the requested row current. Changing the editing parameter or layer may clear the selection. Use `get_editor_state` to discover parameter IDs and rows.",
            params: [
                projectIdParameter,
                {
                    name: "rowIndex",
                    description: "Optional zero-based index of an existing parameter row. Defaults to the current row.",
                    schema: { type: "integer", minimum: 0 },
                    required: false,
                },
                {
                    name: "parameterId",
                    description: "Optional edited parameter ID. Use an empty string to unset it. Unregistered IDs are accepted. The built-in pitch parameter is edited in the piano roll note area.",
                    schema: { type: "string" },
                    required: false,
                },
                {
                    name: "referenceParameterId",
                    description: "Optional reference parameter ID. Use an empty string to unset it. The built-in pitch parameter is unavailable in these rows.",
                    schema: { type: "string" },
                    required: false,
                },
                {
                    name: "layer",
                    description: "Optional parameter editing layer. The layer applies to the entire parameter editor.",
                    schema: { type: "string", enum: ["edited", "transform"] },
                    required: false,
                },
            ],
            result: {
                name: "parameterEditorState",
                schema: objectSchema({
                    project: projectRefSchema,
                    editingClip: editingClipSchema,
                    parameterEditor: parameterEditorSchema,
                    selection: selectionSummarySchema,
                }),
            },
            annotations: stateUpdateAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const parameterId = optionalString(params.parameterId, "parameterId");
                const referenceParameterId = optionalString(params.referenceParameterId, "referenceParameterId");
                const layer = params.layer === undefined ? undefined : requireEnum(params.layer, "layer", ["edited", "transform"]);
                if (parameterId === "pitch" || referenceParameterId === "pitch") {
                    throw new RangeError("The built-in pitch parameter is unavailable in parameter editor rows.");
                }

                const pianoRoll = editorModule.getEditor(project).pianoRoll;
                const parameterEditor = pianoRoll.parameterEditor;
                const rowIndex = params.rowIndex === undefined ? parameterEditor.currentRowIndex : requireInteger(params.rowIndex, "rowIndex", 0, parameterEditor.rowCount - 1);
                const row = parameterEditor.rows[rowIndex];
                if (parameterEditor.currentRowIndex !== rowIndex) {
                    parameterEditor.currentRowIndex = rowIndex;
                }
                if (parameterId !== undefined && row.editingParameterId !== parameterId) {
                    row.editingParameterId = parameterId;
                }
                if (referenceParameterId !== undefined && row.referenceParameterId !== referenceParameterId) {
                    row.referenceParameterId = referenceParameterId;
                }
                if (layer !== undefined && parameterEditor.transformEditing !== (layer === "transform")) {
                    parameterEditor.transformEditing = layer === "transform";
                }

                return {
                    project: summarizeProject(project),
                    editingClip: summarizeEditingClip(pianoRoll.editingClip),
                    parameterEditor: summarizeParameterEditor(parameterEditor),
                    selection: summarizeSelection(project.document.selection),
                };
            },
        },
        {
            name: "set_track_overlay",
            description: "Enables or disables ghost-note overlays for one or more tracks in the piano roll. The current editing clip's own track is always rendered. Returns the tracks with overlay enabled in track list order.",
            params: [
                projectIdParameter,
                {
                    name: "trackHandles",
                    description: "Non-empty list of distinct track handles from `get_project_overview` or `get_editor_state`.",
                    schema: { type: "array", items: { type: "string" }, minItems: 1, uniqueItems: true },
                    required: true,
                },
                {
                    name: "visible",
                    description: "Whether to enable the overlay for the specified tracks.",
                    schema: { type: "boolean" },
                    required: true,
                },
            ],
            result: {
                name: "overlayState",
                schema: objectSchema({
                    project: projectRefSchema,
                    editingClip: editingClipSchema,
                    visibleOverlayTracks: { type: "array", items: trackRefSchema },
                }),
            },
            annotations: stateUpdateAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const handles = requireDistinctStrings(params.trackHandles, "trackHandles");
                if (handles.length === 0) {
                    throw new RangeError("Parameter \"trackHandles\" must not be empty.");
                }
                const visible = requireBoolean(params.visible, "visible");
                const tracks = handles.map(handle => resolveTrack(project, handle));
                const pianoRoll = editorModule.getEditor(project).pianoRoll;
                for (const track of tracks) {
                    if (pianoRoll.isTrackOverlayVisible(track) !== visible) {
                        pianoRoll.setTrackOverlayVisible(track, visible);
                    }
                }

                return {
                    project: summarizeProject(project),
                    editingClip: summarizeEditingClip(pianoRoll.editingClip),
                    visibleOverlayTracks: pianoRoll.getVisibleOverlayTracks().map(summarizeTrack),
                };
            },
        },
        {
            name: "set_additional_tracks",
            description: "Replaces the ordered list of visible additional track lanes in the arrangement or piano roll. Use `get_editor_state` to discover registered lane IDs and their visibility before changing the list.",
            params: [
                projectIdParameter,
                {
                    name: "panel",
                    description: "Target editor panel.",
                    schema: timelinePanelIdSchema,
                    required: true,
                },
                {
                    name: "slot",
                    description: "Optional lane slot. Defaults to top. The bottom slot is available only in the piano roll.",
                    schema: { type: "string", enum: ["top", "bottom"] },
                    required: false,
                },
                {
                    name: "visibleIds",
                    description: "Complete ordered list of distinct registered lane IDs to show in the slot. An empty list hides all lanes in the slot.",
                    schema: { type: "array", items: { type: "string" }, uniqueItems: true },
                    required: true,
                },
            ],
            result: {
                name: "additionalTrackState",
                schema: objectSchema({
                    project: projectRefSchema,
                    panel: timelinePanelIdSchema,
                    slot: { type: "string", enum: ["top", "bottom"] },
                    additionalTracks: additionalTracksSchema,
                }),
            },
            annotations: stateUpdateAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const panelId = requireEnum(params.panel, "panel", timelinePanelIds);
                const slot = params.slot === undefined ? "top" : requireEnum(params.slot, "slot", ["top", "bottom"]);
                const visibleIds = requireDistinctStrings(params.visibleIds, "visibleIds");
                if (panelId === "arrangement" && slot === "bottom") {
                    throw new runtime.MethodLogicError("The bottom lane slot requires the piano roll.");
                }

                const panel = editorModule.getEditor(project)[panelId];
                const lanes = slot === "bottom" ? panel.bottomAdditionalTracks : panel.additionalTracks;
                lanes.setVisibleIds(visibleIds);

                return {
                    project: summarizeProject(project),
                    panel: panelId,
                    slot,
                    additionalTracks: summarizeAdditionalTracks(lanes),
                };
            },
        },
        {
            name: "set_editor_tool",
            description: "Changes the interactive editing tool of the specified visual editor panel. Switching between note, free-pitch, and anchor-pitch tools in the piano roll may clear the selection.",
            params: [
                projectIdParameter,
                {
                    name: "panel",
                    description: "Target editor panel.",
                    schema: panelIdSchema,
                    required: true,
                },
                {
                    name: "tool",
                    description: "Tool to activate. The arrangement and piano roll support note tools. The piano roll also supports pitch tools, and the mixer supports pointer and hand tools.",
                    schema: { type: "string", enum: panelTools.pianoRoll },
                    required: true,
                },
            ],
            result: {
                name: "toolState",
                schema: objectSchema({
                    project: projectRefSchema,
                    panel: panelIdSchema,
                    tool: { type: "string", enum: panelTools.pianoRoll },
                    selection: selectionSummarySchema,
                }),
            },
            annotations: stateUpdateAnnotations,
            execute(rawParams) {
                const params = requireParamsObject(rawParams);
                const project = resolveProject(optionalString(params.projectId, "projectId"));
                const panelId = requireEnum(params.panel, "panel", panelIds);
                const tool = requireEnum(params.tool, "tool", panelTools[panelId]);
                const panel = editorModule.getEditor(project)[panelId];
                if (panel.tool !== tool) {
                    panel.tool = tool;
                }

                return {
                    project: summarizeProject(project),
                    panel: panelId,
                    tool: panel.tool,
                    selection: summarizeSelection(project.document.selection),
                };
            },
        },
    ],
});
