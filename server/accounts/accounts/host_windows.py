"""Windows ACLs, file locks, portable PostgreSQL and the venv launcher/child process pair."""
import csv
import ctypes
import hashlib
import io
import msvcrt
import os
import shutil
import stat
import subprocess
import urllib.request
import zipfile
from ctypes import wintypes

from .host import Unknown, LOCAL, run_tool as _run

SPAWN = {"creationflags": subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP}
LAUNCHER = True
REUSE_ADDRESS = False
DUMP_OUTPUT = ()  # pg_dump writes directly to the private Windows handle
TREE_S = 300
_USER = []

PGSQL = os.path.join(LOCAL, "pgsql")
PGBIN = os.path.join(PGSQL, "bin")
VENV_PYTHON = os.path.join(LOCAL, "venv", "Scripts", "python.exe")

# The portable zip (no installer, no Windows service). The hash is the zip's as first fetched on 9 Dec 2026; a zip
# that differs is refused.
PG_VERSION = "18.7-1"
PG_ZIP = f"postgresql-{PG_VERSION}-windows-x64-binaries.zip"
PG_URL = f"https://get.enterprisedb.com/postgresql/{PG_ZIP}"
PG_SHA256 = "ead0bbc27fb678fa24dcf86b738981323042abd073c744103bf7f3aed23f9a33"
PG_PARTS = ("pgsql/bin/", "pgsql/lib/", "pgsql/share/")

def this_user():
    """This Windows user as icacls names him (DOMAIN\\name) and his SID, read once; never printed."""
    if not _USER:
        r = _run(["whoami", "/user", "/fo", "csv", "/nh"])
        row = next(csv.reader(io.StringIO(r.stdout.strip()))) if r.returncode == 0 and r.stdout.strip() else []
        if len(row) != 2 or not row[1].startswith("S-1-"):
            raise RuntimeError("whoami did not name this Windows user")
        _USER.extend(row)
    return _USER[0]


def this_sid():
    this_user()
    return _USER[1]


def only_this_user(path, tree=False):
    """Only this Windows user may read or write the file (or, with tree, the folder and all that is made in it):
    the rights from the folder above are taken off. Raises if Windows refuses."""
    grant = f"{this_user()}:(OI)(CI)F" if tree else f"{this_user()}:F"
    r = _run(["icacls", path, "/inheritance:r", "/grant:r", grant])
    if r.returncode != 0 or not (private_folder(path) if tree else rights_are_only_this_users(path)):
        raise RuntimeError(f"could not keep {path} to this Windows user alone (icacls exit {r.returncode})")


# A new file made with its rights given to CreateFileW: it is this user's alone from the moment it exists.
_adv = ctypes.WinDLL("advapi32", use_last_error=True)
_k32 = ctypes.WinDLL("kernel32", use_last_error=True)


class _SecurityAttributes(ctypes.Structure):
    _fields_ = [("nLength", wintypes.DWORD), ("lpSecurityDescriptor", ctypes.c_void_p),
                ("bInheritHandle", wintypes.BOOL)]


_adv.ConvertStringSecurityDescriptorToSecurityDescriptorW.argtypes = (
    wintypes.LPCWSTR, wintypes.DWORD, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(wintypes.ULONG))
_adv.ConvertStringSecurityDescriptorToSecurityDescriptorW.restype = wintypes.BOOL
_k32.CreateFileW.argtypes = (wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                             ctypes.POINTER(_SecurityAttributes), wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE)
_k32.CreateFileW.restype = wintypes.HANDLE
_k32.LocalFree.argtypes = (ctypes.c_void_p,)
_k32.CloseHandle.argtypes = (wintypes.HANDLE,)
_adv.GetNamedSecurityInfoW.argtypes = (wintypes.LPCWSTR, ctypes.c_int, wintypes.DWORD, ctypes.POINTER(ctypes.c_void_p),
                                       ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p,
                                       ctypes.POINTER(ctypes.c_void_p))
_adv.GetNamedSecurityInfoW.restype = wintypes.DWORD
_adv.ConvertSidToStringSidW.argtypes = (ctypes.c_void_p, ctypes.POINTER(wintypes.LPWSTR))
_adv.ConvertSidToStringSidW.restype = wintypes.BOOL
_FILE_OBJECT, _OWNER_INFORMATION = 1, 0x1
# Who may own a file in a home: this user, or the machine's administrators and SYSTEM, who can read everything anyway.
OWNERS_ALSO = ("S-1-5-32-544", "S-1-5-18")
_GENERIC_WRITE, _SHARE_READ, _CREATE_NEW, _NORMAL = 0x40000000, 0x1, 1, 0x80
_INVALID_HANDLE = wintypes.HANDLE(-1).value


