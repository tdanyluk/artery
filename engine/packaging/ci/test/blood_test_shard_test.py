import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from blood_test_shard import plan, shard_index, verify


def receipt(*names, listing=False, excluded=()):
    return {
        "choices": [{"name": name} for name in names],
        "exclusions": [{"name": name} for name in excluded],
        "listing": listing,
        "ok": True,
        "exit_code": 0,
        "listed": len(names) if listing else 0,
        "picked": len(names),
        "executed": 0 if listing else len(names),
        "passed": 0 if listing else len(names),
        "cached": 0,
        "failed": 0,
        "refused": 0,
        "skipped": len(excluded),
    }


class ShardTest(unittest.TestCase):
    def test_partition_is_deterministic_and_complete(self):
        rows = [{"file": "pkg/dom/suite.blood", "name": name} for name in ["B", "B with spaces", "-B"]]
        rows += [{"file": "pkg/app/suite.blood", "name": name} for name in ["a2", "a1"]]
        expected = [["a1"], ["a2"], ["-B", "B", "B with spaces"]]
        self.assertEqual(plan(rows, 2, 1), expected)
        self.assertEqual(plan(list(reversed(rows)), 2, 1), expected)

    def test_splits_heavy_and_light_pools_independently(self):
        rows = [{"file": "pkg/paint/suite.blood", "name": f"paint{i}"} for i in range(5)]
        rows += [{"file": "pkg/css/suite.blood", "name": f"css{i}"} for i in range(9)]
        self.assertEqual(
            plan(rows, 2, 1),
            [["paint0", "paint1"], ["paint2", "paint3", "paint4"], [f"css{i}" for i in range(9)]],
        )

    def test_rejects_empty_or_ambiguous_plan(self):
        with self.assertRaises(ValueError):
            plan([], 1, 1)
        with self.assertRaises(ValueError):
            plan([{"file": path, "name": "same"} for path in ["pkg/app/a.blood", "b"]], 1, 1)

    def test_shard_cannot_cross_pool_boundary(self):
        self.assertEqual(shard_index("heavy-5", 5, 2), 4)
        self.assertEqual(shard_index("light-1", 5, 2), 5)
        for label in ["heavy-6", "light-3", "heavy-0", "bogus-1"]:
            with self.subTest(label=label), self.assertRaises(ValueError):
                shard_index(label, 5, 2)

    def test_inventory_accepts_platform_exclusion(self):
        verify(receipt("a", listing=True, excluded=("b",)), ["a", "b"], listing=True)

    def test_inventory_rejects_omitted_tests(self):
        with self.assertRaisesRegex(ValueError, "extra"):
            verify(receipt("a", "b", listing=True), ["a"], listing=True)

    def test_run_rejects_wrong_selection_or_incomplete_execution(self):
        with self.assertRaisesRegex(ValueError, "selection mismatch"):
            verify(receipt("a", "a"), ["a", "b"], listing=False)
        for key, value in [("passed", 0), ("cached", 1), ("refused", 1)]:
            with self.subTest(key=key), self.assertRaisesRegex(ValueError, "complete"):
                verify(receipt("a") | {key: value}, ["a"], listing=False)


if __name__ == "__main__":
    unittest.main()
