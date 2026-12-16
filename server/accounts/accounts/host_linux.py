"""Ubuntu 24.04. One unprivileged uid, PostgreSQL 18 tools and a direct venv process (no launcher)."""
import fcntl
import os
import select
import signal
import stat
from pathlib import Path

from .host import LOCAL, run_tool

VENV_PYTHON = os.path.join(LOCAL, "venv", "bin", "python")
PGBIN = "/usr/lib/postgresql/18/bin"
SPAWN = {"start_new_session": True}
LAUNCHER = False
REUSE_ADDRESS = True  # restart while closed TCP connections still have TIME_WAIT, never SO_REUSEPORT
# With redirected stdout PostgreSQL 18.7 on Ubuntu appended its second contents list
# after the data. Give pg_dump the already-private file descriptor as a seekable file
# so it rewrites the list in place. No pathname in a writable directory is reopened.
DUMP_OUTPUT = ("--file=/proc/self/fd/1",)
OWNERS_ALSO = ()


def tool(name):
    return os.path.join(PGBIN, name)


def setup_postgres(log=print):
    if not os.path.isfile(tool("postgres")) or not run_tool([tool("postgres"), "--version"]).stdout.startswith(
            "postgres (PostgreSQL) 18."):
        raise SystemExit("install postgresql-18 and postgresql-client-18 first")
    log(f"PostgreSQL 18: {PGBIN}")


def lock(fd):
    fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)


def unlock(fd):
    fcntl.flock(fd, fcntl.LOCK_UN)


def this_sid():
    return os.geteuid()


def owner_sid(path):
    return os.lstat(path).st_uid


def redirected(path):
    s = os.lstat(path)
    return not (stat.S_ISDIR(s.st_mode) or (stat.S_ISREG(s.st_mode) and s.st_nlink == 1))


def rights_are_only_this_users(path):
    s = os.lstat(path)
    return (s.st_uid == this_sid() and not redirected(path)
            and stat.S_IMODE(s.st_mode) == (0o700 if stat.S_ISDIR(s.st_mode) else 0o600))


def private_folder(path):
    return stat.S_ISDIR(os.lstat(path).st_mode) and rights_are_only_this_users(path)


def only_this_user(path, tree=False):
    if redirected(path) or owner_sid(path) != this_sid():
        raise SystemExit("refusing an unsafe path or another owner in the accounts home")
    os.chmod(path, 0o700 if tree else 0o600)
    if not rights_are_only_this_users(path):
        raise SystemExit("cannot make accounts path private")


def create_private(path):
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
    return os.fdopen(fd, "wb")


def tree_is_private(path):
    return all(rights_are_only_this_users(os.path.join(root, leaf))
               for root, dirs, files in os.walk(path) for leaf in [".", *dirs, *files])


def audit_modes(path, folders, files):
    for item in folders + files:
        if not rights_are_only_this_users(item):
            only_this_user(item, tree=os.path.isdir(item))


def _identity(pid):
    # The command name can contain spaces and parentheses. Field 22 is start time since boot.
    proc = Path("/proc", str(pid))
    fields = (proc / "stat").read_bytes().rsplit(b") ", 1)[1].split()
    if fields[0] in (b"Z", b"X"):
        raise ProcessLookupError
    boot = Path("/proc/sys/kernel/random/boot_id").read_text().strip().replace("-", "")
    return (int(boot, 16) << 64) | int(fields[19])


def created_of(pid):
    try:
        return _identity(pid)
    except (OSError, ValueError, IndexError):
        return None


def own_created():
    return _identity(os.getpid())


def check(pid, created, image):
    try:
        if _identity(pid) != created:
            return "gone"
        proc = Path("/proc", str(pid))
        args = (proc / "cmdline").read_bytes().split(b"\0")
        if (proc.stat().st_uid != this_sid() or args[:3] != [os.fsencode(VENV_PYTHON), b"-m", b"accounts.service"]
                or not os.path.samefile(proc / "exe", VENV_PYTHON)):
            return "unknown"
        return "ours"
    except (FileNotFoundError, ProcessLookupError):
        return "gone"
    except (OSError, ValueError, IndexError):
        return "unknown"


def children(pid, created):
    return []  # bin/python executes the service itself


def _stop(pid, created):
    try:
        fd = os.pidfd_open(pid)
        try:
            state = check(pid, created, VENV_PYTHON)
            if state != "ours":
                return state == "gone"
            # Signal only the checked process, even if the numeric pid has already been reused.
            signal.pidfd_send_signal(fd, signal.SIGTERM)
            poller = select.poll()
            poller.register(fd, select.POLLIN)
            return bool(poller.poll(10000))
        finally:
            os.close(fd)
    except ProcessLookupError:
        return True
    except OSError:
        return False


def end(launchers, others):
    return all(_stop(pid, made) for pid, made in set(launchers + others))


def alive(pid):
    return created_of(pid) is not None
