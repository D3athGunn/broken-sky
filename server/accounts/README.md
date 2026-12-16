# Accounts

See the [local server instructions](../README.md) for setup, isolated tests, ports and backups.
Run the tests from the repository root with `python server/accounts/run.py test`.

The server reads races, classes and sample names from [the game data](../../game/Content/BrokenSky/Data).
The [name rules](accounts/names.py) use the [denylist](accounts/denylist.txt) and a
[character equivalence table](accounts/lookalikes.json). The [name tests](tests/test_names.py)
compare them against a separate implementation and run without PostgreSQL.

To run just the name tests, change to this directory and run `python -m unittest tests.test_names`.
