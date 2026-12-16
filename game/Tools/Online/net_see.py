"""Compares what the server and the two clients wrote of every player's hero (the BSNetSee lines of an online test).

    python Tools/Online/net_see.py Saved/Online/online_two_heroes
    python Tools/Online/net_see.py Saved/Online/online_two_heroes-lag200-loss5 --lag 200 --lossy
    python Tools/Online/net_see.py Saved/Online/online_fight --scripts Tools/Tests/online_fight_a.txt Tools/Tests/online_fight_b.txt

A test script's `BSNetSee <tag> ...` makes the server and every client write one line for each player's hero as that
machine has him, under the same tag, within a connection's delay of each other (Source/BrokenSky/Net/BSNetTools.h).
This reads server.log, client_a.log and client_b.log of a run (Tools/Online/run_online.ps1) and holds the three
against each other, tag by tag and hero by hero:

  - who he is and what he does must be the same word for word: name, race, sex, class, body, mount, riding, gallop,
    glide, swim, and the way of moving (walking, falling, flying);
  - where he is may differ by what he covers between the moments the lines were written: 60 cm, plus his fastest
    speed on any of the three for 0.15 s and for the time between the server's line and that client's (read from the
    logs' own clocks: the three run on one machine), plus 2 m while he is in the air or afloat (he rises and falls
    there too). A client's line more than three seconds from the server's is a difference by itself; one more than
    a second from it is still compared, and counted and named as late (the server stood still for a long tick, or a
    lost packet was sent again). With --lag <ms> (a run whose connections were delayed on purpose, run_online.ps1
    -Lag) that delay is added to the time: the server has a hero where his own client had him one delay ago;
  - his yaw may differ by 25 degrees (a client eases another player's hero round to the yaw the server sends), and
    by 220 degrees for every second between the two lines (a hero turns on the spot at about 200 degrees a second);
  - the count of players and of heroes must be the same;
  - his fight (stage 3) must be the same word for word: level, greatest health, dead, how often he stood up again, his
    target (a target that is his own, a quest's animal or its pack, is sent to nobody else: the server says so and
    names it, target_own=Grey_Wolf, and then his own client must have it and the other client must have him with no
    target; and target_id, the number the server gives each unit, must be a number over 0 on the server's line, his own
    client must have that same number, the same unit and not only the same name, and the other client 0; snapshots
    written before 7 Dec 2026 have target_own=1 there and no numbers, and are read only with --legacy-target: then the
    server must have a target, which is compared with neither a name nor a number); outside a
    fight his health only comes back (RegenShare of the greatest a second, Config/DefaultGame.ini: 8 %), so a client's may be above the
    server's by what came back while its line came after the server's, and below it only by what came back in the age
    of the client's state (a state's time, the delay and a resend), each with 2 points for rounding; it is not
    compared while the server has him in a fight (a blow can land between the two lines).

The BSNetPeople lines (the people of the zone, `BSNetPeople <tag>`: stage 3, part 3; Net/BSNetPeople.h) are held
against each other word for word: how many people and how many the design gives, how many name no person or stand
twice or are counted wrong, the fingerprint of where
each stands, how many stand off their post and how many ride a patrol; the bodies a client has near its own hero are its
own and are not compared. Every `BSNetPeople <tag>` a script names must have written exactly one line under that tag in
each log, labelled with that log's machine: "server" in the server's, and in each client's "client:" and the hero the
launcher started that client with (--heroes <A> <B>, which run_online.ps1 gives), which that log's own command line
(the engine's "Command Line:" line) must give too (-BSHero=<name>,...): two clients' logs swapped, or a line of the
wrong hero, cannot pass. Without --heroes, the hero of each log's own command line. A `BSNetPeopleHere <tag>` in a client's script is that client's own: exactly one line in its log, labelled as
that client's, and none in the others. Online nobody moves: every BSNetPeople line of a run, on every machine and under
every tag, has the same fingerprint of the places.

The BSNetUnit lines (a unit of the fight: a creature, `BSNetUnit <tag> <name>`) are held against each other the same
way: who, kind, level, greatest health, dead, lives, target and the creature's state word for word, health as above
with nothing coming back (a creature gets no health back by itself), the place and the yaw as a hero's.

A client writes its line once its copy shows what the script expects, or once a limit has passed (the server's word
can arrive ahead of the state it wrote its own line from; UBSNetSettings::SeeSettleSeconds). Its BSNetShown line says
how long it waited: the median and the longest wait of each client are printed, with any that never showed it.

It prints one line for each tag and hero, and at the end how many were the same. Exit code 0: every one was, and
there was at least one. The BSNetExpect lines (each machine's own check of a line against what the script expected)
are counted too: a NO is an error line in that machine's log already. With --scripts (run_online.ps1 gives the run's
two), every check a script names must have written at least one BSNetExpect line under its tag on some machine
(`BSNetGuard <tag> ...`, `BSNetRequests <tag> ...`, `BSNetSent <tag> ...` and `BSNetRun check <tag> ...` with something
to expect, `BSNetCheat step <cm> <tag>`, `BSNetCheat putback <tag>`, also when BSNetOther passes them to the other
client): a check that never
ran is a fault, and so is a tag given to two checks, or to a check and a snapshot (the second could hide behind the
first's line). Every `BSNetSee <tag>` and `BSNetUnit <tag> <name>` a script names must have written its lines on the
server and on both clients (a tag missing on all three is a fault too), and each client must have said it showed what
the script expected before it wrote them (BSNetShown): one that gave up waiting, or wrote no such record, fails the
run.

Each value a check expects is held to every machine due to check it, not to the tag as a whole: a `BSNetSee` or
`BSNetUnit` value on the server and on both clients, a `BSNetGuard` or `BSNetRequests` value on the server, and a
`BSNetSent` or `BSNetRun check` value on the client whose script names it (the first script is client A's, the second
client B's). Each of those machines must have written its own BSNetExpect line for that value (yes, NO or skipped) in
its own log; one that did not is a fault, named with the machine.

A "skipped" line (written, not judged) counts as that machine's check only where a skip is allowed: the value is one
the script marks _clean (`<key>_clean=N`, `<key>_clean_over=N`, `<key>_clean_under=N`), and the run's line loses or
unevenly delays packets on purpose (--lossy: run_online.ps1 gives it with -Loss or -LagMax); or the value is one the
script's BSNetSent marks _nodelay (`<key>_nodelay=N`, `_nodelay_over`, `_nodelay_under`: a count any delay may change),
and the run's line is delayed (--lag) or lossy; or one it marks _delayed (a count that is chance on a line with no
delay), and the line is neither. Any other skip, of a value that must be judged on this line, is a fault, named "skipped
where it must be judged" (the judge's fifth read).
"""
import ctypes
import math
import os
import re
import sys

SIDES = ["server", "client_a", "client_b"]
SAME = ["who", "race", "sex", "class", "body", "mount", "riding", "gallop", "glide", "swim", "mode",
        "level", "maxhp", "dead", "lives", "target", "circles", "circle_x", "circle_y", "circle_z"]
