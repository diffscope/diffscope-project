// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

((bridge) => {
    "use strict";

    const emptyBuffer = new ArrayBuffer(0);
    const maxTick = 2147483647;
    const freeze = Object.freeze;
    const define = Object.defineProperty;
    const own = (object, name) => Object.prototype.hasOwnProperty.call(object, name);
    const oneOf = (value, values, name) => {
        if (typeof value !== "string")
            throw new TypeError(name + " must be a string.");
        if (values.indexOf(value) < 0)
            throw new RangeError(name + " is out of range.");
        return value;
    };
    class EditorError extends Error {
        constructor(result) {
            super(result.message);
            this.name = "EditorError";
            this.code = result.code;
            this.operation = result.operation;
        }
    }

    class FallbackCoreError extends Error {
        constructor(result) {
            super(result && result.message ? result.message : "Core error.");
            this.name = "CoreError";
            this.code = result && result.code ? result.code : "unknown";
            this.operation = result && result.operation ? result.operation : "unknown";
            this.project = null;
        }
    }
    let coreErrorConstructor = null;
    const CoreErrorClass = () => coreErrorConstructor || FallbackCoreError;
    const captureCoreError = project => {
        if (coreErrorConstructor || typeof project.save !== "function")
            return;
        try {
            project.save.call({});
        } catch (error) {
            if (error && error.name === "CoreError" && typeof error.constructor === "function")
                coreErrorConstructor = error.constructor;
        }
    };
    const coreError = (code, message, operation) => {
        const CoreError = CoreErrorClass();
        return new CoreError({
            code,
            message,
            operation: operation || "access",
            project: null,
        });
    };
    const invalidObject = () => {
        throw coreError("invalidObject", "The editor object is no longer available.");
    };
    const result = value => {
        if (!value || value.ok !== true) {
            if (value && value.category === "core") {
                const CoreError = CoreErrorClass();
                throw new CoreError(value);
            }
            if (value && value.category === "editor")
                throw new EditorError(value);
            if (value && value.category === "range")
                throw new RangeError(value.message);
            if (value && value.category === "type")
                throw new TypeError(value.message);
            throw new EditorError(value || { code: "unknown", operation: "unknown", message: "The host returned an invalid editor result." });
        }
        return value.value;
    };
    const call = (operation, args) => result(bridge.invoke(operation, args || [], emptyBuffer));
    const editorInfo = id => call("editorInfo", [id]);
    const ensureValid = id => {
        const info = editorInfo(id);
        if (!info.valid)
            invalidObject();
        return info;
    };

    const object = (value, name) => {
        if (value === null || typeof value !== "object" || Array.isArray(value))
            throw new TypeError(name + " must be an object.");
        return value;
    };
    const array = (value, name) => {
        if (!Array.isArray(value))
            throw new TypeError(name + " must be an array.");
        return value;
    };
    const string = (value, name) => {
        if (typeof value !== "string")
            throw new TypeError(name + " must be a string.");
        return value;
    };
    const boolean = (value, name) => {
        if (typeof value !== "boolean")
            throw new TypeError(name + " must be a boolean.");
        return value;
    };
    const number = (value, minimum, maximum, name) => {
        if (typeof value !== "number")
            throw new TypeError(name + " must be a number.");
        if (!Number.isFinite(value) || value < minimum || value > maximum)
            throw new RangeError(name + " is out of range.");
        return value;
    };
    const integer = (value, minimum, maximum, name) => {
        if (typeof value !== "number")
            throw new TypeError(name + " must be a number.");
        if (!Number.isFinite(value) || !Number.isInteger(value) || value < minimum || value > maximum)
            throw new RangeError(name + " is out of range.");
        return value;
    };
    const tick = (value, name) => integer(value, 0, maxTick, name);
    const property = (target, name, getter, setter) => define(target, name, {
        enumerable: true,
        get: getter,
        set: setter,
    });
    const method = (target, name, callback) => define(target, name, { value: callback });

    const ensureTickRange = (start, length, name) => {
        if (start + length > maxTick)
            throw new RangeError(name + " exceeds the project tick range.");
    };
    const timeRevealRange = (value, name) => {
        object(value, name);
        const start = tick(value.start, name + ".start");
        const length = value.length === undefined ? 0 : tick(value.length, name + ".length");
        ensureTickRange(start, length, name);
        return { start, length };
    };
    const timeRange = (value, name) => {
        object(value, name);
        const start = tick(value.start, name + ".start");
        const length = integer(value.length, 1, maxTick, name + ".length");
        ensureTickRange(start, length, name);
        return { start, length };
    };
    const pitchRange = (value, name) => {
        object(value, name);
        const minKey = integer(value.minKey, 0, 127, name + ".minKey");
        const maxKey = value.maxKey === undefined ? minKey : integer(value.maxKey, minKey, 127, name + ".maxKey");
        return { minKey, maxKey };
    };

    const durations = ["auto", "none", "whole", "half", "quarter", "eighth", "sixteenth", "thirtySecond", "sixtyFourth", "oneHundredTwentyEighth"];
    const tuplets = ["none", "triplet", "quintuplet"];
    const arrangementTools = ["pointer", "pencil", "scissor", "select", "hand"];
    const pianoRollTools = ["pointer", "pencil", "scissor", "select", "hand", "pitchPencil", "pitchLine", "pitchFixing", "pitchTransform", "pitchEraser", "pitchRangeSelect", "pitchPointer", "pitchPen", "pitchConvert", "pitchAnchorSelect"];
    const mixerTools = ["pointer", "hand"];
    const snapOptions = value => {
        object(value, "Options");
        const output = {};
        if (own(value, "duration"))
            output.duration = oneOf(value.duration, durations, "duration");
        if (own(value, "tuplet"))
            output.tuplet = oneOf(value.tuplet, tuplets, "tuplet");
        return output;
    };
    const alignMode = value => value === undefined ? "round" : oneOf(value, ["round", "floor", "ceil"], "Mode");
    const direction = value => {
        oneOf(value, ["previous", "next"], "Direction");
        return value === "next";
    };
    const trackArgument = value => object(value, "Track");
    const entityArgument = value => object(value, "Entity");

    const editorCache = {};
    const rows = {};
    const rowMeta = new WeakMap();

    const panelBase = (target, id, name) => {
        property(target, "id", () => {
            ensureValid(id);
            return name;
        });
        property(target, "shown", () => call("panelInfo", [id, name]).shown);
        property(target, "active", () => call("panelInfo", [id, name]).active);
        method(target, "getScreenshot", () => new Uint8Array(call("screenshot", [id, name])));
    };

    const lanes = (id, slot, resizable) => {
        const target = {};
        method(target, "getAvailable", () => call("lanes.getAvailable", [id, slot]));
        method(target, "getVisibleIds", () => call("lanes.getVisibleIds", [id, slot]));
        method(target, "isVisible", laneId => {
            string(laneId, "Lane ID");
            return call("lanes.isVisible", [id, slot, laneId]);
        });
        method(target, "show", laneId => {
            string(laneId, "Lane ID");
            return call("lanes.show", [id, slot, laneId]);
        });
        method(target, "hide", laneId => {
            string(laneId, "Lane ID");
            return call("lanes.hide", [id, slot, laneId]);
        });
        method(target, "move", (laneId, moveDirection) => {
            string(laneId, "Lane ID");
            return call("lanes.move", [id, slot, laneId, oneOf(moveDirection, ["up", "down"], "Direction")]);
        });
        method(target, "setVisibleIds", ids => {
            array(ids, "Lane IDs");
            const seen = {};
            const normalized = [];
            for (let i = 0; i < ids.length; ++i) {
                const laneId = string(ids[i], "Lane ID");
                if (own(seen, laneId))
                    throw new RangeError("Lane IDs must not contain duplicates.");
                seen[laneId] = true;
                normalized.push(laneId);
            }
            call("lanes.setVisibleIds", [id, slot, normalized]);
        });
        if (resizable) {
            method(target, "getHeight", laneId => {
                string(laneId, "Lane ID");
                return call("lanes.getHeight", [id, slot, laneId]);
            });
            method(target, "setHeight", (laneId, height) => {
                string(laneId, "Lane ID");
                number(height, 0, Number.MAX_VALUE, "Height");
                return call("lanes.setHeight", [id, slot, laneId, height]);
            });
            method(target, "resetHeight", laneId => {
                string(laneId, "Lane ID");
                return call("lanes.resetHeight", [id, slot, laneId]);
            });
        }
        return target;
    };

    const makeArrangement = id => {
        const target = {};
        let additional = null;
        panelBase(target, id, "arrangement");
        property(target, "tool", () => call("arrangement.getTool", [id]), value => call("arrangement.setTool", [id, oneOf(value, arrangementTools, "Tool")]));
        property(target, "autoPageScrolling", () => call("arrangement.getAutoPageScrolling", [id]), value => call("arrangement.setAutoPageScrolling", [id, boolean(value, "Auto page scrolling")]));
        property(target, "trackListWidth", () => call("arrangement.getTrackListWidth", [id]), value => call("arrangement.setTrackListWidth", [id, number(value, 0, Number.MAX_VALUE, "Track list width")]));
        property(target, "additionalTracks", () => additional || (additional = freeze(lanes(id, "arrangement", false))));
        method(target, "resetTrackListWidth", () => call("arrangement.resetTrackListWidth", [id]));
        method(target, "getSnap", () => call("arrangement.getSnap", [id]));
        method(target, "setSnap", options => call("arrangement.setSnap", [id, snapOptions(options)]));
        method(target, "alignTick", (value, mode) => call("arrangement.alignTick", [id, tick(value, "Tick"), alignMode(mode)]));
        method(target, "getViewport", () => call("arrangement.getViewport", [id]));
        method(target, "setViewport", options => {
            object(options, "Options");
            const output = {};
            if (own(options, "startTick"))
                output.startTick = number(options.startTick, 0, Number.MAX_VALUE, "Start tick");
            if (own(options, "pixelDensity"))
                output.pixelDensity = number(options.pixelDensity, 1e-323, Number.MAX_VALUE, "Pixel density");
            if (own(options, "trackScrollOffset"))
                output.trackScrollOffset = number(options.trackScrollOffset, 0, Number.MAX_VALUE, "Track scroll offset");
            call("arrangement.setViewport", [id, output]);
        });
        method(target, "revealTimeRange", (start, length) => {
            const normalizedStart = tick(start, "Start tick");
            const normalizedLength = length === undefined ? 0 : tick(length, "Length");
            ensureTickRange(normalizedStart, normalizedLength, "Time range");
            return call("arrangement.revealTimeRange", [id, normalizedStart, normalizedLength]);
        });
        method(target, "fitTimeRange", (start, length) => {
            const range = timeRange({ start, length }, "Time range");
            return call("arrangement.fitTimeRange", [id, range.start, range.length]);
        });
        method(target, "scrollToTrack", track => {
            trackArgument(track);
            return call("arrangement.scrollToTrack", [id, track]);
        });
        method(target, "scrollToPlayhead", () => call("arrangement.scrollToPlayhead", [id]));
        method(target, "resetZoom", () => call("arrangement.resetZoom", [id]));
        return freeze(target);
    };

    const makeRow = (editorId, rowId) => {
        if (rows[rowId])
            return rows[rowId];
        const state = () => {
            const info = call("row.info", [rowId]);
            if (!info.valid)
                throw coreError("invalidObject", "The parameter editor row is no longer available.");
            return info;
        };
        const target = {};
        property(target, "valid", () => call("row.info", [rowId]).valid);
        property(target, "index", () => call("row.info", [rowId]).index);
        property(target, "editingParameterId", () => state().editingParameterId, value => {
            state();
            string(value, "Editing parameter ID");
            if (value === "pitch")
                throw new RangeError("The built-in pitch parameter cannot be edited through a parameter row.");
            call("row.setEditingParameterId", [rowId, value]);
        });
        property(target, "referenceParameterId", () => state().referenceParameterId, value => {
            state();
            string(value, "Reference parameter ID");
            if (value === "pitch")
                throw new RangeError("The built-in pitch parameter cannot be used as a reference parameter.");
            call("row.setReferenceParameterId", [rowId, value]);
        });
        property(target, "editingParameterDisplayName", () => state().editingParameterDisplayName);
        property(target, "referenceParameterDisplayName", () => state().referenceParameterDisplayName);
        property(target, "editingSupported", () => state().editingSupported);
        property(target, "editingAvailable", () => state().editingAvailable);
        property(target, "editingParameterExists", () => state().editingParameterExists);
        property(target, "referenceSupported", () => state().referenceSupported);
        property(target, "referenceAvailable", () => state().referenceAvailable);
        property(target, "referenceParameterExists", () => state().referenceParameterExists);
        method(target, "swapParameters", () => {
            state();
            call("row.swap", [rowId]);
        });
        rowMeta.set(target, { id: rowId, editorId });
        rows[rowId] = freeze(target);
        return rows[rowId];
    };

    const makeParameterEditor = id => {
        const target = {};
        const state = () => call("parameter.getState", [id]);
        property(target, "rows", () => {
            const value = state();
            const output = [];
            for (let i = 0; i < value.rows.length; ++i)
                output.push(makeRow(id, value.rows[i]));
            return output;
        });
        property(target, "rowCount", () => state().rows.length);
        property(target, "currentRowIndex", () => state().currentRowIndex, value => {
            const valueState = state();
            integer(value, 0, valueState.rows.length - 1, "Current row index");
            call("parameter.setCurrentRowIndex", [id, value]);
        });
        property(target, "currentRow", () => {
            const value = state();
            if (value.currentRowId === null)
                invalidObject();
            return makeRow(id, value.currentRowId);
        });
        property(target, "transformEditing", () => state().transformEditing, value => call("parameter.setTransformEditing", [id, boolean(value, "Transform editing")]));
        method(target, "getAvailableParameters", () => state().availableParameters);
        method(target, "addRow", () => makeRow(id, call("parameter.addRow", [id])));
        method(target, "removeRow", row => {
            if (typeof row === "number") {
                const value = state();
                integer(row, 0, value.rows.length - 1, "Row index");
                return call("parameter.removeRowAt", [id, row]);
            }
            object(row, "Parameter editor row");
            const metadata = rowMeta.get(row);
            if (!metadata)
                throw new TypeError("The target must be a parameter editor row or an index.");
            if (metadata.editorId !== id)
                throw coreError("invalidObject", "The parameter editor row belongs to another editor.");
            return call("parameter.removeRowById", [id, metadata.id]);
        });
        return freeze(target);
    };

    const makePianoRoll = id => {
        const target = {};
        let additional = null;
        let bottomAdditional = null;
        let parameterEditor = null;
        let dynamicMixing = null;
        panelBase(target, id, "pianoRoll");
        property(target, "tool", () => call("piano.getTool", [id]), value => call("piano.setTool", [id, oneOf(value, pianoRollTools, "Tool")]));
        property(target, "pitchToolActive", () => call("piano.isPitchToolActive", [id]));
        property(target, "autoPageScrolling", () => call("piano.getAutoPageScrolling", [id]), value => call("piano.setAutoPageScrolling", [id, boolean(value, "Auto page scrolling")]));
        property(target, "scaleHighlightEnabled", () => call("piano.isScaleHighlightEnabled", [id]), value => call("piano.setScaleHighlightEnabled", [id, boolean(value, "Scale highlight")]));
        property(target, "implicitNoteLength", () => call("piano.getImplicitNoteLength", [id]), value => call("piano.setImplicitNoteLength", [id, integer(value, 1, maxTick, "Implicit note length")]));
        property(target, "trackSelectorVisible", () => call("piano.isTrackSelectorVisible", [id]), value => call("piano.setTrackSelectorVisible", [id, boolean(value, "Track selector visibility")]));
        property(target, "trackSelectorWidth", () => call("piano.getTrackSelectorWidth", [id]), value => call("piano.setTrackSelectorWidth", [id, number(value, 0, Number.MAX_VALUE, "Track selector width")]));
        property(target, "editingClip", () => call("piano.getEditingClip", [id]));
        property(target, "additionalTracks", () => additional || (additional = freeze(lanes(id, "pianoTop", false))));
        property(target, "bottomAdditionalTracks", () => bottomAdditional || (bottomAdditional = freeze(lanes(id, "pianoBottom", true))));
        property(target, "parameterEditor", () => parameterEditor || (parameterEditor = makeParameterEditor(id)));
        property(target, "dynamicMixing", () => dynamicMixing || (dynamicMixing = freeze({
            get available() {
                return call("parameter.getState", [id]).dynamicMixingAvailable;
            },
        })));
        method(target, "resetTrackSelectorWidth", () => call("piano.resetTrackSelectorWidth", [id]));
        method(target, "setEditingClip", (clip, options) => {
            if (clip !== null)
                object(clip, "Clip");
            const input = options === undefined ? {} : object(options, "Options");
            const reveal = own(input, "reveal") ? boolean(input.reveal, "Reveal") : true;
            call("piano.setEditingClip", [id, clip, reveal]);
        });
        method(target, "editTrack", track => {
            trackArgument(track);
            return call("piano.editTrack", [id, track]);
        });
        method(target, "editAdjacentClip", value => call("piano.editAdjacentClip", [id, direction(value)]));
        method(target, "editAdjacentTrack", value => call("piano.editAdjacentTrack", [id, direction(value)]));
        method(target, "isTrackOverlayVisible", track => {
            trackArgument(track);
            return call("piano.isTrackOverlayVisible", [id, track]);
        });
        method(target, "setTrackOverlayVisible", (track, visible) => {
            trackArgument(track);
            call("piano.setTrackOverlayVisible", [id, track, boolean(visible, "Visible")]);
        });
        method(target, "getVisibleOverlayTracks", () => call("piano.getVisibleOverlayTracks", [id]));
        method(target, "getSnap", () => call("piano.getSnap", [id]));
        method(target, "setSnap", options => call("piano.setSnap", [id, snapOptions(options)]));
        method(target, "alignTick", (value, mode) => call("piano.alignTick", [id, tick(value, "Tick"), alignMode(mode)]));
        method(target, "getViewport", () => call("piano.getViewport", [id]));
        method(target, "setViewport", options => {
            object(options, "Options");
            const output = {};
            if (own(options, "startTick"))
                output.startTick = number(options.startTick, 0, Number.MAX_VALUE, "Start tick");
            if (own(options, "pixelDensity"))
                output.pixelDensity = number(options.pixelDensity, 1e-323, Number.MAX_VALUE, "Pixel density");
            if (own(options, "topKey"))
                output.topKey = number(options.topKey, 0, 128, "Top key");
            if (own(options, "keyPixelDensity"))
                output.keyPixelDensity = number(options.keyPixelDensity, 1e-323, Number.MAX_VALUE, "Key pixel density");
            call("piano.setViewport", [id, output]);
        });
        method(target, "revealRange", value => {
            object(value, "Target");
            const output = {};
            if (own(value, "time") && value.time !== undefined)
                output.time = timeRevealRange(value.time, "Time");
            if (own(value, "pitch") && value.pitch !== undefined)
                output.pitch = pitchRange(value.pitch, "Pitch");
            return call("piano.revealRange", [id, output]);
        });
        method(target, "fitRange", value => {
            object(value, "Target");
            const output = {};
            if (own(value, "time") && value.time !== undefined)
                output.time = timeRange(value.time, "Time");
            if (own(value, "pitch") && value.pitch !== undefined)
                output.pitch = pitchRange(value.pitch, "Pitch");
            return call("piano.fitRange", [id, output]);
        });
        method(target, "scrollToPlayhead", () => call("piano.scrollToPlayhead", [id]));
        method(target, "resetZoom", axis => call("piano.resetZoom", [id, axis === undefined ? "both" : oneOf(axis, ["horizontal", "vertical", "both"], "Axis")]));
        return freeze(target);
    };

    const makeMixer = id => {
        const target = {};
        panelBase(target, id, "mixer");
        property(target, "tool", () => call("mixer.getTool", [id]), value => call("mixer.setTool", [id, oneOf(value, mixerTools, "Tool")]));
        method(target, "getViewport", () => call("mixer.getViewport", [id]));
        method(target, "setViewport", options => {
            object(options, "Options");
            const output = {};
            if (own(options, "scrollOffset"))
                output.scrollOffset = number(options.scrollOffset, 0, Number.MAX_VALUE, "Scroll offset");
            call("mixer.setViewport", [id, output]);
        });
        method(target, "scrollToTrack", track => {
            trackArgument(track);
            return call("mixer.scrollToTrack", [id, track]);
        });
        return freeze(target);
    };

    const makeEditor = (id, project) => {
        const target = {};
        let arrangementPanel = null;
        let pianoRollPanel = null;
        let mixerPanel = null;
        property(target, "valid", () => editorInfo(id).valid);
        property(target, "project", () => {
            ensureValid(id);
            return project;
        });
        property(target, "activeEditingArea", () => ensureValid(id).activeEditingArea);
        property(target, "arrangement", () => {
            ensureValid(id);
            if (!arrangementPanel)
                arrangementPanel = makeArrangement(id);
            return arrangementPanel;
        });
        property(target, "pianoRoll", () => {
            ensureValid(id);
            if (!pianoRollPanel)
                pianoRollPanel = makePianoRoll(id);
            return pianoRollPanel;
        });
        property(target, "mixer", () => {
            ensureValid(id);
            if (!mixerPanel)
                mixerPanel = makeMixer(id);
            return mixerPanel;
        });
        method(target, "revealEntity", (entity, options) => {
            ensureValid(id);
            entityArgument(entity);
            const input = options === undefined ? {} : object(options, "Options");
            const output = {};
            output.panel = own(input, "panel") ? oneOf(input.panel, ["auto", "arrangement", "pianoRoll", "mixer"], "Panel") : "auto";
            output.select = own(input, "select") ? boolean(input.select, "Select") : false;
            output.fit = own(input, "fit") ? boolean(input.fit, "Fit") : false;
            return call("revealEntity", [id, entity, output]);
        });
        return freeze(target);
    };

    const exports = freeze({
        EditorError,
        getEditor(project) {
            object(project, "Project");
            const id = call("getEditor", [project]);
            captureCoreError(project);
            if (!editorCache[id]) {
                const value = makeEditor(id, project);
                define(editorCache, id, { value, enumerable: true });
            }
            return editorCache[id];
        },
    });

    return { exports };
})
