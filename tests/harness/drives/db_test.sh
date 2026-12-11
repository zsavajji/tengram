#!/bin/sh
# Restart / rebuild scenarios for chats.db: a fresh start, a reopen, a lost key file, another user_version, a garbage file, a bad
# key file, and dbq's usage. The output is the transcript; a wrong expectation also ends the script with 1.
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
BIN=$ROOT/${HARNESS_OUT:-build/harness-host}
RUN=$BIN/run/db_test
rm -rf "$RUN"; mkdir -p "$RUN/home"
export TG_API_ID=1 TG_API_HASH=h HOME=$RUN/home
D=$RUN/data
bad=0
check() {  # check <what> <got> <want>
  [ "$2" = "$3" ] || { echo "FAILED: $1: got '$2', wanted '$3'"; bad=1; }
}
run() {  # start the engine, wait for engine.json, stop it with TERM, show its db-related log lines
  "$BIN/tengramd_host" --data "$D" 2> "$RUN/run.log" &
  pid=$!
  for i in $(seq 1 100); do [ -f "$D/engine.json" ] && break; sleep 0.1; done
  kill -TERM $pid; wait $pid; rc=$?
  echo "exit=$rc $(grep -c 'deleting' "$RUN/run.log") 'deleting' lines; $(grep -i 'chats.db' "$RUN/run.log" | grep -v 'data in' | sed 's/^\[ *[0-9]*\] //' | tr '\n' '|')"
  check "exit code" "$rc" 0
}
q() { "$BIN/dbq_host" "$D/chats.db" "$D/db.key" "$1"; }
# A user_version the engine migrates (2 to 12) that does not fit the tables is rebuilt through a failed migration; 1 is "not ours".
echo "--- fresh"; run; check "version" "$(q 'pragma user_version')" 12; q "pragma user_version"
q "insert into chats(jid,kind,name) values('9',1,'keep')"
echo "--- reopen keeps rows"; run; q "select jid,name from chats"; check "row kept" "$(q 'select jid,name from chats')" "$(printf '9\tkeep')"
echo "--- version 11 migrates in place"
for sql in "create table chats_v11 as select jid,kind,name,photo,last_ts,last_preview,last_out,last_state,unread,muted_until,pinned,archived,read_inbox,forum,secret,mentions,mentions_off,reactions,translate,draft from chats" \
           "drop table chats" "alter table chats_v11 rename to chats" "pragma user_version=11"; do q "$sql"; done
q "select count(*) from pragma_table_info('chats') where name='bot'"; check "no bot column" "$(q "select count(*) from pragma_table_info('chats') where name='bot'")" 0
run; q "pragma user_version"; check "migrated 11" "$(q 'pragma user_version')" 12
q "select jid,name,bot from chats"; check "row kept, bot 0" "$(q 'select jid,name,bot from chats')" "$(printf '9\tkeep\t0')"
echo "--- key file gone"; rm "$D/db.key"; run; q "select count(*) from chats"; ls -l "$D/db.key" | cut -c1-10
echo "--- other user_version, not ours"; q "pragma user_version=1"; run; q "pragma user_version"; check "rebuilt" "$(q 'pragma user_version')" 12
echo "--- other user_version, migrated but not fitting"; q "pragma user_version=7"; run; q "pragma user_version"; check "rebuilt 7" "$(q 'pragma user_version')" 12
echo "--- garbage db"; head -c 5000 /dev/urandom > "$D/chats.db"; run; q "pragma user_version"; check "rebuilt garbage" "$(q 'pragma user_version')" 12
echo "--- bad key file"; echo "nothex" > "$D/db.key"; run; wc -c < "$D/db.key" | tr -d ' '
echo "--- key file perms"; ls -l "$D/db.key" | cut -c1-10
echo "--- dbq usage"; "$BIN/dbq_host" -h; "$BIN/dbq_host" x; echo "rc=$?"; "$BIN/dbq_host" "$D/chats.db" /nonexistent "select 1"; echo "rc=$?"
"$BIN/dbq_host" "$D/chats.db" "$D/db.key" "select 1, NULL, 'a b', x'00ff', 2.5"; echo "rc=$?"
exit $bad
