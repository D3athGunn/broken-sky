"""Independent reference for the service name tests."""
from accounts.names import DENY as deny
from accounts.names import DENY_LONG as deny_long


def lev1(a, b):
    """True when a and b are equal or one edit apart."""
    if a == b: return True
    la, lb = len(a), len(b)
    if abs(la - lb) > 1: return False
    if la == lb: return sum(x != y for x, y in zip(a, b)) == 1
    if la > lb: a, b, la, lb = b, a, lb, la
    i = j = diff = 0
    while i < la and j < lb:
        if a[i] == b[j]: i += 1; j += 1
        else:
            diff += 1; j += 1
            if diff > 1: return False
    return True


def deny_hit(word):
    w = word.lower().replace("'s", "").replace("'", "")
    if len(w) < 4: return None
    if w in deny: return w
    if len(w) >= 5:
        for d in deny_long:
            if abs(len(d) - len(w)) <= 1 and lev1(w, d): return d
    return None


PLAIN_OK = {"spire", "horse"}
