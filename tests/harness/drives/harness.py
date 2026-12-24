"""The shared part of the drive scripts: starts an engine on the fake TDLib, talks to its socket, reads chats.db and records
a transcript of everything (build/harness-host/run/<drive>.transcript, which run.sh compares with golden/<drive>.transcript).

A drive does `from harness import *` and gets HERE (a fresh folder for its data, logs and traces), DBQ, Eng, Conn, data_dir().
The transcript of one engine run has these parts:
  client      every request sent ('>'), every reply and event received ('<'), and the commands given to the fake TDLib ('#')
  td          every td_api request the engine sent the fake TDLib (the fake's FAKE_TRACE, which also holds the Hub backend's calls)
  hub         the engine's "hub:" log lines (what the notifier asked of the Hub)
  chats.db    every table, after the engine stopped
What varies between runs is normalised: tokens and paths, times and row hashes in the dump, a request's "mute" time. What depends on
timing is made stable: a fresh engine's first hello waits for its log to be quiet, replies that arrive together are sorted.
"""
import atexit, faulthandler, json, os, re, select, signal, socket, subprocess, sys, time, shutil, hashlib

DRIVES = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(DRIVES)))
BIN = os.path.join(ROOT, os.environ.get("HARNESS_OUT", "build/harness-host"))
RUN = os.path.join(BIN, "run")
NAME = os.path.splitext(os.path.basename(sys.argv[0]))[0] + "".join("-" + a for a in sys.argv[1:])  # a drive's scenario is part of its name
HERE = os.path.join(RUN, NAME)  # this drive's folder: data dirs, engine logs, poll traces
DBQ = os.path.join(BIN, "dbq_host")

shutil.rmtree(HERE, ignore_errors=True)
os.makedirs(HERE)
faulthandler.dump_traceback_later(int(os.environ.get("DRIVE_TIMEOUT", "1200")), exit=True)  # a drive that hangs shows where, and ends


def data_dir(name="data"):
    """A fresh data folder for an engine."""
    d = os.path.join(HERE, name)
    shutil.rmtree(d, ignore_errors=True)
    return d


_sections = []  # Section objects, in the order the engines were started
_first_used = {}  # a data folder -> the second an engine first used it (FAKE_MUTE_T0)
_secrets = {}  # a text that varies between runs -> what stands for it in the transcript


def norm(text):
    """The transcript's text without what changes from run to run: tokens, paths, ports."""
    for real, name in sorted(_secrets.items(), key=lambda kv: -len(kv[0])):
        text = text.replace(real, name)
    text = re.sub(r"[ \t]+$", "", text, flags=re.M)
    text = re.sub(r"/voice/\d{12,}\.ogg", "/voice/<ms>.ogg", text)  # voice.send names its file by the clock
    return text


def _sorted_replies(lines):
    """Replies that arrive one after the other, with nothing between them, answer requests that were sent together (a pipelined
    pair): the engine may answer them in either order, so such a run of reply lines is sorted."""
    out, run = [], []
    for l in lines + [""]:
        if re.match(r'^(c\d+ )?< \{"@": "', l):
            run.append(l)
            continue
        out += sorted(run)
        run = []
        out.append(l)
    return out[:-1]


class Section:
    def __init__(self, title):
        self.title = title
        self.client = []
        self.td = []
        self.hub = []
        self.db = []
        self.tail = []

    def text(self):
        out = ["=== " + self.title, "-- client"] + _sorted_replies(self.client)
        out += ["-- td"] + self.td + ["-- hub"] + self.hub
        out += self.db + self.tail
        return "\n".join(out)


def _write_transcript():
    for e in list(_live):
        try:
            e.stop(check=False)
        except BaseException:
            pass
    os.makedirs(RUN, exist_ok=True)
    text = "\n".join(s.text() for s in _sections) + "\n"
    with open(os.path.join(RUN, NAME + ".transcript"), "w") as f:
        f.write(norm(text))


_live = []
atexit.register(_write_transcript)


