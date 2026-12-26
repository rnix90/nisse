# Sync with a phone or tablet (N-940d)

New Messages, To-Do, the watch list and the widget choices of the AI Native desktop, kept the same on this computer and on paired phones and tablets. This is the contract for the
other side (the Android launcher, N-940e); the types are also in `services/crates/nisse-proto/schema/daemon-protocol.schema.json`.

## Decided (2026-12-24)

- **Private network only.** The port opens on Tailscale's or Cloudflare WARP's own interface and nowhere else: not on Wi-Fi, not on a cable. No server of anybody's is involved.
- Off until the person turns on **Sync** in Settings (a password box confirms it).
- Only the sender and one line of a message leave the device that saw it. Full text and pictures never do.

WARP carries traffic between a person's own devices only with a Zero Trust organization that allows it (WARP-to-WARP); the free consumer app does not. Tailscale does by default.

## The parts

| Part | Where | What it does |
|---|---|---|
| Items | `nisse-inbox`: `store.rs`, `sync.rs` | a revision for every change, pages of changes, the rule for a disagreement, checks on what a device sends |
| Shared setup | `nisse-inbox`: `setup.rs` | watch list and widget choices, a yes or no each with its time |
| The port | `nisse-daemon`: `syncport.rs` | TLS on the private interface, frames, the pairing link and its QR code |
| Who may call | `nisse-daemon`: `devices.rs` (N-221) | pairing codes, signatures, roles, revoking |
| Firewall | `packaging/rpm/nisse-daemon/nisse-private-zone.xml` | the zone `nisse-private` holds `tailscale0` and `CloudflareWARP` and opens TCP 47620; no other zone does |
| Settings | `panel/qml/SyncSwitch.qml`, `DevicesView.qml`, `QrCode.qml` | the switch with its state in words, the code to scan |

## Pairing

The person turns Sync on, gives the device a name and presses Pair a Device. The panel shows a QR code of this link (and the link as text):

    nisse-pair:1?h=100.64.0.5,fd7a:115c:a1e0::5&p=47620&f=<64 hex>&c=<8 digits>

`h` addresses to try in order, separated by commas (never WARP's 172.16.0.2, which every WARP device has, so a phone would reach itself; with WARP it is the device address the Zero
Trust organization gives, by default from 100.96.0.0/12, and the device profiles must send that range through WARP); `p` the port; `f` the SHA-256 of the computer's certificate (DER); `c` the one-time code (five minutes, works once, five wrong
tries cancel it). A device that does not know the number after `nisse-pair:` must say it needs an update, and ignore names it does not know.

The device makes an Ed25519 key pair that never leaves it, connects, and sends `pair`. It keeps `h`, `p`, `f` and the `id` it gets back.

## The connection

TLS 1.3, server certificate self-signed: accept it when the SHA-256 of the DER certificate equals `f`, and only then (names and dates mean nothing here). The server name to send is
`nisse.internal`. No client certificate.

Both ways, a frame is four bytes of length (big-endian) and that many bytes of UTF-8 JSON, at most 1 MiB. One question, one answer, in order; a connection may carry many and is
closed after 90 quiet seconds or three refusals. At most 16 connections are open at once.

    {"op":"pair","code":"12345678","public_key_hex":"<64 hex>"}      -> {"ok": Device}
    {"op":"call","request": SignedRequest}                           -> {"ok": answer}
    anything refused                                                 -> {"error": "words for a person"}

A `SignedRequest` signs `nisse-v1`, `device_id`, `ts_ms`, `nonce`, `method`, `args_json`, one per line, joined by newlines (`docs/daemon-protocol.md`). The clocks must agree within a
minute. A new nonce for every call.

## The calls

All the calls a paired device may make are in `docs/daemon-protocol.md`; these are the ones for sync. The arguments are a JSON array.

| Call | Role | Answer |
|---|---|---|
| `ItemsSince(after, limit, wait_secs)` | any | `{"book","items":[Item + rev],"next","has_more"}`. Changes after revision `after`, oldest first, each item once as it stands. `limit` 0 is 100, at most 500. With `wait_secs` (at most 50) and nothing new, it answers when something changes or the time is up |
| `ApplyItems(items)` | full | `{"added","updated","unchanged","refused"}`. At most 500 items |
| `GetSharedSetup()` | any | `{"choices":{"watch:<app id>":{"on","decided_ms"},"widget:<widget id>":{...}}}` |
| `ApplySharedSetup(choices)` | full | `{"changed": n}` |
| `SameMessages(pairs)` | full | `{"same":[true,false,...]}`, one for each pair in order: whether both messages are one piece of news. `pairs` is a list of 1 to 20 pairs of `{"sender","line"}` (at most 80 and 160 characters). It is asked of a model with no tools, one call at a time, and can take up to three minutes; nothing is kept and the audit log has the count alone. Who reads is the person's choice about watched windows: a capable model on the computer, or a cloud AI after a yes; otherwise, and while AI activity is stopped, the answer is a refusal in words |

