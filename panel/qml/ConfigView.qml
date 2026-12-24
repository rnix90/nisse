// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Words.js" as Words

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

    // Which group is open; "" is the list of them (N-901r: one page with eighteen sections was hard to find anything in).
    property string group: ""
    onGroupChanged: flick.contentY = 0
    readonly property var groups: [
        { id: "ai", title: "Your AI", value: Words.aiName(root.mainBackend) },
        { id: "may", title: "What It May Do", value: root.authority === "supervised" ? "Asks before every permission" : "Acts by itself, asks before risky things" },
        { id: "undo", title: "Undo System Changes", value: "Go back to how the system was before one" },
        { id: "devices", title: "Devices and Sync", value: root.counted(devicesView.devices.length, "device") + ", sync is " + (syncSwitchView.enabled ? "on" : "off") },
        { id: "keys", title: "Passwords and Keys", value: "What this computer keeps, without the values" },
        { id: "computer", title: "This Computer", value: "What was chosen at setup, and drives" },
        { id: "jobs", title: "Automatic Jobs", value: root.counted(jobsView.jobs.length, "job") },
        { id: "move", title: "Move or Rebuild", value: "Export this machine, or set it up from a description" }
    ]

    function counted(n, word) {
        return n === 0 ? "No " + word + "s" : (n === 1 ? "1 " + word : n + " " + word + "s")
    }

    function groupTitle(id) {
        var g = groups.find(function (x) { return x.id === id })
        return g ? g.title : ""
    }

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
            errorText = "An AI needs a name."
            return
        }
        if (backendNames().indexOf(name) >= 0) {
            errorText = "There is already an AI called " + name + "."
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
            errorText = "At least one AI is needed."
            return
        }
        var name = draft.backends[i].name
        if (name === draft.main) {
            errorText = name + " is the main AI. Pick another main AI first."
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

    function kindWords(kind) {
        return { max: "Claude Account", ollama: "Local Model (Ollama)", api: "API Key", codex: "Codex", antigravity: "Antigravity", grok: "Grok" }[kind] || kind
    }

    function targetWords(name) {
        var t = targets[name]
        return t === "local-ollama" ? "On This Computer" : (t === "remote-ollama" ? "On Another Computer" : (t === "max-account" ? "Your Claude Account" : (t === "provider-account" ? "Provider account" : "")))
    }

    Component.onCompleted: load()
    // the list of groups says how many jobs there are now
    onVisibleChanged: if (visible) jobsView.refresh()

    Connections {
        target: root.client
        function onReconnected() { if (!root.dirty) root.load() }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- the open group's name and the way back
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 8
            visible: root.group !== ""
            Button {
                objectName: "backToGroups"
                text: "Back"
                onClicked: root.group = ""
            }
            Label {
                objectName: "groupTitle"
                Layout.fillWidth: !["undo", "jobs", "keys"].includes(root.group)
                elide: Text.ElideRight
                font.bold: true
                text: root.groupTitle(root.group)
            }
            // a group of one section has its explanation here; saying the name twice helped nobody
            HelpButton { objectName: "help_history"; visible: root.group === "undo"; toolTipText: undoView.intro }
            HelpButton { objectName: "help_jobs"; visible: root.group === "jobs"; toolTipText: jobsView.intro }
            HelpButton { objectName: "help_secrets"; visible: root.group === "keys"; toolTipText: secretsView.explanation }
        }

        Flickable {
            id: flick
            Layout.fillWidth: true
            Layout.fillHeight: true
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
                    visible: root.source === "broken"
                    color: "#ff7a88"
                    text: "The settings file cannot be used: " + root.loadError + ". nisse is using safe defaults, so it asks before every permission. "
                        + "Saving here replaces the file; the old one is kept next to it as .bak."
                }

                // ---- the groups, each with what is chosen in it now
                Repeater {
                    model: root.groups
                    delegate: ItemDelegate {
                        id: groupRow
                        required property var modelData
                        objectName: "open-" + modelData.id
                        Layout.fillWidth: true
                        visible: root.group === ""
                        Accessible.name: modelData.title
                        Accessible.description: modelData.value
                        contentItem: RowLayout {
                            spacing: 8
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Label {
                                    Layout.fillWidth: true
                                    font.bold: true
                                    text: groupRow.modelData.title
                                }
                                Label {
                                    objectName: "value-" + groupRow.modelData.id
                                    Layout.fillWidth: true
                                    color: "#aab1bd"
                                    elide: Text.ElideRight
                                    text: groupRow.modelData.value
                                }
                            }
                            Label {
                                text: ">"
                                color: "#aab1bd"
                            }
                        }
                        onClicked: root.group = modelData.id
                    }
                }

                ColumnLayout {
                    objectName: "group-ai"
                    Layout.fillWidth: true
                    visible: root.group === "ai"
                    spacing: 10
                    Label { text: "The AIs You Can Use"; font.bold: true }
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
                                        model: root.backendKinds.map(root.kindWords)
                                        currentIndex: Math.max(0, root.backendKinds.indexOf(root.backendField(frame.index, "kind")))
                                        onActivated: root.setBackendKind(frame.index, root.backendKinds[currentIndex])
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
                                    Label { text: "If Away, Use" }
                                    PageComboBox {
                                        objectName: "fallback-" + frame.index
                                        Layout.fillWidth: true
                                        model: ["No Other AI"].concat(root.backendNames().filter(function (n) { return n !== root.backendField(frame.index, "name") }))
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
                        text: "Add an AI"
                        onClicked: root.addBackend()
                    }
                    Switch {
                        objectName: "fallbackSwitch"
                        text: "Use another AI when one cannot be reached."
                        checked: root.fallbackOn
                        onToggled: root.setFallback(checked)
                    }

                    // ---- routes
                    Label { text: "Which AI Does Which Work"; font.bold: true }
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
                    Label { text: "How Much of Your Account Is Used"; font.bold: true }
                    StatusBar {
                        Layout.fillWidth: true
                        client: root.client
                        full: true
                    }
                    Label {
                        objectName: "pathNote"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        opacity: 0.6
                        visible: root.path !== ""
                        text: root.source === "default"
                            ? "Nothing was changed yet, so these are the defaults. The first change is kept in " + root.path + "."
                            : "These settings are kept in " + root.path + ". You can edit it by hand; comments are not kept when it is saved here."
                    }
                }

                ColumnLayout {
                    objectName: "group-may"
                    Layout.fillWidth: true
                    visible: root.group === "may"
                    spacing: 10
                    Label { text: "How Free the AI Is"; font.bold: true }
                    PageComboBox {
                        id: authorityPicker
                        objectName: "authorityPicker"
                        Layout.fillWidth: true
                        model: ["Acts by itself, asks before risky things", "Asks before every permission"]
                        currentIndex: root.authority === "supervised" ? 1 : 0
                        onActivated: root.setAuthority(currentIndex === 1 ? "supervised" : "autonomous")
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "A question waits" }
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
                        Label { text: "seconds for your answer, then it counts as no." ; Layout.fillWidth: true; wrapMode: Text.Wrap }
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

                ColumnLayout {
                    objectName: "group-undo"
                    Layout.fillWidth: true
                    visible: root.group === "undo"
                    spacing: 10
                    UndoView {
                        id: undoView
                        objectName: "undoView"
                        Layout.fillWidth: true
                        client: root.client
                        chatsWorking: root.chatsWorking
                    }
                }

                ColumnLayout {
                    objectName: "group-devices"
                    Layout.fillWidth: true
                    visible: root.group === "devices"
                    spacing: 10
                    SectionHeading { text: "Remote Access"; helpName: "help_remote"; help: remoteSwitchView.explanation }
                    RemoteSwitch {
                        id: remoteSwitchView
                        Layout.fillWidth: true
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
                }

                ColumnLayout {
                    objectName: "group-keys"
                    Layout.fillWidth: true
                    visible: root.group === "keys"
                    spacing: 10
                    SecretsView {
                        id: secretsView
                        objectName: "secretsView"
                        Layout.fillWidth: true
                        client: root.client
                        store: root.secretStore
                    }
                }

                ColumnLayout {
                    objectName: "group-computer"
                    Layout.fillWidth: true
                    visible: root.group === "computer"
                    spacing: 10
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
                    SectionHeading { text: "The Desktop Itself"; helpName: "help_desktop"; help: desktopChangeView.explanation; visible: desktopChangeView.visible }
                    DesktopChange {
                        id: desktopChangeView
                        Layout.fillWidth: true
                        // the AI Native desktop is the one that can be changed; there the panel is pinned as its third column
                        visible: root.aiNative
                        client: root.client
                    }
                }

                ColumnLayout {
                    objectName: "group-jobs"
                    Layout.fillWidth: true
                    visible: root.group === "jobs"
                    spacing: 10
                    JobsView {
                        id: jobsView
                        objectName: "jobsView"
                        Layout.fillWidth: true
                        client: root.client
                    }
                }

                ColumnLayout {
                    objectName: "group-move"
                    Layout.fillWidth: true
                    visible: root.group === "move"
                    spacing: 10
                    SectionHeading { text: "Export This Machine"; helpName: "help_export"; help: exportView.explanation }
                    ExportView {
                        id: exportView
                        objectName: "exportView"
                        Layout.fillWidth: true
                        exporter: root.machineExport
                        suggested: root.exportSuggested
                    }
                    SectionHeading { text: "Set up from a Description"; helpName: "help_setup"; help: setupView.explanation }
                    SetupView {
                        id: setupView
                        objectName: "setupView"
                        Layout.fillWidth: true
                        client: root.client
                        onSetupStarted: function (id) { root.setupStarted(id) }
                    }
                }
            }
        }

        // ---- save: in reach wherever something was changed and not saved
        ColumnLayout {
            objectName: "saveBar"
            Layout.fillWidth: true
            Layout.margins: 8
            visible: root.dirty || root.group === "ai" || root.group === "may"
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
        }
    }
}
