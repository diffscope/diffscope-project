// SPDX-FileCopyrightText: Team OpenVPI
// SPDX-License-Identifier: LGPL-3.0-or-later

((bridge, metadata) => {
    "use strict";

    return {
        id: metadata.id,
        name: metadata.name,
        version: metadata.version,
        description: metadata.description,
        actions: [],
        methods: [
            {
                name: "execute",
                description: "Executes an ad hoc JavaScript script in DiffScope and returns its evaluation result. Before writing and executing a script, call `get_doc_links` and consult the relevant TypeScript declarations, documentation, and examples.",
                internal: false,
                params: [
                    {
                        name: "script",
                        schema: { type: "string" },
                        required: true,
                    },
                ],
                result: {
                    name: "result",
                    schema: {
                        type: "object",
                        properties: {
                            result: {},
                        },
                    },
                },
                execute(params) {
                    if (params === null || typeof params !== "object" || typeof params.script !== "string") {
                        throw new TypeError("Parameter \"script\" must be a string.");
                    }
                    return { result: bridge.evaluate(params.script) };
                },
            },
            {
                name: "panel.layout",
                internal: true,
                params: [
                    {
                        name: "orientation",
                        schema: { type: "string", enum: ["horizontal", "vertical"] },
                        required: false,
                    },
                    {
                        name: "splitRatio",
                        schema: { type: "number", exclusiveMinimum: 0, exclusiveMaximum: 1 },
                        required: false,
                    },
                    {
                        name: "resultVisible",
                        schema: { type: "boolean" },
                        required: false,
                    },
                ],
                result: {
                    name: "layout",
                    schema: {
                        type: "object",
                        properties: {
                            orientation: { type: "string", enum: ["horizontal", "vertical"] },
                            splitRatio: { type: "number", exclusiveMinimum: 0, exclusiveMaximum: 1 },
                            resultVisible: { type: "boolean" },
                        },
                        required: ["orientation", "splitRatio", "resultVisible"],
                    },
                },
                execute(params) {
                    return bridge.panelLayout(params);
                },
            },
        ],
        panels: [
            {
                name: metadata.panelName,
                description: metadata.panelDescription,
                component: metadata.panelComponent,
            },
        ],
    };
})
