<!--
SPDX-FileCopyrightText: Team OpenVPI
SPDX-License-Identifier: GFDL-1.3-or-later
-->

# DiffScope Batch Processing Scripts

DiffScope supports two forms of JavaScript automation.

- **Ad hoc scripts** are evaluated on demand, including through MCP or other remote invocation interfaces. Use this form by default for one-time tasks such as inspecting or editing a project.
- **File-based scripts** are stored as individual JavaScript files or script packages and registered at startup and on reload. Each entry point declares script metadata and reusable actions, methods, or panels through `defineScript()`. Use this form for scripts intended to remain available in DiffScope.

## Reference Material

Before writing a script, consult the relevant TypeScript declarations, documentation, and example code. Retrieve the registered documentation links through the MCP tool `get_doc_links` or read `require("diffscope:runtime").docLinks` in a script. Each link contains a name, description, and URL. If the calling harness cannot read local file URLs directly, call the MCP tool `read_doc` with the file URL from `get_doc_links`.

The shipped TypeScript declarations specify the JavaScript API for both forms. Start with [`core.d.ts`](core.d.ts) for access to projects, documents, and selections, and [`runtime.d.ts`](runtime.d.ts) for runtime services and file-based script definitions. The other declarations describe modules by their `diffscope:` names. See also the [installed examples](#installed-examples).

## JavaScript Engine Limitations

Both ad hoc scripts and file-based scripts execute in DiffScope's embedded Qt JavaScript engine (`QJSEngine`). The engine does not support object spread or object rest syntax (`{ ...source }` and `const { key, ...rest } = source`). Use `Object.assign()` or explicit property copying instead.

## Ad Hoc Scripts

The built-in script `org.diffscope.script-execution` provides an `execute` method that accepts a string parameter named `script`. Invoke this method through MCP or another remote procedure call interface. The same operation is available in the **Script Execution** panel under **View → All Panels** in a project window.

Submit JavaScript source directly, without `defineScript()` or a module export. Execution is synchronous, and the global `require()` function accepts registered module names such as `diffscope:core`.

The result of an ad hoc script is the completion value of its JavaScript evaluation. End the script with an expression statement to use the value of that expression as the script result. The `execute` method returns a JSON object containing this value in its `result` property. Object and array results must be JSON-serializable. If the result is `undefined`, the property is omitted. Note: DO NOT use return statement outside of function declaration.

The following script returns information about open projects.

```javascript
const { application } = require("diffscope:core");
application.projects.map(project => ({
    id: project.id,
    displayName: project.displayName,
    filePath: project.filePath
}));
```

Execution errors and messages written with `console.log()` are available under **Help → JavaScript Debug Console**.

### Media Results

Use `addMediaContentResult()` from `diffscope:runtime` to attach image or audio data to a method result. The function accepts `"image"` or `"audio"`, the encoded media bytes as a `Uint8Array`, and the corresponding MIME type. The function is available during ad hoc script execution and within the `execute()` handler of a file-based script method.

The following ad hoc script reads a PNG file with existing read permission, attaches it to the result, and returns a JSON object.

```javascript
const { addMediaContentResult } = require("diffscope:runtime");
const { getFile } = require("diffscope:fs");

const imagePath = "/absolute/path/to/preview.png";
addMediaContentResult("image", getFile(imagePath).readBytes(), "image/png");
({ description: "Preview image" });
```

For audio, use `"audio"` and the MIME type of the encoded audio data, such as `"audio/wav"`. Multiple calls append media items in order. MCP returns the media items after the JSON result text or the error diagnostic text if execution fails.

## File-Based Scripts

### Script Location and Layout

In DiffScope's settings, open **Batch Process** and read the **Script directory** field. This is the directory DiffScope scans for user scripts. The default is `Scripts` under the application's user configuration directory. Use the path shown in settings for the current installation.

DiffScope scans only the immediate children of the script directory. Each `.js` file is a standalone entry point. Each directory containing `index.js` is a script package. Use a package for helper modules or a QML panel. A package can also keep translation files alongside its entry point.

```text
<Script directory>/
    example.js
    example-package/
        index.js
        helpers.js
        i18n/
            en.json
```

Keep helper files inside their package so the loader discovers only the package entry point.

### Entry Points and Module Loading

DiffScope loads UTF-8 JavaScript in its embedded Qt JavaScript engine. Use `require()` with the module names in the declarations, such as `require("diffscope:core")`. Bare specifiers resolve to modules registered by DiffScope. Export the exact object returned by `defineScript()` through `module.exports` or `module.exports.default`.

For local dependencies, use paths such as `require("./helpers.js")` or `require("./defaults.json")` relative to the file containing the call. With an omitted extension, the loader tries `.js` and then `.json`. A package can load local modules only from within its own directory. A standalone script can load registered modules, and its local module scope is limited to its entry file.

Entry code runs during startup and reload. Keep application operations such as reading a project, opening a dialog, or editing the document inside synchronous action or method handlers. Use a stable script ID unique across built-in and user scripts. The loader registers built-in scripts before user scripts, so a copy of a built-in example needs a new ID.

### Example Script

Save this example as `example.js` at the root of the configured script directory.

```javascript
const { dialogs } = require("diffscope:shell");

module.exports = defineScript({
    id: "org.example.diffscope.batch-process",
    name: "Batch Process Example",
    version: "1.0.0",
    description: "Displays a confirmation message.",
    actions: [
        {
            name: "Show Example Message",
            description: "Confirms that the example script loaded.",
            execute() {
                dialogs.alert("The example script is running.");
            }
        }
    ]
});
```

Choose **Batch Process → Reload Scripts**, then **Batch Process → Show Example Message**. Reload after editing script files. A successful reload recreates the JavaScript engine and resets module state. Load errors are available in the JavaScript Debug Console.

### Project Actions

Set `requiresProject: true` for actions that operate on a project. These actions appear in project windows. Read `application.project` inside `execute()` to obtain the project associated with the invoking window.

### QML Panels

DiffScope runs panel QML and any JavaScript written inside it in the application's QML engine. Batch processing `.js` files run in a separate dedicated JavaScript engine that provides the `diffscope:` script modules. Use the application's QML modules and APIs in panel code. Consult the application source for the QML types and interfaces that match the installed DiffScope version. [DiffScope source repository](https://github.com/diffscope/diffscope-project)

To run batch processing code from a panel, declare a method in the script's `methods` array and call it through the panel's `scriptContext.invokeMethod(name, params)`. Script panels are available under **View → All Panels** in a project window.

### Installed Examples

- [`transpose/index.js`](../builtin/transpose/index.js) demonstrates a project action that reads the selection, prompts for input, and commits one undoable edit. Its `i18n/` directory contains the script's translations.
- [`lrc-labels/index.js`](../builtin/lrc-labels/index.js) demonstrates file import and export, and [`KaraokeLyricsPanel.qml`](../builtin/lrc-labels/KaraokeLyricsPanel.qml) demonstrates calling script methods from a QML panel.