def _jline(m):
    return json.dumps(m, ensure_ascii=False, separators=(", ", ": ")) if not isinstance(m, str) else m


class Conn:
    """A connection to the engine's socket; every message goes into the section's client part (c<n> marks a second one)."""

    def __init__(self, port, section, n=0):
        self.s = socket.create_connection(("127.0.0.1", port))
        self.s.settimeout(20)  # a stuck engine fails a drive instead of hanging it
        self.buf = b""
        self.section = section
        self.mark = "" if n == 0 else "c%d " % n

    def _note(self, arrow, m):
        line = _jline(m)
        # a request's mute until a time (the drive adds a number of seconds to now): the time differs from run to run
        line = re.sub(r'("mute": )1[0-9]{9}\b', r'\1"<time>"', line)
        self.section.client.append(self.mark + arrow + " " + line)

    def send(self, o):
        raw = o if isinstance(o, bytes) else json.dumps(o).encode()
        size = len(raw.replace(RUN.encode(), b"<RUN>"))  # the same in every checkout
        self._note(">", raw.decode("latin-1") if size < 500 else "<%d bytes>" % size)
        self.s.sendall(raw + b"\n")

    def send_together(self, *objs):
        """Several requests in one write: the engine reads them in one go, so what it asks TDLib does not depend on where its read fell."""
        raws = [json.dumps(o).encode() for o in objs]
        for raw in raws:
            self._note(">", raw.decode("latin-1"))
        self.s.sendall(b"\n".join(raws) + b"\n")

    def recv(self, t=3.0):
        end = time.time() + t
        while b"\n" not in self.buf:
            left = end - time.time()
            if left <= 0:
                return None
            if select.select([self.s], [], [], left)[0]:
                d = self.s.recv(65536)
                if not d:
                    self._note("<", "EOF")
                    return "EOF"
                self.buf += d
        line, self.buf = self.buf.split(b"\n", 1)
        m = json.loads(line)
        self._note("<", m)
        return m

    def events(self, quiet=0.4):
        out = []
        while True:
            m = self.recv(quiet)
            if m is None:
                return out
            out.append(m)

    def rpc(self, id, cmd, **f):
        """A request with an id of the drive's own; returns (reply, the events that came before it)."""
        self.send(dict(f, **{"@": id, "cmd": cmd}))
        evs = []
        while True:
            m = self.recv()
            assert m not in (None, "EOF"), "no reply to %s" % cmd
            if m.get("@") == id:
                return m, evs
            evs.append(m)


