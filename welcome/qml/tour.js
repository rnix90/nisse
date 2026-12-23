// SPDX-License-Identifier: GPL-2.0-or-later
.pragma library

// The welcome tour's pages (N-515), kept out of the QML so that a test can read them. Titles are in headline case, the text is sentences.
// N-518a (Bert, 2026-12-06): a page shows its title and one short line; the body is behind More Info.
// The about page carries the notice Fedora's trademark rules ask for (N-902a, docs/fedora-trademark-rules.md).
// Nothing here promises more than the system does: the panel's four tabs are Chat, Approvals, Settings and Audit Log, and the SSH page says
// what the first setup's choice means without claiming to know the answer.
var pages = [
    {
        id: "welcome",
        title: "Welcome to nisse",
        body: "nisse is a computer that looks after itself with you. It has the KDE Plasma desktop and an AI assistant built in, and it can help you use the computer and take care of it.",
        line: "A computer that looks after itself, with you.",
        sticker: true
    },
    {
        id: "panel",
        title: "The Assistant Panel",
        body: "Press Meta+N, or click the nisse star in the system tray, and the panel slides out from the right edge of the screen. Chat with the assistant there, answer its questions under Approvals, change its options under Settings, and read everything it has done under Audit Log.",
        line: "Press Meta+N to open the assistant panel."
    },
    {
        id: "ai",
        title: "Set Up Your AI",
        body: "The assistant works with the AI you picked: Claude, OpenAI, Google, xAI, another company with a key, or the model that runs on this computer. The AI's program comes from its company and is not part of nisse. A small setup window installs it and signs you in with your own account. You can do it now or later.",
        line: "The assistant needs the AI you picked and your account there.",
        action: "Set Up Your AI"
    },
    {
        id: "backend",
        title: "Where the Assistant Runs",
        body: "The assistant uses the AI you picked, and the model on this computer when the internet is away. In the panel's Settings you can point it at another backend instead, such as a model on another computer, and choose how much it may do without asking.",
        line: "The assistant can also run on another model."
    },
    {
        id: "setup",
        title: "Set Up From a Description",
        body: "Describe what you want on this computer in your own words, such as the apps you use, your printer or your network, under Setup in the panel's Settings, and the assistant sets it up in a chat called Setup. The description stays on this computer. Passwords never go in it: the assistant asks for those in nisse's password box.",
        line: "Describe what you want, and the assistant sets it up."
    },
    {
        id: "remote",
        title: "Remote Login",
        body: "Remote login over SSH is off unless you turned it on in the first setup. When it is on it accepts only a key, never a password: put your public key in the file .ssh/authorized_keys in your home folder.",
        line: "Remote login is off unless you turned it on."
    },
    {
        id: "about",
        title: "About nisse and Fedora",
        body: "nisse contains modified Fedora Materials. It is not provided or supported by the Fedora Project. Official Fedora Materials are available from https://fedoraproject.org/. Fedora is a trademark or registered trademark of Red Hat, Inc., or its subsidiaries in the United States and other countries.",
        line: "nisse is not provided or supported by the Fedora Project."
    },
    {
        id: "done",
        title: "You Are Ready",
        body: "That is all. The panel is one keypress away, and this tour will not open again by itself.",
        line: "The panel is one keypress away."
    }
];

function count() {
    return pages.length;
}

function clamp(i) {
    return Math.max(0, Math.min(pages.length - 1, i));
}

function isFirst(i) {
    return i <= 0;
}

function isLast(i) {
    return i >= pages.length - 1;
}

function nextLabel(i) {
    return isLast(i) ? "Finish" : "Next";
}

function next(i) {
    return clamp(i + 1);
}

function back(i) {
    return clamp(i - 1);
}