**Pulling.** Keep `next` and `book`. If an answer has another `book`, the computer started over: ask again from 0. Take the page in, then ask from `next`; go on while `has_more`.
What a device sent comes back to it on the next pull and changes nothing.

**Pushing.** Send the items changed since the last push. Sending one twice is harmless.

## An item, version 1

    {"id":"<32 hex>","source":"com.example.chat","sender":"Sam","summary":"one line, at most 160 characters","at_ms":1798070400000,
     "state":"new|todo|archived|answered","kind":"message|task","decided_ms":0,"label":"Chat","v":1}

- `id` is `item_id(source, sender, stamp, summary)`: 128 bits from two FNV-1a passes. `stamp` is the UTC day (`at_ms / 86400000`) for a message and the exact `at_ms` for a task the
  person wrote. The same function is in the launcher; both sides test the same known answers.
- `source` is what the device that saw the message calls the app: the name in the notification on a computer, the package name on Android. The two are not matched to each other, so a
  chat app that notifies both devices makes two items.
- `label` is the app's name for people. A phone always sends it for its own items. A computer never does, and that is how each side knows where an item can be opened: here, an item with
  a `label` shows where it came from and has no View or Respond.
- `decided_ms` is when the person last decided something; 0 when they have not. An app that replaces its own notification archives the old item without a time, and only when the person
  has not touched it.
- `v`, `kind`, `decided_ms` and `label` may be absent (1, `message`, 0, none). An item with another `v`, state or kind is refused, not guessed at.

**Seven days.** An item is removed for good seven days after it was archived or answered (`decided_ms`; `at_ms` for one without), on the computer and on the launcher alike (Bert,
2026-12-24). New items and To-Do stay. `ApplyItems` counts one that is older as unchanged and does not take it. The known limit: a device that did not sync for more than seven days
may still hold as new what was archived elsewhere meanwhile, and nobody can tell it any more.

**One message on two devices.** The computer's app and the tablet's app can both see a message; those are two items (each names its own app), told apart by `label`, which only a
phone or tablet sends. Each side shows them once and does to both what the person does to one; a copy that arrives within ten minutes of one the person has dealt with takes its
`state` and `decided_ms`, unless it carries a time of its own. The rule for "the same message" is in `nisse-inbox/src/twin.rs` and in the launcher's `Duplicates.kt`:
change both together.

**A message that comes again.** The same line from the same sender on the same day is one item. If the person has archived or answered it and it arrives again at least ten minutes after
the last time, it is new again (`decided_ms` is the time it arrived). Inside the ten minutes it is the same notification reaching a second device late.

## When two devices disagree

The same rule on both sides, for an item and for a choice, so the order things arrive in does not matter (`resolve` in `sync.rs`):

1. any decision beats none (`state` is not `new`, or `decided_ms` is above 0);
2. the later `decided_ms` wins;
3. at the same moment the stronger state does: archived, answered, to-do, new. For a choice, on beats off.

The later time is kept even when both sides have the same state. Without that, three devices can end up different (`any_order_of_arrival_ends_the_same`). A time ahead of the
receiver's clock is brought back to now, so one wrong clock cannot win for ever.

## Schedule entries (N-940i)

The Schedule box, the same on both. No calendar account is read on either side: an entry was seen in a watched app or added by the person. nisse-daemon has this from 0.1-72 on.

Entries have calls of their own and are not a new `kind` of item. A launcher that does not know them never asks. A computer that does not know them refuses the call, so the launcher
keeps its entries and tries again on a later connection (once for each connection: three refusals close it). Never send one through `ApplyItems`: it would be counted as refused.

| Call | Role | Answer |
|---|---|---|
| `EntriesSince(after, limit, wait_secs)` | any | `{"book","entries":[Entry + v + rev],"next","has_more"}`, with the rules of `ItemsSince`; its `book` and revisions are its own |
| `ApplyEntries(entries)` | full | `{"added","updated","unchanged","refused"}`, at most 500 |

    {"v":1,"id":"<32 hex>","title":"at most 160 characters","all_day":false,"start_ms":1798470000000,"end_ms":1798473600000,"first_day":"","last_day":"",
     "origin":"caught|person","source":"com.example.mail","app":"Mail","recurring":false,"state":"shown|hidden","decided_ms":0,"changed_ms":1798070400000}

- With a time: `start_ms`, and `end_ms` (0 when the end was not seen). All day: `all_day` is true, the times are 0, and `first_day` and `last_day` are dates (`2026-12-28`, both days
  included), so the day does not move with the time zone.