def create_private(path):
    """A new file (never one that exists), open for writing in binary: its only right, this user's, is given to
    CreateFileW, so nobody else can open it at any moment. Checked before anything is written into it."""
    sd = ctypes.c_void_p()
    if not _adv.ConvertStringSecurityDescriptorToSecurityDescriptorW(f"D:P(A;;FA;;;{this_sid()})", 1,
                                                                     ctypes.byref(sd), None):
        raise OSError(ctypes.get_last_error(), "no security descriptor")
    try:
        sa = _SecurityAttributes(ctypes.sizeof(_SecurityAttributes), sd, False)
        h = _k32.CreateFileW(path, _GENERIC_WRITE, _SHARE_READ, ctypes.byref(sa), _CREATE_NEW, _NORMAL, None)
    finally:
        _k32.LocalFree(sd)
    if not h or h == _INVALID_HANDLE:
        raise OSError(ctypes.get_last_error(), f"could not make {path}")
    f = os.fdopen(msvcrt.open_osfhandle(h, os.O_WRONLY | os.O_BINARY), "wb")
    if not rights_are_only_this_users(path):
        f.close()
        os.remove(path)
        raise RuntimeError(f"{path} was not made this Windows user's alone")
    return f


def owner_sid(path):
    """The SID of the file's or folder's owner, or None when Windows does not say."""
    owner, sd = ctypes.c_void_p(), ctypes.c_void_p()
    if _adv.GetNamedSecurityInfoW(path, _FILE_OBJECT, _OWNER_INFORMATION, ctypes.byref(owner), None, None, None,
                                  ctypes.byref(sd)) != 0:
        return None
    try:
        text = wintypes.LPWSTR()
        if not _adv.ConvertSidToStringSidW(owner, ctypes.byref(text)):
            return None
        try:
            return text.value
        finally:
            _k32.LocalFree(ctypes.cast(text, ctypes.c_void_p))
    finally:
        _k32.LocalFree(sd)


def redirected(path):
    """A link or a junction (any reparse point): it could lead a home's step to another folder."""
    try:
        return bool(os.lstat(path).st_file_attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT)
    except OSError:
        return True


def private_folder(path):
    """Only this user has rights on the folder, and what is made in it takes only his rights (to files and folders
    alike: (OI)(CI) on his right, and no other)."""
    r = _run(["icacls", path])
    return r.returncode == 0 and rights_are_only_this_users(path) and "(OI)(CI)" in r.stdout


def _only_mine(lines):
    """icacls's lines: each right's holder is this user (a first line starts with the path, the next are indented)."""
    me, seen = this_user().lower(), False
    for line in lines:
        if ":(" not in line:
            continue
        who = line.split(":(", 1)[0].strip().lower()
        if who != me and not who.endswith(" " + me):
            return False
        seen = True
    return seen


def rights_are_only_this_users(path):
    """Every right on the file or folder is this user's (icacls's list; no group, no other user, at least one)."""
    r = _run(["icacls", path])
    return r.returncode == 0 and _only_mine(r.stdout.splitlines())


def tree_is_private(path):
    """Every right on the folder and on everything in it, at any depth, is this user's: each file's own rights and
    the inherited ones (icacls /T lists both). False when anything could not be read."""
    r = _run(["icacls", path, "/T", "/C", "/Q"], timeout=TREE_S)
    return r.returncode == 0 and _only_mine(r.stdout.splitlines())


def tool(name):
    return os.path.join(PGBIN, name + ".exe")


