#!/usr/bin/env python3
"""Exercise both Shacc profiles, deterministic output, and diagnostics."""

import argparse
import hashlib
import pathlib
import re
import subprocess
import sys
import tempfile


def run(command: list[str], expected: int = 0) -> subprocess.CompletedProcess[str]:
    result = subprocess.run(command, text=True, capture_output=True)
    if result.returncode != expected:
        print(result.stdout, end="")
        print(result.stderr, end="", file=sys.stderr)
        raise RuntimeError(
            f"expected exit {expected}, got {result.returncode}: {' '.join(command)}"
        )
    return result


def digest(path: pathlib.Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_private_allocator(log: str, backing_bytes: int) -> None:
    starts = re.findall(
        r"Shacc allocator=private-mspace backing=(\d+) capacity=(\d+) guard=(\d+) "
        r"over_capacity_rejected=(\d+) small_roundtrip=(\d+)\b", log)
    ends = re.findall(
        r"Shacc allocator-final allocations=(\d+) frees=(\d+) failures=(\d+) "
        r"range_failures=(\d+) largest_request=(\d+) guards_ok=(\d+)\b", log)
    if len(starts) != 1 or len(ends) != 1:
        raise RuntimeError("missing or duplicate private allocator receipt")
    start = tuple(map(int, starts[0]))
    allocations, frees, failures, range_failures, largest, guards = map(int, ends[0])
    if start != (backing_bytes, backing_bytes - 128, 64, 1, 1):
        raise RuntimeError(f"unexpected private allocator capacity/self-test: {start}")
    if (allocations == 0 or allocations != frees or failures != 0 or
            range_failures != 0 or not 0 < largest <= backing_bytes - 128 or guards != 1):
        raise RuntimeError(f"failed private allocator final receipt: {ends[0]}")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", required=True, type=pathlib.Path)
    parser.add_argument("--config", required=True, type=pathlib.Path)
    parser.add_argument("--private-arena-bytes", type=int,
                        help="Require successful bounded-mspace receipts on every request")
    arguments = parser.parse_args()
    fixtures = pathlib.Path(__file__).resolve().parent

    with tempfile.TemporaryDirectory(prefix="vita3k-shacc-smoke-") as temporary:
        output = pathlib.Path(temporary)
        common = [str(arguments.compiler), "--config", str(arguments.config)]
        first = output / "smoke-v-1.gxp"
        second = output / "smoke-v-2.gxp"
        fragment = output / "smoke-f.gxp"
        results = []

        for destination in (first, second):
            results.append(run(common + [
                "-profile", "sce_vp_psp2", "-entry", "main", "-O1",
                "-o", str(destination), str(fixtures / "smoke_v.cg"),
            ]))
        if first.read_bytes() != second.read_bytes():
            raise RuntimeError("identical vertex compilations produced different GXPs")

        results.append(run(common + [
            "-profile", "sce_fp_psp2", "-entry", "main", "-O1",
            "-o", str(fragment), str(fixtures / "smoke_f.cg"),
        ]))
        invalid = run(common + [
            "-profile", "sce_vp_psp2", "-entry", "main", "-O1",
            "-o", str(output / "invalid.gxp"), str(fixtures / "invalid.cg"),
        ], expected=1)
        if "error" not in invalid.stderr.lower():
            raise RuntimeError("invalid source failed without a compiler diagnostic")
        results.append(invalid)
        if arguments.private_arena_bytes is not None:
            for result in results:
                check_private_allocator(result.stdout + result.stderr,
                                        arguments.private_arena_bytes)
            print(f"private allocator: {len(results)} checked requests, "
                  f"backing={arguments.private_arena_bytes}, balanced, guards intact")

        print(f"vertex sha256={digest(first)} bytes={first.stat().st_size}")
        print(f"fragment sha256={digest(fragment)} bytes={fragment.stat().st_size}")
        print("invalid-source diagnostics: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