- `origin` says whether it was caught or added. For a caught one `source` is the app and `app` its name for people, whichever side sends it; both are empty for one the person added.
- `id` is 32 hex digits and says nothing. The side that makes an entry makes it: at random for one the person added. Only the computer catches entries.
- `recurring`: it looks like one that repeats.
- `v`, `id`, `title`, `origin` and `state` are always there. The rest may be absent (false, 0 or empty). An entry with another `v`, `origin` or `state` is refused, not guessed at. Field
  names a side does not know are ignored.

**Hide.** `state` and `decided_ms` are settled as for an item: any decision beats none, the later one wins, at the same moment hidden beats shown. So a Hide on either device holds on
both. Removing an entry the person added is a Hide too. **Hide on a recurring entry hides all of them** (Bert, 2026-12-25): the ones with the same `source` and the same title, ignoring
case, punctuation and extra spaces. The computer does it for the entries it has, with the `decided_ms` of the Hide, and never adds a later one of that series; a launcher gets them with the
next pull and may do the same at once. Bringing one back brings all of them back.

**What it says.** The other fields come from the side with the later `changed_ms`. At the same moment the greater one wins, compared field by field in this order: `title` (by code point),
`all_day` (true is greater), `start_ms`, `end_ms`, `first_day`, `last_day`, `recurring`. `origin`, `source` and `app` stay as they first arrived. The two are settled apart: a Hide here and a
new time from there both hold. A time ahead of the receiver's clock is brought back to now.

**Seven days.** An entry is removed seven days after it ended, or after it was hidden if that is later. It ended at `end_ms`, at `start_ms` when that is 0, and for all day at midnight UTC
after `last_day`. `ApplyEntries` counts an older one as unchanged and does not take it.

**What is left out** is decided on the computer before anything is stored or sent (`nisse-daemon/src/schedule.rs`): a colleague's time off and what is not the person's own are never entries,
nor what is over. A recurring one is judged, not dropped for being recurring, and the titles the person hid are shown to the judge as examples.

**How they are found.** By the same rule as New Messages: a local model reads, or a cloud AI after a yes; a picture only ever goes to a local one. Turning the Schedule box off, here or on
a paired device, stops the looking.

Small models guess dates and need minutes to write a window's events down, so they do as little as possible (`schedule.rs`, `days.rs`). From a window's text the daemon itself finds the
entries, their days, times and what repeats; the model is given the names, numbered, and says of each what kind it is. A line that names a day ahead in a mail or a chat goes to it with
the lines around it, and it says what the event is called; a name made of words that are not there is not believed. What it said is remembered by name, so the same meeting is not asked
about again, and one app is asked about at most every 5 minutes (50 on a small computer). A window that shows no text is read from its picture: there the model copies the day as it is
written ("Mon 28") and the date is worked out here; a weekday and a number that do not go together are left out. A time that has gone by without an end is taken for the time of a message.
What reads as a calendar is not asked for messages, and neither is a window that gives its title and nothing else.

A picture is read only when about 3 GB of memory are free for the model (`room_for_a_picture`): on a 4 GB computer with a browser open it swapped for ten minutes and gave no answer. The
daemon's log says when it holds back and when it goes on. Text needs less: a calendar's text took under two minutes on the same computer, the model's start included.

Measured on 2026-12-25 with `cargo run -p nisse-daemon --example schedule_probe` on six texts and three pictures: qwen3-vl 2B (the packed-in one), 4B and 8B gave every event and no wrong
one. Known limits: only the 8B learned a sort of event from what was hidden (asked more pointedly, the small ones also dropped events the person wants), but the hidden event and its series
stay away with every model; and a colleague's appointment in a shared calendar ("Sam: dentist") is shown until it is hidden.

## Checks

| Check | What it proves |
|---|---|
| `cargo test -p nisse-inbox` | ids, revisions, pages, the rule, what a device sends is held to a line |
| `cargo test -p nisse-inbox --test schedule`, `-p nisse-daemon --test schedule` | the entries: the rule, a series, what a device sends; which windows are asked about and what of an answer is believed |
| `cargo test -p nisse-daemon --test syncport` | a test phone over real TLS: pairing by the link alone, an archive both ways, waiting for news, roles, revoking, the pin, bad frames, the port follows the switch and the network |
| `tools/vm/sync_check.py` | the same on a live system with real interfaces and firewalld: the port answers on `tailscale0` and not on another cable, not even for the private address |
| `tools/vm/schedule_check.py` | the packed-in model on a live system: the events of a calendar window, from its text and from its picture, each on the right day; Hide, and one of the person's own |
| `cargo run -p nisse-daemon --example device_probe` | `net-pair` and `net-call`: a phone at the command line, for work on the launcher |

Not proven: a real Tailscale or WARP network, and a real phone.