def setup_postgres(log=print):
    """Fetch the portable zip once, check its hash, and unpack only bin, lib and share."""
    if os.path.exists(tool("postgres")):
        log(f"PostgreSQL {PG_VERSION}: in {PGSQL}")
        return
    download = os.path.join(LOCAL, "download")
    os.makedirs(download, exist_ok=True)
    zpath = os.path.join(download, PG_ZIP)
    if not os.path.exists(zpath):
        log(f"fetching {PG_URL}")
        part = zpath + ".part"
        with urllib.request.urlopen(PG_URL) as r, open(part, "wb") as f:
            shutil.copyfileobj(r, f, 1 << 20)
        os.replace(part, zpath)
    h = hashlib.sha256()
    with open(zpath, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    if h.hexdigest() != PG_SHA256:
        raise SystemExit(f"{zpath}: SHA-256 {h.hexdigest()} is not the one expected ({PG_SHA256}); not unpacked")
    with zipfile.ZipFile(zpath) as z:
        members = [m for m in z.infolist() if m.filename.startswith(PG_PARTS) or
                   (m.filename.startswith("pgsql/") and m.filename.count("/") == 1 and m.filename.endswith(".txt"))]
        for m in members:
            parts = m.filename.split("/")
            if m.filename.startswith("/") or ".." in parts or ":" in m.filename:
                raise SystemExit(f"refused a path in the zip: {m.filename}")
        z.extractall(LOCAL, members)
    log(f"PostgreSQL {PG_VERSION}: unpacked {len(members)} files to {PGSQL}")



def lock(fd):
    msvcrt.locking(fd, msvcrt.LK_NBLCK, 1)


def unlock(fd):
    msvcrt.locking(fd, msvcrt.LK_UNLCK, 1)


def audit_modes(path, folders, files):
    def private():
        return tree_is_private(path) and all(private_folder(d) for d in folders)

    if not private():
        for name in os.listdir(path):
            _run(["icacls", os.path.join(path, name), "/reset", "/T", "/C", "/Q"], timeout=TREE_S)
        if not private():
            raise SystemExit(f"{path}: something in the home could not be made this user's alone")


_k32 = ctypes.WinDLL("kernel32", use_last_error=True)
_k32.OpenProcess.restype = ctypes.c_void_p
_k32.OpenProcess.argtypes = (ctypes.c_uint32, ctypes.c_int, ctypes.c_uint32)
_k32.GetExitCodeProcess.argtypes = (ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32))
_k32.TerminateProcess.argtypes = (ctypes.c_void_p, ctypes.c_uint32)
_k32.WaitForSingleObject.argtypes = (ctypes.c_void_p, ctypes.c_uint32)
_k32.CloseHandle.argtypes = (ctypes.c_void_p,)
_k32.QueryFullProcessImageNameW.argtypes = (ctypes.c_void_p, ctypes.c_uint32, ctypes.c_wchar_p,
                                             ctypes.POINTER(ctypes.c_uint32))
_k32.GetProcessTimes.argtypes = (ctypes.c_void_p,) + (ctypes.POINTER(ctypes.c_uint64),) * 4
_QUERY, _TERMINATE, _SYNCHRONIZE, _STILL_ACTIVE, _WAIT_OBJECT_0 = 0x1000, 0x0001, 0x00100000, 259, 0


class _ProcessEntry(ctypes.Structure):
    _fields_ = [("dwSize", ctypes.c_uint32), ("cntUsage", ctypes.c_uint32), ("th32ProcessID", ctypes.c_uint32),
                ("th32DefaultHeapID", ctypes.c_void_p), ("th32ModuleID", ctypes.c_uint32),
                ("cntThreads", ctypes.c_uint32), ("th32ParentProcessID", ctypes.c_uint32),
                ("pcPriClassBase", ctypes.c_long), ("dwFlags", ctypes.c_uint32), ("szExeFile", ctypes.c_wchar * 260)]


_k32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
_k32.CreateToolhelp32Snapshot.argtypes = (ctypes.c_uint32, ctypes.c_uint32)
_k32.Process32FirstW.argtypes = (ctypes.c_void_p, ctypes.POINTER(_ProcessEntry))
_k32.Process32NextW.argtypes = (ctypes.c_void_p, ctypes.POINTER(_ProcessEntry))
_SNAP_PROCESSES, _NO_HANDLE = 0x2, ctypes.c_void_p(-1).value

def _created(h):
    """A process's creation time (100 ns since 1601) from its handle, or None."""
    times = [ctypes.c_uint64() for _ in range(4)]
    if not _k32.GetProcessTimes(h, *(ctypes.byref(t) for t in times)):
        return None
    return times[0].value


def own_created():
    """This process's own creation time (for the ready file the service writes)."""
    _k32.GetCurrentProcess.restype = ctypes.c_void_p
    return _created(_k32.GetCurrentProcess())


def created_of(pid):
    """A running process's creation time, or None (the service names its parent, the launcher, which waits for it)."""
    h = _k32.OpenProcess(_QUERY, False, int(pid))
    if not h:
        return None
    try:
        return _created(h)
    finally:
        _k32.CloseHandle(h)


