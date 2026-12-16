"""The service's process: started detached, found by its pid file, stopped (standard library only)."""
from ipaddress import IPv4Address
from socket import INADDR_LOOPBACK

LOCAL_IPV4 = str(IPv4Address(INADDR_LOOPBACK))

import json
import os
import subprocess
import time
import urllib.error
import urllib.request

from .host import Unknown, system
from .pg import ROOT, VENV_PYTHON, clean_env

created_of, own_created, alive = system.created_of, system.own_created, system.alive
_children, _check, _end = system.children, system.check, system.end
_started = {}

# Calls to the IPv4 loopback never go through a proxy the environment or the system names: they carry sessions and keys.
_DIRECT = urllib.request.build_opener(urllib.request.ProxyHandler({}))


def ask(port, path, body, timeout=5):
    """One call to a service on the IPv4 loopback: (HTTP status, answer)."""
    data = json.dumps(body).encode("utf-8")
    req = urllib.request.Request(f"http://{LOCAL_IPV4}:{port}{path}", data=data, method="POST",
                                 headers={"Content-Type": "application/json"})
    try:
        with _DIRECT.open(req, timeout=timeout) as r:
            return r.status, json.loads(r.read().decode("utf-8"))
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read().decode("utf-8"))


def answers(port):
    try:
        return ask(port, "/", {"ask": 0}, timeout=2)[1].get("why") == "bad_request"
    except OSError:
        return False


def pid_file(home):
    return os.path.join(home.run, "service.pid")


def ready_file(home):
    """Written by the service itself once its port is bound: its pid and creation time, its parent's (the venv's
    python.exe, which Popen started), its port and its home (accounts.service.main)."""
    return os.path.join(home.run, "service.ready")


def _read(path):
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return None


def _write(path, data):
    """Written whole or not at all (a reader never sees half a file)."""
    part = path + ".part"
    with open(part, "w", encoding="utf-8") as f:
        json.dump(data, f)
    os.replace(part, path)


def _whole(info, *pairs):
    """Each (pid, created) pair of the record is there whole (both numbers above 0) or not at all."""
    for pid, created in pairs:
        if (pid in info) != (created in info):
            return False
        if pid in info and not (int(info[pid]) > 0 and int(info[created]) > 0):
            return False
    return True


def _record(home):
    """This home's record, or None when there is none. A start writes it before its process is made ("starting"),
    adds the launcher Popen made, then the child that holds the port. Raises Unknown when it cannot be read whole,
    lacks a creation time, or is another home's (a copied file never names this home's service)."""
    if not os.path.exists(pid_file(home)):
        return None
    info = _read(pid_file(home))
    try:
        ok = (info["home"] == os.path.normcase(home.path) and _whole(info, ("pid", "created"),
                                                                     ("child", "child_created")) and
              ("child" in info or info.get("starting") is True))
    except (TypeError, KeyError, ValueError, AttributeError):
        ok = False
    if not ok:
        raise Unknown(f"the service's record in {home.run} cannot be read whole or is another home's; it is kept")
    return info


def _ready(home):
    """The ready file, when it is whole and this home's: (pid, created, parent, parent_created)."""
    r = _read(ready_file(home))
    try:
        if r["home"] == os.path.normcase(home.path) and int(r["pid"]) > 0 and int(r["created"]) > 0:
            return int(r["pid"]), int(r["created"]), int(r.get("parent") or 0), int(r.get("parent_created") or 0)
    except (TypeError, KeyError, ValueError):
        pass
    return None


def _identities(home):
    """Every process this home's service may be, launcher first: [(pid, created, image, state)]. Taken from the
    record, from the ready file the service wrote (it names its parent, the launcher, too) and from the launcher's
    own children while the launcher is proved ours, so the process that holds the port is found even when a start
    ended before it was recorded. Raises Unknown when the record cannot be read, or names no process yet and nothing
    else does (a start cut short at its first step: look before deleting the record)."""
    info = _record(home)
    found = {}
    if info and "pid" in info:
        found[int(info["pid"])] = (int(info["created"]), VENV_PYTHON)
    if info and "child" in info:
        found[int(info["child"])] = (int(info["child_created"]), None)
    ready = _ready(home)
    if ready:
        pid, created, parent, parent_created = ready
        found.setdefault(pid, (created, None))
        if system.LAUNCHER and parent and parent_created:
            found.setdefault(parent, (parent_created, VENV_PYTHON))
    if info is not None and not found:
        raise Unknown(f"a start of the service in {home.path} ended before its process was recorded; if nothing "
                      f"answers on port {info.get('port')}, delete {pid_file(home)}")
    out = [(pid, created, image, _check(pid, created, image)) for pid, (created, image) in found.items()]
    for pid, created, image, state in list(out):
        if image is not None and state == "ours":
            for child, made in _children(pid, created):
                if child not in found:
                    out.append((child, made, None, _check(child, made, None)))
    out.sort(key=lambda t: t[2] is None)
    return out


def service_state(home):
    """(pid, state) of this home's service: state is "ours" when any process it may be runs (the launcher or the
    child that holds the port), "gone" when none does (or there is no record), "unknown" when the record or a process
    cannot be checked. The pid is the launcher's when it is known."""
    try:
        ids = _identities(home)
    except Unknown:
        return None, "unknown"
    if not ids:
        return None, "gone"
    states = [state for _, _, _, state in ids]
    if "unknown" in states:
        return ids[0][0], "unknown"
    return ids[0][0], "ours" if "ours" in states else "gone"


