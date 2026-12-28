"""Fail closed when the private compiler allocator receipt is incomplete."""

import unittest

from smoke import check_private_allocator


class PrivateAllocatorReceiptTests(unittest.TestCase):
    log = (
        "Shacc allocator=private-mspace backing=16777216 capacity=16777088 guard=64 "
        "over_capacity_rejected=1 small_roundtrip=1\n"
        "Shacc allocator-final allocations=42 frees=42 failures=0 range_failures=0 "
        "largest_request=65540 guards_ok=1\n"
    )

    def test_valid(self):
        check_private_allocator(self.log, 16777216)

    def test_missing_or_duplicate(self):
        for log in ("", self.log.splitlines()[0], self.log.splitlines()[1], self.log * 2):
            with self.subTest(log=log), self.assertRaises(RuntimeError):
                check_private_allocator(log, 16777216)

    def test_bad_capacity_selftest_or_cleanup(self):
        replacements = (
            ("backing=16777216", "backing=33554432"),
            ("capacity=16777088", "capacity=16777216"),
            ("guard=64", "guard=0"),
            ("over_capacity_rejected=1", "over_capacity_rejected=0"),
            ("small_roundtrip=1", "small_roundtrip=0"),
            ("allocations=42", "allocations=0"),
            ("frees=42", "frees=41"),
            (" failures=0", " failures=1"),
            ("range_failures=0", "range_failures=1"),
            ("largest_request=65540", "largest_request=0"),
            ("largest_request=65540", "largest_request=16777216"),
            ("guards_ok=1", "guards_ok=0"),
        )
        for old, new in replacements:
            with self.subTest(new=new), self.assertRaises(RuntimeError):
                check_private_allocator(self.log.replace(old, new), 16777216)


if __name__ == "__main__":
    unittest.main()
