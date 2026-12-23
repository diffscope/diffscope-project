// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

((bridge) => {
    "use strict";

    const errorToken = Symbol("SynthError");
    const emptyBuffer = new ArrayBuffer(0);
    const maxTick = 2147483647;
    const minInt32 = -2147483648;
    const maxInt32 = 2147483647;

    class SynthError extends Error {
        constructor(token, result) {
            if (token !== errorToken) {
                throw new TypeError("SynthError cannot be constructed directly.");
            }
            super(result.message);
            this.name = "SynthError";
            this.code = result.code;
            this.operation = result.operation;
            this.errorPayload = result.errorPayload === undefined ? null : result.errorPayload;
        }
    }

    const messages = Object.freeze({
        invalidObject: "The project or document object is no longer available.",
        invalidState: "An action or method must be executing.",
        invalidData: "The supplied objects do not belong to the required document or contain duplicates.",
        transactionConflict: "The document cannot be accessed in its current transaction state.",
        unsupportedOperation: "The requested operation is unsupported.",
        sourceUnavailable: "The audio source is unavailable.",
        decodeFailed: "Could not decode the requested audio data.",
        compressionConflict: "Embedding would replace a shared lossless copy with lossy audio.",
        alreadyExists: "The destination file already exists.",
        serviceUnavailable: "No enabled healthy synthesis service is available.",
        unknownService: "The synthesis service instance does not exist.",
        unknownArchitecture: "The synthesis architecture is unavailable.",
        unknownSinger: "The synthesis singer is unavailable.",
        unsupportedPipeline: "The synthesis pipeline does not support this operation.",
        schemaUnavailable: "The JSON schema is unavailable or uses unsupported assertions.",
        invalidConfiguration: "The synthesis configuration is invalid.",
        unknownPiece: "The synthesis piece does not exist in this project.",
        unknownTask: "The synthesis task does not exist.",
        unknownExtractor: "The audio extractor is unavailable.",
        unknownPackage: "The package is not installed.",
        synthesisFailed: "Synthesis failed.",
        extractionFailed: "Audio extraction failed.",
        tempoPlanFailed: "The tempo plan is invalid or could not be applied.",
        dependencyCycle: "The parameter mappings form a dependency cycle.",
        audioUnavailable: "Synthesized audio is unavailable.",
        localServerUnavailable: "The local DSSP server is not configured or unavailable.",
        localServerFailed: "The local DSSP server operation failed.",
        packageManagerUnavailable: "DSPM is unavailable.",
        packageManagerFailed: "The DSPM operation failed.",
        timeout: "The operation timed out.",
        canceled: "The operation was canceled.",
        unknown: "An unknown synthesis error occurred.",
    });

    const call = (operation, args, data) => {
        const result = bridge.invoke(operation, args || [], data === undefined ? emptyBuffer : data);
        if (result.ok) {
            return result.value;
        }
        if (result.message === result.code) {
            result.message = result.category === "permission" && result.path
                ? `Access to "${result.path}" is required.`
                : (messages[result.code] || result.message);
        }
        switch (result.category) {
        case "core": throw new (require("diffscope:core").CoreError)(result);
        case "audio": throw new (require("diffscope:audio").AudioError)(result);
        case "permission": throw new (require("diffscope:fs").PermissionDeniedError)(result.message, result.path);
        case "file": throw new (require("diffscope:fs").FileSystemError)(Object.assign({ destinationPath: null }, result));
        case "range": throw new RangeError(result.message);
        case "type": throw new TypeError(result.message);
        default: throw new SynthError(errorToken, result);
        }
    };

    const own = (obj, key) => Object.prototype.hasOwnProperty.call(obj, key);
    const isPlainObject = value => {
        if (value === null || typeof value !== "object" || Array.isArray(value)) {
            return false;
        }
        const proto = Object.getPrototypeOf(value);
        return proto === Object.prototype || proto === null;
    };
    const isObject = value => value !== null && typeof value === "object" && !Array.isArray(value);
    const object = (value, name) => {
        if (!isObject(value)) {
            throw new TypeError(name + " must be an object.");
        }
        return value;
    };
    const options = value => value === undefined ? {} : object(value, "Options");
    const string = (value, name) => {
        if (typeof value !== "string") {
            throw new TypeError(name + " must be a string.");
        }
        return value;
    };
    const nonEmptyString = (value, name) => {
        string(value, name);
        if (value.length === 0) {
            throw new RangeError(name + " must be non-empty.");
        }
        return value;
    };
    const boolean = (value, fallback, name) => {
        if (value === undefined) {
            return fallback;
        }
        if (typeof value !== "boolean") {
            throw new TypeError((name || "Option") + " must be a boolean.");
        }
        return value;
    };
    const number = (value, minimum, maximum, name, integer) => {
        if (typeof value !== "number") {
            throw new TypeError(name + " must be a number.");
        }
        if (!Number.isFinite(value) || value < minimum || value > maximum || (integer && !Number.isSafeInteger(value))) {
            throw new RangeError(name + " is out of range.");
        }
        return value;
    };
    const positiveNumber = (value, name) => {
        if (typeof value !== "number") {
            throw new TypeError(name + " must be a number.");
        }
        if (!Number.isFinite(value) || value <= 0) {
            throw new RangeError(name + " must be a positive finite number.");
        }
        return value;
    };
    const nonNegativeNumber = (value, name) => {
        if (typeof value !== "number") {
            throw new TypeError(name + " must be a number.");
        }
        if (!Number.isFinite(value) || value < 0) {
            throw new RangeError(name + " must be a non-negative finite number.");
        }
        return value;
    };
    const timeoutOption = value => value === undefined ? undefined : number(value, 1, Number.MAX_SAFE_INTEGER, "timeoutMs", true);
    const choice = (value, choices, name) => {
        if (typeof value !== "string") {
            throw new TypeError(name + " must be a string.");
        }
        if (choices.indexOf(value) < 0) {
            throw new RangeError(name + " has an unsupported value.");
        }
        return value;
    };
    const array = (value, name, nonEmpty) => {
        if (!Array.isArray(value)) {
            throw new TypeError(name + " must be an array.");
        }
        if (nonEmpty && value.length === 0) {
            throw new RangeError(name + " must be non-empty.");
        }
        return value;
    };

    const ensureJsonValue = (value, name) => {
        const active = new Set();
        const visit = current => {
            if (current === null || typeof current === "boolean" || typeof current === "string") {
                return;
            }
            if (typeof current === "number") {
                if (!Number.isFinite(current)) {
                    throw new RangeError(name + " must be a finite JSON value.");
                }
                return;
            }
            if (typeof current !== "object" || active.has(current) || (!Array.isArray(current) && !isPlainObject(current))) {
                throw new TypeError(name + " must be a finite JSON value.");
            }
            active.add(current);
            if (Array.isArray(current)) {
                for (let i = 0; i < current.length; ++i) {
                    visit(current[i]);
                }
            } else {
                const keys = Object.keys(current);
                for (let i = 0; i < keys.length; ++i) {
                    visit(current[keys[i]]);
                }
            }
            active.delete(current);
        };
        visit(value);
        return value;
    };

    const stages = ["pronunciation", "phoneme", "duration", "parameter", "audio"];
    const taskStates = ["queued", "awaitingResponse", "streamingQueued", "synthesizing", "succeeded", "failed", "canceled"];
    const extractionTypes = ["note", "tempo", "pitch", "separation"];

    const pieceIdFromRef = (value, name) => {
        if (typeof value === "string") {
            return value;
        }
        if (isObject(value) && typeof value.id === "string") {
            return value.id;
        }
        throw new TypeError((name || "Piece reference") + " must be a SynthesisPieceId or SynthesisPieceInfo.");
    };

    const pcmFromHost = value => ({
        sampleRate: value.sampleRate,
        channels: value.channels.map(channel => new Float32Array(channel)),
    });

    const parseResynthesizeOptions = value => {
        const input = options(value);
        const out = {};
        if (input.fromStage !== undefined) {
            out.fromStage = choice(input.fromStage, stages, "fromStage");
        }
        if (input.readCache !== undefined) {
            out.readCache = boolean(input.readCache, true, "readCache");
        }
        if (input.writeCache !== undefined) {
            out.writeCache = boolean(input.writeCache, true, "writeCache");
        }
        return out;
    };

    const parseOtherSingersSource = (value, name) => {
        if (typeof value === "string") {
            if (value !== "current") {
                throw new RangeError(name + ' must be "current" or a singer sources object.');
            }
            return value;
        }
        const obj = object(value, name);
        nonEmptyString(obj.category, name + ".category");
        const singers = array(obj.singers, name + ".singers", true);
        for (let i = 0; i < singers.length; ++i) {
            object(singers[i], name + ".singers[" + i + "]");
        }
        return obj;
    };

    const parseOtherSingersTarget = value => {
        const target = object(value, "Target");
        const hasClips = target.clips !== undefined;
        const hasPieces = target.pieces !== undefined;
        if (hasClips === hasPieces) {
            throw new TypeError("Target must specify either clips or pieces.");
        }
        if (hasClips) {
            const clips = array(target.clips, "Target.clips", true);
            const normalized = [];
            for (let i = 0; i < clips.length; ++i) {
                normalized.push(object(clips[i], "Clip"));
            }
            return { clips: normalized };
        }
        const pieces = array(target.pieces, "Target.pieces", true);
        const normalized = [];
        const seen = Object.create(null);
        for (let i = 0; i < pieces.length; ++i) {
            const id = pieceIdFromRef(pieces[i], "Piece");
            if (own(seen, id)) {
                throw new RangeError("Target.pieces must not contain duplicates.");
            }
            seen[id] = true;
            normalized.push(id);
        }
        return { pieces: normalized };
    };

    const parseOtherSingersPlan = value => {
        const plan = object(value, "Plan");
        const out = {};
        if (plan.pronunciation !== undefined) {
            out.pronunciation = parseOtherSingersSource(plan.pronunciation, "Plan.pronunciation");
        }
        if (plan.phoneme !== undefined) {
            out.phoneme = parseOtherSingersSource(plan.phoneme, "Plan.phoneme");
        }
        if (plan.duration !== undefined) {
            out.duration = parseOtherSingersSource(plan.duration, "Plan.duration");
        }
        if (plan.parameters !== undefined) {
            const params = array(plan.parameters, "Plan.parameters", false);
            const normalized = [];
            const seen = Object.create(null);
            for (let i = 0; i < params.length; ++i) {
                const item = object(params[i], "Parameter mapping");
                const targetId = nonEmptyString(item.targetParameterId, "targetParameterId");
                if (own(seen, targetId)) {
                    throw new RangeError("Plan.parameters must not contain duplicate targetParameterId values.");
                }
                seen[targetId] = true;
                const entry = {
                    targetParameterId: targetId,
                    source: parseOtherSingersSource(item.source, "Parameter mapping source"),
                };
                if (item.sourceParameterId !== undefined) {
                    entry.sourceParameterId = nonEmptyString(item.sourceParameterId, "sourceParameterId");
                }
                normalized.push(entry);
            }
            out.parameters = normalized;
        }
        if (plan.readCache !== undefined) {
            out.readCache = boolean(plan.readCache, true, "readCache");
        }
        if (plan.writeCache !== undefined) {
            out.writeCache = boolean(plan.writeCache, true, "writeCache");
        }
        if (plan.timeoutMs !== undefined) {
            out.timeoutMs = timeoutOption(plan.timeoutMs);
        }
        return out;
    };

    const parseSynthesisContextSource = value => {
        const target = object(value, "Synthesis context");
        if (target.entityType === "clip") {
            if (target.valid === false || target.kind === "singing") {
                return { kind: "clip", value: target };
            }
            throw new TypeError("Synthesis context must be a SingingClip or SynthesisContextInput.");
        }
        const archId = nonEmptyString(target.architectureId, "architectureId");
        const singers = array(target.singers, "singers", true);
        const normalizedSingers = [];
        for (let i = 0; i < singers.length; ++i) {
            const s = object(singers[i], "Singer input");
            const entry = { id: nonEmptyString(s.id, "singer.id") };
            if (s.extra !== undefined) {
                entry.extra = ensureJsonValue(s.extra, "singer.extra");
            }
            normalizedSingers.push(entry);
        }
        const out = { architectureId: archId, singers: normalizedSingers };
        if (target.architectureExtra !== undefined) {
            out.architectureExtra = ensureJsonValue(target.architectureExtra, "architectureExtra");
        }
        return { kind: "input", value: out };
    };

    const parseInferenceOptions = value => {
        const input = options(value);
        const out = {};
        if (input.readCache !== undefined) {
            out.readCache = boolean(input.readCache, true, "readCache");
        }
        if (input.writeCache !== undefined) {
            out.writeCache = boolean(input.writeCache, true, "writeCache");
        }
        if (input.priority !== undefined) {
            out.priority = number(input.priority, minInt32, maxInt32, "priority", true);
        }
        if (input.timeoutMs !== undefined) {
            out.timeoutMs = timeoutOption(input.timeoutMs);
        }
        if (input.displayName !== undefined) {
            out.displayName = string(input.displayName, "displayName");
        }
        return out;
    };

    const parseScoreInput = (value, timedPhonemes, allowParameters, requireRequestedParameters) => {
        const score = object(value, "Score");
        const out = {
            pieceDuration: positiveNumber(score.pieceDuration, "pieceDuration"),
            notes: [],
        };
        const notes = array(score.notes, "notes", false);
        for (let i = 0; i < notes.length; ++i) {
            const n = object(notes[i], "Score note");
            const phonemes = array(n.phonemes, "note.phonemes", false);
            const normalizedPhonemes = [];
            for (let j = 0; j < phonemes.length; ++j) {
                const ph = object(phonemes[j], "Phoneme");
                if (typeof ph.onset !== "boolean") {
                    throw new TypeError("phoneme.onset must be a boolean.");
                }
                const phOut = {
                    token: string(ph.token, "phoneme.token"),
                    onset: ph.onset,
                    language: string(ph.language, "phoneme.language"),
                };
                if (timedPhonemes) {
                    phOut.start = number(ph.start, -Number.MAX_VALUE, Number.MAX_VALUE, "phoneme.start", false);
                }
                normalizedPhonemes.push(phOut);
            }
            const noteOut = {
                gap: nonNegativeNumber(n.gap, "note.gap"),
                duration: positiveNumber(n.duration, "note.duration"),
                cent: number(n.cent, minInt32, maxInt32, "note.cent", true),
                slur: boolean(n.slur, false, "note.slur"),
                pronunciation: string(n.pronunciation, "note.pronunciation"),
                language: string(n.language, "note.language"),
                phonemes: normalizedPhonemes,
            };
            out.notes.push(noteOut);
        }
        if (score.mix !== undefined) {
            const mix = object(score.mix, "mix");
            const weights = array(mix.weights, "mix.weights", true);
            const normalizedWeights = [];
            let frameCount = -1;
            for (let i = 0; i < weights.length; ++i) {
                const curve = array(weights[i], "mix.weights[" + i + "]", true);
                if (frameCount < 0) {
                    frameCount = curve.length;
                } else if (curve.length !== frameCount) {
                    throw new RangeError("mix.weights curves must have equal length.");
                }
                const values = [];
                for (let j = 0; j < curve.length; ++j) {
                    values.push(nonNegativeNumber(curve[j], "mix weight"));
                }
                normalizedWeights.push(values);
            }
            const mixOut = { weights: normalizedWeights };
            if (mix.sampleRate !== undefined) {
                mixOut.sampleRate = positiveNumber(mix.sampleRate, "mix.sampleRate");
            }
            out.mix = mixOut;
        }
        if (allowParameters && score.parameters !== undefined) {
            const params = object(score.parameters, "parameters");
            const normalizedParams = {};
            const keys = Object.keys(params);
            for (let i = 0; i < keys.length; ++i) {
                const key = keys[i];
                const param = object(params[key], "Parameter " + key);
                const vals = array(param.values, "Parameter values", false);
                const normalizedVals = [];
                for (let j = 0; j < vals.length; ++j) {
                    normalizedVals.push(number(vals[j], -Number.MAX_VALUE, Number.MAX_VALUE, "Parameter value", false));
                }
                const entry = { values: normalizedVals };
                if (param.sampleRate !== undefined) {
                    entry.sampleRate = positiveNumber(param.sampleRate, "Parameter sampleRate");
                }
                normalizedParams[key] = entry;
            }
            out.parameters = normalizedParams;
        }
        if (requireRequestedParameters) {
            const req = array(score.requestedParameters, "requestedParameters", true);
            const seen = Object.create(null);
            const normalizedReq = [];
            for (let i = 0; i < req.length; ++i) {
                const id = nonEmptyString(req[i], "requestedParameter");
                if (own(seen, id)) {
                    throw new RangeError("requestedParameters must not contain duplicates.");
                }
                seen[id] = true;
                normalizedReq.push(id);
            }
            out.requestedParameters = normalizedReq;
        }
        return out;
    };

    const validateJsonSchema = (schema, data, operation) => {
        ensureJsonValue(data, "Extra data");
        const unavailable = () => new SynthError(errorToken, {
            code: "schemaUnavailable",
            operation,
            message: messages.schemaUnavailable,
            errorPayload: null,
        });
        const equal = (left, right) => {
            if (left === right) return true;
            if (!left || !right || typeof left !== "object" || typeof right !== "object" || Array.isArray(left) !== Array.isArray(right)) return false;
            const keys = Object.keys(left);
            return keys.length === Object.keys(right).length && keys.every(key => own(right, key) && equal(left[key], right[key]));
        };
        const pointer = (path, key) => path + "/" + String(key).replace(/~/g, "~0").replace(/\//g, "~1");
        const typeMatches = (value, type) => type === "null"
            ? value === null
            : type === "array"
                ? Array.isArray(value)
                : type === "object"
                    ? value !== null && typeof value === "object" && !Array.isArray(value)
                    : type === "integer"
                        ? typeof value === "number" && Number.isInteger(value)
                        : typeof value === type;
        const supported = [
            "$schema", "$id", "$comment", "title", "description", "default", "examples",
            "deprecated", "readOnly", "writeOnly", "type", "const", "enum",
            "minimum", "maximum", "exclusiveMinimum", "exclusiveMaximum", "multipleOf",
            "required", "properties", "additionalProperties", "minProperties", "maxProperties",
            "items", "minItems", "maxItems", "uniqueItems", "minLength", "maxLength", "pattern",
            "allOf", "anyOf", "oneOf", "not",
        ];
        const check = (node, value, path, errors) => {
            const issue = message => errors.push({ path, message });
            if (node === true) return;
            if (node === false) { issue("The schema rejects this value."); return; }
            if (!node || typeof node !== "object" || Array.isArray(node)) throw unavailable();
            const schemaKeys = Object.keys(node);
            for (let i = 0; i < schemaKeys.length; ++i) {
                if (supported.indexOf(schemaKeys[i]) < 0) throw unavailable();
            }
            if (node.type !== undefined) {
                const types = Array.isArray(node.type) ? node.type : [node.type];
                if (!types.some(type => typeMatches(value, type))) {
                    issue("Unexpected JSON value type.");
                    return;
                }
            }
            if (own(node, "const") && !equal(value, node.const)) issue("Value differs from the required constant.");
            if (node.enum && !node.enum.some(item => equal(item, value))) issue("Value is outside the allowed enumeration.");
            if (typeof value === "number") {
                if (node.minimum !== undefined && value < node.minimum) issue("Value is below the minimum.");
                if (node.maximum !== undefined && value > node.maximum) issue("Value exceeds the maximum.");
                if (node.exclusiveMinimum !== undefined && value <= node.exclusiveMinimum) issue("Value must exceed the exclusive minimum.");
                if (node.exclusiveMaximum !== undefined && value >= node.exclusiveMaximum) issue("Value must be below the exclusive maximum.");
                if (node.multipleOf !== undefined && Math.abs(value / node.multipleOf - Math.round(value / node.multipleOf)) > 1e-9) issue("Value is not a multiple of the required number.");
            }
            if (typeof value === "string") {
                const length = Array.from(value).length;
                if (node.minLength !== undefined && length < node.minLength) issue("String is too short.");
                if (node.maxLength !== undefined && length > node.maxLength) issue("String is too long.");
                if (node.pattern !== undefined && !new RegExp(node.pattern, "u").test(value)) issue("String does not match the required pattern.");
            }
            if (Array.isArray(value)) {
                if (node.minItems !== undefined && value.length < node.minItems) issue("Array contains too few items.");
                if (node.maxItems !== undefined && value.length > node.maxItems) issue("Array contains too many items.");
                if (node.uniqueItems && value.some((item, index) => value.slice(0, index).some(other => equal(item, other)))) issue("Array items must be unique.");
                if (node.items !== undefined) {
                    for (let i = 0; i < value.length; ++i) {
                        check(node.items, value[i], pointer(path, i), errors);
                    }
                }
            } else if (value !== null && typeof value === "object") {
                const props = node.properties || {};
                const keys = Object.keys(value);
                if (node.minProperties !== undefined && keys.length < node.minProperties) issue("Object contains too few properties.");
                if (node.maxProperties !== undefined && keys.length > node.maxProperties) issue("Object contains too many properties.");
                const req = node.required || [];
                for (let i = 0; i < req.length; ++i) {
                    if (!own(value, req[i])) {
                        errors.push({ path: pointer(path, req[i]), message: "Required property is missing." });
                    }
                }
                for (let i = 0; i < keys.length; ++i) {
                    const key = keys[i];
                    if (own(props, key)) check(props[key], value[key], pointer(path, key), errors);
                    else if (node.additionalProperties !== undefined) check(node.additionalProperties, value[key], pointer(path, key), errors);
                }
            }
            const matches = alt => { const issues = []; check(alt, value, path, issues); return issues.length === 0; };
            if (node.allOf) {
                for (let i = 0; i < node.allOf.length; ++i) check(node.allOf[i], value, path, errors);
            }
            if (node.anyOf && !node.anyOf.some(matches)) issue("Value does not satisfy any of the alternatives.");
            if (node.oneOf && node.oneOf.filter(matches).length !== 1) issue("Value must satisfy exactly one alternative.");
            if (own(node, "not") && matches(node.not)) issue("Value satisfies a prohibited schema.");
        };
        const errors = [];
        check(schema, data, "", errors);
        return { valid: errors.length === 0, errors };
    };

    const parseExtractorOption = value => {
        if (value === undefined) {
            return undefined;
        }
        const obj = object(value, "extractor");
        if (own(obj, "extractorId")) {
            const out = { extractorId: nonEmptyString(obj.extractorId, "extractor.extractorId") };
            if (obj.serviceId !== undefined) {
                out.serviceId = string(obj.serviceId, "extractor.serviceId");
            }
            return out;
        }
        string(obj.type, "extractor.type");
        nonEmptyString(obj.id, "extractor.id");
        string(obj.serviceId, "extractor.serviceId");
        object(obj.inputAudio, "extractor.inputAudio");
        return obj;
    };

    const parseRegionOption = value => {
        if (value === undefined) {
            return undefined;
        }
        const reg = object(value, "region");
        return {
            offsetSeconds: nonNegativeNumber(reg.offsetSeconds, "region.offsetSeconds"),
            durationSeconds: positiveNumber(reg.durationSeconds, "region.durationSeconds"),
        };
    };

    const parseSeparationRouting = (input, out) => {
        if (input.outputTrackCount !== undefined) {
            out.outputTrackCount = number(input.outputTrackCount, 1, maxInt32, "outputTrackCount", true);
        }
        if (input.outputRoutes !== undefined) {
            const routes = array(input.outputRoutes, "outputRoutes", true);
            const normalized = [];
            for (let i = 0; i < routes.length; ++i) {
                normalized.push(number(routes[i], -1, maxInt32, "outputRoutes[" + i + "]", true));
            }
            out.outputRoutes = normalized;
        }
    };

    const packExtractionSource = source => {
        if (source instanceof Uint8Array) {
            const copy = new Uint8Array(source.byteLength);
            copy.set(source);
            return { descriptor: { kind: "bytes" }, buffer: copy.buffer };
        }
        const obj = object(source, "Audio extraction source");
        if (Array.isArray(obj.channels) && typeof obj.sampleRate === "number") {
            const sampleRate = positiveNumber(obj.sampleRate, "AudioBuffer.sampleRate");
            if (sampleRate > maxInt32) {
                throw new RangeError("AudioBuffer.sampleRate is out of range.");
            }
            const channels = array(obj.channels, "AudioBuffer.channels", true);
            if (channels.length > 256) {
                throw new RangeError("AudioBuffer.channels exceeds supported channel count.");
            }
            let frameCount = -1;
            for (let i = 0; i < channels.length; ++i) {
                if (!(channels[i] instanceof Float32Array)) {
                    throw new TypeError("AudioBuffer.channels entries must be Float32Array instances.");
                }
                if (frameCount < 0) {
                    frameCount = channels[i].length;
                } else if (channels[i].length !== frameCount) {
                    throw new RangeError("AudioBuffer.channels entries must have equal length.");
                }
            }
            if (frameCount <= 0) {
                throw new RangeError("AudioBuffer must contain at least one frame.");
            }
            const packed = new Float32Array(channels.length * frameCount);
            for (let i = 0; i < channels.length; ++i) {
                const ch = channels[i];
                for (let j = 0; j < frameCount; ++j) {
                    if (!Number.isFinite(ch[j])) {
                        throw new RangeError("Audio samples must be finite.");
                    }
                }
                packed.set(ch, i * frameCount);
            }
            return {
                descriptor: { kind: "pcm", sampleRate, channelCount: channels.length, frameCount },
                buffer: packed.buffer,
            };
        }
        if (obj.entityType === "clip") {
            if (obj.valid === false || obj.kind === "audio") {
                return { descriptor: { kind: "clip", object: obj }, buffer: emptyBuffer };
            }
            throw new TypeError("Audio extraction source must be an AudioClip, FileHandle, Uint8Array, or AudioBuffer.");
        }
        if (obj.kind === "file" && typeof obj.path === "string") {
            return { descriptor: { kind: "file", object: obj }, buffer: emptyBuffer };
        }
        return { descriptor: { kind: "object", object: obj }, buffer: emptyBuffer };
    };

    const parsePureExtractionOptions = (value, isSeparation) => {
        const input = options(value);
        const out = {};
        if (input.extractor !== undefined) {
            out.extractor = parseExtractorOption(input.extractor);
        }
        if (input.region !== undefined) {
            out.region = parseRegionOption(input.region);
        }
        if (input.timeoutMs !== undefined) {
            out.timeoutMs = timeoutOption(input.timeoutMs);
        }
        if (isSeparation) {
            parseSeparationRouting(input, out);
        }
        return out;
    };

    const projectCache = new WeakMap();

    const makeProjectSynthesis = project => {
        const facade = {};
        const state = () => call("projectState", [project]);
        const ensureValid = () => {
            const current = state();
            if (!current.valid) {
                throw new (require("diffscope:core").CoreError)({
                    code: "invalidObject",
                    operation: "access",
                    message: messages.invalidObject,
                    project: null,
                });
            }
            return current;
        };

        Object.defineProperty(facade, "valid", {
            enumerable: true,
            get() { return state().valid; },
        });
        Object.defineProperty(facade, "project", {
            enumerable: true,
            get() { ensureValid(); return project; },
        });
        Object.defineProperty(facade, "synthesizingPieceCount", {
            enumerable: true,
            get() { return ensureValid().synthesizingPieceCount; },
        });
        Object.defineProperty(facade, "queuedPieceCount", {
            enumerable: true,
            get() { return ensureValid().queuedPieceCount; },
        });

        facade.getPieces = () => call("getPieces", [project]);
        facade.getPiecesForClip = clip => call("getPiecesForClip", [project, object(clip, "Singing clip")]);
        facade.getPiecesInRange = (clip, start, length) => call("getPiecesInRange", [
            project,
            object(clip, "Singing clip"),
            nonNegativeNumber(start, "start"),
            nonNegativeNumber(length, "length"),
        ]);
        facade.getPiece = id => call("getPiece", [project, string(id, "pieceId")]);
        facade.resynthesize = opts => { call("resynthesize", [project, parseResynthesizeOptions(opts)]); };
        facade.resynthesizeClip = (clip, opts) => {
            call("resynthesizeClip", [project, object(clip, "Singing clip"), parseResynthesizeOptions(opts)]);
        };
        facade.resynthesizePiece = (piece, opts) => {
            call("resynthesizePiece", [project, pieceIdFromRef(piece, "piece"), parseResynthesizeOptions(opts)]);
        };
        facade.waitForSynthesis = opts => {
            const input = options(opts);
            const normalized = {};
            if (input.untilStage !== undefined) {
                normalized.untilStage = choice(input.untilStage, stages, "untilStage");
            }
            if (input.timeoutMs !== undefined) {
                normalized.timeoutMs = timeoutOption(input.timeoutMs);
            }
            if (input.throwOnFailure !== undefined) {
                normalized.throwOnFailure = boolean(input.throwOnFailure, false, "throwOnFailure");
            }
            if (input.clips !== undefined && input.pieces !== undefined) {
                throw new TypeError("Specify either clips or pieces, not both.");
            }
            if (input.clips !== undefined) {
                const clips = array(input.clips, "clips", true);
                const list = [];
                for (let i = 0; i < clips.length; ++i) {
                    list.push(object(clips[i], "Clip"));
                }
                normalized.clips = list;
            }
            if (input.pieces !== undefined) {
                const pieces = array(input.pieces, "pieces", true);
                const list = [];
                const seen = Object.create(null);
                for (let i = 0; i < pieces.length; ++i) {
                    const id = pieceIdFromRef(pieces[i], "Piece");
                    if (own(seen, id)) {
                        throw new RangeError("pieces must not contain duplicates.");
                    }
                    seen[id] = true;
                    list.push(id);
                }
                normalized.pieces = list;
            }
            return call("waitForSynthesis", [project, normalized]);
        };
        facade.cancelPiece = (piece, opts) => {
            const input = options(opts);
            const currentTaskOnly = boolean(input.currentTaskOnly, false, "currentTaskOnly");
            return call("cancelPiece", [project, pieceIdFromRef(piece, "piece"), currentTaskOnly]);
        };
        facade.cancelClip = clip => call("cancelClip", [project, object(clip, "Singing clip")]);
        facade.cancelAll = () => { call("cancelAll", [project]); };
        facade.readPieceAudio = piece => pcmFromHost(call("readPieceAudio", [project, pieceIdFromRef(piece, "piece")]));
        facade.previewResynthesizeWithOtherSingers = (target, plan) => call("previewResynthesizeWithOtherSingers", [
            project,
            parseOtherSingersTarget(target),
            parseOtherSingersPlan(plan),
        ]);
        facade.resynthesizeWithOtherSingers = (target, plan) => call("resynthesizeWithOtherSingers", [
            project,
            parseOtherSingersTarget(target),
            parseOtherSingersPlan(plan),
        ]);

        return Object.freeze(facade);
    };

    const services = {};
    Object.defineProperty(services, "refreshing", {
        enumerable: true,
        get() { return call("services.refreshing", []); },
    });
    services.getServices = () => call("services.getServices", []);
    services.getService = serviceId => call("services.getService", [string(serviceId, "serviceId")]);
    services.getServiceMetadata = serviceId => call("services.getServiceMetadata", [string(serviceId, "serviceId")]);
    services.refresh = opts => {
        const input = options(opts);
        const wait = boolean(input.wait, true, "wait");
        const timeoutMs = timeoutOption(input.timeoutMs);
        return call("services.refresh", [wait, timeoutMs]);
    };
    services.getArchitectures = () => call("services.getArchitectures", []);
    services.getArchitecture = architectureId => call("services.getArchitecture", [string(architectureId, "architectureId")]);
    services.getSingers = architectureId => call("services.getSingers", [
        architectureId === undefined ? undefined : string(architectureId, "architectureId"),
    ]);
    services.getSinger = (architectureId, singerId) => call("services.getSinger", [
        string(architectureId, "architectureId"),
        string(singerId, "singerId"),
    ]);
    services.getGroups = (architectureId, serviceId) => call("services.getGroups", [
        architectureId === undefined ? undefined : string(architectureId, "architectureId"),
        serviceId === undefined ? undefined : string(serviceId, "serviceId"),
    ]);
    services.resolvePipeline = target => {
        const parsed = parseSynthesisContextSource(target);
        return call("services.resolvePipeline", [parsed.kind, parsed.value]);
    };
    services.validateArchitectureExtra = (architectureId, extra) => {
        const info = call("services.getArchitectureSchema", [string(architectureId, "architectureId")]);
        if (!info.found) {
            throw new SynthError(errorToken, {
                code: "unknownArchitecture",
                operation: "services.validateArchitectureExtra",
                message: messages.unknownArchitecture,
                errorPayload: null,
            });
        }
        if (info.schema === null) {
            throw new SynthError(errorToken, {
                code: "schemaUnavailable",
                operation: "services.validateArchitectureExtra",
                message: messages.schemaUnavailable,
                errorPayload: null,
            });
        }
        return validateJsonSchema(info.schema, extra, "services.validateArchitectureExtra");
    };
    services.validateSingerExtra = (architectureId, singerId, extra) => {
        const info = call("services.getSingerSchema", [
            string(architectureId, "architectureId"),
            string(singerId, "singerId"),
        ]);
        if (!info.found) {
            throw new SynthError(errorToken, {
                code: "unknownSinger",
                operation: "services.validateSingerExtra",
                message: messages.unknownSinger,
                errorPayload: null,
            });
        }
        if (info.schema === null) {
            throw new SynthError(errorToken, {
                code: "schemaUnavailable",
                operation: "services.validateSingerExtra",
                message: messages.schemaUnavailable,
                errorPayload: null,
            });
        }
        return validateJsonSchema(info.schema, extra, "services.validateSingerExtra");
    };
    services.getSynthesisSettings = () => call("services.getSynthesisSettings", []);
    Object.freeze(services);

    const inference = Object.freeze({
        predictPronunciation(context, notes, opts) {
            const ctx = parseSynthesisContextSource(context);
            const list = array(notes, "notes", false);
            const normalized = [];
            for (let i = 0; i < list.length; ++i) {
                const n = object(list[i], "Pronunciation note");
                const entry = { lyric: string(n.lyric, "note.lyric") };
                if (n.language !== undefined) {
                    entry.language = string(n.language, "note.language");
                }
                normalized.push(entry);
            }
            return call("inference.predictPronunciation", [ctx.kind, ctx.value, normalized, parseInferenceOptions(opts)]);
        },
        predictPhonemes(context, notes, opts) {
            const ctx = parseSynthesisContextSource(context);
            const list = array(notes, "notes", false);
            const normalized = [];
            for (let i = 0; i < list.length; ++i) {
                const n = object(list[i], "Phoneme note");
                const entry = { pronunciation: string(n.pronunciation, "note.pronunciation") };
                if (n.language !== undefined) {
                    entry.language = string(n.language, "note.language");
                }
                if (n.syllableSliceStart !== undefined) {
                    entry.syllableSliceStart = number(n.syllableSliceStart, 0, maxInt32, "syllableSliceStart", true);
                }
                if (n.syllableSliceEnd !== undefined) {
                    entry.syllableSliceEnd = number(n.syllableSliceEnd, 0, maxInt32, "syllableSliceEnd", true);
                }
                if (entry.syllableSliceStart !== undefined && entry.syllableSliceEnd !== undefined && entry.syllableSliceEnd < entry.syllableSliceStart) {
                    throw new RangeError("syllableSliceEnd must not be less than syllableSliceStart.");
                }
                normalized.push(entry);
            }
            return call("inference.predictPhonemes", [ctx.kind, ctx.value, normalized, parseInferenceOptions(opts)]);
        },
        predictDuration(context, score, opts) {
            const ctx = parseSynthesisContextSource(context);
            const parsedScore = parseScoreInput(score, false, false, false);
            return call("inference.predictDuration", [ctx.kind, ctx.value, parsedScore, parseInferenceOptions(opts)]);
        },
        predictParameters(context, score, opts) {
            const ctx = parseSynthesisContextSource(context);
            const parsedScore = parseScoreInput(score, true, true, true);
            return call("inference.predictParameters", [ctx.kind, ctx.value, parsedScore, parseInferenceOptions(opts)]);
        },
        synthesizeAudio(context, score, opts) {
            const ctx = parseSynthesisContextSource(context);
            const parsedScore = parseScoreInput(score, true, true, false);
            const res = call("inference.synthesizeAudio", [ctx.kind, ctx.value, parsedScore, parseInferenceOptions(opts)]);
            return {
                audio: pcmFromHost(res.audio),
                fromCache: res.fromCache,
            };
        },
    });

    const extraction = Object.freeze({
        getExtractors(typeOrOptions, maybeOptions) {
            let type;
            let rawOpts;
            if (typeof typeOrOptions === "string") {
                type = choice(typeOrOptions, extractionTypes, "Extraction type");
                rawOpts = maybeOptions;
            } else if (typeOrOptions === undefined) {
                rawOpts = maybeOptions;
            } else if (isObject(typeOrOptions)) {
                if (maybeOptions !== undefined) {
                    throw new TypeError("Unexpected second argument when options object is passed first.");
                }
                rawOpts = typeOrOptions;
            } else {
                throw new TypeError("First argument must be an extraction type or options object.");
            }
            const input = options(rawOpts);
            const normalized = {};
            if (input.serviceId !== undefined) {
                normalized.serviceId = string(input.serviceId, "serviceId");
            }
            if (input.timeoutMs !== undefined) {
                normalized.timeoutMs = timeoutOption(input.timeoutMs);
            }
            return call("extraction.getExtractors", [type, normalized]);
        },
        extractNotes(source, opts) {
            const packed = packExtractionSource(source);
            const normalized = parsePureExtractionOptions(opts, false);
            if (packed.descriptor.kind === "clip" && normalized.region !== undefined) {
                throw new TypeError("region is unsupported for AudioClip sources.");
            }
            return call("extraction.extractNotes", [packed.descriptor, normalized], packed.buffer);
        },
        extractTempo(source, opts) {
            const packed = packExtractionSource(source);
            const normalized = parsePureExtractionOptions(opts, false);
            if (packed.descriptor.kind === "clip" && normalized.region !== undefined) {
                throw new TypeError("region is unsupported for AudioClip sources.");
            }
            return call("extraction.extractTempo", [packed.descriptor, normalized], packed.buffer);
        },
        extractPitch(source, opts) {
            const packed = packExtractionSource(source);
            const normalized = parsePureExtractionOptions(opts, false);
            if (packed.descriptor.kind === "clip" && normalized.region !== undefined) {
                throw new TypeError("region is unsupported for AudioClip sources.");
            }
            return call("extraction.extractPitch", [packed.descriptor, normalized], packed.buffer);
        },
        separateAudio(source, opts) {
            const packed = packExtractionSource(source);
            const normalized = parsePureExtractionOptions(opts, true);
            if (packed.descriptor.kind === "clip" && normalized.region !== undefined) {
                throw new TypeError("region is unsupported for AudioClip sources.");
            }
            const res = call("extraction.separateAudio", [packed.descriptor, normalized], packed.buffer);
            return {
                extractor: res.extractor,
                stems: res.stems.map(stem => ({
                    name: stem.name,
                    fileNameSuffix: stem.fileNameSuffix,
                    audio: pcmFromHost(stem.audio),
                })),
            };
        },
        planTempo(clip, beats, opts) {
            object(clip, "Audio clip");
            const beatList = array(beats, "beats", false);
            const normalizedBeats = [];
            for (let i = 0; i < beatList.length; ++i) {
                const b = object(beatList[i], "Extracted beat");
                if (typeof b.downbeat !== "boolean") {
                    throw new TypeError("beat.downbeat must be a boolean.");
                }
                normalizedBeats.push({
                    seconds: nonNegativeNumber(b.seconds, "beat.seconds"),
                    downbeat: b.downbeat,
                });
            }
            const input = options(opts);
            const normalized = {};
            if (input.variable !== undefined) normalized.variable = boolean(input.variable, false, "variable");
            if (input.automatic !== undefined) normalized.automatic = boolean(input.automatic, true, "automatic");
            if (input.automaticReference !== undefined) normalized.automaticReference = boolean(input.automaticReference, true, "automaticReference");
            if (input.moveAudio !== undefined) normalized.moveAudio = boolean(input.moveAudio, true, "moveAudio");
            if (input.bpm !== undefined) normalized.bpm = number(input.bpm, 10, 1000, "bpm", false);
            if (input.smoothing !== undefined) normalized.smoothing = number(input.smoothing, 0, 100, "smoothing", false);
            if (input.minimumSegmentBeats !== undefined) normalized.minimumSegmentBeats = number(input.minimumSegmentBeats, 1, 64, "minimumSegmentBeats", true);
            if (input.referenceBeat !== undefined) normalized.referenceBeat = number(input.referenceBeat, 0, maxInt32, "referenceBeat", true);
            if (input.referenceTick !== undefined) normalized.referenceTick = number(input.referenceTick, 0, maxTick, "referenceTick", true);
            return call("extraction.planTempo", [clip, normalizedBeats, normalized]);
        },
        extractNotesToTrack(clip, opts) {
            object(clip, "Audio clip");
            const input = options(opts);
            const normalized = {};
            if (input.extractor !== undefined) normalized.extractor = parseExtractorOption(input.extractor);
            if (input.timeoutMs !== undefined) normalized.timeoutMs = timeoutOption(input.timeoutMs);
            return call("extraction.extractNotesToTrack", [clip, normalized]);
        },
        extractPitchToTrack(clip, opts) {
            object(clip, "Audio clip");
            const input = options(opts);
            const normalized = {};
            if (input.extractor !== undefined) normalized.extractor = parseExtractorOption(input.extractor);
            if (input.timeoutMs !== undefined) normalized.timeoutMs = timeoutOption(input.timeoutMs);
            return call("extraction.extractPitchToTrack", [clip, normalized]);
        },
        applyTempoPlan(clip, plan) {
            object(clip, "Audio clip");
            const p = object(plan, "Tempo plan");
            if (typeof p.valid !== "boolean") {
                throw new TypeError("plan.valid must be a boolean.");
            }
            const normalized = {
                valid: p.valid,
                error: p.error === null || p.error === undefined ? null : string(p.error, "plan.error"),
            };
            if (p.valid) {
                normalized.begin = number(p.begin, 0, maxTick, "plan.begin", true);
                normalized.end = number(p.end, normalized.begin, maxTick, "plan.end", true);
                normalized.clipPosition = number(p.clipPosition, 0, maxTick, "plan.clipPosition", true);
                normalized.clipStart = number(p.clipStart, 0, maxTick, "plan.clipStart", true);
                normalized.clipLength = number(p.clipLength, 1, maxTick, "plan.clipLength", true);
                normalized.clipContentLength = number(p.clipContentLength, 0, maxTick, "plan.clipContentLength", true);
                const tempi = array(p.tempi, "plan.tempi", true);
                const normalizedTempi = [];
                const seenPositions = Object.create(null);
                for (let i = 0; i < tempi.length; ++i) {
                    const pt = object(tempi[i], "Tempo point");
                    const pos = number(pt.position, normalized.begin, normalized.end, "tempo.position", true);
                    if (own(seenPositions, pos)) {
                        throw new RangeError("plan.tempi must not contain duplicate positions.");
                    }
                    seenPositions[pos] = true;
                    normalizedTempi.push({
                        position: pos,
                        value: number(pt.value, 10, 1000, "tempo.value", false),
                    });
                }
                normalized.tempi = normalizedTempi;
            }
            return call("extraction.applyTempoPlan", [clip, normalized]);
        },
        separateAudioToTracks(clip, opts) {
            object(clip, "Audio clip");
            const input = object(opts, "Separation options");
            const mode = choice(input.outputMode, ["linkToFile", "embed"], "outputMode");
            const normalized = { outputMode: mode };
            if (input.extractor !== undefined) normalized.extractor = parseExtractorOption(input.extractor);
            if (input.timeoutMs !== undefined) normalized.timeoutMs = timeoutOption(input.timeoutMs);
            parseSeparationRouting(input, normalized);
            if (mode === "linkToFile") {
                normalized.directory = object(input.directory, "directory");
                normalized.overwrite = boolean(input.overwrite, false, "overwrite");
            } else {
                normalized.compression = input.compression === undefined ? "lossless" : choice(input.compression, ["lossless", "lossy"], "compression");
                normalized.allowDowngrade = boolean(input.allowDowngrade, false, "allowDowngrade");
            }
            return call("extraction.separateAudioToTracks", [clip, normalized]);
        },
    });

    const tasks = {};
    Object.defineProperty(tasks, "runningTaskCount", {
        enumerable: true,
        get() { return call("tasks.getCounts", []).runningTaskCount; },
    });
    Object.defineProperty(tasks, "queuedTaskCount", {
        enumerable: true,
        get() { return call("tasks.getCounts", []).queuedTaskCount; },
    });
    tasks.getTasks = filter => {
        const input = options(filter);
        const normalized = {};
        if (input.serviceId !== undefined) {
            normalized.serviceId = string(input.serviceId, "serviceId");
        }
        if (input.types !== undefined) {
            const types = array(input.types, "filter.types", false);
            const seen = Object.create(null);
            const out = [];
            for (let i = 0; i < types.length; ++i) {
                const t = choice(types[i], stages, "stage");
                if (own(seen, t)) {
                    throw new RangeError("filter.types must not contain duplicates.");
                }
                seen[t] = true;
                out.push(t);
            }
            normalized.types = out;
        }
        if (input.states !== undefined) {
            const states = array(input.states, "filter.states", false);
            const seen = Object.create(null);
            const out = [];
            for (let i = 0; i < states.length; ++i) {
                const s = choice(states[i], taskStates, "task state");
                if (own(seen, s)) {
                    throw new RangeError("filter.states must not contain duplicates.");
                }
                seen[s] = true;
                out.push(s);
            }
            normalized.states = out;
        }
        return call("tasks.getTasks", [normalized]);
    };
    tasks.getTask = taskId => call("tasks.getTask", [string(taskId, "taskId")]);
    tasks.getTaskDiagnostics = taskId => call("tasks.getTaskDiagnostics", [string(taskId, "taskId")]);
    tasks.setPriority = (taskId, priority) => call("tasks.setPriority", [
        string(taskId, "taskId"),
        number(priority, minInt32, maxInt32, "priority", true),
    ]);
    tasks.cancel = taskId => call("tasks.cancel", [string(taskId, "taskId")]);
    tasks.removeFinished = taskId => call("tasks.removeFinished", [string(taskId, "taskId")]);
    tasks.clearFinished = () => { call("tasks.clearFinished", []); };
    tasks.clearFailed = () => { call("tasks.clearFailed", []); };
    tasks.getCacheSizes = () => call("tasks.getCacheSizes", []);
    tasks.clearCache = targetStages => {
        if (targetStages === undefined) {
            call("tasks.clearCache", []);
            return;
        }
        const list = array(targetStages, "stages", false);
        const seen = Object.create(null);
        const normalized = [];
        for (let i = 0; i < list.length; ++i) {
            const s = choice(list[i], stages, "stage");
            if (own(seen, s)) {
                throw new RangeError("stages must not contain duplicates.");
            }
            seen[s] = true;
            normalized.push(s);
        }
        call("tasks.clearCache", [normalized]);
    };
    tasks.clearDiagnostics = () => { call("tasks.clearDiagnostics", []); };
    Object.freeze(tasks);

    const localServer = Object.freeze({
        getStatus() { return call("localServer.getStatus", []); },
        getDevices(opts) {
            const input = options(opts);
            return call("localServer.getDevices", [timeoutOption(input.timeoutMs)]);
        },
        start(opts) {
            const input = options(opts);
            return call("localServer.start", [boolean(input.wait, true, "wait"), timeoutOption(input.timeoutMs)]);
        },
        stop(opts) {
            const input = options(opts);
            return call("localServer.stop", [boolean(input.wait, true, "wait"), timeoutOption(input.timeoutMs)]);
        },
        restart(opts) {
            const input = options(opts);
            return call("localServer.restart", [boolean(input.wait, true, "wait"), timeoutOption(input.timeoutMs)]);
        },
    });

    const packages = {};
    Object.defineProperty(packages, "operationActive", {
        enumerable: true,
        get() { return call("packages.getOperationActive", []); },
    });
    packages.getPackages = opts => {
        const input = options(opts);
        return call("packages.getPackages", [boolean(input.refresh, false, "refresh"), timeoutOption(input.timeoutMs)]);
    };
    packages.getPackageDetails = (id, version, opts) => {
        const input = options(opts);
        return call("packages.getPackageDetails", [
            nonEmptyString(id, "Package ID"),
            nonEmptyString(version, "Package version"),
            timeoutOption(input.timeoutMs),
        ]);
    };
    Object.freeze(packages);

    const exports = Object.freeze({
        SynthError,
        getProjectSynthesis(project) {
            object(project, "Project");
            call("getProjectSynthesis", [project]);
            let facade = projectCache.get(project);
            if (!facade) {
                facade = makeProjectSynthesis(project);
                projectCache.set(project, facade);
            }
            return facade;
        },
        services,
        inference,
        extraction,
        tasks,
        localServer,
        packages,
    });

    return { exports };
})
