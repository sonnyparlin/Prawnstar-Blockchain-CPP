#!/usr/bin/env python3
"""Generate disposable local fixtures; never write over existing keys."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess

KEYS = ("genesisNode.pem", "node2Wallet.pem", "exchange.pem", "alice.pem", "bob.pem")
MARKER = "prawnstar-disposable-devnet-v1\n"


def initialize(target: Path) -> Path:
    if not shutil.which("openssl"):
        raise RuntimeError("OpenSSL 3 command-line utility is required")
    target = target.absolute()
    # mkdir fails if this directory already exists, including symlinks.
    target.mkdir(mode=0o700)
    try:
        for name in KEYS:
            fd = os.open(target / name, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            with os.fdopen(fd, "wb") as output:
                subprocess.run(
                    ["openssl", "genpkey", "-algorithm", "EC",
                     "-pkeyopt", "ec_paramgen_curve:secp256k1"],
                    stdout=output, check=True, timeout=15,
                )
        (target / "config.json").write_text(json.dumps({
            "master_server_ip": "127.0.0.1", "master_server_port": "10001"
        }, indent=2) + "\n", encoding="utf-8")
        (target / ".prawnstar-disposable").write_text(MARKER, encoding="utf-8")
    except BaseException:
        # Only remove the newly created directory from this invocation.
        shutil.rmtree(target)
        raise
    return target


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dir", type=Path, default=Path(".prawnstar-devnet"))
    args = parser.parse_args()
    location = initialize(args.dir)
    print("Disposable development fixtures generated (do not use with real funds):")
    print(location)
    print("Set PRAWNSTAR_DEVNET_DIR to that directory before running the node.")


if __name__ == "__main__":
    main()
