// SPDX-License-Identifier: GPL-2.0-or-later
//! The accessibility tree of the person's session (N-612; spike 2026-12-09: AT-SPI is off on the image, every app registers
//! once the session's switch is on, and a button is pressed through its action, since positions are window-relative on
//! Wayland). The helper is run by the screen tools server, the person's own process, with python3 and GObject's D-Bus:
//!
//!   python3 -c HELPER list          the active window's controls, one "role: name" a line (at most 60)
//!   python3 -c HELPER press NAME    press the control called NAME in the active window
//!   python3 -c HELPER focus         the role of the control with the keyboard focus (N-812b), empty when none shows
//!   python3 -c HELPER window        the active window as "application name TAB title" (N-812a)
//!
//! It turns accessibility on first when it is off; it stays on for the session. A name is matched without its keyboard
//! accelerator mark and case, exactly first, else as the one control whose name contains it.

pub const HELPER: &str = r#"import json, sys, time
from gi.repository import Gio, GLib

ROLES = {"push button", "button", "check box", "radio button", "toggle button", "menu item", "check menu item",
         "radio menu item", "link", "combo box", "page tab", "text", "entry", "password text", "spin button", "slider"}
PRESSABLE = ("press", "click", "activate", "toggle", "jump")
PASSWORD_TEXT = 40

def role_of(number, name):
    # Qt names a password field's role "text" and says what it is only in the number, ATSPI_ROLE_PASSWORD_TEXT (seen on the
    # installed disk, 2026-12-10, Qt 6.10)
    return "password text" if number == PASSWORD_TEXT else name

session =Gio.bus_get_sync(Gio.BusType.SESSION, None)

def sess(method, args=None, sig=None):
    v = session.call_sync("org.a11y.Bus", "/org/a11y/bus", "org.freedesktop.DBus.Properties", method,
                          GLib.Variant(sig, args) if sig else None, None, Gio.DBusCallFlags.NONE, 5000, None)
    return v.unpack()

just_enabled = not sess("Get", ("org.a11y.Status", "IsEnabled"), "(ss)")[0]
if just_enabled:
    sess("Set", ("org.a11y.Status", "IsEnabled", GLib.Variant("b", True)), "(ssv)")
    time.sleep(1.5)
address = session.call_sync("org.a11y.Bus", "/org/a11y/bus", "org.a11y.Bus", "GetAddress", None, None,
                            Gio.DBusCallFlags.NONE, 5000, None).unpack()[0]
a11y = Gio.DBusConnection.new_for_address_sync(
    address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

def call(dest, path, iface, method, args=None, sig=None):
    v = a11y.call_sync(dest, path, iface, method, GLib.Variant(sig, args) if sig else None, None,
                       Gio.DBusCallFlags.NONE, 3000, None)
    return v.unpack() if v is not None else ()

def prop(dest, path, iface, name):
    return call(dest, path, "org.freedesktop.DBus.Properties", "Get", (iface, name), "(ss)")[0]

def children(dest, path):
    return call(dest, path, "org.a11y.atspi.Accessible", "GetChildren")[0]

def active(dest, path):
    states = call(dest, path, "org.a11y.atspi.Accessible", "GetState")[0]
    return bool(states[0] & (1 << 1))           # ATSPI_STATE_ACTIVE

APP = [""]

def active_window():
    # the on-screen keyboard's surface says it is active too, without a title (seen on the installed disk, 2026-12-09): a
    # window with a title wins, and of several the newest app's
    found = None
    for (bus, path) in children("org.a11y.atspi.Registry", "/org/a11y/atspi/accessible/root"):
        try:
            for (b, p) in children(bus, path):
                if active(b, p) and prop(b, p, "org.a11y.atspi.Accessible", "Name").strip():
                    found = (b, p)
                    APP[0] = prop(bus, path, "org.a11y.atspi.Accessible", "Name").strip()
        except Exception:
            continue
    return found

def walk(node, out, depth=0):
    if depth > 30 or len(out) >= 400:
        return
    bus, path = node
    try:
        role = role_of(call(bus, path, "org.a11y.atspi.Accessible", "GetRole")[0],
                       call(bus, path, "org.a11y.atspi.Accessible", "GetRoleName")[0])
        name = prop(bus, path, "org.a11y.atspi.Accessible", "Name")
    except Exception:
        return
    if role in ROLES and name.strip():
        out.append((role, name.replace("&", "").strip(), bus, path))
    try:
        for child in children(bus, path):
            walk(child, out, depth + 1)
    except Exception:
        pass

window = active_window()
# the apps already running register with the tree a moment after it is turned on
for _ in range(8 if just_enabled else 0):
    if window is not None:
        break
    time.sleep(0.5)
    window = active_window()
if window is None:
    print("No window is active, or it shows nothing to the accessibility tree.")
    sys.exit(1)
def focused(node, depth=0):
    # the deepest control with the keyboard focus (ATSPI_STATE_FOCUSED is bit 12), by its role
    if depth > 30:
        return None
    bus, path = node
    found = None
    try:
        if call(bus, path, "org.a11y.atspi.Accessible", "GetState")[0][0] & (1 << 12):
            found = role_of(call(bus, path, "org.a11y.atspi.Accessible", "GetRole")[0],
                            call(bus, path, "org.a11y.atspi.Accessible", "GetRoleName")[0])
    except Exception:
        return None
    try:
        for child in children(bus, path):
            found = focused(child, depth + 1) or found
    except Exception:
        pass
    return found

if sys.argv[1] == "window":
    print(APP[0] + "	" + prop(window[0], window[1], "org.a11y.atspi.Accessible", "Name").strip())
    sys.exit(0)
if sys.argv[1] == "focus":
    print(focused(window) or "")
    sys.exit(0)
controls = []
walk(window, controls)
if sys.argv[1] == "list":
    seen = []
    for role, name, _, _ in controls:
        line = role + ": " + name
        if line not in seen:
            seen.append(line)
    print("\n".join(seen[:60]))
    sys.exit(0)
want = sys.argv[2].replace("&", "").strip().lower()
exact = [c for c in controls if c[1].lower() == want]
loose = [c for c in controls if want in c[1].lower()]
pick = exact[0] if exact else (loose[0] if len(loose) == 1 else None)
if pick is None:
    if len(loose) > 1:
        print("More than one control is called something like %s: %s." % (sys.argv[2], ", ".join(c[1] for c in loose[:6])))
    else:
        print("There is no control called %s in the active window." % sys.argv[2])
    sys.exit(1)
role, name, bus, path = pick
try:
    n = prop(bus, path, "org.a11y.atspi.Action", "NActions")
    names = [call(bus, path, "org.a11y.atspi.Action", "GetName", (i,), "(i)")[0].lower() for i in range(n)]
except Exception:
    print("%s cannot be pressed." % name)
    sys.exit(1)
index = next((i for i, a in enumerate(names) if a in PRESSABLE), 0 if names else None)
if index is None or not call(bus, path, "org.a11y.atspi.Action", "DoAction", (index,), "(i)")[0]:
    print("%s did not take the press." % name)
    sys.exit(1)
print("Pressed %s (%s)." % (name, role))
"#;
