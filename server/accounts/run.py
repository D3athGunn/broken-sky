"""The accounts service's scripts: set up, start, stop, status, copies, tests (server/accounts/README.md).

  python server/accounts/run.py setup                  PostgreSQL 18 and the service's venv (once)
  python server/accounts/run.py start --players-port 7702   add the player interface for the HTTPS proxy
  python server/accounts/run.py start [--test-logins]  the database and the service, on the IPv4 loopback:7701 and :7700
  python server/accounts/run.py stop                   the service, then the database
  python server/accounts/run.py status
  python server/accounts/run.py backup [--to FILE]     private copy without sessions, tickets or mail codes
  python server/accounts/run.py check FILE             reads a copy whole, as a restore would, and changes nothing
  python server/accounts/run.py copies [--also FOLDER] a copy every 30 minutes until Ctrl+C, each read whole, the old ones
                                                       cleaned away; a second folder gets them too
  python server/accounts/run.py restore FILE           the database becomes the copy (stop the service first)
  python server/accounts/run.py test                   the service's own tests (ports 7835 to 7839, a home of their own)

Keys and the database live in the home (server/accounts/local/home by default), never in Git: a home or a copy
inside a checkout must be where it ignores it and tracks nothing (here: under server/accounts/local). <home>/keys.json is the service's and these
scripts' alone; a realm server is given the path of its own <home>/callers/realm-<n>.json and a test client that of
<home>/callers/test-login.json, each holding only its own key. Nothing prints a key.
"""
from ipaddress import IPv4Address
from socket import INADDR_LOOPBACK

LOCAL_IPV4 = str(IPv4Address(INADDR_LOOPBACK))

import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from accounts import copies, pg, proc  # noqa: E402

DEFAULT_HOME = os.path.join(pg.LOCAL, "home")
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))


def home_is_allowed(path):
    """A home (or a copy's file) is allowed where no Git checkout would take it in: outside every checkout, or in one
    whose own ignore rules ignore it (this one ignores server/accounts/local/), with nothing at it or under it that
    the checkout tracks. Git's index is asked too, so a tracked file is never taken for an ignored one. Paths are
    resolved first, so a link cannot lead a home into a checkout; another lane's checkout beside this one is checked
    by its own rules."""
    path = os.path.realpath(path)
    top = path
    while not os.path.exists(os.path.join(top, ".git")):
        parent = os.path.dirname(top)
        if parent == top:
            return True                                           # in no checkout at all
        top = parent
    rel = os.path.relpath(path, top)
    if rel == ".":
        return False
    # The checkout's own index and settings: no GIT_DIR, GIT_INDEX_FILE or other GIT_ setting from the environment.
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("GIT_")}
    ignored = subprocess.run(["git", "-C", top, "check-ignore", "-q", rel], capture_output=True, text=True,
                             timeout=60, env=env)
    tracked = subprocess.run(["git", "-C", top, "ls-files", "--", rel], capture_output=True, text=True, timeout=60,
                             env=env)
    return ignored.returncode == 0 and tracked.returncode == 0 and not tracked.stdout.strip()