class Eng(Conn):
    exe = "tengramd_host"  # a drive can set Eng.exe = "tengramd_fast" (mode.cpp's short timers) for all its engines
    pop_newest = False  # Eng.pop_newest = True: req() drops a page's `newest` from the reply it returns (the transcript has it)
    auto_download = False  # and Eng.auto_download = True for the engine's own defaults (no prefs.json written)

    def __init__(self, tag, data, ready=False, exe=None, extra=None, args=(), hello=True, auto_download=None):
        """Starts the engine on `data`, waits for engine.json and (hello=True) opens the first connection and says hello.
        A data folder without prefs.json gets one with autoNet none, so that the automatic download of media does not race with the media
        states a drive checks. auto_download=True leaves the defaults."""
        self.data = data
        if auto_download is None:
            auto_download = Eng.auto_download
        if not auto_download and not os.path.exists(data + "/prefs.json"):
            os.makedirs(data, exist_ok=True)
            open(data + "/prefs.json", "w").write('{"autoNet": "none"}')
        self.tag = str(tag)
        exe = exe or Eng.exe
        if not os.path.exists(data + "/db.key"):  # a new data folder (or one made again): its mute clock starts now
            _first_used[os.path.realpath(data)] = int(time.time())
        env = dict(os.environ, TG_API_ID="1", TG_API_HASH="h", FAKE_STDIN="1", POLL_TRACE=os.path.join(HERE, "poll-%s.txt" % tag),
                   FAKE_TRACE=os.path.join(HERE, "td-%s.txt" % tag),
                   FAKE_MUTE_T0=str(_first_used.setdefault(os.path.realpath(data), int(time.time()))),
                   HOME=HERE)  # without --data the engine is the packaged service and works in HOME: never the real one
        if ready:
            env["FAKE_READY"] = "1"
            env["FAKE_HOLD"] = "1"  # the fake gives the engine nothing until we are connected and have said hello (then: go)
        env.update(extra or {})
        self.logpath = os.path.join(HERE, "eng-%s.log" % tag)
        self.log = open(self.logpath, "w")
        self.section = Section("engine %s: %s%s%s%s" % (tag, exe, " ready" if ready else "", "".join(" " + a for a in args),
                                                       "".join(" %s=%s" % kv for kv in sorted((extra or {}).items()))))
        _sections.append(self.section)
        self.p = subprocess.Popen([os.path.join(BIN, exe), "--data", data] + list(args), env=env, stdin=subprocess.PIPE, stderr=self.log)
        _live.append(self)
        end = time.time() + 5
        while not os.path.exists(data + "/engine.json"):
            assert time.time() < end, "no engine.json"
            time.sleep(0.02)
        if hello and not ready:
            self._settle()  # a fresh engine's hello says where TDLib's first updates have got to unless it waits for them
        self.info = json.load(open(data + "/engine.json"))
        _secrets[self.info["token"]] = "<TOKEN>"
        _secrets[os.path.realpath(data)] = "<DATA>"
        _secrets[os.path.realpath(HERE)] = "<RUN>"
        _secrets[os.path.realpath(ROOT)] = "<ROOT>"
        _secrets[data] = "<DATA>"
        _secrets[HERE] = "<RUN>"
        self.n = 0
        self.conns = 0
        self.stopped = False
        self.hello = None
        if hello:
            Conn.__init__(self, self.info["port"], self.section)
            self.send({"@": "h", "cmd": "hello", "token": self.info["token"], "proto": 1})
            self.hello = self.recv()
        if ready:
            self.cmd("go")  # the start-up's events now reach us, in the same order every run

    def _settle(self, quiet=0.15, most=2.0):
        """Waits until the engine's log has been quiet for `quiet` s (at most `most`)."""
        end = time.time() + most
        size, since = -1, time.time()
        while time.time() < end:
            now = os.path.getsize(self.logpath)
            if now != size:
                size, since = now, time.time()
            elif time.time() - since >= quiet:
                return
            time.sleep(0.02)

    def conn(self, hello=True, token=None, proto=1):
        """Another connection (its lines in the transcript start with c<n>); hello=True also says hello and keeps the reply."""
        self.conns += 1
        c = Conn(self.info["port"], self.section, self.conns)
        if hello:
            c.send({"@": "h", "cmd": "hello", "token": token or self.info["token"], "proto": proto})
            c.hello = c.recv()
        return c

    def cmd(self, line):
        """A command to the fake TDLib (its stdin)."""
        self.section.client.append("# " + line)
        self.p.stdin.write((line + "\n").encode())
        self.p.stdin.flush()

    def req(self, cmd, **f):
        """Sends a request; returns (reply, the events that came before it)."""
        self.n += 1
        id = "r%d" % self.n
        self.send(dict(f, **{"@": id, "cmd": cmd}))
        evs = []
        while True:
            m = self.recv(5)
            assert m not in (None, "EOF"), "no reply to %s" % cmd
            if m.get("@") == id:
                if Eng.pop_newest and isinstance(m.get("result"), dict):
                    m["result"].pop("newest", None)
                return m, evs
            evs.append(m)

    def req1(self, id, cmd, **f):
        """As req with an id of the drive's own; returns the reply, events that came before it are dropped."""
        self.send(dict(f, **{"@": id, "cmd": cmd}))
        while True:
            m = self.recv(5)
            assert m not in (None, "EOF"), cmd
            if m.get("@") == id:
                return m

    def q(self, sql):
        return query(self.data, sql)

    def logtext(self):
        return open(self.logpath).read()

    def stop(self, check=True, settle=True):
        """Stops the engine with TERM. settle: first wait for the engine's log to be quiet, so the stop does not cut what the engine is
        doing at a different point each run (a drive that tests the stop's own flush passes settle=False)."""
        if not self.stopped:
            if settle and check and self.p.poll() is None:
                self._settle(0.25, 1.5)
            self.stopped = True
            _live.remove(self)
            self.p.send_signal(signal.SIGTERM)
            try:
                rc = self.p.wait(10)
            except subprocess.TimeoutExpired:
                self.p.kill()
                rc = self.p.wait()
            self.log.close()
            self._finish(rc)
            if check:
                assert rc == 0, rc
        return self.logtext()

    def _finish(self, rc):
        s = self.section
        s.client.append("# engine exit %d" % rc)
        tp = os.path.join(HERE, "td-%s.txt" % self.tag)
        if os.path.exists(tp):
            s.td = [l.rstrip("\n") for l in open(tp)]
        s.hub = [re.sub(r"^\[ *\d+\] ", "", l) for l in self.logtext().splitlines() if re.match(r"^\[ *\d+\] hub: ", l)]
        s.db = dump_db(self.data)


