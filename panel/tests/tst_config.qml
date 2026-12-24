// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtTest
import "../qml"

TestCase {
    id: tc
    name: "config"
    when: windowShown
    width: 520
    height: 1800
    visible: true

    function baseConfig() {
        return {
            authority: "autonomous", approval_expiry_secs: 900, fallback: true, main: "max",
            backends: [
                { name: "max", kind: "max", base_url: null, model: null, fallback: null },
                { name: "here", kind: "ollama", base_url: "http://127.0.0.1:11434", model: "gpt-oss:20b", fallback: "max" }
            ],
            routes: { vision: "here" },
            targets: { max: "max-account", here: "local-ollama" }
        }
    }

    QtObject {
        id: stub
        property string killSwitchJson: JSON.stringify({ engaged: false })
        property string usageJson: ""
        property var reply: ({ config: tc.baseConfig(), source: "file", error: null, path: "/home/u/.config/nisse/backends.toml" })
        property var saved: []
        property string failWith: ""
        function config() { return JSON.stringify(reply) }
        function saveConfig(json) {
            saved.push(JSON.parse(json))
            if (failWith !== "")
                return failWith
            reply = { config: JSON.parse(json), source: "file", error: null, path: reply.path }
            return ""
        }
        function remoteAccess() { return JSON.stringify({ enabled: false, running: false, restarts: 0, error: null }) }
        function setRemoteAccess(on) { return "" }
        signal remoteAccessChanged(string json)
        signal configChanged()
        signal devicesChanged()
        function devices() { return [] }
        signal reconnected()
        function engageKillSwitch(r) { return "" }
        function releaseKillSwitch() { return "" }
        function refreshUsage() {}
    }

    QtObject {
        id: secretStub
        property var stored: []
        property string failWith: ""
        function store(name, value) {
            if (failWith !== "")
                return failWith
            stored.push([name, value])
            return ""
        }
    }

    QtObject {
        id: choiceStub
        property string choices: ""
        property string extras: ""
        property bool failed: false
        property string busy: ""
        property string errorId: ""
        property string error: ""
        property string ownExperience: ""
        property int asked: 0
        signal extrasListed()
        function refresh() { asked++ }
        function change(id, value) {}
    }

    ConfigView {
        id: view
        anchors.fill: parent
        client: stub
        secretStore: secretStub
        choiceStore: choiceStub
    }

    function init() {
        stub.reply = { config: baseConfig(), source: "file", error: null, path: "/home/u/.config/nisse/backends.toml" }
        stub.saved = []
        stub.failWith = ""
        secretStub.stored = []
        secretStub.failWith = ""
        view.load()
        view.group = "ai"
    }

    // ---- the groups (N-901r)
    function test_settings_opens_on_a_list_of_groups_that_say_what_is_chosen() {
        view.group = ""
        compare(view.groups.length, 8)
        for (var i = 0; i < view.groups.length; ++i) {
            verify(findChild(view, "open-" + view.groups[i].id).visible, view.groups[i].id)
            verify(findChild(view, "group-" + view.groups[i].id) !== null, "every row opens something: " + view.groups[i].id)
            verify(!findChild(view, "group-" + view.groups[i].id).visible)
        }
        compare(findChild(view, "value-ai").text, "Claude")
        compare(findChild(view, "value-may").text, "Acts by itself, asks before risky things")
        compare(findChild(view, "value-devices").text, "No devices, sync is off")
        verify(!findChild(view, "saveBar").visible)
    }

    function test_a_row_opens_its_group_and_back_returns() {
        view.group = ""
        waitForPolish(view)
        wait(20)
        mouseClick(findChild(view, "open-may"))
        compare(view.group, "may")
        compare(findChild(view, "groupTitle").text, "What It May Do")
        verify(findChild(view, "authorityPicker").visible)
        verify(!findChild(view, "addBackend").visible)
        waitForPolish(view)
        wait(20)
        mouseClick(findChild(view, "backToGroups"))
        compare(view.group, "")
    }

    function test_what_was_changed_and_not_saved_can_be_saved_from_anywhere() {
        view.setAuthority("supervised")
        view.group = ""
        verify(findChild(view, "saveBar").visible)
        view.revert()
        verify(!findChild(view, "saveBar").visible)
    }

    // N-929: Network Drives is a Settings part of the Unix-like experience only
    function test_network_drives_shows_only_in_the_unix_like_experience() {
        var part = findChild(view, "netDrivesView")
        verify(part)
        view.group = "computer"
        choiceStub.ownExperience = "windows-like"
        verify(!part.visible)
        choiceStub.ownExperience = "unix-like"
        verify(part.visible)
        choiceStub.ownExperience = ""
        verify(!part.visible)
    }

    function test_looking_at_settings_again_asks_for_the_choices_again() {
        view.group = "computer"
        view.viewing = false
        var before = choiceStub.asked
        view.viewing = true
        compare(choiceStub.asked, before + 1)
    }

    function test_the_secrets_are_part_of_the_settings() {
        var secrets = findChild(view, "secretsView")
        verify(secrets)
        compare(secrets.store, secretStub)
    }

    // N-306h: the section is there when there is something to choose, under its heading.
    function test_the_choices_are_part_of_the_settings() {
        var choices = findChild(view, "choicesView")
        verify(choices)
        compare(choices.store, choiceStub)
        verify(choiceStub.asked > 0)
        view.group = "computer"
        compare(findChild(view, "choicesHeading").visible, false)
        choiceStub.choices = JSON.stringify([{id: "ssh", title: "Enable SSH Login", kind: "bool", options: [], effective: false}])
        compare(findChild(view, "choicesHeading").visible, true)
        compare(findChild(view, "choicesHeading").text, "Choices")
        choiceStub.choices = ""
    }

    function test_it_shows_what_the_daemon_is_using() {
        compare(view.authority, "autonomous")
        compare(view.expirySecs, 900)
        verify(view.fallbackOn)
        compare(view.mainBackend, "max")
        compare(view.backendNames().join(","), "max,here")
        compare(view.routeOf("vision"), "here")
        compare(view.routeOf("chat"), "")
        verify(!view.dirty)
    }

    function test_editing_marks_it_changed_and_saving_sends_what_was_edited() {
        view.setAuthority("supervised")
        view.setExpiry(120)
        view.setFallback(false)
        view.setRoute("background", "here")
        verify(view.dirty)
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved.length, 1)
        var s = stub.saved[0]
        compare(s.authority, "supervised")
        compare(s.approval_expiry_secs, 120)
        compare(s.fallback, false)
        compare(s.routes.background, "here")
        compare(s.routes.vision, "here")
        compare(s.main, "max")
        compare(s.backends.length, 2)
        verify(!view.dirty)
        compare(findChild(view, "savedNote").text, "Saved. It takes effect on the next message.")
    }

    function test_a_refusal_from_the_daemon_is_shown_and_the_edits_are_kept() {
        stub.failWith = "main backend \"x\" is not defined"
        view.setAuthority("supervised")
        mouseClick(findChild(view, "saveButton"))
        verify(findChild(view, "configError").visible)
        verify(findChild(view, "configError").text.indexOf("not defined") >= 0)
        verify(view.dirty)
        compare(view.authority, "supervised")
    }

    function test_the_save_button_is_off_until_something_changes() {
        verify(!findChild(view, "saveButton").enabled)
        view.setFallback(false)
        verify(findChild(view, "saveButton").enabled)
    }

    function test_revert_goes_back_to_what_the_daemon_has() {
        view.setAuthority("supervised")
        mouseClick(findChild(view, "revertButton"))
        compare(view.authority, "autonomous")
        verify(!view.dirty)
    }

    function test_adding_a_backend_gives_it_a_free_name_and_a_local_ollama_start() {
        view.addBackend()
        compare(view.backendNames().length, 3)
        var name = view.backendNames()[2]
        verify(name.length > 0 && name !== "max" && name !== "here")
        view.addBackend()
        var names = view.backendNames()
        compare(names[2] === names[3], false, "names stay unique")
        compare(view.backendField(2, "kind"), "ollama")
        compare(view.backendField(2, "base_url"), "http://localhost:11434")
        verify(view.dirty)
    }

    function test_a_provider_cli_is_picked_as_a_kind_and_takes_no_address() {
        view.setBackendKind(1, "codex")
        compare(view.backendField(1, "kind"), "codex")
        compare(view.backendField(1, "base_url"), "", "a provider CLI has no address")
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[0].backends[1].kind, "codex")
        compare(stub.saved[0].backends[1].base_url, null)
    }

    function test_the_kind_picker_offers_every_kind_the_daemon_knows() {
        compare(view.backendKinds.join(","), "max,ollama,api,codex,antigravity,grok")
        compare(findChild(view, "kind-1").currentText, "Local Model (Ollama)", "in plain words")
    }

    function test_going_back_to_ollama_gives_it_the_local_address_again() {
        view.setBackendKind(1, "grok")
        view.setBackendKind(1, "ollama")
        compare(view.backendField(1, "base_url"), "http://localhost:11434")
    }

    function test_a_provider_account_says_where_work_goes() {
        var config = baseConfig()
        config.backends.push({ name: "openai", kind: "codex", base_url: null, model: null, fallback: null })
        config.targets.openai = "provider-account"
        stub.reply = { config: config, source: "file", error: null, path: "/home/u/.config/nisse/backends.toml" }
        view.load()
        compare(view.targetWords("openai"), "Provider account")
    }

    function test_the_eye_is_never_offered_a_provider_cli() {
        view.setBackendKind(1, "codex")
        compare(view.routeChoices("vision").join(","), "default,max")
        compare(view.routeChoices("chat").join(","), "main,max,here")
        compare(view.modelEye, false)
    }

    function apiConfig() {
        var config = baseConfig()
        config.backends.push({ name: "deepseek", kind: "api", base_url: "https://api.deepseek.com/anthropic", model: "m1",
                               fallback: null, key_secret: "api-key-deepseek" })
        config.targets.deepseek = "provider-account"
        return config
    }

    function loadApi() {
        stub.reply = { config: apiConfig(), source: "file", error: null, path: "/home/u/.config/nisse/backends.toml" }
        view.load()
    }

    function test_an_api_backend_shows_the_address_the_model_and_a_key_box() {
        loadApi()
        verify(findChild(view, "url-2").visible)
        verify(findChild(view, "model-2").visible)
        verify(findChild(view, "key-2").visible)
        verify(findChild(view, "saveKey-2").visible)
        verify(!findChild(view, "key-1").visible, "an Ollama backend has no key")
        verify(!findChild(view, "key-0").visible)
    }

    function test_the_key_goes_to_the_wallet_under_the_name_the_daemon_gave_and_is_not_kept() {
        loadApi()
        var box = findChild(view, "key-2")
        box.text = "sk-secret-123"
        mouseClick(findChild(view, "saveKey-2"))
        compare(secretStub.stored.length, 1)
        compare(secretStub.stored[0][0], "api-key-deepseek")
        compare(secretStub.stored[0][1], "sk-secret-123")
        compare(box.text, "", "the box is emptied once the wallet has it")
        verify(JSON.stringify(view.draft).indexOf("sk-secret-123") < 0, "the key is not part of the settings")
    }

    function test_a_wallet_refusal_is_shown_and_the_key_stays_in_the_box() {
        loadApi()
        secretStub.failWith = "The wallet is locked."
        var box = findChild(view, "key-2")
        box.text = "sk-secret-123"
        mouseClick(findChild(view, "saveKey-2"))
        compare(view.errorText, "The wallet is locked.")
        compare(box.text, "sk-secret-123")
    }

    function test_the_key_box_waits_until_the_settings_are_saved() {
        loadApi()
        verify(!findChild(view, "saveKey-2").enabled, "nothing typed yet")
        findChild(view, "key-2").text = "sk-typed"
        verify(findChild(view, "saveKey-2").enabled)
        view.setBackendField(2, "model", "m2")
        verify(!findChild(view, "saveKey-2").enabled, "the wallet name comes from the saved settings")
        verify(findChild(view, "keyWait-2").visible)
    }

    function test_an_openai_style_provider_is_marked_so() {
        view.setBackendKind(1, "api")
        var box = findChild(view, "openai-1")
        verify(box !== null && !box.checked)
        box.toggle()
        box.toggled()
        compare(view.backendField(1, "style"), "openai")
        view.useDeepSeek(1)
        verify(view.backendField(1, "style") !== "openai", "DeepSeek's address speaks Anthropic's style")
        view.setBackendField(1, "style", "openai")
        view.setBackendKind(1, "ollama")
        verify(view.backendField(1, "style") !== "openai", "it belongs to a company's address")
    }

    function test_the_deepseek_preset_fills_the_address_and_leaves_the_model_to_the_person() {
        view.addBackend()
        view.setBackendKind(2, "api")
        compare(view.backendField(2, "base_url"), "", "an api backend starts with no address")
        view.setBackendField(2, "model", "")
        view.useDeepSeek(2)
        compare(view.backendField(2, "base_url"), "https://api.deepseek.com/anthropic")
        compare(view.backendField(2, "model"), "", "DeepSeek's own pages disagree on model names: the person types it")
    }

    function test_editing_a_backend_field() {
        view.setBackendField(1, "model", "qwen3-vl:8b")
        view.setBackendField(1, "base_url", "http://192.0.2.10:11434")
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[0].backends[1].model, "qwen3-vl:8b")
        compare(stub.saved[0].backends[1].base_url, "http://192.0.2.10:11434")
    }

    function test_renaming_a_backend_follows_every_reference_to_it() {
        view.renameBackend(1, "desk")
        compare(view.backendNames().join(","), "max,desk")
        compare(view.routeOf("vision"), "desk")
        view.setMain("desk")
        view.renameBackend(0, "cloud")
        compare(view.backendField(1, "fallback"), "cloud", "the fallback pointed at max, which is now cloud")
        compare(view.mainBackend, "desk")
    }

    function test_a_name_that_is_taken_or_empty_is_not_accepted() {
        view.renameBackend(1, "max")
        compare(view.backendNames().join(","), "max,here")
        verify(findChild(view, "configError").visible)
        view.renameBackend(1, "   ")
        compare(view.backendNames().join(","), "max,here")
    }

    function test_removing_a_backend_clears_what_pointed_at_it() {
        view.removeBackend(1)
        compare(view.backendNames().join(","), "max")
        compare(view.routeOf("vision"), "", "its route is gone")
        view.addBackend()
        view.setBackendField(1, "fallback", "max")
        view.setBackendField(0, "fallback", view.backendNames()[1])
        view.removeBackend(1)
        compare(view.backendField(0, "fallback"), "", "a fallback that pointed at it is cleared")
    }

    // N-923d: the backend the AI steps down to offline is one of the entries, so renaming or removing it must not leave the setting pointing at nothing
    function test_the_offline_backend_follows_a_rename_and_is_cleared_by_a_removal() {
        var c = baseConfig()
        c.offline = "here"
        stub.reply = { config: c, source: "file", error: null, path: "/x" }
        view.load()
        view.renameBackend(1, "desk")
        compare(view.payload().offline, "desk", "the rename is followed")
        view.removeBackend(1)
        verify(view.payload().offline === null || view.payload().offline === undefined, "removing it clears the setting")
        mouseClick(findChild(view, "saveButton"))
        verify(stub.saved[stub.saved.length - 1].offline === null || stub.saved[stub.saved.length - 1].offline === undefined)
    }

    function test_the_offline_backend_is_saved_as_it_was_read() {
        var c = baseConfig()
        c.offline = "here"
        stub.reply = { config: c, source: "file", error: null, path: "/x" }
        view.load()
        view.setBackendField(1, "model", "qwen3-vl:8b")
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[stub.saved.length - 1].offline, "here", "a save keeps the offline backend")
    }

    // N-923e: with a local model named for offline use, "Never Send Pictures to Claude" has an eye to hand the screen to on every install
    function test_never_send_pictures_is_offered_when_the_offline_model_can_be_the_eye() {
        var toggle = findChild(view, "neverSendPictures")
        view.setRoute("vision", "")
        verify(!toggle.visible, "no model eye and no offline model")
        var c = baseConfig()
        c.offline = "here"
        c.routes = {}
        stub.reply = { config: c, source: "file", error: null, path: "/x" }
        view.load()
        verify(toggle.visible, "the offline model is an Ollama one: it looks at the screen")
        mouseClick(toggle)
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[stub.saved.length - 1].eye_pictures, false)
        compare(stub.saved[stub.saved.length - 1].offline, "here")
    }

    function test_the_main_backend_cannot_be_removed() {
        view.removeBackend(0)
        compare(view.backendNames().length, 2)
        verify(findChild(view, "configError").text.indexOf("main") >= 0)
    }

    function test_the_last_backend_cannot_be_removed() {
        view.removeBackend(1)
        view.removeBackend(0)
        compare(view.backendNames().length, 1)
    }

    function test_changing_the_main_backend() {
        view.setMain("here")
        compare(view.mainBackend, "here")
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[0].main, "here")
    }

    // The eye (N-621): its row is the "vision" route, and with no route it is the system's default, not the main backend.
    function test_the_eye_row_is_named_and_defaults_to_the_system_choice() {
        compare(findChild(view, "routeName-vision").text, "Eye")
        var picker = findChild(view, "route-vision")
        compare(picker.model[0], "default")
        compare(picker.model[picker.currentIndex], "here")
        compare(findChild(view, "route-chat").model[0], "main")
    }

    function test_never_send_pictures_is_offered_for_a_model_eye_only_and_saved() {
        var toggle = findChild(view, "neverSendPictures")
        compare(toggle.text, "Never Send Pictures to Claude")
        verify(toggle.visible, "the eye is the model here")
        verify(!toggle.checked)
        mouseClick(toggle)
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[0].eye_pictures, false)
        verify(toggle.checked, "kept after the reload")
        view.setRoute("vision", "max")
        verify(!toggle.visible, "Claude is the eye")
        view.setRoute("vision", "")
        verify(!toggle.visible, "no route and the system's eye is Claude")
        stub.reply = { config: baseConfig(), source: "file", error: null, path: "p", system_eye_model: true }
        view.load()
        view.setRoute("vision", "")
        verify(toggle.visible, "no route and the system's eye is a model")
    }

    function test_a_route_set_to_nothing_is_left_out_of_what_is_saved() {
        view.setRoute("vision", "")
        mouseClick(findChild(view, "saveButton"))
        compare(Object.keys(stub.saved[0].routes).length, 0)
    }

    function test_a_missing_settings_file_is_no_warning() {
        // N-901r: every new computer has none, and Settings opened with an orange line about it
        stub.reply = { config: baseConfig(), source: "default", error: null, path: "/p" }
        view.load()
        verify(!findChild(view, "sourceNote").visible)
        verify(findChild(view, "pathNote").text.indexOf("defaults") >= 0)
    }

    function test_a_broken_file_says_why_and_that_saving_replaces_it() {
        stub.reply = { config: baseConfig(), source: "broken", error: "main backend \"ghost\" is not defined", path: "/p" }
        view.load()
        var text = findChild(view, "sourceNote").text
        verify(findChild(view, "sourceNote").visible)
        verify(text.indexOf("ghost") >= 0, text)
        verify(text.indexOf(".bak") >= 0, text)
    }

    function test_a_good_file_shows_no_source_note() {
        verify(!findChild(view, "sourceNote").visible)
    }

    function test_the_plain_words_about_terminal_sessions_say_how_to_stop_the_recording() {
        // N-518a: behind the help button beside the section's name, not a paragraph
        view.group = "may"
        var help = findChild(view, "terminalNote")
        verify(help.visible && help.toolTipText !== undefined, "a help button")
        var text = help.toolTipText
        verify(text.indexOf("terminal") >= 0, text)
        verify(text.indexOf("audit log") >= 0, text)
        verify(text.indexOf("/etc/claude-code/managed-settings.json") >= 0, text)
    }

    function test_each_section_explains_itself_behind_a_help_button() {
        // N-518a (Bert, 2026-12-06): the section's name on screen, its explanation behind the help button beside it
        var at = { help_remote: "devices", help_devices: "devices", help_setup: "move", help_export: "move", help_secrets: "keys", help_history: "undo",
                   help_jobs: "jobs", terminalNote: "may" }
        for (var name in at) {
            view.group = at[name]
            var h = findChild(view, name)
            verify(h !== null, name)
            verify(h.visible && h.toolTipText.length > 20, name + ": " + h.toolTipText)
        }
        verify(findChild(view, "help_remote").toolTipText.indexOf("Claude's own") >= 0, "the remote access section explains whose sessions")
        verify(findChild(view, "help_devices").toolTipText.indexOf("full access") >= 0)
        verify(findChild(view, "help_history").toolTipText.indexOf("Go back") >= 0)
        verify(findChild(view, "help_jobs").toolTipText.indexOf("schedule") >= 0)
    }

    function test_the_other_switches_are_here_too() {
        verify(findChild(view, "remoteSwitch") !== null)
        verify(findChild(view, "usageFull").visible, "the use of the account, in full")
        compare(findChild(view, "killButton"), null, "Stop All AI is at the top of every page already")
    }

    function test_the_file_location_is_shown() {
        verify(findChild(view, "pathNote").text.indexOf("/home/u/.config/nisse/backends.toml") >= 0)
    }

    // N-923k: the tools switch of an Ollama backend, greyed out under seven billion parameters
    function withModels(models) {
        stub.reply = { config: baseConfig(), models: models, source: "file", error: null, path: "/home/u/.config/nisse/backends.toml" }
        view.load()
    }

    function test_the_tools_switch_is_on_for_a_big_model_and_changing_it_is_a_saved_edit() {
        withModels({ here: { billions: 20, tools: "allowed" } })
        var sw = findChild(view, "tools-1")
        verify(sw.visible)
        verify(sw.enabled)
        verify(sw.checked)
        sw.toggle()
        sw.toggled()
        compare(view.backendField(1, "tools"), false)
        verify(view.dirty)
        mouseClick(findChild(view, "saveButton"))
        compare(stub.saved[0].backends[1].tools, false)
    }

    function test_the_tools_switch_is_greyed_out_under_seven_billion_and_says_why() {
        withModels({ here: { billions: 2.3, tools: "too-small" } })
        var sw = findChild(view, "tools-1")
        verify(sw.visible)
        verify(!sw.enabled)
        verify(!sw.checked)
        compare(findChild(view, "toolsWhy-1").text, "Tools need a model of 7 billion parameters or more. This one has 2.3 billion.")
    }

    function test_an_unknown_size_greys_it_out_and_says_so() {
        withModels({ here: { billions: null, tools: "unknown" } })
        verify(!findChild(view, "tools-1").enabled)
        compare(findChild(view, "toolsWhy-1").text, "nisse could not find out how big this model is.")
    }

    function test_a_big_model_with_tools_switched_off_shows_the_switch_off_and_still_usable() {
        var cfg = baseConfig()
        cfg.backends[1].tools = false
        stub.reply = { config: cfg, models: { here: { billions: 20, tools: "switched-off" } }, source: "file", error: null, path: "/p" }
        view.load()
        var sw = findChild(view, "tools-1")
        verify(sw.enabled)
        verify(!sw.checked)
        verify(!findChild(view, "toolsWhy-1").visible, "nothing to explain: the person chose it")
    }

    function test_only_an_ollama_backend_has_the_switch() {
        withModels({ here: { billions: 20, tools: "allowed" } })
        verify(!findChild(view, "tools-0").visible)
    }

    function test_a_backend_that_stops_being_ollama_loses_its_tools_setting() {
        var cfg = baseConfig()
        cfg.backends[1].tools = false
        stub.reply = { config: cfg, models: {}, source: "file", error: null, path: "/p" }
        view.load()
        view.setBackendKind(1, "codex")
        compare(view.backendField(1, "tools"), "")
        verify(view.payload().backends[1].tools === null || view.payload().backends[1].tools === undefined)
    }
}