def running_pid(home):
    """The pid of this home's service if any of its processes runs (the same processes we started, not pids used
    again), else None. Raises Unknown when it cannot be checked: then nobody may take it for stopped."""
    pid, state = service_state(home)
    if state == "unknown":
        raise Unknown(f"the service of {home.path} cannot be checked; its record is kept")
    return pid if state == "ours" else None


def _remove(*paths):
    for path in paths:
        try:
            os.remove(path)
        except OSError:
            pass


def _end_all(home):
    """End every process the service may be (the child that holds the port first, the launcher last). True when every
    one is gone."""
    ids = _identities(home)
    for pid, created, image, state in ids:
        if state == "unknown":
            raise Unknown(f"the service's process (pid {pid}) could not be checked; its record is kept")
    return _end([(p, c) for p, c, image, _ in ids if image is not None],
                [(p, c) for p, c, image, _ in ids if image is None])


def start_service(home, port, test_logins=False, extra=(), wait_s=180):
    """Start the service detached (no window, no console), and wait until that very process says it holds the port
    (its ready file names it) and answers there. Under the home's lock. The record is written before the process is
    made, and grows with the launcher Popen made and the child that holds the port; a start that fails ends both and
    keeps the record if either could not be ended. The service takes no PG setting from the environment, and does not
    start while a restore of its home is unfinished."""
    with home.lock():
        if home.restore_unfinished():
            raise RuntimeError("a restore of this home began and did not end: run `run.py restore` again first")
        if running_pid(home):
            raise RuntimeError("the service of this home runs already")
        os.makedirs(home.run, exist_ok=True)
        os.makedirs(home.logs, exist_ok=True)
        _remove(ready_file(home))
        record = {"home": os.path.normcase(home.path), "port": port, "test_logins": test_logins, "starting": True}
        _write(pid_file(home), record)
        # The home was audited under this lock (pg.Home.audit), so the service does not look at every file again in
        # its first seconds.
        args = [VENV_PYTHON, "-m", "accounts.service", "--home", home.path, "--port", str(port), "--db-port",
                str(home.db_port), "--ready-file", ready_file(home), "--home-checked"]
        args += (["--test-logins"] if test_logins else []) + list(extra)
        out = open(os.path.join(home.logs, "service.out"), "ab")
        try:
            p = subprocess.Popen(args, cwd=ROOT, stdout=out, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                                 close_fds=True, env=clean_env(), **system.SPAWN)
        except BaseException:
            _remove(pid_file(home))                       # nothing was made
            raise
        finally:
            out.close()
        try:
            # While Popen holds the new process, its pid names it alone.
            created = created_of(p.pid)
            if created is None:
                raise RuntimeError("the service's process could not be checked at its start")
            record.update(pid=p.pid, created=created)
            _write(pid_file(home), record)
            end = time.monotonic() + wait_s
            while time.monotonic() < end:
                if p.poll() is not None:
                    raise RuntimeError(f"the service ended at its start (code {p.returncode}); see {home.logs}")
                ready = _ready(home)
                expected = (ready[2:] if system.LAUNCHER else ready[:2]) if ready else None
                if expected == (p.pid, created) and _read(ready_file(home)).get("port") == port and answers(port):
                    record.update(child=ready[0], child_created=ready[1])
                    record.pop("starting")
                    _write(pid_file(home), record)
                    _started[home.run] = p
                    return p.pid
                time.sleep(0.2)
            raise RuntimeError(f"the service did not answer on {LOCAL_IPV4}:{port} in {wait_s} s; see {home.logs}")
        except BaseException:
            # Popen still holds the launcher's handle, so its pid is its own: the launcher's children (and the child
            # the ready file names) are ended, then the launcher, whatever the record holds.
            made = created_of(p.pid) if p.poll() is None else None
            ready = _ready(home)
            others = [(ready[0], ready[1])] if ready and ready[2] == p.pid else []
            gone = _end([(p.pid, made)] if made else [], others)
            if p.poll() is None:
                p.kill()
                gone = p.wait(10) is not None and gone
            if not gone:
                raise RuntimeError(f"the service's start failed and a process of it did not end; the record "
                                   f"{pid_file(home)} is kept for `run.py stop`")
            _remove(pid_file(home), ready_file(home))
            raise


def stop_service(home):
    """End this home's service, under the home's lock: every process it may be (the child that holds the port and the
    launcher), each checked by its creation time on the handle that ends it. The record goes only once all are gone,
    and stays when anything could not be checked or ended."""
    with home.lock():
        info = _record(home)
        if info is None and _ready(home) is None:
            return None
        pid, state = service_state(home)
        if state == "unknown":
            raise Unknown(f"the service's process (pid {pid}) could not be checked; its record is kept")
        if not _end_all(home):
            raise RuntimeError(f"the service (pid {pid}) did not end; its record is kept")
        child = _started.get(home.run)
        if child is not None and child.poll() is not None:
            del _started[home.run]
        _remove(pid_file(home), ready_file(home))
        return pid if state == "ours" else None
