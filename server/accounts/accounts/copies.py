"""Copies of the accounts' database made by themselves: `run.py copies` (server/accounts/README.md).

One every so many minutes, while the service runs. Each is read whole before it gets its name (pg.Home.backup), so a copy that
could not be brought back is found when it is made and not when it is needed. Old ones are cleaned away: the newest are kept, and of each day before them
the last one. A second folder (another disk, another machine's share) gets every copy too, compared byte for byte.

Only files named accounts-<UTC time>.dump are ever cleaned away: a copy somebody made under another name stays.
"""
import contextlib
import datetime
import hashlib
import json
import os
import re
import socket
import time

from . import pg

NAME = re.compile(r"accounts-(\d{8}-\d{6})\.dump")
STAMP = "%Y%m%d-%H%M%S"


def made(folder):
    """The copies in this folder that were made by themselves (or by `run.py backup` without a name), the newest first."""
    found = []
    for name in os.listdir(folder) if os.path.isdir(folder) else []:
        if m := NAME.fullmatch(name):
            with contextlib.suppress(ValueError):
                found.append((datetime.datetime.strptime(m[1], STAMP), os.path.join(folder, name)))
    return sorted(found, reverse=True)


def old(times, keep, days):
    """Which of these moments (the newest first) are cleaned away: all but the newest `keep` and the last one of each of the
    newest `days` days."""
    last_of = {}
    for t in times:
        last_of.setdefault(t.date(), t)
    kept = set(times[:keep]) | {last_of[d] for d in sorted(last_of, reverse=True)[:days]}
    return [t for t in times if t not in kept]


def claim(folder, home):
    """The second folder is this home's alone: two databases' copies have the same kind of name, and the cleaning of one would
    take the other's. The folder of another home's own copies is never taken, whether it holds one yet or not."""
    mark, mine = os.path.join(folder, "copies-of.json"), {"machine": socket.gethostname(), "home": os.path.realpath(home.path)}
    if os.path.exists(os.path.join(os.path.dirname(os.path.realpath(folder)), os.path.basename(home.keys_file))):
        raise RuntimeError(f"{folder} is where an accounts service keeps its own copies: take another folder")
    if not os.path.exists(mark):
        if made(folder):
            raise RuntimeError(f"{folder} holds copies already and does not say whose: take another folder")
        pg.write_private(mark, json.dumps(mine))
    with open(mark, encoding="utf-8") as f:
        if json.load(f) != mine:
            raise RuntimeError(f"{folder} holds another database's copies: take another folder")


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while block := f.read(1 << 20):
            h.update(block)
    return h.digest()


def send(path, folder):
    """The same copy in a second folder: this user's alone there too, whole or not there."""
    if not pg.private_folder(folder):
        raise RuntimeError(f"{folder}: a copy goes only into a folder that this user alone can read")
    to = os.path.join(folder, os.path.basename(path))
    part = to + ".part"
    with contextlib.suppress(FileNotFoundError):
        os.remove(part)
    try:
        with open(path, "rb") as f, pg.create_private(part) as out:
            while block := f.read(1 << 20):
                out.write(block)
            out.flush()
            os.fsync(out.fileno())
        if digest(part) != digest(path):
            raise RuntimeError(f"{folder}: the copy there is not the same as here")
        os.replace(part, to)
    except BaseException:
        with contextlib.suppress(OSError):
            os.remove(part)
        raise
    return to


def clean(folder, keep, days):
    found = made(folder)
    gone = set(old([t for t, _ in found], keep, days))
    for t, path in found:
        if t in gone:
            os.remove(path)
    return len(gone)


def once(home, also, keep, days):
    """One copy, read whole, sent on, and then (only then) the old ones cleaned away. Its path."""
    path = home.backup()
    if also:
        claim(also, home)
        send(path, also)
    for folder in filter(None, (home.backups, also)):
        clean(folder, keep, days)
    return path


def again_and_again(home, also, every_s, keep, days, log=print, stop=lambda: False):
    """Until somebody ends it. A copy that fails is said and tried again in five minutes, and nothing is cleaned away."""
    while not stop():
        try:
            path = once(home, also, keep, days)
            log(f"{datetime.datetime.now(datetime.timezone.utc):%H:%M:%S} a copy, read whole: {path}" + (f", and in {also}" if also else ""))
            wait = every_s
        except (Exception, SystemExit) as e:
            log(f"{datetime.datetime.now(datetime.timezone.utc):%H:%M:%S} NO COPY: {e}")
            wait = min(every_s, 300)
        until = time.monotonic() + wait
        while time.monotonic() < until and not stop():
            time.sleep(min(1, max(until - time.monotonic(), 0)))


def age(home):
    """Seconds since the newest copy, or None."""
    found = made(home.backups)
    return (datetime.datetime.now(datetime.timezone.utc).replace(tzinfo=None) - found[0][0]).total_seconds() if found else None