SCHEMA = 13  # chats.db's user_version as a fresh engine makes it

# What version 13 added, taken off a file the engine has just made, for a test that sets an older user_version: the view first (it
# names chats), the folders' tables, and people and topics as version 12 had them. chats.peer is the test's own table.
STRIP13 = ["drop view folder_members", "drop table folders", "drop table folder_chats",
           "create table people_v12 as select user, color, photo from people", "drop table people", "alter table people_v12 rename to people",
           "create table topics_v12 as select chat, topic, name, color, general, pinned, closed, hidden, ord, unread, mentions, read_inbox, "
           "last_id, last_ts, last_preview, last_out, muted_until, reactions, draft from topics", "drop table topics",
           "alter table topics_v12 rename to topics"]


def idle_timeout(ms):
    """Whether a poll() timeout is the engine idle: no timer (-1), or only the data pruning's (2 min after the start while logged in)."""
    return ms == -1 or 100000 < ms <= 120000


def query(data, sql, key="db.key"):
    p = subprocess.run([DBQ, data + "/chats.db", data + "/" + key, sql], capture_output=True, text=True)
    assert p.returncode == 0, (sql, p.stderr)
    return [l.split("\t") for l in p.stdout.splitlines()]


def _cell(c):
    """The SQL that shows column c: quoted, a newline or a tab as \\n and \\t. Masked: muted_until holding a time (now + a mute: it differs
    from run to run) shows as <time>, and a message's sig (a hash of the row, an engine-internal change detector) as <sig>."""
    q = "replace(replace(quote(\"%s\"), char(10), '\\n'), char(9), '\\t')" % c
    if c == "muted_until":
        return "case when \"%s\" between 1000000000 and 4000000000 then '<time>' else %s end" % (c, q)
    if c == "sig":
        return "case when \"%s\" is null then 'NULL' else '<sig>' end" % c
    return q


def dump_db(data):
    """Every table of chats.db, all columns quoted, rows in the order of all their values."""
    if not os.path.exists(data + "/chats.db") or not os.path.exists(data + "/db.key"):
        return ["-- chats.db: none"]
    out = ["-- chats.db"]
    try:
        tables = [r[0] for r in query(data, "select name from sqlite_master where type='table' and name not like 'sqlite_%' order by name")]
        for t in tables:
            cols = [r[0] for r in query(data, "select name from pragma_table_info('%s')" % t)]
            expr = " || char(9) || ".join(_cell(c) for c in cols)
            rows = query(data, "select %s from \"%s\" order by %s" % (expr, t, ",".join('"%s"' % c for c in cols)))
            out.append("## %s (%s) %d rows" % (t, ", ".join(cols), len(rows)))
            out += [" | ".join(r) if r else "" for r in rows]
    except AssertionError as x:
        out.append("-- dump failed: %s" % (x,))
    return out
