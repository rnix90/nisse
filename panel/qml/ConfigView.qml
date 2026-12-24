// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The settings (N-216): how much the AI may do without asking, how long an approval waits, the backends and which kind
// of work goes to which, and the switches that live in the daemon (usage, remote access, kill switch). The daemon owns
// the file; this edits a copy and sends it back, and the daemon refuses anything it would not accept itself.
Item {
    id: root
    property var client
    // Saves nisse's own secrets in the wallet (N-706): the value goes there, not through the daemon.
    property var secretStore
    // Export This Machine (N-517b)
    property var machineExport
    property var tpmUnlock
    property string exportSuggested: ""
    // The setup's session started (N-708): Main shows its chat.
    signal setupStarted(string id)
    // The setup choices (N-306h), listed as the person and changed with an administrator's password.
    property var choiceStore
    // the panel is the third column of the AI Native desktop right now (N-940g)
    property bool aiNative: false
    /** False while nobody can see this page: the sidebar is away. */
    property bool viewing: true
    // How many chats have a turn in progress (the undo list is disabled while any does, N-311).
    property int chatsWorking: 0

    readonly property var categories: ["chat", "vision", "background"]

    property var draft: ({ authority: "autonomous", approval_expiry_secs: 900, fallback: true, main: "", backends: [], routes: ({}) })
    property var targets: ({})
    /// Each Ollama model's size and whether it has tools, as the daemon found them out (N-923k): { name: { billions, tools } }.
    property var models: ({})
    /// The eye of a person who chose none is a model (set at first boot).
    property bool systemEyeModel: false
    property string original: ""
    property string source: "file"
    property string loadError: ""
    property string path: ""
    property string errorText: ""
    property string savedText: ""

    readonly property string authority: draft.authority
    readonly property int expirySecs: draft.approval_expiry_secs
    readonly property bool fallbackOn: draft.fallback === true
    readonly property string mainBackend: draft.main
    readonly property bool dirty: JSON.stringify(draft) !== original
    readonly property bool modelEye: {
        var chosen = draft.routes ? draft.routes.vision : undefined
        if (!chosen) {
            // no eye of its own: the system's, else the model the AI steps down to offline (N-923e), which is the eye once pictures never go to Claude
            if (systemEyeModel)
                return true
            for (var j = 0; j < draft.backends.length; ++j)
                if (draft.backends[j].name === draft.offline)
                    return draft.backends[j].kind === "ollama"
            return false
        }
        for (var i = 0; i < draft.backends.length; ++i)
            if (draft.backends[i].name === chosen)
                return draft.backends[i].kind === "ollama"
        return false
    }

    // ---- loading and saving

    function load() {
        var reply = {}
        try {
            reply = JSON.parse(client.config())
        } catch (e) {
            reply = {}
        }
        if (!reply.config) {
            errorText = "The settings could not be read from the daemon."
            return
        }
        systemEyeModel = reply.system_eye_model === true
        models = reply.models ? reply.models : ({})
        var cfg = JSON.parse(JSON.stringify(reply.config))
        targets = cfg.targets ? cfg.targets : ({})
        delete cfg.targets
        if (!cfg.routes)
            cfg.routes = ({})
        draft = cfg
        original = JSON.stringify(draft)
        source = reply.source ? reply.source : "file"
        loadError = reply.error ? reply.error : ""
        path = reply.path ? reply.path : ""
        errorText = ""
        savedText = ""
    }

    function revert() {
        load()
    }

    function payload() {
        var p = JSON.parse(JSON.stringify(draft))
        var routes = {}
        for (var cat in p.routes)
            if (p.routes[cat] !== "")
                routes[cat] = p.routes[cat]
        p.routes = routes
        return p
    }

    function save() {
        errorText = ""
        savedText = ""
        var err = client.saveConfig(JSON.stringify(payload()))
        if (err !== "") {
            errorText = err
            return
        }
        load()
        savedText = "Saved. It takes effect on the next message."
    }

    // ---- editing a copy

    function copy() {
        return JSON.parse(JSON.stringify(draft))
    }

    function setAuthority(a) { var d = copy(); d.authority = a; draft = d }
    function setExpiry(secs) { var d = copy(); d.approval_expiry_secs = secs; draft = d }
    function setFallback(on) { var d = copy(); d.fallback = on; draft = d }
    function setNeverSendPictures(never) { var d = copy(); d.eye_pictures = !never; draft = d }
    function setMain(name) { var d = copy(); d.main = name; draft = d }

    function setRoute(category, name) {
        var d = copy()
        if (name === "")
            delete d.routes[category]
        else
            d.routes[category] = name
        draft = d
    }

    function routeOf(category) {
        return draft.routes && draft.routes[category] ? draft.routes[category] : ""
    }

    function backendNames() {
        var out = []
        for (var i = 0; i < draft.backends.length; ++i)
            out.push(draft.backends[i].name)
        return out
    }

    function backendField(i, key) {
        var v = draft.backends[i] ? draft.backends[i][key] : null
        return v === null || v === undefined ? "" : v
    }

    function setBackendField(i, key, value) {
        var d = copy()
        d.backends[i][key] = value === "" ? null : value
        draft = d
    }

    readonly property var backendKinds: ["max", "ollama", "api", "codex", "antigravity", "grok"]

    // DeepSeek documents one Anthropic-compatible address; its model names differ between its own pages, so the person types it.
    function useDeepSeek(i) {
        var d = copy()
        d.backends[i].base_url = "https://api.deepseek.com/anthropic"
        d.backends[i].style = null
        draft = d
    }

    // Changing the kind keeps the rest in step: a provider CLI takes no address, Ollama starts at this computer, and an
    // api backend starts with no address for the person to give.
    function setBackendKind(i, kind) {
        var d = copy()
        d.backends[i].kind = kind
        if (kind === "ollama") {
            if (!d.backends[i].base_url)
                d.backends[i].base_url = "http://localhost:11434"
        } else if (kind === "api") {
            if (d.backends[i].base_url === "http://localhost:11434")
                d.backends[i].base_url = null
        } else {
            d.backends[i].base_url = null
        }
        // the tools switch belongs to Ollama backends only
        if (kind !== "ollama")
            d.backends[i].tools = null
        // and the style to a company's address
        if (kind !== "api")
            d.backends[i].style = null
        draft = d
    }

    // The tools switch of an Ollama backend (N-923k): on unless the person switched it off, and greyed out when the model has under seven billion parameters
    // or its size is not known.
    function modelInfo(i) {
        var info = models[backendField(i, "name")]
        return info ? info : ({ billions: null, tools: "unknown" })
    }
    function toolsAvailable(i) {
        var t = modelInfo(i).tools
        return t === "allowed" || t === "switched-off"
    }
    function toolsOn(i) {
        return toolsAvailable(i) && draft.backends[i].tools !== false
    }
    function toolsWhy(i) {
        var info = modelInfo(i)
        if (info.tools === "too-small")
            return "Tools need a model of 7 billion parameters or more. This one has " + (Math.round(info.billions * 10) / 10) + " billion."
        if (info.tools === "unknown")
            return "nisse could not find out how big this model is."
        return ""
    }

    // The names a route may point at: the Eye can only use Claude or an Ollama model, never a provider CLI.
    function routeChoices(category) {
        var out = [category === "vision" ? "default" : "main"]
        for (var i = 0; i < draft.backends.length; ++i) {
            var kind = draft.backends[i].kind
            if (category === "vision" && kind !== "max" && kind !== "ollama")
                continue
            out.push(draft.backends[i].name)
        }
        return out
    }

    function addBackend() {
        var d = copy()
        var taken = backendNames()
        var name = "new-ollama"
        for (var n = 2; taken.indexOf(name) >= 0; ++n)
            name = "new-ollama-" + n
        d.backends.push({ name: name, kind: "ollama", base_url: "http://localhost:11434", model: null, fallback: null })
        draft = d
        errorText = ""
    }

    function renameBackend(i, newName) {
        var name = newName.trim()
        var old = draft.backends[i].name
        if (name === old)
            return
        if (name === "") {
            errorText = "A backend needs a name."
            return
        }
        if (backendNames().indexOf(name) >= 0) {
            errorText = "There is already a backend called " + name + "."
            return
        }
        var d = copy()
        d.backends[i].name = name
        if (d.main === old)
            d.main = name
        if (d.offline === old)
            d.offline = name
        for (var cat in d.routes)
            if (d.routes[cat] === old)
                d.routes[cat] = name
        for (var j = 0; j < d.backends.length; ++j)
            if (d.backends[j].fallback === old)
                d.backends[j].fallback = name
        draft = d
        errorText = ""
    }

    function removeBackend(i) {
        if (draft.backends.length <= 1) {
            errorText = "At least one backend is needed."
            return
        }
        var name = draft.backends[i].name
        if (name === draft.main) {
            errorText = name + " is the main backend. Pick another main backend first."
            return
        }
        var d = copy()
        d.backends.splice(i, 1)
        if (d.offline === name)
            d.offline = null
        for (var cat in d.routes)
            if (d.routes[cat] === name)
                delete d.routes[cat]
        for (var j = 0; j < d.backends.length; ++j)
            if (d.backends[j].fallback === name)
                d.backends[j].fallback = null
        draft = d
        errorText = ""
    }

    function targetWords(name) {
        var t = targets[name]
        return t === "local-ollama" ? "this computer" : (t === "remote-ollama" ? "another computer" : (t === "max-account" ? "Max account" : (t === "provider-account" ? "Provider account" : "")))
    }

    Component.onCompleted: load()

    Connections {
        target: root.client
        function onReconnected() { if (!root.dirty) root.load() }
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.implicitHeight + 24
        clip: true

        ColumnLayout {
            id: column
            x: 12
            y: 12
            width: parent.width - 24
            spacing: 10

            Label {
                objectName: "sourceNote"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                visible: root.source !== "file"
                color: "#e0623f"
                text: root.source === "broken"
                    ? "The settings file cannot be used: " + root.loadError + ". nisse is using safe defaults (supervised). Saving here replaces the file; the old one is kept next to it as .bak."
                    : "There is no settings file yet, so these are the defaults. Saving creates it."
            }
            Label {
                objectName: "pathNote"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                opacity: 0.6
                visible: root.path !== ""
                text: "File: " + root.path + " (you can edit it by hand; comments are not kept when it is saved here)"
            }

            // ---- authority and timeouts
            Label { text: "How much the AI may do"; font.bold: true }
            PageComboBox {
                id: authorityPicker
                objectName: "authorityPicker"
                Layout.fillWidth: true
                model: ["autonomous", "supervised"]
                currentIndex: root.authority === "supervised" ? 1 : 0
                displayText: currentIndex === 0 ? "Autonomous: acts without asking (risky actions still ask)" : "Supervised: asks about every permission prompt"
                onActivated: root.setAuthority(model[currentIndex])
            }
            RowLayout {
                Layout.fillWidth: true
                Label { text: "An approval waits" }
                SpinBox {
                    wheelEnabled: false // scrolling the page changes nothing
                    id: expiryBox
                    objectName: "expiryBox"
                    from: 1
                    to: 86400
                    stepSize: 30
                    editable: true
                    value: root.expirySecs
                    onValueModified: root.setExpiry(value)
                }
                Label { text: "seconds for an answer, then counts as denied" ; Layout.fillWidth: true; wrapMode: Text.Wrap }
            }

            // ---- backends
            Label { text: "Backends"; font.bold: true }
            Repeater {
                model: root.draft.backends.length
                delegate: Frame {
                    id: frame
                    required property int index
                    Layout.fillWidth: true
                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 4
                        RowLayout {
                            TextField {
                                objectName: "name-" + frame.index
                                Layout.fillWidth: true
                                text: root.backendField(frame.index, "name")
                                onEditingFinished: root.renameBackend(frame.index, text)
                            }
                            PageComboBox {
                                objectName: "kind-" + frame.index
                                model: root.backendKinds
                                currentIndex: Math.max(0, root.backendKinds.indexOf(root.backendField(frame.index, "kind")))
                                onActivated: root.setBackendKind(frame.index, model[currentIndex])
                            }
                            Button {
                                objectName: "remove-" + frame.index
                                text: "Remove"
                                onClicked: root.removeBackend(frame.index)
                            }
                        }
                        Label {
                            opacity: 0.7
                            text: root.targetWords(root.backendField(frame.index, "name"))
                            visible: text !== ""
                        }
                        TextField {
                            objectName: "url-" + frame.index
                            Layout.fillWidth: true
                            visible: root.backendField(frame.index, "kind") === "ollama" || root.backendField(frame.index, "kind") === "api"
                            placeholderText: root.backendField(frame.index, "kind") === "api" ? (root.backendField(frame.index, "style") === "openai" ? "Address from the provider, for example https://api.example.com/v1" : "Address from the provider, for example https://api.example.com/anthropic") : "Address, for example http://localhost:11434"
                            text: root.backendField(frame.index, "base_url")
                            onEditingFinished: root.setBackendField(frame.index, "base_url", text)
                        }
                        TextField {
                            objectName: "model-" + frame.index
                            Layout.fillWidth: true
                            visible: root.backendField(frame.index, "kind") !== "max"
                            placeholderText: root.backendField(frame.index, "kind") === "ollama" ? "Model, for example gpt-oss:20b" : "Model, or leave empty for the default"
                            text: root.backendField(frame.index, "model")
                            onEditingFinished: root.setBackendField(frame.index, "model", text)
                        }
                        Switch {
                            objectName: "tools-" + frame.index
                            visible: root.backendField(frame.index, "kind") === "ollama"
                            enabled: root.toolsAvailable(frame.index)
                            text: "Allow Tools"
                            checked: root.toolsOn(frame.index)
                            onToggled: root.setBackendField(frame.index, "tools", checked ? null : false)
                        }
                        Label {
                            objectName: "toolsWhy-" + frame.index
                            visible: root.backendField(frame.index, "kind") === "ollama" && text !== ""
                            opacity: 0.7
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                            text: root.toolsWhy(frame.index)
                        }
                        CheckBox {
                            objectName: "openai-" + frame.index
                            visible: root.backendField(frame.index, "kind") === "api"
                            text: "OpenAI-Style Address"
                            checked: root.backendField(frame.index, "style") === "openai"
                            onToggled: root.setBackendField(frame.index, "style", checked ? "openai" : null)
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            ToolTip.text: "Turn this on when the provider's page speaks of an OpenAI-compatible API and not of an Anthropic one."
                        }
                        Button {
                            objectName: "deepseek-" + frame.index
                            visible: root.backendField(frame.index, "kind") === "api"
                            text: "Use DeepSeek Address"
                            onClicked: root.useDeepSeek(frame.index)
                        }
                        RowLayout {
                            visible: root.backendField(frame.index, "kind") === "api"
                            Layout.fillWidth: true
                            TextField {
                                id: keyBox
                                objectName: "key-" + frame.index
                                Layout.fillWidth: true
                                visible: root.backendField(frame.index, "kind") === "api"
                                echoMode: TextInput.Password
                                placeholderText: "Key from the provider"
                            }
                            Button {
                                objectName: "saveKey-" + frame.index
                                text: "Save Key"
                                visible: root.backendField(frame.index, "kind") === "api"
                                enabled: !root.dirty && root.backendField(frame.index, "key_secret") !== "" && keyBox.text !== ""
                                onClicked: {
                                    var error = root.secretStore.store(root.backendField(frame.index, "key_secret"), keyBox.text)
                                    if (error === "") {
                                        keyBox.text = ""
                                        root.errorText = ""
                                    } else {
                                        root.errorText = error
                                    }
                                }
                            }
                        }
                        Label {
                            objectName: "keyWait-" + frame.index
                            visible: root.backendField(frame.index, "kind") === "api" && root.dirty
                            opacity: 0.7
                            text: "Save the settings first, then add the key. It goes to the wallet and nowhere else."
                        }
                        RowLayout {
                            Label { text: "If away, use" }
                            PageComboBox {
                                objectName: "fallback-" + frame.index
                                Layout.fillWidth: true
                                model: ["nothing (fail)"].concat(root.backendNames().filter(function (n) { return n !== root.backendField(frame.index, "name") }))
                                currentIndex: {
                                    var f = root.backendField(frame.index, "fallback")
                                    var at = model.indexOf(f)
                                    return f === "" || at < 0 ? 0 : at
                                }
                                onActivated: root.setBackendField(frame.index, "fallback", currentIndex === 0 ? "" : model[currentIndex])
                            }
                        }
                    }
                }
            }
            Button {
                objectName: "addBackend"
                text: "Add a Backend"
                onClicked: root.addBackend()
            }
            Switch {
                objectName: "fallbackSwitch"
                text: "Step up to a fallback when a backend is away"
                checked: root.fallbackOn
                onToggled: root.setFallback(checked)
            }

            // ---- routes
            Label { text: "Which Backend Does Which Work"; font.bold: true }
            RowLayout {
                Layout.fillWidth: true
                Label { text: "Main (everything without its own choice)"; Layout.fillWidth: true; wrapMode: Text.Wrap }
                PageComboBox {
                    objectName: "mainPicker"
                    model: root.backendNames()
                    currentIndex: Math.max(0, model.indexOf(root.mainBackend))
                    onActivated: root.setMain(model[currentIndex])
                }
            }
            Repeater {
                model: root.categories
                delegate: RowLayout {
                    id: routeRow
                    required property string modelData
                    Layout.fillWidth: true
                    Label {
                        objectName: "routeName-" + routeRow.modelData
                        Layout.fillWidth: true
                        text: modelData === "chat" ? "Chat and Code" : (modelData === "vision" ? "Eye" : "Background Jobs")
                    }
                    PageComboBox {
                        objectName: "route-" + routeRow.modelData
                        // with no choice of its own the eye is the system's, and other work goes to the main backend
                        model: root.routeChoices(routeRow.modelData)
                        currentIndex: root.routeOf(routeRow.modelData) === "" ? 0 : Math.max(0, root.routeChoices(routeRow.modelData).indexOf(root.routeOf(routeRow.modelData)))
                        onActivated: root.setRoute(routeRow.modelData, currentIndex === 0 ? "" : model[currentIndex])
                    }
                }
            }

            Switch {
                objectName: "neverSendPictures"
                text: "Never Send Pictures to Claude"
                visible: root.modelEye
                checked: root.draft.eye_pictures === false
                onToggled: root.setNeverSendPictures(checked)
            }

            // ---- save
            RowLayout {
                Button {
                    objectName: "saveButton"
                    text: "Save"
                    highlighted: true
                    enabled: root.dirty
                    onClicked: root.save()
                }
                Button {
                    objectName: "revertButton"
                    text: "Revert"
                    enabled: root.dirty
                    onClicked: root.revert()
                }
            }
            Label {
                objectName: "configError"
                Layout.fillWidth: true
                visible: root.errorText !== ""
                wrapMode: Text.Wrap
                color: "#e0623f"
                text: root.errorText
            }
            Label {
                objectName: "savedNote"
                Layout.fillWidth: true
                visible: root.savedText !== ""
                text: root.savedText
            }

            // ---- what lives in the daemon
            Label { text: "Usage"; font.bold: true }
            StatusBar {
                Layout.fillWidth: true
                client: root.client
            }
            SectionHeading { text: "Remote Access"; helpName: "help_remote"; help: remoteSwitchView.explanation }
            RemoteSwitch {
                id: remoteSwitchView
                Layout.fillWidth: true
                client: root.client
            }
            SectionHeading { text: "The Desktop Itself"; helpName: "help_desktop"; help: desktopChangeView.explanation; visible: desktopChangeView.visible }
            DesktopChange {
                id: desktopChangeView
                Layout.fillWidth: true
                // the AI Native desktop is the one that can be changed; there the panel is pinned as its third column
                visible: root.aiNative
                client: root.client
            }
            SectionHeading { text: "Sync"; helpName: "help_sync"; help: syncSwitchView.explanation }
            SyncSwitch {
                id: syncSwitchView
                Layout.fillWidth: true
                client: root.client
            }
            SectionHeading { text: "Paired Devices"; helpName: "help_devices"; help: devicesView.explanation }
            DevicesView {
                id: devicesView
                Layout.fillWidth: true
                client: root.client
            }
            // ---- setup from the person's own description (N-708)
            SectionHeading { text: "Setup"; helpName: "help_setup"; help: setupView.explanation }
            SetupView {
                id: setupView
                objectName: "setupView"
                Layout.fillWidth: true
                client: root.client
                onSetupStarted: function (id) { root.setupStarted(id) }
            }
            SectionHeading {
                text: "Unlock with This Computer's Chip"; helpName: "help_tpm"; help: tpmView.explanation
                visible: tpmView.offered
            }
            TpmView {
                id: tpmView
                objectName: "tpmView"
                Layout.fillWidth: true
                visible: offered
                tpm: root.tpmUnlock
            }
            SectionHeading { text: "Export This Machine"; helpName: "help_export"; help: exportView.explanation }
            ExportView {
                id: exportView
                objectName: "exportView"
                Layout.fillWidth: true
                exporter: root.machineExport
                suggested: root.exportSuggested
            }
            SectionHeading {
                text: "Network Drives"; helpName: "help_netdrives"; help: netDrivesView.explanation
                visible: netDrivesView.offered
            }
            NetworkDrivesView {
                id: netDrivesView
                objectName: "netDrivesView"
                Layout.fillWidth: true
                visible: offered
                store: root.choiceStore
            }
            SectionHeading { text: "Secrets"; helpName: "help_secrets"; help: secretsView.explanation }
            SecretsView {
                id: secretsView
                objectName: "secretsView"
                Layout.fillWidth: true
                client: root.client
                store: root.secretStore
            }
            Label {
                objectName: "choicesHeading"
                visible: choicesView.hasContent
                text: "Choices"
                font.bold: true
            }
            ChoicesView {
                id: choicesView
                objectName: "choicesView"
                Layout.fillWidth: true
                store: root.choiceStore
                viewing: root.viewing
            }
            Label { text: "Kill Switch"; font.bold: true }
            KillSwitchBar {
                Layout.fillWidth: true
                client: root.client
            }

            // ---- going back (N-311)
            SectionHeading { text: "System History"; helpName: "help_history"; help: undoView.intro }
            UndoView {
                id: undoView
                objectName: "undoView"
                Layout.fillWidth: true
                client: root.client
                chatsWorking: root.chatsWorking
            }

            // ---- the AI's own scheduled work (N-701)
            SectionHeading { text: "Quiet Jobs"; helpName: "help_jobs"; help: jobsView.intro }
            JobsView {
                id: jobsView
                objectName: "jobsView"
                Layout.fillWidth: true
                client: root.client
            }

            SectionHeading {
                text: "Terminal Sessions"
                helpName: "terminalNote"
                help: "Claude Code sessions you start yourself in a terminal on this computer are recorded in the local audit log "
                    + "(marked as terminal), and the system is snapshotted before each of your messages so a bad change can be rolled "
                    + "back, but they are never limited or held. To stop both, delete "
                    + "/etc/claude-code/managed-settings.json (it holds only nisse's audit and snapshot hooks)."
            }
        }
    }
}
