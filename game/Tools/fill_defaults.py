"""A test script for a packaged game, with every argument written out (lane online, 14 Dec 2026; game/AGENTS.md, gotcha 245).

    python Tools/fill_defaults.py Tools/Tests/online_seats_a.txt Saved/filled_a.txt [<in> <out> ...]      (from game/)

A console command of the game (UFUNCTION(Exec)) may have arguments with a default value, and a script may leave them out.
That works only in the editor's program: the defaults are metadata, which a packaged game does not have. There
  - a whole number left out: "Bad or missing property", and the command is NOT run;
  - a decimal number left out: it runs, with 0 in place of its default, and nothing says so;
  - a name or a text left out: it runs with an empty one, whatever its default.
This reads the commands from the headers (Source/BrokenSky) and writes a copy of the script with the left-out arguments at
the end of each line. Comments, times and everything else stay. It prints how many lines it changed. A command that runs
a line of its own (BSUIUnseen BSBagUse ...) is read at the inner command too. The original script is never changed.

The defaults are those of this checkout's headers. A build made from older sources may have had others: then write the
argument out in the script.

A script with the line "# fill_defaults: as it is", or one that Tools/Capture/capture.py wrote, is copied unchanged: its
shots are tuned on packaged builds, by their pictures. A camera that left out a height has looked from 0 since its first
"before", and must go on doing so.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "Source", "BrokenSky")
TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\S+')
AS_IT_IS = "# fill_defaults: as it is"
CAPTURES = "# Written by Tools/Capture/capture.py"   # (a capture's script from before the line above was)
RUNS_A_LINE = ("bsnetother", "bsuiunseen")           # commands whose first word is the command of a line they run
# (The macro's own words may hold brackets: UFUNCTION(Exec, meta=(DisplayName="...")).)
DECLARED = re.compile(r"UFUNCTION\(((?:[^()]|\((?:[^()]|\([^()]*\))*\))*)\)\s*(?:virtual\s+)?void\s+(\w+)\(([^;{]*?)\)\s*(?:const)?\s*(?:override)?\s*;")


class Default(str):
    """An argument's default as a word of a script's line; whole: a whole number, which a packaged game cannot leave out.
    known: False for a form of default this tool cannot write (the line that needs it stops the tool, no other)."""
    whole = False
    known = True


def split_arguments(text):
    """The arguments of a declaration: at the commas that stand in no bracket and no text."""
    parts, depth, quoted, part = [], 0, False, ""
    for sign in text:
        if sign == '"':
            quoted = not quoted
        if not quoted and sign in "(<":
            depth += 1
        if not quoted and sign in ")>":
            depth -= 1
        if sign == "," and depth == 0 and not quoted:
            parts.append(part)
            part = ""
        else:
            part += sign
    return [p.strip() for p in parts + [part] if p.strip()]


def as_word(value, kind):
    """A default as the header has it (kind: the argument's type and name), as a word of a script's line."""
    value = value.strip()
    if value == "NAME_None":
        word = Default("None")
    elif re.fullmatch(r'(?:FString\(|FName\()?(?:TEXT\()?"((?:\\.|[^"\\])*)"\)*', value):
        word = Default('"' + re.search(r'"((?:\\.|[^"\\])*)"', value).group(1) + '"')
    elif re.fullmatch(r"FString\(\)", value):
        word = Default('""')
    elif re.fullmatch(r"[+-]?(?:\d+\.?\d*|\.\d+)[fF]?", value):
        word = Default(value.rstrip("fF").rstrip("."))
        word.whole = not re.match(r"(?:const\s+)?(?:float|double)\b", kind)
    elif value in ("true", "false"):
        word = Default(value)
        word.whole = True
    else:
        word = Default(value)
        word.known = False
    return word


def commands(source=SOURCE):
    """Every Exec function of the game's headers: its name in small letters -> the defaults of its arguments in order (None
    where an argument has no default)."""
    found = {}
    for folder, _, names in os.walk(source):
        for name in names:
            if not name.endswith(".h"):
                continue
            with open(os.path.join(folder, name), encoding="utf-8", errors="replace") as file:
                text = file.read()
            if "UFUNCTION" not in text:
                continue
            for words, command, arguments in DECLARED.findall(text):
                if not re.search(r"\bexec\b", words, re.I):
                    continue
                defaults = []
                for argument in split_arguments(arguments):
                    if "=" not in argument:
                        defaults.append(None)
                        continue
                    kind, value = argument.split("=", 1)
                    defaults.append(as_word(value, kind.strip()))
                found[command.lower()] = defaults
    if not found:
        raise SystemExit(f"fill_defaults: no command found under {source}")
    return found


def left_out(line, known):
    """The defaults of the arguments this line of a script leaves out (none: all are there, or the game says so itself)."""
    head = re.match(r"\s*[0-9.]+\s+", line)
    if not head or line.lstrip().startswith("#"):
        return []
    words = TOKEN.findall(line[head.end():])
    while words and words[0].lower() in RUNS_A_LINE:
        words = words[1:]                # the command of the line it runs
    defaults = known.get(words[0].lower()) if words else None
    if defaults is None:
        return []                        # a console command or a variable: it reads its words itself
    missing = defaults[len(words) - 1:]
    return [] if any(value is None for value in missing) else missing


def filled(line, known):
    """The line with the arguments it leaves out, or the line itself."""
    missing = left_out(line, known)
    if not missing:
        return line
    strange = [value for value in missing if not value.known]
    if strange:
        raise SystemExit(f"fill_defaults: '{line.strip()}' leaves out an argument whose default this tool cannot write: "
                         f"{', '.join(strange)}. Write it out in the script")
    body = line.rstrip("\r\n")
    return body.rstrip() + " " + " ".join(missing) + line[len(body):]


def taken_otherwise(line, known):
    """Does the line leave out an argument that a packaged game takes otherwise than the editor's program? A whole number
    stops the command there; a decimal one is 0, a name none and a text empty."""
    for value in left_out(line, known):
        if value.whole or not value.known:
            return True
        if value not in ("None", '""') and (value.startswith('"') or float(value) != 0.0):
            return True
    return False


def write(script, out, known):
    with open(script, encoding="utf-8", newline="") as file:
        lines = file.readlines()
    as_it_is = any(line.strip() == AS_IT_IS or line.startswith(CAPTURES) for line in lines)
    new = lines if as_it_is else [filled(line, known) for line in lines]
    with open(out, "w", encoding="utf-8", newline="") as file:
        file.writelines(new)
    return sum(1 for a, b in zip(lines, new) if a != b)


def main():
    files = sys.argv[1:]
    if not files or len(files) % 2:
        raise SystemExit(__doc__)
    for out in files[1::2]:
        # (By the file itself: Windows takes a.txt and A.txt for one.)
        if any(os.path.normcase(os.path.abspath(out)) == os.path.normcase(os.path.abspath(script))
               or (os.path.exists(out) and os.path.exists(script) and os.path.samefile(out, script)) for script in files[::2]):
            raise SystemExit(f"fill_defaults: {out} is one of the scripts: the copy must have another name")
    known = commands()
    for script, out in zip(files[::2], files[1::2]):
        print(f"{os.path.basename(script)}: {write(script, out, known)} line(s) with arguments written out, {out}")


if __name__ == "__main__":
    main()
