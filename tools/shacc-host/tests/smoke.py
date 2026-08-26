#!/usr/bin/env python3
"""Exercise both Shacc profiles, deterministic output, and diagnostics."""

import argparse
import hashlib
import pathlib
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


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--compiler", required=True, type=pathlib.Path)
    parser.add_argument("--config", required=True, type=pathlib.Path)
    arguments = parser.parse_args()
    fixtures = pathlib.Path(__file__).resolve().parent

    with tempfile.TemporaryDirectory(prefix="vita3k-shacc-smoke-") as temporary:
        output = pathlib.Path(temporary)
        common = [str(arguments.compiler), "--config", str(arguments.config)]
        first = output / "smoke-v-1.gxp"
        second = output / "smoke-v-2.gxp"
        fragment = output / "smoke-f.gxp"

        for destination in (first, second):
            run(common + [
                "-profile", "sce_vp_psp2", "-entry", "main", "-O1",
                "-o", str(destination), str(fixtures / "smoke_v.cg"),
            ])
        if first.read_bytes() != second.read_bytes():
            raise RuntimeError("identical vertex compilations produced different GXPs")

        run(common + [
            "-profile", "sce_fp_psp2", "-entry", "main", "-O1",
            "-o", str(fragment), str(fixtures / "smoke_f.cg"),
        ])
        invalid = run(common + [
            "-profile", "sce_vp_psp2", "-entry", "main", "-O1",
            "-o", str(output / "invalid.gxp"), str(fixtures / "invalid.cg"),
        ], expected=1)
        if "error" not in invalid.stderr.lower():
            raise RuntimeError("invalid source failed without a compiler diagnostic")

        print(f"vertex sha256={digest(first)} bytes={first.stat().st_size}")
        print(f"fragment sha256={digest(fragment)} bytes={fragment.stat().st_size}")
        print("invalid-source diagnostics: ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
