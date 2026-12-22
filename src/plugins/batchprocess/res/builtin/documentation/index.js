const fs = require("diffscope:fs");
const runtime = require("diffscope:runtime");

function parseOptionalLineNumber(value, name) {
    if (value === undefined) {
        return undefined;
    }
    if (typeof value !== "number") {
        throw new TypeError(`Parameter "${name}" must be an integer.`);
    }
    if (!Number.isSafeInteger(value) || value < 1) {
        throw new RangeError(`Parameter "${name}" must be a positive integer.`);
    }
    return value;
}

function splitLines(text) {
    if (text.length === 0) {
        return [];
    }
    const lines = text.replace(/\r\n|\r/g, "\n").split("\n");
    if (lines[lines.length - 1] === "") {
        lines.pop();
    }
    return lines;
}

module.exports = defineScript({
    id: "org.diffscope.documentation",
    name: "Documentation",
    version: "1.0.0",
    description: "Provides access to registered documentation for DiffScope script development.",
    actions: [],
    methods: [
        {
            name: "get_doc_links",
            description: "Returns the registered links to TypeScript declarations, documentation, and example code for DiffScope script development. If a link is a file URL and the calling harness cannot read local files directly, call the `read_doc` tool with that URL.",
            params: [],
            result: {
                name: "docLinks",
                schema: {
                    type: "array",
                    items: {
                        type: "object",
                        properties: {
                            name: { type: "string" },
                            description: { type: "string" },
                            url: { type: "string" },
                        },
                        required: ["name", "description", "url"],
                    },
                },
            },
            annotations: {
                readOnlyHint: true,
                destructiveHint: false,
                idempotentHint: true,
                openWorldHint: false,
            },
            execute() {
                return runtime.docLinks;
            },
        },
        {
            name: "read_doc",
            description: "Reads the text content of a documentation file by URL. Use this tool if the calling harness cannot read local files directly. The url parameter must be a file URL returned by `get_doc_links`. Optional 1-based inclusive startLine and endLine parameters restrict the returned line range.",
            params: [
                {
                    name: "url",
                    description: "A file URL returned by `get_doc_links`.",
                    schema: { type: "string" },
                    required: true,
                },
                {
                    name: "startLine",
                    description: "Optional 1-based inclusive starting line number. Defaults to 1.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
                {
                    name: "endLine",
                    description: "Optional 1-based inclusive ending line number. Defaults to the last line of the file.",
                    schema: { type: "integer", minimum: 1 },
                    required: false,
                },
            ],
            result: {
                name: "document",
                schema: {
                    type: "object",
                    properties: {
                        content: { type: "string" },
                        totalLines: { type: "integer", minimum: 0 },
                        startLine: { type: "integer", minimum: 0 },
                        endLine: { type: "integer", minimum: 0 },
                    },
                    required: ["content", "totalLines", "startLine", "endLine"],
                },
            },
            annotations: {
                readOnlyHint: true,
                destructiveHint: false,
                idempotentHint: true,
                openWorldHint: false,
            },
            execute(params) {
                if (params === null || typeof params !== "object" || typeof params.url !== "string") {
                    throw new TypeError("Parameter \"url\" must be a string.");
                }
                const requestedStart = parseOptionalLineNumber(params.startLine, "startLine");
                const requestedEnd = parseOptionalLineNumber(params.endLine, "endLine");
                if (requestedStart !== undefined && requestedEnd !== undefined && requestedStart > requestedEnd) {
                    throw new RangeError("Parameter \"startLine\" must not exceed \"endLine\".");
                }
                const path = fs.fileUrlToPath(params.url);
                if (path === null) {
                    throw new runtime.MethodLogicError("Parameter \"url\" must be a valid local file URL.");
                }
                const text = fs.getFile(path, "read").readText();
                const lines = splitLines(text);
                const totalLines = lines.length;
                if (totalLines === 0) {
                    return {
                        content: "",
                        totalLines: 0,
                        startLine: 0,
                        endLine: 0,
                    };
                }
                const startLine = requestedStart ?? 1;
                if (startLine > totalLines) {
                    return {
                        content: "",
                        totalLines,
                        startLine: 0,
                        endLine: 0,
                    };
                }
                const endLine = Math.min(requestedEnd ?? totalLines, totalLines);
                const content = requestedStart === undefined && requestedEnd === undefined
                    ? text
                    : lines.slice(startLine - 1, endLine).join("\n");
                return {
                    content,
                    totalLines,
                    startLine,
                    endLine,
                };
            },
        },
    ],
});
