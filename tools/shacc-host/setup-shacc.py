#!/usr/bin/env python3
"""Install Vita firmware and the Shacc service without interactive prompts."""

import argparse
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
BASE = "http://dus01.psp2.update.playstation.net/update/psp2/image/2022_0209"
# Sony's US 3.74 manifest uses HTTP. Authenticate every file before installation.
PUPS = {
    "pre": ("pre_efd1ef6c1cc2fe92e72e9e783e421237", 128798720,
            "339d1439eb329cfbd1a936f0a1563458e0555ef52975486b2844e24b6049e33e"),
    "firmware": ("rel_f2c7b12fe85496ec88a0391b514d6e3b", 133834240,
                 "6ef6dc8da6db026f28647713e473486d770087a605c52a8d751bfca7478386cf"),
    "font": ("sd_59dcf059d3328fb67be7e51f8aa33418", 56778752,
             "c3c03fc7363dd573d90e5157629bf11551f434b283cc898d9ffc71dd716b791c"),
}


def valid(path, size, digest):
    if not path.is_file() or path.stat().st_size != size:
        return False
    sha = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            sha.update(chunk)
    return sha.hexdigest() == digest


def fetch(cache, name, offline):
    image, size, digest = PUPS[name]
    path = cache / (image + ".PUP")
    if valid(path, size, digest):
        return path
    if offline:
        raise ValueError(f"Missing or corrupt cached PUP: {path}")
    cache.mkdir(parents=True, exist_ok=True)
    print(f"Downloading {name} PUP", flush=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        part = Path(tmp) / "download"
        subprocess.run([
            "curl", "-q", "--fail", "--silent", "--show-error", "--retry", "3",
            "--connect-timeout", "20", "--max-time", "600", "--max-filesize", str(size),
            "--output", str(part), f"{BASE}/{image}/PSP2UPDAT.PUP?dest=us",
        ], check=True)
        if not valid(part, size, digest):
            raise ValueError(f"Size or SHA-256 mismatch for {name} PUP")
        part.replace(path)
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True, help="Dedicated Vita filesystem directory")
    parser.add_argument("--libshacccg", type=Path, required=True)
    parser.add_argument("--host", type=Path, default=HERE / "vita3k-shacc")
    parser.add_argument("--service-vpk", type=Path, default=HERE / "vita3k-shacc-service.vpk")
    parser.add_argument("--cache", type=Path, default=Path.home() / ".cache/vita3k-shacc/pups")
    parser.add_argument("--offline", action="store_true", help="Require a complete verified cache")
    args = parser.parse_args()
    for path in (args.host, args.service_vpk, args.libshacccg):
        if not path.is_file() or not path.stat().st_size:
            parser.error(f"Missing or empty file: {path}")
    root = args.root.resolve()
    config = root / "shacc.conf"
    command = [args.host.resolve(), "--config", config, "--setup", "--root", root,
               "--service-vpk", args.service_vpk.resolve(), "--libshacccg", args.libshacccg.resolve()]
    for name in PUPS:
        command.extend([f"--{name}-pup", fetch(args.cache.resolve(), name, args.offline)])
    subprocess.run(command, stdin=subprocess.DEVNULL, check=True)
    print(f"Config written to {config}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        sys.exit(f"Setup failed: {error}")