def children(pid, created):
    """The processes whose parent is pid and that were made after it: [(pid, created)]. Asked only while a handle to
    the process made at `created` is held (Windows gives no pid again while a handle to it is open), so a pid used
    again is never asked for. Raises Unknown when Windows gives no list (an empty one would look like no child)."""
    snap = _k32.CreateToolhelp32Snapshot(_SNAP_PROCESSES, 0)
    if not snap or snap == _NO_HANDLE:
        raise Unknown("Windows gave no list of processes: the service's processes cannot be checked")
    found = []
    try:
        e = _ProcessEntry()
        e.dwSize = ctypes.sizeof(_ProcessEntry)
        more = _k32.Process32FirstW(snap, ctypes.byref(e))
        while more:
            if e.th32ParentProcessID == int(pid):
                made = created_of(e.th32ProcessID)
                if made is not None and made >= created:
                    found.append((int(e.th32ProcessID), made))
            more = _k32.Process32NextW(snap, ctypes.byref(e))
    finally:
        _k32.CloseHandle(snap)
    return found


def _image(h):
    buf = ctypes.create_unicode_buffer(1024)
    size = ctypes.c_uint32(len(buf))
    return buf.value if _k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(size)) else None


def alive(pid):
    h = _k32.OpenProcess(_QUERY, False, int(pid))
    if not h:
        return False
    try:
        code = ctypes.c_uint32()
        return bool(_k32.GetExitCodeProcess(h, ctypes.byref(code))) and code.value == _STILL_ACTIVE
    finally:
        _k32.CloseHandle(h)


_ERROR_INVALID_PARAMETER = 87                             # OpenProcess: no process has that pid


def _open(pid, access):
    """(handle, state): a handle with state "open", or None with "gone" (no such process) or "unknown"."""
    h = _k32.OpenProcess(access, False, int(pid))
    if h:
        return h, "open"
    return None, "gone" if ctypes.get_last_error() == _ERROR_INVALID_PARAMETER else "unknown"


def _state(h, created, image=VENV_PYTHON):
    """What the open handle's process is: "ours" (made at `created`, and running `image` when one is given), "gone"
    (it has ended, or the pid is another program's now) or "unknown" (Windows would not say)."""
    code = ctypes.c_uint32()
    if not _k32.GetExitCodeProcess(h, ctypes.byref(code)):
        return "unknown"
    if code.value != _STILL_ACTIVE:
        return "gone"
    exe, made = _image(h), _created(h)
    if exe is None or made is None:
        return "unknown"
    same_image = image is None or os.path.normcase(exe) == os.path.normcase(image)
    return "ours" if created is not None and made == created and same_image else "gone"


def kill(pid, created, wait_s=10, image=VENV_PYTHON):
    """End a process we started at once (TerminateProcess) and wait until it is gone. It is checked on the very
    handle that ends it (made at `created`, running `image`), so a pid used again by another program is never ended,
    and nothing is ended without `created`. True when it is gone; False when it could not be ended or checked."""
    if not pid or created is None:
        return False
    h, state = _open(pid, _TERMINATE | _SYNCHRONIZE | _QUERY)
    if h is None:
        return state == "gone"
    try:
        state = _state(h, created, image)
        if state != "ours":
            return state == "gone"
        _k32.TerminateProcess(h, 1)
        return _k32.WaitForSingleObject(h, int(wait_s * 1000)) == _WAIT_OBJECT_0
    finally:
        _k32.CloseHandle(h)


def check(pid, created, image):
    h, state = _open(pid, _QUERY)
    if h is None:
        return state
    try:
        return _state(h, created, image)
    finally:
        _k32.CloseHandle(h)


def _hold(pid, created, image):
    """A handle to the process made at `created` (running `image`), or None: while it is open, Windows gives its pid
    to no other process, so its children can be asked for after it has ended."""
    h, _ = _open(pid, _QUERY | _SYNCHRONIZE)
    if h is not None and _state(h, created, image) != "ours":
        _k32.CloseHandle(h)
        return None
    return h


def end(launchers, others):
    """End the child processes first and the launchers last, each checked on the handle that ends it; then end any
    child a launcher made after the first look (an orphan still names its parent's pid). The launchers' handles are
    held throughout, so their pids are never another's. launchers: [(pid, created)]; others: [(pid, created)].
    True when every one is gone."""
    held = [(pid, created, _hold(pid, created, VENV_PYTHON)) for pid, created in launchers]
    try:
        gone = True
        descendants = list(others)
        for pid, created, h in held:
            if h is not None:
                descendants += [c for c in children(pid, created) if c not in descendants]
        for pid, created in descendants:
            gone = kill(pid, created, image=None) and gone
        for pid, created, _ in held:
            gone = kill(pid, created) and gone
        for pid, created, h in held:
            if h is not None:
                for child, made in children(pid, created):
                    gone = kill(child, made, image=None) and gone
        return gone
    finally:
        for _, _, h in held:
            if h is not None:
                _k32.CloseHandle(h)