# His bag (stage 3, part 2): only the server and his own client have it (another client writes na). What shows of his
# gear (gear_<place>) is on all three.
# (branch: the way he chose at level 6, from his unit's own state, which goes to his own client only.)
# His quests (stage 3, part 3): his book and the window the server has open for him, sent to his own client only.
OWN_SAME = ["silver", "slots", "bag", "waiting", "worn", "bagdone", "taught", "branch", "quests", "qlog"]
SAME_UNIT = ["who", "kind", "level", "maxhp", "dead", "lives", "target", "state"]
# The people (BSNetPeople): the same word for word on all three; the bodies are each client's own (a server has none).
SAME_PEOPLE = ["people", "design", "unknown", "twice", "wrong_count", "places", "away", "riders", "riders_off"]
# (A program packaged before 14 Dec 2026 has no such word: then none of the three may have it.)
LATER_PEOPLE = ["riders_off"]
# Each record is read from the start of its log line (its clock and frame first): words inside a record, a player's
# text in a test's log for one, can never read as a record of their own.
RECORD = r"^\ufeff?(?:\[[\d.:-]+\]\[\s*\d+\])?"
LINE = re.compile(RECORD + r"LogBrokenSky: (?:Display|Error): BSNetSee (\S+) (\S+)((?: \S+=\S*)+)\s*$")
UNIT = re.compile(RECORD + r"LogBrokenSky: (?:Display|Error): BSNetUnit (\S+) (\S+)((?: \S+=\S*)+)\s*$")
PEOPLE = re.compile(RECORD + r"LogBrokenSky: (?:Display|Error): BSNetPeople (\S+) (\S+)((?: \S+=\S*)+)\s*$")
ONE = re.compile(RECORD + r"LogBrokenSky: (?:Display|Error): BSNetSee(Here|Server) (\S+) (\S+)((?: \S+=\S*)+)\s*$")
NO_TARGET = (None, "", "none", "na", "0", "not_his")   # what is no real target, in a snapshot of either kind
CLOCK = re.compile(r"^\[(\d{4})\.(\d\d)\.(\d\d)-(\d\d)\.(\d\d)\.(\d\d):(\d{3})\]")
FRAME = re.compile(r"^\[[\d.]+-[\d.]+:\d{3}\]\[\s*(\d+)\]")
STILL = 60.0         # cm: two machines' places of a hero who stands
REPLY = 0.15         # seconds of his speed allowed on top of the time between the two lines
LATE = 3.0           # a client's line this long after the server's is a fault of its own
SLOW = 1.0           # ... and this long after it, it is compared still, and named as late
LAG = 0.0            # seconds of delay put on every connection on purpose (--lag <ms>)
LOSSY = False        # the run's line loses or unevenly delays packets on purpose (--lossy): a _clean value may be skipped
LEGACY_TARGET = False  # --legacy-target: logs from before 7 Dec 2026, whose target_own=1 had no name and no number
CLEAN_KEY = re.compile(r"_clean(_over|_under)?(_since)?$")   # (BSNetRequests reads _since last: <key>_clean_over_since)
NODELAY_KEY = re.compile(r"_nodelay(_over|_under)?$")         # (BSNetSent's only: judged on a line with no delay at all)
DELAYED_KEY = re.compile(r"_delayed(_over|_under)?$")         # (BSNetSent's only: judged on a line with delay or loss)
# (The verdict is the last ": yes", ": NO" or ": skipped" of the line, with at most its note in brackets after it: words
# a check quotes can never be read as its verdict.)
EXPECT = re.compile(RECORD + r"LogBrokenSky: (Display|Error): BSNetExpect (\S+) (\S+) (.*): (yes|NO|skipped)((?: \(.*\))?)\s*$")
SHOWN = re.compile(RECORD + r"LogBrokenSky: Display: BSNetShown (\S+) (\S+) after (\d+) ms, (\d+) frames(:.*)?$")
MALFORMED = []       # a script's check that cannot be read as written (due_values fills it): the run fails
TURNS = []           # a creature's state or target that differs between two lines next to its change from the other line's word (state_was, target_was): allowed, named
HERO_WORD = "-bshero="   # (the hero's argument on a client's command line, read without regard to case, as the engine does)
SINCE_OF = {}        # a BSNetGuard check's since=<tag>, by its tag and its hero (due_values fills it): its verdicts must name it
WHO_OF = []          # (tag, value, machines, hero) of each value whose line names its hero with who=: that hero's verdict must come
COMMAND_LINE = re.compile(RECORD + r"LogInit: (?:Display: )?Command Line: ")
OWN_LABEL = {}       # each client's label: "client:" and its hero (main fills it)
SCRIPT_ROWS = []     # (tag, hero) of every BSNetSee a script names with who=: that row must be on all three machines
SCRIPT_TARGET_OWN = {}  # (tag, hero): the target_own a script's BSNetSee asks of him, which the server's line must have
HEROES = {}          # --heroes: the hero the launcher started each client with
LABEL_FAULTS = []    # a client whose own command line does not give the launcher's hero: the run fails
SHOWN_LABELS = {}    # each log's BSNetShown labels, by its path (read() fills it): each must be that machine's own


def due_values(paths):
    """(tag, value, sides) for every value a check of the scripts expects: the machines due to write a line for it."""
    due = []
    for index, path in enumerate(paths[:2]):
        own = "client_a" if index == 0 else "client_b"
        other = "client_b" if index == 0 else "client_a"
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                words = line.split()
                if words and re.fullmatch(r"[0-9.]+", words[0]):
                    words = words[1:]
                passed = False
                while words and words[0] == "BSNetOther":
                    words, passed = words[1:], True
                if len(words) < 2:
                    continue
                client = other if passed else own
                if words[0] == "BSNetSee":
                    values, sides = words[2:], SIDES
                elif words[0] == "BSNetUnit" and len(words) >= 3:
                    values, sides = words[3:], SIDES
                elif words[0] == "BSNetPeople":
                    values, sides = words[2:], SIDES
                elif words[0] == "BSNetPeopleHere":
                    values, sides = words[2:], [client]
                elif words[0] in ("BSNetSeeHere", "BSNetSeeServer"):
                    values, sides = words[2:], [client] if words[0] == "BSNetSeeHere" else ["server"]
                    if not any(v.startswith("who=") for v in values) and any("=" in v for v in values):
                        # (the game checks a value only of the hero who= names: without it, none is checked)
                        MALFORMED.append(" ".join(words) + " (values with no who=: the game checks none of them)")
                        continue
                elif words[0] in ("BSNetGuard", "BSNetRequests"):
                    values, sides = words[2:], ["server"]
                    sinces = [value[len("since="):] for value in values if value.startswith("since=")]
                    if words[0] == "BSNetGuard" and len(sinces) > 1:
                        MALFORMED.append(" ".join(words) + " (more than one since=)")
                        continue
                    if words[0] == "BSNetGuard" and sinces:
                        who = next((value[len("who="):] for value in values if value.startswith("who=")), "")
                        SINCE_OF[(words[1], who)] = sinces[0]
                elif words[0] == "BSNetSent":
                    values, sides = words[2:], [client]
                elif words[0] == "BSNetChatSeen":
                    # (this client's own chat: `BSNetChatSeen <tag> <count>[_clean] <say|zone|whisper|party|guild|emote> <speaker> <words | * |
                    # text: parts>`, never without words; the game writes the count as a number: 06 is count=6)
                    count = re.fullmatch(r"(\d{1,6})(_clean)?", words[2]) if len(words) >= 3 else None
                    if len(words) < 6 or not count or words[3] not in ("say", "zone", "whisper", "party", "guild", "emote"):
                        MALFORMED.append(" ".join(words))
                        continue
                    due.append((words[1], f"count{count.group(2) or ''}={int(count.group(1))}", [client]))
                    continue
                elif words[0] == "BSNetBubbleSeen":
                    # (this client's own bubbles: `BSNetBubbleSeen <tag> <hero|none> <words>`)
                    if len(words) < 4:
                        MALFORMED.append(" ".join(words))
                        continue
                    due.append((words[1], "over=" + words[2], [client]))
                    continue
                elif words[0] == "BSNetCheat" and len(words) >= 4 and words[1] == "step":
                    # (this client's own step, when the script names a tag: `BSNetCheat step <cm> <tag>`: stepped=1)
                    due.append((words[3], "stepped=1", [client]))
                    if OWN_LABEL.get(client):
                        WHO_OF.append((words[3], "stepped=1", [client], OWN_LABEL[client][len("client:"):]))
                    continue
                elif words[0] == "BSNetCheat" and len(words) >= 3 and words[1] == "putback":
                    # (this client's own hero put back where the server has him: `BSNetCheat putback <tag>`: put_back=1)
                    due.append((words[2], "put_back=1", [client]))
                    if OWN_LABEL.get(client):
                        WHO_OF.append((words[2], "put_back=1", [client], OWN_LABEL[client][len("client:"):]))
                    continue
                elif words[0] == "BSNetRun" and words[1] == "check" and len(words) >= 3:
                    # (this client's own measure of its hero's run: `BSNetRun check <tag> gain_over=20 ...`)
                    due += [(words[2], value, [client]) for value in words[3:] if "=" in value]
                    continue
                else:
                    continue
                if words[0] in ("BSNetSee", "BSNetUnit", "BSNetPeople", "BSNetPeopleHere", "BSNetSeeHere", "BSNetSeeServer") \
                        and any(CLEAN_KEY.search(v.split("=", 1)[0]) for v in values if "=" in v):
                    # (a snapshot's row has no _clean: the game reads hp_clean as a word of the row, which none has)
                    MALFORMED.append(" ".join(words) + " (a _clean value in a snapshot: only the counts of BSNetGuard, BSNetRequests, BSNetSent and BSNetRun check have it)")
                    continue
                named = next((value[len("who="):] for value in values if value.startswith("who=")), "")
                if words[0] == "BSNetUnit":
                    named = words[2]   # (a unit's verdict begins with the unit the script names: "Furrow_Boar dead=0")
                for value in values:
                    # (who= names the hero, and a guard's since=<tag> the line its _since counts from: no check of their own)
                    if "=" in value and not value.startswith(("who=", "since=")):
                        due.append((words[1], value, sides))
                        if named:
                            WHO_OF.append((words[1], value, sides, named))
    return due


def windows_words(line):
    """A command line's arguments, by Windows itself (the first word is read by other rules, so one is put before it)."""
    split = ctypes.windll.shell32.CommandLineToArgvW
    split.argtypes = [ctypes.c_wchar_p, ctypes.POINTER(ctypes.c_int)]
    split.restype = ctypes.POINTER(ctypes.c_wchar_p)
    count = ctypes.c_int()
    words = split("game.exe " + line, ctypes.byref(count))
    if not words:
        return []
    found = [words[index] for index in range(1, count.value)]
    free = ctypes.windll.kernel32.LocalFree
    free.argtypes = [ctypes.c_void_p]
    free(words)
    return found


def own_label(path):
    """client: and the hero a client's log's own command line gives it (-BSHero=<name>,... on the engine's "Command
    Line:" line, and nowhere else in the log), or None."""
    if not os.path.exists(path):
        return None
    # (The log's one "Command Line:" record, read as arguments, quoted ones whole: exactly one of them is the hero's,
    # and the hero's word comes nowhere else in it, not inside another argument either. Its name ends at a comma.)
    records = []
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        for raw in handle:
            m = COMMAND_LINE.search(raw)
            if m:
                records.append(raw[m.end():].strip())
    if len(records) != 1 or records[0].lower().count(HERO_WORD) != 1:
        return None
    heroes = [word for word in windows_words(records[0]) if word.lower().startswith(HERO_WORD)]
    if len(heroes) != 1:
        return None
    name = heroes[0][len(HERO_WORD):].split(",")[0].strip()
    return "client:" + name.replace(" ", "_") if name else None


