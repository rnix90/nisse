// SPDX-License-Identifier: GPL-2.0-or-later
//! Reading what an application's windows show, through the accessibility bus (AT-SPI), for the watch list (N-940). The walk is over the `A11yTree` trait so it can be tested
//! on an in-memory tree; `BusTree` is the real one, over D-Bus.
use std::collections::HashSet;
use std::rc::Rc;

/// One accessible object: the bus name that owns it and its path.
#[derive(Debug, Clone, PartialEq)]
pub struct Node {
    pub bus: String,
    pub path: String,
}

pub trait A11yTree {
    fn children(&self, node: &Node) -> Vec<Node>;
    /// The accessible's name (a label, a button, a title); empty when it has none.
    fn name(&self, node: &Node) -> String;
    /// The text a text field or document holds, when the object has the Text interface.
    fn text(&self, node: &Node) -> Option<String>;
    /// Whether this is a menu, a tool bar or a status bar: they are the application's and not what the window shows, and a "Today" button is not a day.
    fn is_furniture(&self, _node: &Node) -> bool {
        false
    }
    /// What can say which application this is: its accessible name, and (for the real tree) its process's name and command. Many Qt applications have an empty
    /// accessible name, so the name alone cannot find them.
    fn app_labels(&self, node: &Node) -> Vec<String> {
        vec![self.name(node)]
    }
}

/// The application among `apps` that is the one with desktop id `app_id`: the first whose labels match.
pub fn find_app(tree: &dyn A11yTree, apps: &[Node], app_id: &str) -> Option<Node> {
    apps.iter().find(|n| tree.app_labels(n).iter().any(|label| app_matches(app_id, label))).cloned()
}

/// The words under `root` in reading order, one per line: names and text, depth first. What a part of the window repeats of the part it is in is left out (a button and the
/// label in it); two parts that say the same are both there, because a calendar says "All day" and "9:00 AM" many times and each belongs to its event. Limited in depth, in objects visited and in length, so a
/// huge document cannot make the daemon walk for long or hold much.
pub fn collect(tree: &dyn A11yTree, root: &Node, max_depth: usize, max_nodes: usize, max_chars: usize) -> String {
    let mut out = String::new();
    let mut visited = 0;
    let mut stack = vec![(root.clone(), 0usize, Rc::new(HashSet::<String>::new()))];
    while let Some((node, depth, above)) = stack.pop() {
        if visited >= max_nodes || out.len() >= max_chars {
            break;
        }
        visited += 1;
        if depth > 0 && tree.is_furniture(&node) {
            continue;
        }
        let mut said = (*above).clone();
        let mut push = |line: &str| {
            if !above.contains(line) {
                if !out.is_empty() {
                    out.push('\n');
                }
                out.push_str(line);
                said.insert(line.to_string());
            }
        };
        let name = tree.name(&node);
        name.lines().map(str::trim).filter(|l| !l.is_empty()).for_each(&mut push);
        // a text that is also the name is there once; what repeats within a text is what it says
        if let Some(text) = tree.text(&node).filter(|t| t.trim() != name.trim()) {
            text.lines().map(str::trim).filter(|l| !l.is_empty()).for_each(&mut push);
        }
        if depth < max_depth {
            let said = Rc::new(said);
            // pushed in reverse so the first child is visited first
            for child in tree.children(&node).into_iter().rev() {
                stack.push((child, depth + 1, Rc::clone(&said)));
            }
        }
    }
    if out.len() > max_chars {
        let mut cut = max_chars;
        while !out.is_char_boundary(cut) {
            cut -= 1;
        }
        out.truncate(cut);
    }
    out
}

/// Whether the accessible application called `accessible_name` is the app with desktop id `app_id` ("org.kde.kmail2" and "KMail" or "kmail2"): the last part of the id
/// against the name, either containing the other, with the digits Qt apps add to their ids ignored. A shared start is not enough ("kate" and "kdeconnect").
pub fn app_matches(app_id: &str, accessible_name: &str) -> bool {
    let id = app_id.rsplit('.').next().unwrap_or("").to_lowercase();
    let name = accessible_name.trim().to_lowercase();
    let strip = |s: &str| s.trim_end_matches(|c: char| c.is_ascii_digit()).to_string();
    let (id, name) = (strip(&id), strip(&name));
    if id.len() < 3 || name.len() < 3 {
        return false;
    }
    id == name || id.contains(&name) || name.contains(&id)
}

// ---- the real tree: the accessibility bus

use nisse_inbox::watchlist::WindowReader;
use std::sync::Arc;

const REGISTRY: &str = "org.a11y.atspi.Registry";
const ROOT: &str = "/org/a11y/atspi/accessible/root";
const ACCESSIBLE: &str = "org.a11y.atspi.Accessible";
const TEXT: &str = "org.a11y.atspi.Text";

/// The accessibility bus (a separate bus whose address the session bus gives out), walked with blocking calls from a thread that is not one of the runtime's.
pub struct BusTree {
    handle: tokio::runtime::Handle,
    conn: zbus::Connection,
}

