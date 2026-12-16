"""The update script closes admission under the same locks as enter, ticket, save and leave."""


def drain(c, realms, closed):
    with c.transaction():
        rows = c.execute("SELECT id FROM realms WHERE id=ANY(%s) ORDER BY id FOR UPDATE", (realms,)).fetchall()
        if {row[0] for row in rows} != set(realms):
            raise RuntimeError("missing realm, no change made")
        c.execute("UPDATE realms SET draining=%s WHERE id=ANY(%s)", (closed, realms))
        if closed:
            # Already used tickets stay available for the realm to recover a lost answer.
            c.execute("DELETE FROM tickets WHERE realm=ANY(%s) AND used IS NULL", (realms,))


def occupied(c, realms):
    # Even a realm that missed a beat must finish writing its heroes.
    return c.execute("SELECT count(*) FROM heroes WHERE online_realm=ANY(%s)", (realms,)).fetchone()[0]


def live(c, realms):
    return dict(c.execute("SELECT id,instance FROM realms WHERE id=ANY(%s) AND instance<>'' "
                          "AND last_beat > clock_timestamp() - interval '15 seconds'", (realms,)).fetchall())