def label_fault(side, label):
    """None if a client's line carries its own label, else the fault."""
    want = OWN_LABEL.get(side)
    if want is None:
        return f"{side}'s log names no hero on its command line (-BSHero=), so its lines' label cannot be held to it"
    if label != want:
        return f"{side}'s log has the line of {label}, not of its own hero ({want})"
    return None


def read(path):
    heroes, counts, expects, shown = {}, {}, [], []
    if not os.path.exists(path):
        return None, counts, expects, shown
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        for raw in handle:
            w = SHOWN.search(raw)
            if w:
                shown.append((w.group(1), int(w.group(3)), w.group(5) is None))
                SHOWN_LABELS.setdefault(path, []).append((w.group(1), w.group(2)))
                continue
            p = PEOPLE.search(raw)
            if p:
                fields = dict(pair.split("=", 1) for pair in p.group(3).split())
                fields["_clock"] = clock(raw)
                fields["_people"] = "1"
                fields["_label"] = p.group(2)
                # (Exactly one line under a tag in each log: a second is kept as a fault of the first, never in its place.)
                had = heroes.setdefault("people:" + p.group(1), {}).get("(people)")
                if had is not None:
                    had["_twice"] = str(int(had.get("_twice", "1")) + 1)
                else:
                    heroes["people:" + p.group(1)]["(people)"] = fields
                continue
            u = UNIT.search(raw)
            if u:
                fields = dict(pair.split("=", 1) for pair in u.group(3).split())
                fields["_clock"] = clock(raw)
                fields["_unit"] = "1"
                fields["_label"] = u.group(2)
                # (One line of a unit under a tag in each log: a second is kept as a fault of the first.)
                had = heroes.setdefault("unit:" + u.group(1), {}).get(fields.get("who", "?"))
                if had is not None:
                    had["_twice"] = str(int(had.get("_twice", "1")) + 1)
                else:
                    heroes["unit:" + u.group(1)][fields.get("who", "?")] = fields
                continue
            m = LINE.search(raw)
            if m:
                tag, fields = m.group(1), dict(pair.split("=", 1) for pair in m.group(3).split())
                fields["_clock"] = clock(raw)
                fields["_label"] = m.group(2)
                if "who" in fields:
                    # (One line of a hero under a tag in each log: a second, right or wrong, is kept as a fault of the
                    # first, never in its place.)
                    had = heroes.setdefault(tag, {}).get(fields["who"])
                    if had is not None:
                        had["_twice"] = str(int(had.get("_twice", "1")) + 1)
                    else:
                        heroes[tag][fields["who"]] = fields
                elif "players" in fields:
                    # (One count line under a tag in each log: a second is kept as a fault of the first.)
                    if tag in counts:
                        counts[tag]["_twice"] = str(int(counts[tag].get("_twice", "1")) + 1)
                    else:
                        counts[tag] = fields
                continue
            e = EXPECT.search(raw)
            if e:
                # (tag, the machine that checked it, what it checked, yes|NO|skipped, the value checked: the last word)
                expects.append((e.group(2), e.group(3), e.group(4), e.group(5), e.group(4).split()[-1] if e.group(4).split() else ""))
    return heroes, counts, expects, shown


def standstills(path):
    """Where the server stood still, read from its own log: each line carries its clock and its frame's number (the
    last three figures of it). Two lines in a row, from the first player's joining on, more than a second and less
    than half a minute apart (the number comes round after a thousand frames), between which it ran fewer than
    half the frames its 30 a second give: (the first line's time of day, seconds between them, frames between them).
    A skill's pause and a show's end go by the server's world clock, which a frame longer than 0.4 s cuts short: a
    check that fails next to such a stretch may be the machine's, not the code's."""
    found, last, joined = [], None, False
    if not os.path.exists(path):
        return found
    with open(path, encoding="utf-8-sig", errors="replace") as handle:
        for raw in handle:
            raw = raw.lstrip("﻿")
            m = FRAME.match(raw)
            if not m:
                continue
            joined = joined or "Join succeeded" in raw
            now = (clock(raw), int(m.group(1)), raw[12:24])
            if joined and last is not None:
                seconds = now[0] - last[0]
                if seconds < 0.0:
                    seconds += 86400.0
                frames = (now[1] - last[1]) % 1000
                if 1.0 < seconds < 30.0 and frames < seconds * 15.0:
                    found.append((last[2], seconds, frames))
            last = now
    return found


def clock(raw):
    """The log line's own time, in seconds of its day (the three logs are of one machine)."""
    m = CLOCK.match(raw.lstrip("\ufeff"))
    if not m:
        return float("nan")
    return int(m.group(4)) * 3600.0 + int(m.group(5)) * 60.0 + int(m.group(6)) + int(m.group(7)) / 1000.0


def apart(base, other):
    """Seconds between two machines' lines; a run over midnight is still a small number."""
    d = abs(base.get("_clock", float("nan")) - other.get("_clock", float("nan")))
    return min(d, 86400.0 - d) if d == d else float("nan")


def after(base, other):
    """Seconds the other machine's line came after the server's (below 0: before it); over midnight too."""
    d = other.get("_clock", float("nan")) - base.get("_clock", float("nan"))
    if d == d and d > 43200.0:
        d -= 86400.0
    if d == d and d < -43200.0:
        d += 86400.0
    return d


def stall(base):
    """How much older than its line the server's place may be: the server takes a snapshot where the ask for it comes
    among the moves that waited for its tick, so after a late tick it has him where he was when the tick was due (run
    x92w, 7 Dec 2026: 0.44 s late, 353 cm at 600 cm/s). That tick's length over two of its ticks, one second at most."""
    late = number(base, "tick_ms") / 1000.0 - 2.0 / 30.0
    return min(max(late, 0.0), 1.0) if late == late else 0.0


def gap(base, other):
    return math.sqrt(sum((number(base, k) - number(other, k)) ** 2 for k in ("x", "y", "z")))


def number(fields, key):
    try:
        return float(fields.get(key, "nan"))
    except ValueError:
        return float("nan")




def combat_setting(key, default):
    """A number of BSCombatSettings as the game has it: Config/DefaultGame.ini's, or the class's own default."""
    ini = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Config", "DefaultGame.ini")
    section = ""
    try:
        with open(ini, encoding="utf-8", errors="replace") as f:
            for line in f:
                line = line.strip()
                if line.startswith("["):
                    section = line
                elif section == "[/Script/BrokenSky.BSCombatSettings]" and line.startswith(key + "="):
                    return float(line.split("=", 1)[1])
    except (OSError, ValueError):
        pass
    return default


REGEN = combat_setting("RegenShare", 0.04)   # the share of his greatest health a hero gets back each second outside a fight (0.08 since 20 Nov)
STATE = 0.25         # seconds: the slowest a unit's state is sent (BSNetSettings IdleStateRate, 4 a second)
ROUND = 2.0          # points: each line rounds his health up to a whole point, on both machines


def health_fault(base, other, side):
    """His health on a client against the server's, outside a fight. Health only comes back there, and at a known rate
    (REGEN of the greatest each second, in every frame), so the client's may be above the server's by what came back
    while its line came after the server's, and below it only by what came back in the age of the client's state (a
    state's time and the delay), never by more; ROUND on either side for the rounding."""
    if base.get("hp") is None or base.get("combat") == "1" or base.get("dead") == "1":
        return None
    late = after(base, other)
    late = late if late == late else 0.0
    rate = 0.0 if base.get("_unit") == "1" else REGEN * number(base, "maxhp")
    # The client's state is at most a state's time old, plus the delay one way and, under loss, a resend (both ways).
    least = min(0.0, rate * (late - STATE - 3.0 * LAG)) - ROUND
    most = max(0.0, rate * late) + ROUND
    d = number(other, "hp") - number(base, "hp")
    if not least <= d <= most:
        return f"hp: server={base.get('hp')} {side}={other.get('hp')} ({d:+.0f}; allowed {least:+.0f} to {most:+.0f}, the line {late:+.2f} s after the server's)"
    return None


def turned_from(lead, lag, key, window):
    """True when lead's line saw its key change, at most window ms before the line, from the word lag's line has."""
    age = number(lead, key + "_ms")
    was = lead.get(key + "_was")
    return age == age and age <= window and was not in (None, "na") and lag.get(key) == was


