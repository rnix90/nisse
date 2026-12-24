// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library
// The panel's plain words for the names the program uses (N-901r).

// An AI's name as a person says it. The two that nisse sets up have names of their own; any other is the person's own word.
function aiName(name) {
    return name === "max" ? "Claude" : (name === "local" ? "This Computer" : name)
}

// Who answers, from the client's short label: a kind, or "ollama @ host".
function aiLabel(label) {
    if (!label || label === "unknown" || label === "daemon offline")
        return ""
    if (label.indexOf("ollama @ ") === 0) {
        var host = label.substring(9)
        return host === "localhost" || host === "127.0.0.1" || host === "::1" ? "The model on this computer" : "The model on " + host
    }
    return { max: "Claude", api: "Your AI", codex: "Codex", antigravity: "Antigravity", grok: "Grok" }[label] || label
}

function freedom(authority) {
    return authority === "autonomous" ? "acts by itself" : (authority === "supervised" ? "asks first" : "")
}

function capital(text) {
    return text.length > 0 ? text.charAt(0).toUpperCase() + text.substring(1) : text
}

// ---- a request for the person's OK

// What the AI wants to do, by the guard's category; a plain permission prompt has none.
// A program that asks through nisse may say it in its own words ("Move 14 files to the trash"); what the AIs' own prompts say is "Tool: argument".
function wants(category, approval) {
    var own = approval && approval.summary && approval.summary.indexOf(approval.tool + ":") !== 0 ? sentence(approval.summary) : ""
    return {
        "delete": "The AI wants to delete something.",
        "overwrite": "The AI wants to replace a file.",
        "outbound": "The AI wants to send or change something outside this computer.",
        "spend": "The AI wants to spend money.",
        "protected": "The AI wants to change something nisse depends on.",
        "secret": "The AI wants to use a password or a key."
    }[category] || own || "The AI asks if it may do this."
}

// Whether it can be taken back, where that is known. Nothing is said where it is not.
function takenBack(category) {
    return {
        "delete": "nisse may not be able to bring it back.",
        "overwrite": "What the file holds now may be lost.",
        "outbound": "What is sent cannot be taken back."
    }[category] || ""
}

// The command, the file or the address it is about.
function subject(approval) {
    var d = approval.detail || {}
    var input = d.tool_input || d.input || {}
    return d.command || input.command || input.file_path || input.url || input.path || input.pattern || approval.summary || ""
}

function sentence(text) {
    if (!text)
        return ""
    var t = capital(String(text).trim())
    return /[.!?:]$/.test(t) ? t : t + "."
}

// ---- the audit log

function recordKind(kind) {
    var known = {
        "message": "Message", "tool": "Action", "approval-requested": "Asked for Your OK", "approval-approved": "Allowed",
        "approval-denied": "Not Allowed", "approval-expired": "Not Answered in Time", "cancel": "Stopped", "kill-switch": "Stop All AI",
        "remote-access": "Remote Access", "session-closed": "Chat Closed", "session-backend": "AI of a Chat Changed",
        "backend-fallback": "Another AI Stepped In", "config-changed": "Settings Changed", "sessions-at-boot": "Chats After a Restart"
    }
    return known[kind] || capital(String(kind).replace(/-/g, " "))
}

// A record's details as "name: value" pairs; the whole record is one press away.
function pairs(detail) {
    var out = []
    for (var k in detail) {
        var v = detail[k]
        if (v === null || v === undefined || v === "")
            continue
        out.push(k.replace(/_/g, " ") + ": " + (typeof v === "object" ? JSON.stringify(v) : v))
    }
    return out.join(", ")
}