impl BusTree {
    /// Connects to the accessibility bus; None when there is none (no at-spi service in this session). Also asks apps to publish their trees (Qt apps do so only
    /// when the accessibility status says it is wanted).
    pub fn new(handle: tokio::runtime::Handle) -> Option<BusTree> {
        let conn = handle.block_on(async {
            let session = zbus::Connection::session().await.ok()?;
            let reply = session.call_method(Some("org.a11y.Bus"), "/org/a11y/bus", Some("org.a11y.Bus"), "GetAddress", &()).await.ok()?;
            let address: String = reply.body().deserialize().ok()?;
            let conn = zbus::connection::Builder::address(address.as_str()).ok()?.build().await.ok()?;
            // Qt and GTK turn their accessibility on when this says so
            let _ = session
                .call_method(Some("org.a11y.Bus"), "/org/a11y/bus", Some("org.freedesktop.DBus.Properties"), "Set", &("org.a11y.Status", "IsEnabled", zbus::zvariant::Value::from(true)))
                .await;
            Some(conn)
        })?;
        Some(BusTree { handle, conn })
    }

    fn proxy<'a>(&'a self, node: &'a Node, interface: &'a str) -> Option<zbus::Proxy<'a>> {
        // no property cache: it is filled by GetAll, which Qt's accessibility bridge answers badly, and every name then reads as empty
        self.handle
            .block_on(
                zbus::proxy::Builder::<zbus::Proxy>::new(&self.conn)
                    .destination(node.bus.as_str())
                    .ok()?
                    .path(node.path.as_str())
                    .ok()?
                    .interface(interface)
                    .ok()?
                    .cache_properties(zbus::proxy::CacheProperties::No)
                    .build(),
            )
            .ok()
    }

    /// The root of the registry: its children are the running accessible applications.
    pub fn applications(&self) -> Vec<Node> {
        self.children(&Node { bus: REGISTRY.to_string(), path: ROOT.to_string() })
    }
}

impl A11yTree for BusTree {
    fn children(&self, node: &Node) -> Vec<Node> {
        let Some(p) = self.proxy(node, ACCESSIBLE) else { return Vec::new() };
        let kids: Vec<(String, zbus::zvariant::OwnedObjectPath)> = self.handle.block_on(p.call("GetChildren", &())).unwrap_or_default();
        kids.into_iter().map(|(bus, path)| Node { bus, path: path.to_string() }).collect()
    }

    fn name(&self, node: &Node) -> String {
        let Some(p) = self.proxy(node, ACCESSIBLE) else { return String::new() };
        self.handle.block_on(p.get_property::<String>("Name")).unwrap_or_default()
    }

    fn is_furniture(&self, node: &Node) -> bool {
        const ROLES: [u32; 5] = [33, 34, 54, 63, 41]; // the numbers of AT-SPI's roles menu, menu bar, status bar, tool bar and popup menu
        let Some(p) = self.proxy(node, ACCESSIBLE) else { return false };
        self.handle.block_on(p.call::<_, _, u32>("GetRole", &())).is_ok_and(|role| ROLES.contains(&role))
    }

    fn app_labels(&self, node: &Node) -> Vec<String> {
        let mut labels = vec![self.name(node)];
        // the process behind the application: its name and the program it was started as
        let pid: Option<u32> = self.handle.block_on(async {
            let dbus = zbus::fdo::DBusProxy::new(&self.conn).await.ok()?;
            dbus.get_connection_unix_process_id(zbus::names::BusName::try_from(node.bus.as_str()).ok()?).await.ok()
        });
        if let Some(pid) = pid {
            if let Ok(comm) = std::fs::read_to_string(format!("/proc/{pid}/comm")) {
                labels.push(comm.trim().to_string());
            }
            if let Ok(cmd) = std::fs::read(format!("/proc/{pid}/cmdline")) {
                if let Some(first) = cmd.split(|b| *b == 0).next() {
                    let program = String::from_utf8_lossy(first);
                    labels.push(program.rsplit('/').next().unwrap_or("").to_string());
                }
            }
        }
        labels
    }

    fn text(&self, node: &Node) -> Option<String> {
        let p = self.proxy(node, TEXT)?;
        let count: i32 = self.handle.block_on(p.get_property::<i32>("CharacterCount")).ok()?;
        if count <= 0 {
            return None;
        }
        self.handle.block_on(p.call("GetText", &(0i32, count.min(4000)))).ok()
    }
}

/// The real `WindowReader`: finds the accessible application that matches the desktop id and collects the words in it.
#[derive(Clone)]
pub struct AtspiReader {
    tree: Arc<BusTree>,
}

impl AtspiReader {
    pub fn new(tree: BusTree) -> AtspiReader {
        AtspiReader { tree: Arc::new(tree) }
    }
}

impl WindowReader for AtspiReader {
    fn read(&self, app_id: &str) -> Option<String> {
        let apps = self.tree.applications();
        let app = find_app(self.tree.as_ref(), &apps, app_id)?;
        let text = collect(self.tree.as_ref(), &app, 12, 400, 6000);
        if text.trim().is_empty() {
            None
        } else {
            Some(text)
        }
    }
}