def compare(tag, who, lines):
    """lines: {side: fields}. -> list of differences."""
    faults = []
    base = lines["server"]
    if base.get("_people") == "1":
        for side in SIDES:
            if lines[side].get("_twice"):
                faults.append(f"{lines[side]['_twice']} lines under this tag in {side}'s log")
        if base.get("_label") != "server":
            faults.append(f"the server's log has the line of {base.get('_label')}")
        for side in SIDES[1:]:
            fault = label_fault(side, lines[side].get("_label"))
            if fault:
                faults.append(fault)
        if lines["client_a"].get("_label") == lines["client_b"].get("_label"):
            faults.append(f"both clients' lines are labelled {lines['client_a'].get('_label')}")
        for side in SIDES[1:]:
            for key in SAME_PEOPLE:
                if key in LATER_PEOPLE and base.get(key) is None and lines[side].get(key) is None:
                    continue
                if base.get(key) is None or base.get(key) != lines[side].get(key):
                    faults.append(f"{key}: server={base.get(key)} {side}={lines[side].get(key)}")
        return faults
    unit = base.get("_unit") == "1"
    for side in SIDES:
        if lines[side].get("_twice"):
            faults.append(f"{lines[side]['_twice']} lines of {who} under this tag in {side}'s log")
    # (target_own is the server's word alone: every client writes na, his own client too, of a hero and of a unit. A
    # client's line that names a target there, or says 0, is a fault: what a client has of an own target is in target
    # and target_id, held below.)
    # (A line with no target_own at all is a fault too: every client's line has had it since 7 Dec 2026; only older logs,
    # read with --legacy-target, may go without.)
    for side in SIDES[1:]:
        own = lines[side].get("target_own")
        if own != "na" and not (own is None and LEGACY_TARGET):
            faults.append(f"target_own: {side}'s line of {who} says {own if own is not None else 'nothing'}, and a client writes na (the server's word alone)")
    if not unit:
        # (Each machine's line is its own: the server's labelled server, each client's with its own hero, the one the
        # launcher started it with; and "own" says whether the hero of the line is that client's own. A line moved from
        # one log to the other, or a client that took another hero's line for its own, is a fault.)
        if base.get("_label") not in (None, "server"):
            faults.append(f"the server's log has the line of {base.get('_label')}")
        for side in SIDES[1:]:
            if OWN_LABEL.get(side) is None:
                continue
            fault = label_fault(side, lines[side].get("_label"))
            if fault:
                faults.append(fault)
            mine = OWN_LABEL[side] == "client:" + str(who).replace(" ", "_")
            if lines[side].get("own") not in ("0", "1"):
                faults.append(f"own: {side}'s line of {who} says own={lines[side].get('own')}, not 0 or 1")
            elif (lines[side].get("own") == "1") != mine:
                faults.append(f"own: {side}'s line of {who} says own={lines[side].get('own')}, and its own hero is {OWN_LABEL[side][len('client:'):]}")
        # (The target the script names as his own is on the server's line, the one the clients are held to below.)
        asked = SCRIPT_TARGET_OWN.get((tag, who))
        if asked is not None and base.get("target_own") != asked and not (LEGACY_TARGET and base.get("target_own") == "1" and asked not in ("1", "0", "na")):
            faults.append(f"target_own: the script asks the server's line of {who} for {asked}, and it says {base.get('target_own')}")
        if asked not in (None, "1", "0", "na") and LEGACY_TARGET and base.get("target_own") == "1" and base.get("target") != asked:
            faults.append(f"target: the script asks for {asked} as {who}'s own target, and the server's line (target_own=1) has {base.get('target')}")
    else:
        # (A unit's line too is each machine's own: the server's labelled server, each client's with its own hero.)
        if base.get("_label") not in (None, "server"):
            faults.append(f"the server's log has the unit's line of {base.get('_label')}")
        for side in SIDES[1:]:
            if OWN_LABEL.get(side) is not None:
                fault = label_fault(side, lines[side].get("_label"))
                if fault:
                    faults.append(fault)
    for side in SIDES[1:]:
        other = lines[side]
        # (A gallop leaves the ground over every bump: between lines some 0.3 s apart he may be in the air on one machine
        # and on the ground on another (run h91wlag, 7 Dec 2026). Only if one of the two took off or landed that shortly
        # before its line (mode_ms): a rider stuck in the air on one machine is still a fault.)
        since = min((number(f, "mode_ms") for f in (base, other) if number(f, "mode_ms") == number(f, "mode_ms")), default=float("inf"))
        bumps = (not unit and base.get("gallop") == "1" and other.get("gallop") == "1" and {base.get("mode"), other.get("mode")} == {"walking", "falling"}
                 and since <= 1000.0 * (REPLY + apart(base, other) + LAG))
        # (A creature turns from one state to the next, or to another target, between the lines: on 9 Dec 2026 (q154) a
        # boar that had warned turned on the knight between the server's line and the clients', 105 ms later, and both
        # clients had it fighting him. Each word on its own, and only where one of the two lines had that word change from
        # the word the other line still has (state_was, target_was), at most that shortly before (state_ms, target_ms: the
        # most the change can be ago there). A line without them (logs before 9 Dec 2026, 34a-57l's state_ms alone) is
        # held to the same state and target; a creature that stays in another state on one machine is still a fault.)
        window = 1000.0 * (REPLY + apart(base, other) + LAG)
        turned = {key for key in ("state", "target") if unit and base.get(key) != other.get(key)
                  and any(turned_from(lead, lag, key, window) for lead, lag in ((base, other), (other, base)))}
        if turned:
            TURNS.append(f"{tag} {who} {side}: " + ", ".join(
                f"{key} {base.get(key)}/{other.get(key)} (was {base.get(key + '_was')}/{other.get(key + '_was')}, "
                f"{base.get(key + '_ms')}/{other.get(key + '_ms')} ms)" for key in sorted(turned)))
        for key in (SAME_UNIT if unit else SAME):
            if key == "mode" and bumps:
                continue
            if key in turned:
                continue
            if key == "target" and not unit and base.get("target_own") not in (None, "0", "na"):
                # His target is his own (a quest's animal, its pack; the server names it): only his own client is sent it.
                legacy = base.get("target_own") == "1"
                target = base.get(key)
                if legacy and not LEGACY_TARGET:
                    faults.append("target_own=1 is the flag of snapshots before 7 Dec 2026, with no name and no number: read such logs with --legacy-target")
                if legacy and target in NO_TARGET:
                    faults.append(f"target: the server's line says his target is his own (target_own=1) and has none ({target})")
                if not legacy and target in NO_TARGET:
                    faults.append(f"target: the server's line names {base.get('target_own')} as his own target, which is no real target ({target})")
                if not legacy and base.get("target_own") != target:
                    faults.append(f"target: the server's line names {base.get('target_own')} as his own target and {target} as his target")
                want = target if other.get("own") == "1" else "none"
                if other.get(key) != want:
                    faults.append(f"target: server={target} (his own, sent to his client alone) {side}={other.get(key)}, not {want}")
                if not (legacy and all("target_id" not in lines[s] for s in SIDES)):
                    # (The same unit, not only the same name: the number the server gave it, sent once with it: ASCII
                    # digits, over 0. Every current snapshot has it; only target_own=1, before 7 Dec 2026, goes without,
                    # and then on none of the three lines.)
                    server_id = base.get("target_id") or ""
                    if not re.fullmatch(r"[1-9][0-9]{0,9}", server_id, re.ASCII):
                        faults.append(f"target_id: the server's line names his own target and no number for it ({server_id or 'missing'})")
                    want_id = server_id if other.get("own") == "1" else "0"
                    if other.get("target_id") != want_id:
                        faults.append(f"target_id: server={server_id or 'missing'} (his own target) {side}={other.get('target_id')}, not {want_id}")
                continue
            if base.get(key) != other.get(key):
                faults.append(f"{key}: server={base.get(key)} {side}={other.get(key)}")
        hp = health_fault(base, other, side)
        if hp:
            faults.append(hp)
    speed = max(number(f, "speed") for f in lines.values())
    speed = speed if speed == speed else 0.0
    in_air = any(f.get("mode") in ("falling", "flying") for f in lines.values())
    for side in SIDES[1:]:
        other = lines[side]
        late = apart(base, other)
        if not late <= LATE + 5.0 * LAG:
            faults.append(f"time: {side}'s line is {late:.2f} s from the server's")
            continue
        allowed = STILL + speed * (REPLY + late + stall(base) + LAG) + (200.0 if in_air else 0.0)
        far = gap(base, other)
        if not far <= allowed:
            faults.append(f"place: {side} is {far:.0f} cm from the server's (allowed {allowed:.0f}, the lines {late * 1000:.0f} ms apart)")
        if "yaw" not in base:
            continue   # a line of an older build, without the yaw
        turn = abs((number(base, "yaw") - number(other, "yaw") + 180.0) % 360.0 - 180.0)
        turn_allowed = 25.0 + 220.0 * (late + LAG)
        if not turn <= turn_allowed:
            faults.append(f"yaw: {side} is {turn:.0f} degrees from the server's (allowed {turn_allowed:.0f})")
    own = [side for side in SIDES if lines[side].get("own") == "1"]
    if unit:
        return faults
    for key in sorted(k for k in base if k.startswith("gear_")):
        for side in SIDES[1:]:
            if base.get(key) != lines[side].get(key):
                faults.append(f"{key}: server={base.get(key)} {side}={lines[side].get(key)}")
    for side in SIDES[1:]:
        for key in OWN_SAME:
            if key not in base:
                continue   # a line of an older build, without the bag
            if side in own and base.get(key) != lines[side].get(key):
                faults.append(f"{key}: server={base.get(key)} {side}={lines[side].get(key)}")
            elif side not in own and lines[side].get(key) != "na":
                faults.append(f"{key}: {side} is not his own client and should not know it, it has {lines[side].get(key)}")
    if len(own) != 1 or own[0] == "server":
        faults.append(f"own: his own player's machine should be one client, it is {own or 'none'}")
    return faults


