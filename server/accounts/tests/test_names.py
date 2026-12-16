"""The name's rules, its key and the denylist, with no database (proof 1's letters; server/README.md)."""
import json
import os
import unittest

from accounts import names

from tests import reference_names as reference


class Rules(unittest.TestCase):
    def code(self, raw):
        return names.check(raw)[2]

    def test_capitals_are_the_services(self):
        self.assertEqual(names.check("bRONWEN")[0], "Bronwen")
        self.assertEqual(names.check("ÉLODIE")[0], "Élodie")

    def test_length(self):
        self.assertEqual(self.code(""), "name_short")
        self.assertEqual(self.code("Ab"), "name_short")
        self.assertIsNone(self.code("Abe"))
        self.assertIsNone(self.code("Abcdefghijkl"))
        self.assertEqual(self.code("Abcdefghijklm"), "name_long")
        self.assertEqual(self.code("A" * 500), "name_long")

    def test_letters(self):
        for bad in ("Bron wen", "Bron9", "Bron-wen", "Bron'wen", "Bron_wen", "Bronwen!", "\u674e\u5c0f\u9f8d",
                    "Brońweń́", "Br\u043enwen", "\u0412ronwen", "Bro​nwen", None, 5):
            self.assertEqual(self.code(bad), "name_letters", repr(bad))
        for good in ("Bronwen", "Élodie", "José", "Naïa", "\u0411\u0440\u043e\u043d\u044f"):
            self.assertIsNone(self.code(good), good)

    def test_denylist(self):
        self.assertEqual(self.code("Thrall"), "name_refused")
        self.assertEqual(self.code("ARTHAS"), "name_refused")
        self.assertEqual(self.code("Arthaz"), "name_refused")          # one letter from an entry of 5 or more
        self.assertEqual(self.code("Thr\u0430ll"), "name_letters")       # a Cyrillic a in a Latin name
        self.assertEqual(self.code("Ilidan"), "name_refused")          # one letter short of an entry
        self.assertIsNone(self.code("Horse"))                         # check.py lets the plain word pass
        self.assertIsNone(self.code("Bronwen"))

    def test_denylist_reads_the_file(self):
        self.assertTrue(os.path.exists(names.DENYLIST))
        self.assertGreater(len(names.DENY), 100)
        self.assertIn("thrall", names.DENY)


class Key(unittest.TestCase):
    def same(self, a, b):
        self.assertEqual(names.key(a), names.key(b), f"{a!r} and {b!r} look the same")

    def differ(self, a, b):
        self.assertNotEqual(names.key(a), names.key(b), f"{a!r} and {b!r} do not look the same")

    def test_capitals(self):
        self.same("taken", "TAKEN")
        self.same("Taken", "tAKEN")

    def test_accents(self):
        self.same("Zoë", "Zoe")
        self.same("Élodie", "Elodie")
        self.same("\u0401\u043b\u043a\u0430", "\u0415\u043b\u043a\u0430")

    def test_every_capital_pair(self):
        table = names.CAPITAL
        self.assertTrue(table)
        for letter, latin in table.items():
            with self.subTest(letter=letter):
                self.same(letter + "oo", latin.upper() + "oo")

    def test_every_small_pair(self):
        table = names.SMALL
        self.assertTrue(table)
        for letter, latin in table.items():
            with self.subTest(letter=letter):
                self.same("B" + letter + "b", "B" + latin + "b")

    def test_every_sequence(self):
        for pair, one in names.SEQUENCES:
            with self.subTest(pair=pair):
                self.same("A" + pair + "a", "A" + one + "a")
        self.same("Arnold", "Amold")
        self.differ("Rna", "Ma")       # the first letter is drawn as a capital: R and n are not M

    def test_whole_names_across_alphabets(self):
        self.same("\u0421\u043e\u0440\u0435\u0445", "Copex")        # every letter Cyrillic
        self.same("\u0410\u0441\u0435", "Ace")
        self.same("\u0412\u0435\u0435", "Bee")                       # a capital ve is drawn as B
        self.differ("Ab\u0432", "Abb")                               # a small ve is not b

    def test_different_names_differ(self):
        self.differ("Bronwen", "Bronwyn")
        self.differ("Ilan", "Llan")


class LooksTable(unittest.TestCase):
    def test_table_maps_to_latin_small_letters(self):
        with open(os.path.join(os.path.dirname(names.__file__), "lookalikes.json"), encoding="utf-8") as f:
            t = json.load(f)
        for part in ("capital", "small"):
            for letter, latin in t[part].items():
                self.assertEqual(names.alphabet(letter), "cyrillic", letter)
                self.assertTrue(len(latin) == 1 and "a" <= latin <= "z", latin)


class SameAsTheNamesChecker(unittest.TestCase):
    """The service refuses exactly what tests/reference_names.py's deny_hit refuses, by check.py's own code."""

    def test_deny_hit_agrees(self):
        self.assertEqual(reference.PLAIN_OK, names.PLAIN_OK)
        words = set(names.DENY)
        for d in sorted(names.DENY):
            words.add(d[1:])
            words.add(d + "a")
            words.add(d[:-1] + ("x" if d[-1] != "x" else "y"))
        with open(os.path.join(names.REPO, "game", "Content", "BrokenSky", "Data", "names.json"), encoding="utf-8") as f:
            data = json.load(f)
        for sexes in data["ai_player"].values():
            for lst in sexes.values():
                words.update(w for n in lst for w in n.split())
        words.update(n["name"].split()[0] for n in data["npc"])
        for w in sorted(words):
            with self.subTest(word=w):
                self.assertEqual(names.deny_hit(w), reference.deny_hit(w))


if __name__ == "__main__":
    unittest.main()
