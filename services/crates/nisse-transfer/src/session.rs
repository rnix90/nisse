// SPDX-License-Identifier: GPL-2.0-or-later
//! The person's real wallet, through libsecret's Python bindings (the Secret Service ties a session to one D-Bus
//! connection, so separate busctl calls cannot read a secret). The values travel between this process and the helper on
//! stdin and stdout only, base64 in JSON; never a command line or a file.

use nisse_mcp_core::Runner;
use nisse_secrets::{ask, OFF};

use crate::{Item, Wallet};

const ITEMS: &str = r#"import base64, json, gi
gi.require_version("Secret", "1")
from gi.repository import Secret
service = Secret.Service.get_sync(Secret.ServiceFlags.OPEN_SESSION | Secret.ServiceFlags.LOAD_COLLECTIONS, None)
collection = Secret.Collection.for_alias_sync(service, "default", Secret.CollectionFlags.LOAD_ITEMS, None)
out = []
for item in collection.get_items():
    item.load_secret_sync(None)
    value = item.get_secret()
    if value is None:
        continue
    out.append({"label": item.get_label(), "attributes": dict(item.get_attributes()),
                "secret": base64.b64encode(bytes(value.get())).decode(), "content_type": value.get_content_type()})
print(json.dumps(out))
"#;

const CREATE: &str = r#"import base64, json, sys, gi
gi.require_version("Secret", "1")
from gi.repository import Secret
item = json.load(sys.stdin)
service = Secret.Service.get_sync(Secret.ServiceFlags.OPEN_SESSION | Secret.ServiceFlags.LOAD_COLLECTIONS, None)
collection = Secret.Collection.for_alias_sync(service, "default", Secret.CollectionFlags.NONE, None)
# as libsecret's own store call does (and so secret-tool): a wallet still locked at login is unlocked first
if collection.get_locked():
    service.unlock_sync([collection], None)
data = base64.b64decode(item["secret"])
try:
    text = data.decode("utf-8")
except UnicodeDecodeError:
    sys.exit("not text: libsecret's bindings carry text secrets only")
value = Secret.Value.new(text, len(data), item.get("content_type") or "text/plain")
Secret.Item.create_sync(collection, None, item["attributes"], item["label"], value, Secret.ItemCreateFlags.REPLACE, None)
"#;

/// The wallet of the session this process runs in.
pub struct SessionWallet<'a> {
    pub run: &'a mut dyn Runner,
}

fn plain(e: String) -> String {
    if e == OFF {
        format!("{OFF}.")
    } else {
        e
    }
}

impl Wallet for SessionWallet<'_> {
    fn items(&mut self) -> Result<Vec<Item>, String> {
        let out = ask(self.run, &["python3".into(), "-c".into(), ITEMS.into()], None).map_err(plain)?;
        if out.status != 0 {
            return Err(format!("the wallet could not be read: {}", out.stderr.trim().lines().last().unwrap_or("")));
        }
        serde_json::from_str(out.stdout.trim()).map_err(|e| format!("the wallet's list was not readable: {e}"))
    }

    fn create(&mut self, item: &Item) -> Result<(), String> {
        let text = serde_json::to_vec(item).map_err(|e| e.to_string())?;
        let out = ask(self.run, &["python3".into(), "-c".into(), CREATE.into()], Some(&text)).map_err(plain)?;
        if out.status != 0 {
            return Err(out.stderr.trim().lines().last().unwrap_or("the wallet said no").to_string());
        }
        Ok(())
    }
}