def named_checks(paths):
    """The tags of the checks the test scripts name (the module's text says which), in order, those named twice, and the
    snapshots they ask for (a BSNetSee tag, or "unit:" and a BSNetUnit tag, as read() keys them)."""
    tags = []
    twice = []
    snapshots = []
    bares = set()   # every snapshot's tag, of either kind (a BSNetSee x and a BSNetUnit x would share one BSNetShown x)
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                words = line.split()
                if words and re.fullmatch(r"[0-9.]+", words[0]):
                    words = words[1:]
                while words and words[0] == "BSNetOther":
                    words = words[1:]
                tag = None
                if len(words) >= 2 and (words[0] == "BSNetGroundPast" or words[0] in ("BSNetGuard", "BSNetRequests", "BSNetSent") and any("=" in w and not w.startswith("who=") for w in words[2:])):
                    tag = words[1]
                elif len(words) >= 2 and words[0] in ("BSNetChatSeen", "BSNetBubbleSeen"):
                    tag = words[1]
                elif len(words) >= 2 and words[0] in ("BSNetSeeHere", "BSNetSeeServer") and not any("=" in w and not w.startswith("who=") for w in words[2:]):
                    # (with nothing to expect it writes no verdict: its tag is only kept apart from every other)
                    if (words[1] in bares or words[1] in tags) and words[1] not in twice:
                        twice.append(words[1])
                    bares.add(words[1])
                elif len(words) >= 2 and words[0] in ("BSNetSeeHere", "BSNetSeeServer", "BSNetPeopleHere", "BSNetGlideEnd"):
                    tag = words[1]   # (its own tag, also with nothing to expect: no other line may share it)
                elif len(words) >= 4 and words[0] == "BSNetCheat" and words[1] == "step":
                    tag = words[3]
                elif len(words) >= 3 and words[0] == "BSNetCheat" and words[1] == "putback":
                    tag = words[2]
                elif len(words) >= 4 and words[0] == "BSNetRun" and words[1] == "check" and any("=" in w for w in words[3:]):
                    tag = words[2]
                snapshot = None
                if len(words) >= 2 and words[0] == "BSNetSee":
                    snapshot = words[1]
                    for word in words[2:]:
                        if word.startswith("who=") and (words[1], word[4:]) not in SCRIPT_ROWS:
                            SCRIPT_ROWS.append((words[1], word[4:]))
                elif len(words) >= 3 and words[0] == "BSNetUnit":
                    snapshot = "unit:" + words[1]
                elif len(words) >= 2 and words[0] == "BSNetPeople":
                    snapshot = "people:" + words[1]
                # A tag is one check's or one snapshot's, whatever their kinds: lines under one tag are pooled (a
                # check's with a snapshot's, a BSNetSee's with a BSNetUnit's, whose BSNetShown records are one).
                bare = snapshot.split(":", 1)[1] if snapshot and snapshot.startswith(("unit:", "people:")) else snapshot
                if snapshot and (bare in bares or bare in tags) and bare not in twice:
                    twice.append(bare)
                if snapshot:
                    bares.add(bare)
                    if snapshot not in snapshots:
                        snapshots.append(snapshot)
                if tag and (tag in tags or tag in bares) and tag not in twice:
                    twice.append(tag)
                if tag and tag not in tags:
                    tags.append(tag)
    return tags, twice, snapshots


def script_words(paths):
    """What the two scripts ask of particular rows: (Here|Server, tag, hero or None, the machine) of every BSNetSeeHere and
    BSNetSeeServer (a client's own, passed on with BSNetOther the other client's; the server's), (unit:tag, unit name) of
    every BSNetUnit, and SCRIPT_TARGET_OWN, the target_own a BSNetSee names for a hero."""
    one, units = [], []
    for index, path in enumerate(paths[:2]):
        client = "client_a" if index == 0 else "client_b"
        other = "client_b" if index == 0 else "client_a"
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                words = line.split()
                if words and re.fullmatch(r"[0-9.]+", words[0]):
                    words = words[1:]
                passed = False
                while words and words[0] == "BSNetOther":
                    words, passed = words[1:], True
                who = next((w[4:] for w in words[2:] if w.startswith("who=")), None)
                values = [w for w in words[2:] if "=" in w and not w.startswith("who=")]
                if len(words) >= 2 and words[0] == "BSNetSeeHere":
                    one.append(("Here", words[1], who, other if passed else client, values))
                elif len(words) >= 2 and words[0] == "BSNetSeeServer":
                    one.append(("Server", words[1], who, "server", values))
                elif len(words) >= 3 and words[0] == "BSNetUnit":
                    units.append(("unit:" + words[1], words[2]))
                elif len(words) >= 2 and words[0] == "BSNetSee" and who:
                    for word in words[2:]:
                        if word.startswith("target_own="):
                            SCRIPT_TARGET_OWN[(words[1], who)] = word.split("=", 1)[1]
    return one, units


def echo_tags(paths):
    """{client: tags}: the tags of the BSNetRequests, BSNetGuard, BSNetPerf and BSNetGroundPast lines a client's script sends (passed on
    with BSNetOther, the other client's): the server's answer to each is written again in that client's log, under
    "server". No other verdict under "server" belongs in a client's log."""
    echo = {"client_a": set(), "client_b": set()}
    for index, path in enumerate(paths[:2]):
        client = "client_a" if index == 0 else "client_b"
        other = "client_b" if index == 0 else "client_a"
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                words = line.split()
                if words and re.fullmatch(r"[0-9.]+", words[0]):
                    words = words[1:]
                passed = False
                while words and words[0] == "BSNetOther":
                    words, passed = words[1:], True
                if len(words) >= 2 and words[0] in ("BSNetRequests", "BSNetGuard", "BSNetPerf", "BSNetGroundPast"):
                    echo[other if passed else client].add(words[1])
    return echo


def one_rows(path):
    """{(Here|Server, tag, label, hero): [fields of each such row]}: the rows of BSNetSeeHere and BSNetSeeServer in one
    log, each read whole (a row with no fields after its hero is no row)."""
    rows = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8-sig", errors="replace") as handle:
            for raw in handle:
                m = ONE.search(raw)
                if m:
                    fields = dict(pair.split("=", 1) for pair in m.group(4).split())
                    if "who" in fields and len(fields) > 1:
                        rows.setdefault((m.group(1), m.group(2), m.group(3), fields["who"]), []).append(fields)
    return rows


def na_allowed(side, key, row):
    """Whether a machine may write na for a word of a shared row: the server for what shows of the bodies (it draws none);
    a client for target_own, and for another hero's own fields (his bag, purse, book, branch and skills' state: OWN_SAME)."""
    if side == "server":
        return key.startswith("body")
    return key == "target_own" or (row.get("own") != "1" and (key in OWN_SAME or key in ("armed", "burst")))


def holds(fields, value):
    """A value a script asks of a row (riding=1, x_over=-63000, z_under=3200) on that row, by the game's own rule
    (FBSNetTools::See): _over more than, _under less than, else the same word. Unlike the game's rule, "na" does not hold:
    a single-machine row is that machine's own sight, and what a script asks of it must be a word it can say. Capitals
    do not count, as in the game: a packaged program writes a name as it was first written anywhere in it, so the way
    "a" is "A" there (game/AGENTS.md, gotcha 322)."""
    key, _, want = value.partition("=")
    how = 1 if key.endswith("_over") else -1 if key.endswith("_under") else 0
    key = key[:-5] if how > 0 else key[:-6] if how < 0 else key
    have = fields.get(key)
    if have is None:
        return False
    if have.lower() == "na":
        return False
    if how == 0:
        return have.lower() == want.lower()
    try:
        return float(have) > float(want) if how > 0 else float(have) < float(want)
    except ValueError:
        return False


def own_people(paths):
    """{tag: client} for every BSNetPeopleHere a client's script names: that client's own line of the people (passed on
    with BSNetOther, the other client's)."""
    own = {}
    for index, path in enumerate(paths[:2]):
        client = "client_a" if index == 0 else "client_b"
        other = "client_b" if index == 0 else "client_a"
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                words = line.split()
                if words and re.fullmatch(r"[0-9.]+", words[0]):
                    words = words[1:]
                passed = False
                while words and words[0] == "BSNetOther":
                    words, passed = words[1:], True
                if len(words) >= 2 and words[0] == "BSNetPeopleHere":
                    own[words[1]] = other if passed else client
    return own


def may_skip(expect):
    """Whether a BSNetExpect line may say "skipped": a value the script marks _clean, on a lossy run, _nodelay, on a
    delayed or lossy one, or _delayed, on one that is neither."""
    # (A chat's count marked _clean is judged on every line: at least so many where the line loses packets.)
    key = expect[4].split("=", 1)[0]
    if NODELAY_KEY.search(key):
        # (Only BSNetSent's check reads _nodelay: its lines say "sent <kind>=N". The judge's read online-next-10dec-11.)
        return (LOSSY or LAG > 0) and expect[2].startswith("sent ")
    if DELAYED_KEY.search(key):
        return not LOSSY and LAG <= 0 and expect[2].startswith("sent ")
    return LOSSY and not key.startswith("count") and bool(CLEAN_KEY.search(key))


