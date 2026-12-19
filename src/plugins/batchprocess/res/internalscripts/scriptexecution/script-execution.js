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
