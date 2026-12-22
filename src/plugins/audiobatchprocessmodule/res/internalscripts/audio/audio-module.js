// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

((bridge) => {
    "use strict";

    class AudioError extends Error {
        constructor(result) {
            super(result.message);
            this.name = "AudioError";
            this.code = result.code;
            this.operation = result.operation;
        }
    }

    const emptyBuffer = new ArrayBuffer(0);
    const messages = Object.freeze({
        invalidObject: "The project or document object is no longer available.",
        invalidState: "An action or method must be executing.",
        invalidData: "The supplied objects do not belong to the required document or contain duplicates.",
        transactionConflict: "The document cannot be accessed in its current transaction state.",
        unsupportedFormat: "The audio format or encoding configuration is unsupported.",
        sourceUnavailable: "The audio source is unavailable.",
        contentMismatch: "The file does not match the audio clip's source.",
        decodeFailed: "Could not decode the requested audio data.",
        encodeFailed: "Could not encode the audio data.",
        compressionConflict: "Embedding would replace a shared lossless copy with lossy audio.",
        renderFailed: "Could not render the project audio.",
        exportFailed: "Could not export the project audio.",
        playbackUnavailable: "Local playback control is unavailable.",
        unknownEffectType: "The effect type is unavailable.",
        effectSchemaUnavailable: "The effect schema is unavailable or uses unsupported assertions.",
        cancelled: "The audio operation was cancelled.",
        alreadyExists: "The destination file already exists.",
        invalidRange: "The audio range exceeds the source length.",
        invalidBuffer: "The PCM buffer is invalid.",
    });
    const call = (operation, args, data = emptyBuffer) => {
        const result = bridge.invoke(operation, args, data);
        if (result.ok) {
            return result.value;
        }
        if (result.message === result.code) {
            result.message = result.category === "permission" && result.path ? `Read access to "${result.path}" is required.` : messages[result.code] || result.message;
        }
        switch (result.category) {
        case "core": throw new (require("diffscope:core").CoreError)(result);
        case "permission": throw new (require("diffscope:fs").PermissionDeniedError)(result.message, result.path);
        case "file": throw new (require("diffscope:fs").FileSystemError)(Object.assign({ destinationPath: null }, result));
        case "range": throw new RangeError(result.message);
        case "type": throw new TypeError(result.message);
        default: throw new AudioError(result);
        }
    };

    const object = (value, name) => {
        if (value === null || typeof value !== "object" || Array.isArray(value)) {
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
    const number = (value, minimum, maximum, name, integer = false) => {
        if (typeof value !== "number") {
            throw new TypeError(name + " must be a number.");
        }
        if (!Number.isFinite(value) || value < minimum || value > maximum || (integer && !Number.isSafeInteger(value))) {
            throw new RangeError(name + " is out of range.");
        }
        return value;
    };
    const boolean = (value, fallback) => {
        if (value === undefined) {
            return fallback;
        }
        if (typeof value !== "boolean") {
            throw new TypeError("Expected a boolean option.");
        }
        return value;
    };
    const choice = (value, choices, name) => {
        if (!choices.includes(value)) {
            throw new TypeError(name + " has an unsupported value.");
        }
        return value;
    };
    const list = (value, name, nonEmpty = false) => {
        if (!Array.isArray(value)) {
            throw new TypeError(name + " must be an array.");
        }
        if (nonEmpty && value.length === 0) {
            throw new RangeError(name + " must be non-empty.");
        }
        return value.map(item => object(item, name + " item"));
    };
    const range = (value, max) => {
        if (value === undefined) {
            return undefined;
        }
        object(value, "Range");
        const start = number(value.start, 0, max, "Range start", true);
        const length = number(value.length, 0, max - start, "Range length", true);
        return { start, length };
    };
    const byteFormat = value => {
        object(value, "Audio encoding format");
        const result = { type: choice(value.type, ["wav", "flac", "ogg", "mp3"], "Audio format"), quality: 100 };
        if (result.type === "wav") {
            result.sampleFormat = choice(value.sampleFormat, ["float32", "int24", "int16", "uint8"], "Sample format");
        } else if (result.type === "flac") {
            result.sampleFormat = choice(value.sampleFormat, ["int24", "int16", "int8"], "Sample format");
        } else {
            if (result.type === "ogg") {
                result.codec = choice(value.codec, ["vorbis", "opus"], "Ogg codec");
            }
            if (value.quality !== undefined) {
                result.quality = number(value.quality, 0, 100, "Encoding quality", true);
            }
        }
        return result;
    };

    const readRange = value => range(options(value).range, Number.MAX_SAFE_INTEGER);
    const pcm = value => ({ sampleRate: value.sampleRate, channels: value.channels.map(channel => new Float32Array(channel)) });
    const sourceCall = (operation, source, readOptions) => {
        if (source instanceof Uint8Array) {
            const bytes = new Uint8Array(source.byteLength);
            bytes.set(source);
            return call(operation, [null, readRange(readOptions)], bytes.buffer);
        }
        return call(operation, [object(source, "Audio source"), readRange(readOptions)]);
    };
    const writeOptions = value => ({ overwrite: boolean(options(value).overwrite, false) });
    const mixOptions = value => {
        const input = options(value);
        return {
            range: range(input.range, 2147483647),
            sampleRate: input.sampleRate === undefined ? 48000 : number(input.sampleRate, Number.MIN_VALUE, 2147483647, "Sample rate"),
            channelCount: input.channelCount === undefined ? 2 : choice(input.channelCount, [1, 2], "Channel count"),
            respectMuteSolo: boolean(input.respectMuteSolo, true),
            effectsEnabled: boolean(input.effectsEnabled, true),
        };
    };
    const exportOptions = value => {
        const result = mixOptions(object(value, "Export options"));
        number(result.sampleRate, 1, 2147483647, "Sample rate", true);
        result.overwrite = boolean(value.overwrite, false);
        result.format = byteFormat(value.format);
        result.mixingMode = value.mixingMode === undefined ? "mixed" : choice(value.mixingMode, ["mixed", "separated", "separatedThroughMaster"], "Mixing mode");
        if (result.mixingMode === "mixed") {
            result.destination = object(value.destination, "Destination");
            if (value.tracks !== undefined) {
                result.tracks = list(value.tracks, "Tracks", true);
            }
        } else {
            result.outputs = list(value.outputs, "Outputs", true).map(output => ({ track: object(output.track, "Track"), destination: object(output.destination, "Destination") }));
        }
        return result;
    };

    const effectType = id => call("getEffectType", [string(id, "Effect ID")]);
    const validateEffectData = (id, data) => {
        const info = effectType(id);
        const unavailable = code => new AudioError({ code, operation: "validateEffectData", message: messages[code] });
        if (info === null) {
            throw unavailable("unknownEffectType");
        }
        if (info.dataSchema === null) {
            throw unavailable("effectSchemaUnavailable");
        }
        const active = new Set();
        const json = value => {
            if (value === null || typeof value === "boolean" || typeof value === "string" || (typeof value === "number" && Number.isFinite(value))) {
                return;
            }
            if (typeof value !== "object" || active.has(value) || (!Array.isArray(value) && Object.getPrototypeOf(value) !== Object.prototype && Object.getPrototypeOf(value) !== null)) {
                throw new TypeError("Effect data must be a finite JSON value.");
            }
            active.add(value);
            if (Array.isArray(value)) {
                for (let index = 0; index < value.length; ++index) json(value[index]);
            } else {
                for (const key of Object.keys(value)) json(value[key]);
            }
            active.delete(value);
        };
        json(data);
        const equal = (left, right) => {
            if (left === right) return true;
            if (!left || !right || typeof left !== "object" || typeof right !== "object" || Array.isArray(left) !== Array.isArray(right)) return false;
            const keys = Object.keys(left);
            return keys.length === Object.keys(right).length && keys.every(key => Object.prototype.hasOwnProperty.call(right, key) && equal(left[key], right[key]));
        };
        const own = (value, key) => Object.prototype.hasOwnProperty.call(value, key);
        const pointer = (path, key) => path + "/" + String(key).replace(/~/g, "~0").replace(/\//g, "~1");
        const typeMatches = (value, type) => type === "null" ? value === null : type === "array" ? Array.isArray(value) : type === "object" ? value !== null && typeof value === "object" && !Array.isArray(value) : type === "integer" ? Number.isInteger(value) : typeof value === type;
        const check = (schema, value, path, errors) => {
            const issue = message => errors.push({ path, message });
            if (schema === true) return;
            if (schema === false) { issue("The schema rejects this value."); return; }
            if (!schema || typeof schema !== "object") throw unavailable("effectSchemaUnavailable");
            const supported = ["$schema", "$id", "$comment", "title", "description", "default", "examples", "deprecated", "readOnly", "writeOnly", "type", "const", "enum", "minimum", "maximum", "exclusiveMinimum", "exclusiveMaximum", "multipleOf", "required", "properties", "additionalProperties", "minProperties", "maxProperties", "items", "minItems", "maxItems", "uniqueItems", "minLength", "maxLength", "pattern", "allOf", "anyOf", "oneOf", "not"];
            if (Object.keys(schema).some(key => !supported.includes(key))) throw unavailable("effectSchemaUnavailable");
            if (schema.type !== undefined && !(Array.isArray(schema.type) ? schema.type : [schema.type]).some(type => typeMatches(value, type))) {
                issue("Unexpected JSON value type.");
                return;
            }
            if (own(schema, "const") && !equal(value, schema.const)) issue("Value differs from the required constant.");
            if (schema.enum && !schema.enum.some(item => equal(item, value))) issue("Value is outside the allowed enumeration.");
            if (typeof value === "number") {
                if (schema.minimum !== undefined && value < schema.minimum) issue("Value is below the minimum.");
                if (schema.maximum !== undefined && value > schema.maximum) issue("Value exceeds the maximum.");
                if (schema.exclusiveMinimum !== undefined && value <= schema.exclusiveMinimum) issue("Value must exceed the exclusive minimum.");
                if (schema.exclusiveMaximum !== undefined && value >= schema.exclusiveMaximum) issue("Value must be below the exclusive maximum.");
                if (schema.multipleOf !== undefined && Math.abs(value / schema.multipleOf - Math.round(value / schema.multipleOf)) > 1e-9) issue("Value is not a multiple of the required number.");
            }
            if (typeof value === "string") {
                const length = Array.from(value).length;
                if (schema.minLength !== undefined && length < schema.minLength) issue("String is too short.");
                if (schema.maxLength !== undefined && length > schema.maxLength) issue("String is too long.");
                if (schema.pattern !== undefined && !new RegExp(schema.pattern, "u").test(value)) issue("String does not match the required pattern.");
            }
            if (Array.isArray(value)) {
                if (schema.minItems !== undefined && value.length < schema.minItems) issue("Array contains too few items.");
                if (schema.maxItems !== undefined && value.length > schema.maxItems) issue("Array contains too many items.");
                if (schema.uniqueItems && value.some((item, index) => value.slice(0, index).some(other => equal(item, other)))) issue("Array items must be unique.");
                if (schema.items !== undefined) value.forEach((item, index) => check(schema.items, item, pointer(path, index), errors));
            } else if (value !== null && typeof value === "object") {
                const properties = schema.properties || {};
                const keys = Object.keys(value);
                if (schema.minProperties !== undefined && keys.length < schema.minProperties) issue("Object contains too few properties.");
                if (schema.maxProperties !== undefined && keys.length > schema.maxProperties) issue("Object contains too many properties.");
                (schema.required || []).forEach(key => { if (!own(value, key)) errors.push({ path: pointer(path, key), message: "Required property is missing." }); });
                keys.forEach(key => {
                    if (own(properties, key)) check(properties[key], value[key], pointer(path, key), errors);
                    else if (schema.additionalProperties !== undefined) check(schema.additionalProperties, value[key], pointer(path, key), errors);
                });
            }
            const matches = alternative => { const issues = []; check(alternative, value, path, issues); return issues.length === 0; };
            if (schema.allOf) schema.allOf.forEach(alternative => check(alternative, value, path, errors));
            if (schema.anyOf && !schema.anyOf.some(matches)) issue("Value does not satisfy any of the alternatives.");
            if (schema.oneOf && schema.oneOf.filter(matches).length !== 1) issue("Value must satisfy exactly one alternative.");
            if (own(schema, "not") && matches(schema.not)) issue("Value satisfies a prohibited schema.");
        };
        const errors = [];
        check(info.dataSchema, data, "", errors);
        return { valid: errors.length === 0, errors };
    };

    const exports = Object.freeze({
        AudioError,
        getFileInfo(source) { return sourceCall("getFileInfo", source); },
        getClipInfo(clip) { return call("getClipInfo", [object(clip, "Audio clip")]); },
        importAudioClip(track, file, value) {
            const input = object(value, "Import options");
            const result = { position: number(input.position, 0, 2147483646, "Clip position", true) };
            if (input.name !== undefined) result.name = string(input.name, "Clip name");
            return call("importAudioClip", [object(track, "Track"), object(file, "File"), result]);
        },
        replaceAudioClip(clip, file) { return call("replaceAudioClip", [object(clip, "Audio clip"), object(file, "File")]); },
        relinkAudioClip(clip, file) { return call("relinkAudioClip", [object(clip, "Audio clip"), object(file, "File")]); },
        updateAudioClipDigest(clip, file) { return call("updateAudioClipDigest", [object(clip, "Audio clip"), object(file, "File")]); },
        embedAudioClips(clips, value) {
            const input = options(value);
            return call("embedAudioClips", [list(clips, "Audio clips"), { compression: input.compression === undefined ? "lossless" : choice(input.compression, ["lossless", "lossy"], "Compression"), allowDowngrade: boolean(input.allowDowngrade, false) }]);
        },
        extractEmbeddedAudio(clip, file, value) { call("extractEmbeddedAudio", [object(clip, "Audio clip"), object(file, "Destination"), writeOptions(value)]); },
        linkEmbeddedAudioToFile(clip, file, value) { call("linkEmbeddedAudioToFile", [object(clip, "Audio clip"), object(file, "Destination"), writeOptions(value)]); },
        decodeAudio(source, value) { return pcm(sourceCall("decodeAudio", source, value)); },
        readClipAudio(clip, value) { return pcm(call("readClipAudio", [object(clip, "Audio clip"), readRange(value)])); },
        getExportFormats() { return call("getExportFormats", []); },
        encodeAudio(value, format) {
            object(value, "Audio buffer");
            const sampleRate = number(value.sampleRate, 1, 2147483647, "Sample rate", true);
            const channels = list(value.channels, "Channels", true);
            if (channels.length > 4096 || channels.some(channel => !(channel instanceof Float32Array) || channel.length !== channels[0].length)) {
                throw new TypeError("Channels must be Float32Array instances of equal length.");
            }
            const frames = channels[0].length;
            const data = new Float32Array(frames * channels.length);
            for (let frame = 0; frame < frames; ++frame) {
                for (let channel = 0; channel < channels.length; ++channel) {
                    const sample = channels[channel][frame];
                    if (!Number.isFinite(sample)) throw new RangeError("Audio samples must be finite.");
                    data[frame * channels.length + channel] = sample;
                }
            }
            return new Uint8Array(call("encodeAudio", [byteFormat(format), channels.length, sampleRate], data.buffer));
        },
        renderAudio(project, value) {
            const input = options(value);
            const result = mixOptions(input);
            result.throughMaster = boolean(input.throughMaster, true);
            if (input.tracks !== undefined) result.tracks = list(input.tracks, "Tracks", true);
            return pcm(call("renderAudio", [object(project, "Project"), result]));
        },
        previewExport(project, value) { return call("previewExport", [object(project, "Project"), exportOptions(value)]); },
        exportAudio(project, value) { return call("exportAudio", [object(project, "Project"), exportOptions(value)]); },
        getEffectTypes() { return call("getEffectTypes", []); },
        getEffectType: effectType,
        getDefaultEffectData(id) { return call("getDefaultEffectData", [string(id, "Effect ID")]); },
        validateEffectData,
        getPlaybackState(project) { return call("getPlaybackState", [object(project, "Project")]); },
        play(project) { call("play", [object(project, "Project")]); },
        pause(project) { call("pause", [object(project, "Project")]); },
        stop(project) { call("stop", [object(project, "Project")]); },
    });

    return { exports };
})