def riders_apart(folder, scripts=()):
    """The riders of the patrols (BSNetRiders, written with each BSNetPeople): each machine's place of each rider against
    the server's. They ride on between the two lines, so a rider may be as far apart as he goes in the time between them
    by the machine's own clock (one machine plays all three), and as the line's delay explains. A tag for which a
    script asks riders=n of everybody (BSNetPeople, not BSNetPeopleHere) needs a line with n riders on each of the
    three. Returns the faults."""
    speed = 420.0
    row = re.compile(RECORD + r"LogBrokenSky: Display: BSNetRiders (\S+) (\S+): (.*?)\s*$")
    rider = re.compile(r"(\S+#\d+) x=(-?\d+) y=(-?\d+) (rides|rests) off=(\d+) body=(\d)")   # (and what follows)
    seen, faults, worst, checks = {}, [], 0.0, 0
    for side in SIDES:
        with open(os.path.join(folder, side + ".log"), encoding="utf-8-sig", errors="replace") as handle:
            for raw in handle:
                m = row.match(raw)
                if m and m[2] == ("server" if side == "server" else OWN_LABEL.get(side)):
                    seen.setdefault(m[1], {})[side] = (clock(raw), {r[0]: (int(r[1]), int(r[2])) for r in rider.findall(m[3])})
    asked = {}
    for script in scripts:
        with open(script, encoding="utf-8-sig", errors="replace") as handle:
            for raw in handle:
                m = re.match(r"\s*[\d.]+\s+BSNetPeople\s+(\S+)\s.*?\briders=(\d+)", raw)
                if m:
                    asked[m[1]] = int(m[2])
    for tag, riders in asked.items():
        for side in SIDES:
            if side not in seen.get(tag, {}) and riders:
                faults.append(f"{tag}: no line on {side}, the script asks {riders} riders")
            elif side in seen.get(tag, {}) and len(seen[tag][side][1]) != riders:
                faults.append(f"{tag}: {len(seen[tag][side][1])} riders on {side}, the script asks {riders}")
    for tag, by_side in seen.items():
        if "server" not in by_side:
            continue   # (one client's own line, BSNetPeopleHere: its riders_off says what it must)
        for side in SIDES:
            if side not in by_side:
                faults.append(f"{tag}: no line on {side}")
        at, base = by_side["server"]
        for side in SIDES[1:]:
            if side not in by_side:
                continue
            then, rows = by_side[side]
            if set(rows) != set(base):
                faults.append(f"{tag}: {side} has {', '.join(sorted(rows)) or 'no riders'}, the server {', '.join(sorted(base)) or 'none'}")
                continue
            for who, (x, y) in rows.items():
                checks += 1
                far = math.hypot(x - base[who][0], y - base[who][1])
                room = speed * (abs(then - at) + REPLY + LAG) + 60.0
                worst = max(worst, far - speed * abs(then - at))
                if not far <= room:
                    faults.append(f"{tag}: {who} {far:.0f} cm from the server's place on {side} ({room:.0f} allowed)")
    if seen or faults:
        print(f"BSNetRiders: {checks} places of riders compared with the server's, the worst {max(worst, 0.0):.0f} cm further than they ride between two lines"
              + (f"; DIFFERENT: {'; '.join(faults[:8])}" if faults else ""))
    return faults


