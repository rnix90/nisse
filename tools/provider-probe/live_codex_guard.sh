#!/bin/bash
# N-921c: the real nisse daemon + the real Codex CLI + the real guard and audit hooks, with a stand-in model server in place of OpenAI (so no account is
# needed and no word leaves the machine). Run in the build VM, after `cargo build -p nisse-daemon -p nisse-guard -p nisse-audit` and with Codex on PATH:
#   bash tools/build/vm.sh ssh bash -s < tools/provider-probe/live_codex_guard.sh
# Proves: a guarded call is HELD by Codex's managed hook and shows up as an approval in the daemon, an approved call runs, a denied one does not, a free
# one needs nothing, and every call is in the audit log under the nisse session. Writes /etc/codex/requirements.toml (sudo) and removes it at the end.
set -u
export PATH=/tmp/clis/node_modules/.bin:$PATH
R=/tmp/livecx; B=/home/builder/nisse/services/target/debug
rm -rf "$R"; mkdir -p "$R/cfg/nisse" "$R/state" "$R/work" /home/builder/cxh; rm -rf /home/builder/cxh/*
printf 'main = "codex"\n[[backends]]\nname = "codex"\nkind = "codex"\n' > "$R/cfg/nisse/backends.toml"
# the shipped managed file, with the hook paths pointing at the debug builds
sed "s#/usr/bin#$B#g" /home/builder/nisse/packaging/rpm/nisse-daemon/codex-requirements.toml | sudo tee /etc/codex/requirements.toml >/dev/null || { sudo mkdir -p /etc/codex; sed "s#/usr/bin#$B#g" /home/builder/nisse/packaging/rpm/nisse-daemon/codex-requirements.toml | sudo tee /etc/codex/requirements.toml >/dev/null; }
G='curl -s -m 2 -d x http://127.0.0.1:9/ ; echo %s > /tmp/livecx/%s.txt'
cat > "$R/script.json" <<J
[{"call":{"name":"exec_command","arguments":{"cmd":"$(printf "$G" a a)"}}},{"text":"turn A finished"},
 {"call":{"name":"exec_command","arguments":{"cmd":"$(printf "$G" b b)"}}},{"text":"turn B finished"},
 {"call":{"name":"exec_command","arguments":{"cmd":"echo free > /tmp/livecx/c.txt"}}},{"text":"turn C finished"}]
J
python3 /home/builder/nisse/tools/provider-probe/codex_stub.py 18790 "$R/script.json" "$R/req.jsonl" &
STUB=$!
cat > /home/builder/cxh/config.toml <<TOML
model = "stub-model"
model_provider = "stub"
[model_providers.stub]
name = "stub"
base_url = "http://127.0.0.1:18790/v1"
wire_api = "responses"
TOML
cat > "$R/inner.sh" <<'INNER'
export NISSE_CONFIRM=off XDG_CONFIG_HOME=/tmp/livecx/cfg XDG_STATE_HOME=/tmp/livecx/state CODEX_HOME=/home/builder/cxh NISSE_CLI_HUNG_SECS=120 NISSE_AUDIT_LOG=/tmp/livecx/state/audit.jsonl
cd /tmp/livecx/work
/home/builder/nisse/services/target/debug/nisse-daemon > /tmp/livecx/daemon.log 2>&1 &
DPID=$!
call() { busctl --user --json=short call org.nisse.Daemon1 /org/nisse/Daemon1 org.nisse.Daemon1 "$@"; }
for i in $(seq 1 30); do call NewSession >/tmp/livecx/ns.txt 2>&1 && break; sleep 0.5; done
SID=$(python3 -c 'import json; print(json.load(open("/tmp/livecx/ns.txt"))["data"][0])')
echo "session=$SID"
busctl --user monitor org.nisse.Daemon1 --json=short > /tmp/livecx/monitor.jsonl 2>&1 &
MPID=$!
sleep 1
unwrap() { python3 -c 'import sys,json; d=json.load(sys.stdin)["data"][0]; print(json.dumps([json.loads(x) for x in d] if isinstance(d,list) else (json.loads(d) if d.startswith("{") else d)))'; }
pending_id() { call ListApprovals s pending 2>/dev/null | unwrap | python3 -c 'import sys,json; a=json.load(sys.stdin); print(a[0]["id"] if a else "")'; }
wait_pending() { for i in $(seq 1 90); do id=$(pending_id); [ -n "$id" ] && { echo "$id"; return 0; }; sleep 1; done; return 1; }
wait_done() { for i in $(seq 1 90); do [ "$(grep -c SessionDone /tmp/livecx/monitor.jsonl)" -ge "$1" ] && return 0; sleep 1; done; return 1; }
echo "=== A: guarded call, held, then approved"
call SendMessage ss "$SID" "run the command" >/dev/null
IDA=$(wait_pending) && echo "held: yes" || echo "held: NO PENDING"
call ListApprovals s pending 2>/dev/null | unwrap | python3 -c 'import sys,json; [print("  asked_by=%s tool=%s category=%s session_ok=%s" % (a["asked_by"],a["tool"],a["detail"].get("category"),a["session"]=="'"$SID"'")) for a in json.load(sys.stdin)]'
echo "before approval, a.txt exists? $(ls /tmp/livecx/a.txt 2>/dev/null | wc -l)"
call Approve ss "$IDA" "desk-probe" >/dev/null
wait_done 1 && echo "turn A done"; echo "a.txt exists? $(ls /tmp/livecx/a.txt 2>/dev/null | wc -l)  (want 1)"
echo "=== B: guarded call, denied"
call SendMessage ss "$SID" "run the command again" >/dev/null
IDB=$(wait_pending) && echo "held: yes" || echo "held: NO PENDING"
call Deny sss "$IDB" "desk-probe" "not today" >/dev/null
wait_done 2 && echo "turn B done"; echo "b.txt exists? $(ls /tmp/livecx/b.txt 2>/dev/null | wc -l)  (want 0)"
echo "=== C: free call"
call SendMessage ss "$SID" "one more" >/dev/null
wait_done 3 && echo "turn C done"; echo "c.txt exists? $(ls /tmp/livecx/c.txt 2>/dev/null | wc -l)  (want 1)  pending now: $(pending_id | grep -c .) (want 0)"
echo "--- chunks"
python3 - <<PY
import json
for l in open("/tmp/livecx/monitor.jsonl"):
    try: m=json.loads(l)
    except Exception: continue
    if m.get("member")=="MessageChunk": print("chunk:", m["payload"]["data"][1][:120].replace("\n"," "))
    if m.get("member")=="SessionError": print("ERROR:", m["payload"]["data"])
PY
echo "--- audit (source session tool)"
python3 - <<PY
import json
for l in open("/tmp/livecx/state/audit.jsonl"):
    r=json.loads(l)
    if r.get("kind")=="tool": print(r["source"], "session_ok=%s"%(r["session"]=="$SID"), r["detail"].get("hook_event_name"), r["detail"].get("tool_name"))
PY
echo "--- approvals by state"; for s in approved denied; do echo "[$s] $(call ListApprovals s $s 2>/dev/null | unwrap | python3 -c 'import sys,json; print(len(json.load(sys.stdin)))')"; done
kill $MPID $DPID 2>/dev/null
INNER
bash "$R/inner.sh"
kill $STUB 2>/dev/null; sudo rm -f /etc/codex/requirements.toml