def main(argv=None):
    os.umask(0o077)
    p = argparse.ArgumentParser(prog="run.py", description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("what", choices=["setup", "start", "stop", "status", "backup", "check", "copies", "restore", "test"])
    p.add_argument("file", nargs="?", help="restore: the copy to bring back")
    p.add_argument("--home", default=DEFAULT_HOME)
    p.add_argument("--port", type=int, default=7700)
    p.add_argument("--players-port", type=int, help="start: player calls behind the HTTPS proxy, usually 7702")
    p.add_argument("--db-port", type=int, default=7701)
    p.add_argument("--test-logins", action="store_true", help="start: the test login works (this machine only)")
    p.add_argument("--to", help="backup: the file to write")
    p.add_argument("--also", help="copies: a second folder, on another disk or another machine")
    p.add_argument("--every", type=float, default=30, help="copies: minutes between two")
    p.add_argument("--keep", type=int, default=3, help="copies: how many of the newest are kept")
    p.add_argument("--days", type=int, default=7, help="copies: and the last one of each of so many days")
    a = p.parse_args(argv)
    if a.players_port is not None and (a.players_port in (a.port, a.db_port) or not 1 <= a.players_port <= 65535):
        p.error("choose a separate valid players port")
    places = (("a home", a.home), ("a copy", a.to), ("a copy", a.to + ".part" if a.to else None),
              ("a copy", a.file if a.what == "restore" else None), ("a copy", a.also))
    for what, path in places:
        if path and not home_is_allowed(path):
            print(f"{path}: {what} must be where no Git checkout takes it in (in this repository: under {pg.LOCAL}); "
                  "keys and copies are never put where Git sees them")
            return 2
    home = pg.Home(a.home, a.db_port)

    if a.what == "setup":
        pg.setup_postgres()
        pg.setup_venv()
        return 0
    if a.what == "test":
        return subprocess.run([pg.VENV_PYTHON, "-m", "unittest", "discover", "-s", "tests", "-t", ".", "-v"],
                              cwd=HERE).returncode
    if not os.path.exists(pg.tool("postgres")) or not os.path.exists(pg.VENV_PYTHON):
        print("not set up: run `python server/accounts/run.py setup` first")
        return 1

    # Start, stop, copy and restore hold the home's lock from their first step to their last (pg.Home.lock).
    if a.what == "start":
        with home.lock():
            if home.restore_unfinished():
                print("a restore of this home began and did not end: run `run.py restore <copy>` again; the service "
                      "does not start until one ends")
                return 1
            home.init()
            home.start()
            pid = proc.running_pid(home)
            if pid:
                print(f"the service runs already (pid {pid})")
            else:
                extra = ["--players-port", str(a.players_port)] if a.players_port else []
                pid = proc.start_service(home, a.port, a.test_logins, extra)
                print(f"the service runs: {LOCAL_IPV4}:{a.port} (pid {pid}), test logins "
                      f"{'on' if a.test_logins else 'off'}")
                if a.players_port:
                    from accounts.mail import settings
                    print(f"players: {LOCAL_IPV4}:{a.players_port}, mail mode: {settings(home)['mode']}")
        print(f"the database runs: {LOCAL_IPV4}:{a.db_port}; keys in {home.keys_file}")
        return 0
    if a.what == "stop":
        with home.lock():
            pid = proc.stop_service(home)
            print(f"the service: {'stopped (pid %d)' % pid if pid else 'was not running'}")
            was = home.running()
            home.stop()
        print(f"the database: {'stopped' if was else 'was not running'}")
        return 0
    if a.what == "status":
        pid = proc.running_pid(home)
        print(f"the database: {'runs' if home.running() else 'stopped'} ({home.data})")
        print(f"the service: {'runs, pid %d' % pid if pid else 'stopped'}")
        age = copies.age(home)
        print("the newest copy: " + ("none" if age is None else f"{age / 60:.0f} minutes old"))
        return 0
    if a.what == "copies":
        if not 1 <= a.every <= 24 * 60 or a.keep < 1 or a.days < 0:
            p.error("copies: --every 1 to 1440 minutes, --keep 1 or more, --days 0 or more")
        if a.also and not pg.private_folder(a.also):
            print(f"{a.also}: a copy holds the players' accounts, so it goes only into a folder that this user alone can read")
            return 2
        print(f"a copy every {a.every:g} minutes into {home.backups}" + (f" and {a.also}" if a.also else "") + " (Ctrl+C ends it)", flush=True)
        try:
            copies.again_and_again(home, a.also and os.path.abspath(a.also), a.every * 60, a.keep, a.days,
                                   log=lambda text: print(text, flush=True))
        except KeyboardInterrupt:
            print("no more copies are made")
        return 0
    if a.what == "check":
        well = bool(a.file) and os.path.isfile(a.file) and pg.copy_is_whole(a.file)
        print(f"{a.file}: " + ("a whole copy" if well else "no copy that can be read whole"))
        return 0 if well else 1
    if a.what == "backup":
        print("copy made:", home.backup(a.to))
        return 0
    if a.what == "restore":
        if not a.file:
            p.error("restore needs the copy's file")
        with home.lock():
            if proc.running_pid(home):
                print("stop the service first: `python server/accounts/run.py stop`, then start the database alone "
                      "with `run.py start` after the restore")
                return 1
            home.start()
            kept = home.restore(a.file)
        print("brought back:", a.file)
        if kept:
            print("the state before it is kept as a copy too:", kept)
        print("each realm has a new key now: start every realm server again, reading its caller's file anew")
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main())
