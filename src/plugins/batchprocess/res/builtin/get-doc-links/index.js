const runtime = require("diffscope:runtime");

module.exports = defineScript({
    id: "org.diffscope.get-doc-links",
    name: "Get Documentation Links",
    version: "1.0.0",
    description: "Provides access to registered documentation for DiffScope script development.",
    actions: [],
    methods: [
        {
            name: "get_doc_links",
            description: "Returns the registered links to TypeScript declarations, documentation, and example code for DiffScope script development.",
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
    ],
});
