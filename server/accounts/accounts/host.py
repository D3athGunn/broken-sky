"""Shared paths and the selection of the one host adapter."""
import os
import subprocess

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
LOCAL = os.path.join(ROOT, "local")


class Unknown(RuntimeError):
    """The service's record or process cannot be checked: nobody may take it for stopped."""


def clean_env():
    """The environment without any PG setting (PGOPTIONS could make every session read-only, PGHOSTADDR send a
    connection elsewhere): for the service, PostgreSQL and its tools."""
    return {k: v for k, v in os.environ.items() if not k.upper().startswith("PG")}


def run_tool(args, timeout=60, **kw):
    """A helper program with a time limit (ended when it is over) and no PG setting from the environment."""
    return subprocess.run(args, capture_output=True, text=True, env=clean_env(), timeout=timeout, **kw)


if os.name == "nt":
    from . import host_windows as system
else:
    from . import host_linux as system
