"""A hero's name: its rules, its key, and the repository's denylist (server/README.md, "The name").

- Allowed: 3 to 12 letters, all of one alphabet (Latin, accented Latin letters too, or Cyrillic), no digits, spaces
  or marks. The service sets the capitals: the first letter a capital, the rest small.
- The key: two names that look the same on the screen have the same key. Accents are taken off, then every letter is
  mapped by lookalikes.json (the first letter as the capital it is drawn as, the others as small letters), then the
  small letters' look-alike pairs ("rn" and "m") are folded. Unique on a realm is unique by key.
- The denylist: accounts/denylist.txt, read with the same rule as tests/reference_names.py (a name equal to an entry, or
  one letter from an entry of five letters or more, is refused; the words the reference allows, pass here too).
"""
import json
import os
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
DENYLIST = os.path.join(HERE, "denylist.txt")

SHORTEST = 3
LONGEST = 12

# English words that sit one letter from a denylist entry and that tests/reference_names.py lets pass (its PLAIN_OK).
PLAIN_OK = {"spire", "horse"}

with open(os.path.join(HERE, "lookalikes.json"), encoding="utf-8") as _f:
    _TABLE = json.load(_f)
CAPITAL = _TABLE["capital"]
SMALL = _TABLE["small"]
SEQUENCES = [tuple(p) for p in _TABLE["sequences"]]


def _bare(c):
    """The letter with its accents taken off."""
    return "".join(x for x in unicodedata.normalize("NFD", c) if not unicodedata.combining(x))


def alphabet(c):
    """'latin' or 'cyrillic' for a letter a name may hold; None for anything else."""
    if len(c) != 1 or not c.isalpha() or len(c.upper()) != 1 or len(c.lower()) != 1:
        return None
    bare = _bare(c)
    if len(bare) == 1 and bare.isascii():
        return "latin"
    if len(bare) == 1 and 0x0400 <= ord(bare) <= 0x045F:
        return "cyrillic"
    return None


def drawn(name):
    """The name as the game draws it: the first letter a capital, the rest small."""
    name = unicodedata.normalize("NFC", name)
    return name[:1].upper() + name[1:].lower()


def key(name):
    """The key of a name: two names that look the same have the same key."""
    name = drawn(name)
    if not name:
        return ""
    first = _bare(name[0])
    first = CAPITAL.get(first, first.lower())
    rest = "".join(SMALL.get(b, b) for b in (_bare(c).lower() for c in name[1:]))
    for pair, one in SEQUENCES:
        rest = rest.replace(pair, one)
    return first + rest


# ------------------------------------------------------------------------------------------------- the denylist
def _lev1(a, b):
    """True when a and b are equal or one edit apart (tests/reference_names.py's lev1)."""
    if a == b:
        return True
    la, lb = len(a), len(b)
    if abs(la - lb) > 1:
        return False
    if la == lb:
        return sum(x != y for x, y in zip(a, b)) == 1
    if la > lb:
        a, b, la, lb = b, a, lb, la
    i = j = diff = 0
    while i < la and j < lb:
        if a[i] == b[j]:
            i += 1
            j += 1
        else:
            diff += 1
            j += 1
            if diff > 1:
                return False
    return True


def load_denylist(path=DENYLIST):
    deny = set()
    with open(path, encoding="utf-8") as f:
        for raw in f:
            s = raw.strip()
            if not s or s.startswith("#"):
                continue
            if s.startswith("!"):
                deny.add(s[1:].split()[0].lower())
            else:
                deny.update(s.split())
    return deny


DENY = load_denylist()
DENY_LONG = [d for d in DENY if len(d) >= 5]


def deny_hit(word):
    """The denylist entry a word matches or sits one letter from (tests/reference_names.py's deny_hit), or None."""
    w = word.lower().replace("'s", "").replace("'", "")
    if len(w) < 4:
        return None
    if w in DENY:
        return w
    if len(w) >= 5:
        for d in DENY_LONG:
            if abs(len(d) - len(w)) <= 1 and _lev1(w, d):
                return d
    return None


def refused(name):
    """The denylist entry that refuses a name (as it is drawn, and as its key), or None."""
    plain = drawn(name).lower()
    if plain in PLAIN_OK:
        return None
    return deny_hit(plain) or deny_hit(key(name))


# ------------------------------------------------------------------------------------------------- the rules
def check(raw):
    """(drawn name, key, None) for a name that keeps the rules, else (None, None, the refusal's code)."""
    if not isinstance(raw, str):
        return None, None, "name_letters"
    if len(raw) > 4 * LONGEST:
        return None, None, "name_long"
    name = unicodedata.normalize("NFC", raw)
    if not name:
        return None, None, "name_short"
    kinds = {alphabet(c) for c in name}
    if None in kinds or len(kinds) != 1:
        return None, None, "name_letters"
    if len(name) < SHORTEST:
        return None, None, "name_short"
    if len(name) > LONGEST:
        return None, None, "name_long"
    if refused(name):
        return None, None, "name_refused"
    return drawn(name), key(name), None