def main():
    global LAG, LOSSY, LEGACY_TARGET
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    folder = args.pop(0)
    scripts = []
    while args:
        word = args.pop(0)
        if word == "--lag" and args:
            LAG = float(args.pop(0)) / 1000.0
        elif word == "--lossy":
            LOSSY = True
        elif word == "--legacy-target":
            LEGACY_TARGET = True
        elif word == "--heroes" and len(args) >= 2:
            HEROES["client_a"], HEROES["client_b"] = args.pop(0).strip(), args.pop(0).strip()
        elif word == "--scripts" and args:
            scripts, args = args, []
        else:
            sys.exit(__doc__)
    data = {}
    for side in SIDES:
        heroes, counts, expects, shown = read(os.path.join(folder, side + ".log"))
        if heroes is None:
            print(f"net_see: no {side}.log in {folder}")
            return 1
        data[side] = (heroes, counts, expects, shown)
        if side != "server":
            # (The launcher's heroes are needed, and must be two: a client's log can never name its own label.)
            told = own_label(os.path.join(folder, side + ".log"))
            want = "client:" + HEROES[side].replace(" ", "_") if HEROES.get(side) else None
            if want is None:
                LABEL_FAULTS.append(f"no hero of the launcher for {side} (--heroes <A> <B>)")
            elif told != want:
                LABEL_FAULTS.append(f"{side}'s own command line gives it {told}, the launcher started it as {want}")
            OWN_LABEL[side] = want
    if HEROES and HEROES.get("client_a", "").casefold().replace(" ", "_") == HEROES.get("client_b", "").casefold().replace(" ", "_"):
        LABEL_FAULTS.append(f"the launcher gave both clients the same hero, {HEROES.get('client_a')}")
    if LABEL_FAULTS:
        print("BSNetPeople: " + "; ".join(LABEL_FAULTS))
    tags = []
    for side in SIDES:
        for tag in data[side][0]:
            if tag not in tags:
                tags.append(tag)
    same = total = 0
    late_lines = []
    own_tags = own_people(scripts)
    one_words, unit_words = script_words(scripts)
    # (A client's own line of the people, BSNetPeopleHere, is looked for also when no log has it: its tag is in no log's
    # rows then, and its verdicts alone, which may stay, are not the line.)
    tags += [f"people:{tag}" for tag in own_tags if f"people:{tag}" not in tags]
    for tag in tags:
        if tag.startswith("people:") and tag[7:] in own_tags:
            # A client's own line of the people (BSNetPeopleHere): exactly one, in its own log, and none in the others.
            owner = own_tags[tag[7:]]
            total += 1
            records = {side: data[side][0].get(tag, {}).get("(people)") for side in SIDES}
            mine = records[owner]
            faults = [f"a line in {side}'s log" for side in SIDES if side != owner and records[side] is not None]
            if mine is None:
                faults.append(f"no line in {owner}'s log")
            else:
                if mine.get("_twice"):
                    faults.append(f"{mine['_twice']} lines under this tag in {owner}'s log")
                fault = label_fault(owner, mine.get("_label"))
                if fault:
                    faults.append(fault)
            if faults:
                print(f"{tag:26} {'(people)':12} DIFFERENT ({owner}'s own line): " + "; ".join(faults))
            else:
                same += 1
                print(f"{tag:26} {'(people)':12} {owner}'s own: {mine.get('people')} people, places {mine.get('places')}, bodies {mine.get('bodies')}"
                      f" ({mine.get('near')} near, {mine.get('bodies_off')} off their place, {mine.get('missing')} missing, {mine.get('far')} beyond)")
            continue
        names = []
        for side in SIDES:
            for who in data[side][0].get(tag, {}):
                if who not in names:
                    names.append(who)
        for who in names:
            total += 1
            lines = {side: data[side][0].get(tag, {}).get(who) for side in SIDES}
            missing = [side for side in SIDES if lines[side] is None]
            if missing:
                print(f"{tag:26} {who:12} DIFFERENT: no line on {', '.join(missing)}")
                continue
            faults = compare(tag, who, lines)
            s = lines["server"]
            # How far each client has him from where the server has him, how long after the server it wrote, how fast he goes.
            gaps = ", ".join(f"{side[-1]} {gap(s, lines[side]):.0f} cm in {apart(s, lines[side]) * 1000:.0f} ms"
                             + ("*" if lines[side].get("own") == "1" else "") for side in SIDES[1:])
            slow = max(apart(s, lines[side]) for side in SIDES[1:])
            if slow == slow and slow > SLOW:
                late_lines.append(f"{tag} {who} ({slow:.2f} s)")
            if faults:
                print(f"{tag:26} {who:12} DIFFERENT: " + "; ".join(faults)
                      + ("" if s.get("_people") == "1" else f" | speed {s.get('speed')} cm/s, off the server's place: {gaps}"))
            elif s.get("_people") == "1":
                same += 1
                print(f"{tag:26} {who:12} the same on all three: {s.get('people')} people, places {s.get('places')}, riders {s.get('riders')} | bodies near "
                      + ", ".join(f"{side}: {lines[side].get('bodies')} ({lines[side].get('bodies_off')} off their place)" for side in SIDES[1:]))
            elif s.get("_unit") == "1":
                same += 1
                print(f"{tag:26} {who:12} the same on all three: level {s.get('level')}, {s.get('hp')} of {s.get('maxhp')} health, dead={s.get('dead')}, "
                      f"state={s.get('state')}, target={s.get('target')}, at x={s.get('x')} y={s.get('y')} | speed {s.get('speed')} cm/s, off the server's place: {gaps}")
            else:
                same += 1
                print(f"{tag:26} {who:12} the same on all three: {s.get('mode')}, mount={s.get('mount')} gallop={s.get('gallop')} glide={s.get('glide')} swim={s.get('swim')}, "
                      f"body={s.get('body')}, at x={s.get('x')} y={s.get('y')} z={s.get('z')} | speed {s.get('speed')} cm/s, off the server's place: {gaps} (* his own client)")
        if tag.startswith(("unit:", "people:")):
            continue
        counts = [data[side][1].get(tag) for side in SIDES]
        # (zone: the Zone lines of chat the server sent on, and each client heard from it: the same on all three.)
        if any(c is None for c in counts) or len({(c.get("players"), c.get("heroes"), c.get("zone")) for c in counts}) != 1:
            total += 1
            print(f"{tag:26} {'(the count)':12} DIFFERENT: " + ", ".join(f"{side} players={c.get('players') if c else '?'} heroes={c.get('heroes') if c else '?'} zone={c.get('zone') if c else '?'}" for side, c in zip(SIDES, counts)))
        elif any(c.get("_twice") for c in counts):
            total += 1
            print(f"{tag:26} {'(the count)':12} DIFFERENT: " + ", ".join(f"{c['_twice']} count lines in {side}'s log" for side, c in zip(SIDES, counts) if c.get("_twice")))
    # Online nobody moves: one fingerprint of the places in every BSNetPeople line of the run.
    prints = {}
    for side in SIDES:
        for tag, records in data[side][0].items():
            if tag.startswith("people:") and "(people)" in records:
                prints.setdefault(records["(people)"].get("places"), []).append(f"{tag[7:]} on {side}")
    moved = len(prints) > 1 or bool(riders_apart(folder, scripts))
    if len(prints) > 1:
        print("BSNetPeople: the places differ within the run (online nobody moves): "
              + "; ".join(f"{place} in {', '.join(where[:6])}" for place, where in prints.items()))
    elif prints:
        print(f"BSNetPeople: one fingerprint of the places in the whole run, {next(iter(prints))}, in all {len(next(iter(prints.values())))} lines")
    # (Each machine's own verdicts: under its own label, in its own log. The totals and "written" count them alone: the
    # server's answers written again in a client's log are not counted twice, and none stands in for a client's own.)
    own = {side: [e for e in data[side][2] if e[1] == ("server" if side == "server" else OWN_LABEL.get(side))] for side in SIDES}
    yes = sum(1 for side in SIDES for e in own[side] if e[3] == "yes")
    # (A NO: each machine's own, and any other that is not the server's own NO written again in a client's log, its
    # answer to that client's check: that one is counted once, as the server's.)
    server_no = {(e[0], e[2]) for e in own["server"] if e[3] == "NO"}
    no = sum(1 for side in SIDES for e in data[side][2] if e[3] == "NO"
             and (e in own[side] or not (side != "server" and e[1] == "server" and (e[0], e[2]) in server_no)))
    skipped = sum(1 for side in SIDES for e in own[side] if e[3] == "skipped")
    # (skipped: a check marked _clean in a run whose line loses or unevenly delays packets on purpose: written, not judged.)
    print(f"BSNetExpect: {yes} yes, {no} NO" + (f", {skipped} skipped (not judged on this run's line)" if skipped else "")
          + " (each machine's own check of what the script expected)")
    named, twice, snapshots = named_checks(scripts)
    written = {e[0] for side in SIDES for e in own[side]}
    unwritten = [tag for tag in named if tag not in written]
    if named:
        print(f"BSNetExpect: {len(named) - len(unwritten)} of the {len(named)} checks the scripts name wrote their lines"
              + (f"; never written: {', '.join(unwritten)}" if unwritten else ""))
    if twice:
        print(f"BSNetExpect: a tag the scripts give to more than one check (each check needs its own): {', '.join(twice)}")
    # Each value, on each machine due to check it: that machine's own line in its own log (a client's log also holds the
    # server's answers to its checks, under "server": those are not its own).
    # A skip counts only where it is allowed (may_skip); any other is a fault of its own, named with the machine.
    # (A client's own: under its own label only. A verdict in a client's log under the other client's label, or in the
    # server's log under a client's, is no machine's own, and a fault.)
    # (Under "server" in a client's log: only the server's answer to that client's own BSNetRequests, BSNetGuard or
    # BSNetPerf, echo_tags.)
    echo = echo_tags(scripts)
    # (An answer is the same word for word as a verdict of the server's own (its tag, what it checked, its verdict), and,
    # when the scripts are read, of a tag that client's script asked.)
    server_says = {(e[0], e[2], e[3]) for e in own["server"]}
    stray = [f"{e[0]} {e[4]} under {e[1]} in {side}'s log" for side in SIDES for e in data[side][2]
             if e[1] != ("server" if side == "server" else OWN_LABEL.get(side))
             and not (side != "server" and e[1] == "server" and (e[0], e[2], e[3]) in server_says and (not scripts or e[0] in echo[side]))]
    if stray:
        print(f"BSNetExpect: {len(stray)} verdict(s) under another machine's label: {', '.join(stray[:8])}")
    checked = {side: {(e[0], e[4]) for e in own[side] if e[3] != "skipped" or may_skip(e)} for side in SIDES}
    bad_skips = [f"{e[0]} {e[4]} on {side}" for side in SIDES for e in own[side] if e[3] == "skipped" and not may_skip(e)]
    if bad_skips:
        print(f"BSNetExpect: {len(bad_skips)} skipped where it must be judged (" + ("not a _clean value" if LOSSY else "the run's line is not lossy")
              + f"): {', '.join(bad_skips[:20])}" + (f" and {len(bad_skips) - 20} more" if len(bad_skips) > 20 else ""))
    due = due_values(scripts)
    if MALFORMED:
        print(f"BSNetExpect: {len(MALFORMED)} check(s) of the scripts cannot be read as written: " + "; ".join(MALFORMED[:8]))
    # A guard's rise is judged from the line its script names: each such verdict names that baseline (since=<tag>).
    # (A verdict begins with its hero: "Saelis since=glide_settled refused_since=0".)
    # (With no who= in the script, every hero's verdict under that tag.)
    wrong_since = []
    for e in own["server"]:
        since = SINCE_OF.get((e[0], (e[2].split() or [""])[0]), SINCE_OF.get((e[0], "")))
        if "_since=" in e[4] and since is not None and f"since={since}" not in e[2].split():
            wrong_since.append(f"{e[0]} {e[4]} ({e[2]})")
    if wrong_since:
        print(f"BSNetExpect: {len(wrong_since)} rise(s) judged from another line than the script's since=: {'; '.join(wrong_since[:8])}")
    unchecked = []
    for tag, value, sides in due:
        for side in sides:
            if (tag, value) not in checked[side]:
                unchecked.append(f"{tag} {value} on {side}")
    # (Where the script names the hero, his own verdict: another hero's under the same tag and value is not it.)
    others = []
    for tag, value, sides, who in WHO_OF:
        for side in sides:
            if (tag, value) in checked[side] and not any(e[0] == tag and e[4] == value and (e[2].split() or [""])[0] == who for e in own[side]):
                others.append(f"{tag} {value} on {side} for {who}")
    if others:
        print(f"BSNetExpect: {len(others)} value(s) checked for another hero than the script names: {', '.join(others[:8])}")
    # (And what a script asks of a hero's or a unit's shared row holds on each machine's own row, read by net_see itself by
    # the game's rule: na only where that machine cannot know the word (na_allowed).)
    asked_wrong = []
    for tag, value, sides, who in WHO_OF:
        key = value.split("=", 1)[0]
        base_key = key.removesuffix("_over").removesuffix("_under")
        for side in sides:
            row = (data[side][0].get(tag) or {}).get(who) or (data[side][0].get("unit:" + tag) or {}).get(who)
            if row is None or (row.get(base_key) == "na" and na_allowed(side, base_key, row)):
                continue
            if base_key == "target_own" and LEGACY_TARGET and row.get("target_own") == "1" and value.split("=", 1)[1] not in ("1", "0", "na"):
                continue   # (before 7 Dec 2026 the server's flag 1 stood for the name: compare holds it to the target)
            if not holds(row, value):
                asked_wrong.append(f"{tag} {value} on {side} for {who} (it is {row.get(base_key, 'not a word of the row')})")
    if asked_wrong:
        print(f"BSNetExpect: {len(asked_wrong)} value(s) the scripts ask that a machine's own row does not hold: {', '.join(asked_wrong[:8])}")
    if due:
        print(f"BSNetExpect: {sum(len(d[2]) for d in due) - len(unchecked)} of the {sum(len(d[2]) for d in due)} values the scripts expect were checked by each machine due to"
              + (f"; never checked: {', '.join(unchecked[:20])}" + (f" and {len(unchecked) - 20} more" if len(unchecked) > 20 else "") if unchecked else ""))
    # Every snapshot a script asks for, on all three machines (one missing everywhere is never compared above).
    absent = {key: [side for side in SIDES if not data[side][0].get(key)] for key in snapshots}
    unseen = [f"{key} (not on {', '.join(sides)})" for key, sides in absent.items() if sides]
    incomplete = {key for key, sides in absent.items() if sides}
    # (And each hero a script's snapshot names, who=, has his row on all three: the row the script asks about is never
    # left out while other rows keep the tag. And under each tag of a BSNetSee each machine has as many rows of heroes
    # as its own count of them says, heroes=: a hero's row is never left out on all three while the others keep it.)
    for tag, hero in SCRIPT_ROWS:
        sides = [side for side in SIDES if hero not in (data[side][0].get(tag) or {})]
        if sides and tag not in incomplete:
            unseen.append(f"{tag} of {hero} (not on {', '.join(sides)})")
            incomplete.add(tag)
    launched = {HEROES[side].replace(" ", "_") for side in SIDES[1:] if HEROES.get(side)}
    for key in snapshots:
        if key.startswith("unit:") and key not in incomplete:
            # (A unit's rows are of the unit the script names, on every machine, and of no other.)
            named = {name for tag, name in unit_words if tag == key}
            wrong = [f"{side} has {', '.join(sorted(data[side][0].get(key, {}))) or 'none'}" for side in SIDES if set(data[side][0].get(key, {})) != named]
            if wrong:
                unseen.append(f"{key}'s unit is {' or '.join(sorted(named))}: {', '.join(wrong)}")
                incomplete.add(key)
        if key.startswith(("unit:", "people:")) or key in incomplete:
            continue
        short = [f"{side} {len(data[side][0].get(key, {}))} of heroes={(data[side][1].get(key) or {}).get('heroes')}" for side in SIDES
                 if str(len(data[side][0].get(key, {}))) != (data[side][1].get(key) or {}).get("heroes")]
        # (And both heroes the launcher started are among them, on every machine: a count of 1 with one row is not enough.)
        short += [f"{side} without {', '.join(sorted(launched - set(data[side][0].get(key, {}))))}" for side in SIDES if launched - set(data[side][0].get(key, {}))]
        if short:
            unseen.append(f"{key}'s rows ({', '.join(short)})")
            incomplete.add(key)
    # (BSNetSeeHere and BSNetSeeServer are one machine's own check: its row is there, on the machine the script means, with
    # that machine's own label, and of the hero it names.)
    # (Exactly one row of that hero there, read whole, and what the script asks of it holds on it by the game's own rule:
    # the machine's own verdicts say so too, each due above.)
    # (And its tag is that machine's alone: no row of it under another label or on another machine, one count line there
    # and none elsewhere, as many rows there as that count says, and one row of each hero.)
    rows_one = {side: one_rows(os.path.join(folder, side + ".log")) for side in SIDES}
    single = {}      # tag: (Here|Server, the machine), of every single-machine tag the scripts name or the logs have
    asked_one = {}   # tag: [(hero, values)] the scripts ask of its rows
    for word, tag, who, side, values in one_words:
        single[tag] = (word, side)
        asked_one.setdefault(tag, []).append((who, values))
    observed = {t for side in SIDES for (w, t, lab, h) in rows_one[side]}
    for tag in sorted(set(single) | observed):
        where = sorted({(s, w, lab) for s in SIDES for (w, t, lab, h) in rows_one[s] if t == tag})
        if tag in single:
            word, side = single[tag]
        elif len({s for s, _, _ in where}) == 1:
            side, word = where[0][0], where[0][1]
            single[tag] = (word, side)
        else:
            unseen.append(f"BSNetSee{where[0][1]} {tag} has rows on {', '.join(sorted({s for s, _, _ in where}))}: one machine's own tag, on more than one")
            incomplete.add(f"one:{tag}")
            continue
        label = "server" if side == "server" else OWN_LABEL.get(side)
        name = f"BSNetSee{word} {tag}"
        faults = []
        # (BSNetSeeServer is the server's own, BSNetSeeHere a client's; a tag is never both one machine's and shared.)
        if (word == "Server") != (side == "server"):
            faults.append(f"on {side}, and BSNetSeeServer is the server's own, BSNetSeeHere a client's")
        elsewhere = sorted({f"{s} ({lab}, {w})" for s, w, lab in where if s != side or lab != label or w != word})
        if elsewhere:
            faults.append(f"rows on another machine, under another label or word: {', '.join(elsewhere)}")
        shared = [s for s in SIDES if data[s][0].get(tag)]
        if shared:
            faults.append(f"shared BSNetSee rows under the same tag on {', '.join(shared)}")
        # (One count line there and none elsewhere, with as many heroes as its rows there; at most one row of a hero, and
        # both heroes the launcher started among them.)
        count = data[side][1].get(tag)
        heroes_seen = [h for (w, t, lab, h), found in rows_one[side].items() if w == word and t == tag and lab == label for row in found]
        counted = [s for s in SIDES if s != side and data[s][1].get(tag) is not None]
        if count is None or count.get("_twice") or counted or count.get("heroes") != str(len(heroes_seen)):
            faults.append(f"its count (on {side}: " + ("none" if count is None else f"heroes={count.get('heroes')} with {len(heroes_seen)} rows"
                          + (f", {count['_twice']} count lines" if count.get("_twice") else "")) + (f"; also on {', '.join(counted)}" if counted else "") + ")")
        twice_heroes = sorted({h for h in heroes_seen if heroes_seen.count(h) > 1})
        if twice_heroes:
            faults.append(f"{', '.join(twice_heroes)}: more than one row on {side}")
        if launched and launched - set(heroes_seen):
            faults.append(f"on {side} without {', '.join(sorted(launched - set(heroes_seen)))}")
        # (Exactly one row of the hero the script names, and what it asks of him holds on that row by the game's own rule,
        # but for na: this machine's own sight says every word the script asks. The machine's own verdicts say so too.)
        for who, values in asked_one.get(tag, []):
            if who is None:
                continue   # (a bare one names no hero: its rows, its count and both heroes are checked above)
            mine = [row for (w, t, lab, h), found in rows_one[side].items() if w == word and t == tag and lab == label and h == who for row in found]
            if not mine:
                faults.append(f"no row of {who} on {side} labelled {label}")
            elif len(mine) > 1:
                faults.append(f"{len(mine)} rows of {who} on {side}, not one")
            else:
                wrong = [f"{value} (it is {mine[0].get(value.split('=', 1)[0].removesuffix('_over').removesuffix('_under'), 'not a word of the row')})"
                         for value in values if not holds(mine[0], value)]
                if wrong:
                    faults.append(f"of {who} on {side}: {', '.join(wrong)}")
        if faults:
            unseen.append(f"{name} ({'; '.join(faults)})")
            incomplete.add(f"{word}:{tag}")
    # (And every shared BSNetSee tag of the logs, the scripts' or not, found by its rows, its count lines or its BSNetShown
    # records: its count on all three, as many rows on each as its count says, and both heroes the launcher started among
    # them. A tag a single machine writes is checked above; a unit's tag has no count.)
    units = {key[5:] for side in SIDES for key in data[side][0] if key.startswith("unit:")} | {key[5:] for key, _ in unit_words}
    seen_tags = {key for side in SIDES for key in data[side][0] if not key.startswith(("unit:", "people:"))}
    seen_tags |= {key for side in SIDES for key in data[side][1]}
    seen_tags |= {key for side in SIDES for key, _ in SHOWN_LABELS.get(os.path.join(folder, side + ".log"), [])}
    seen_tags |= {t for side in SIDES for (w, t, lab, h) in rows_one[side]}
    for key in sorted(seen_tags):
        if key in incomplete or key in single or key in units or {t for side in SIDES for (w, t, lab, h) in rows_one[side]} & {key}:
            continue
        short = [f"{side} no count" for side in SIDES if data[side][1].get(key) is None]
        short += [f"{side} {len(data[side][0].get(key, {}))} of heroes={data[side][1][key].get('heroes')}" for side in SIDES
                  if data[side][1].get(key) is not None and str(len(data[side][0].get(key, {}))) != data[side][1][key].get("heroes")]
        if launched:
            short += [f"{side} without {', '.join(sorted(launched - set(data[side][0].get(key, {}))))}" for side in SIDES if launched - set(data[side][0].get(key, {}))]
        if short:
            unseen.append(f"{key}'s rows ({', '.join(short)})")
            incomplete.add(key)
    # (Every count line, of every tag: as many players as the launcher started, under its machine's own label; and every
    # BSNetShown under its own client's label.)
    wrong_counts = []
    for side in SIDES:
        want = "server" if side == "server" else OWN_LABEL.get(side)
        for key, count in data[side][1].items():
            if count.get("_label") != want:
                wrong_counts.append(f"{key}'s count in {side}'s log is labelled {count.get('_label')}")
            if launched and count.get("players") != str(len(launched)):
                wrong_counts.append(f"{key}'s count in {side}'s log says players={count.get('players')}, and {len(launched)} were started")
        for key, label in SHOWN_LABELS.get(os.path.join(folder, side + ".log"), []):
            if label != want:
                wrong_counts.append(f"BSNetShown {key} in {side}'s log is labelled {label}")
    if wrong_counts:
        print(f"BSNetSee: {len(wrong_counts)} count or shown line(s) wrong: {'; '.join(wrong_counts[:8])}" + (f" and {len(wrong_counts) - 8} more" if len(wrong_counts) > 8 else ""))
    if snapshots or unseen:
        print(f"BSNetSee: {len(snapshots) - len(incomplete & set(snapshots))} of the {len(snapshots)} snapshots the scripts ask for were written on the server and both clients"
              + (f"; missing: {', '.join(unseen)}" if unseen else ""))
    gave_up = []
    for side in SIDES[1:]:
        waits = sorted(ms for _, ms, _ in data[side][3])
        never = [tag for tag, _, held in data[side][3] if not held]
        # Every snapshot the scripts ask for: this client said it showed what was expected before it wrote its lines.
        shown = {tag for tag, _, held in data[side][3] if held}
        # (A BSNetPeople line has no such record: it is written when the word comes, the people standing where they stand.)
        unsaid = [key for key in snapshots if not key.startswith("people:")
                  and (key[5:] if key.startswith("unit:") else key) not in shown and (key[5:] if key.startswith("unit:") else key) not in never]
        gave_up += [f"{tag} on {side}" for tag in never] + [f"{key} on {side} (no record)" for key in unsaid]
        if waits:
            print(f"BSNetShown: {side} wrote {len(waits)} lines a median {waits[len(waits) // 2]} ms and at most {waits[-1]} ms after the server's word came"
                  + (f"; it never showed what was expected for {', '.join(never)}" if never else ""))
        if unsaid:
            print(f"BSNetShown: {side} never said it showed {', '.join(unsaid)}")
    if TURNS:
        print(f"BSNetSee: {len(TURNS)} creature line(s) whose state or target differs next to its change from the other line's word (state_was, target_was; not a fault): " + "; ".join(TURNS[:8]))
    if late_lines:
        print(f"BSNetSee: {len(late_lines)} of them written more than {SLOW:.0f} s after the server's (a long tick of the server, or a packet sent again): " + ", ".join(late_lines[:12]))
    still = standstills(os.path.join(folder, "server.log"))
    if still:
        print(f"BSNetSee: the server stood still {len(still)} time(s) while players were on it (its log: far fewer frames than its 30 a second; a check that fails "
              "next to one may be the machine's): " + ", ".join(f"at {at} for {seconds:.1f} s ({frames} frames)" for at, seconds, frames in still[:8]))
    print(f"BSNetSee: {same} of {total} lines the same on the server and both clients, under {len(tags)} tags"
          + (f" (the connections were delayed by {LAG * 1000:.0f} ms on purpose)" if LAG > 0 else ""))
    return 0 if total > 0 and same == total and no == 0 and not unwritten and not unchecked and not twice and not unseen and not gave_up and not bad_skips and not MALFORMED and not moved and not LABEL_FAULTS and not wrong_since and not others and not stray and not wrong_counts and not asked_wrong else 1


if __name__ == "__main__":
    sys.exit(main())
