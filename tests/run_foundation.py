#!/usr/bin/env python3
from pathlib import Path
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from init_devnet import initialize

with tempfile.TemporaryDirectory(prefix="prawnstar-foundation-") as temp:
    devdir = initialize(Path(temp) / "keys")
    env = {**os.environ, "PRAWNSTAR_DEVNET_DIR": str(devdir)}
    env.pop("PRAWNSTAR_DEVNET_DATA_DIR", None)  # never reuse an external journal in tests
    subprocess.run([sys.argv[1]], env=env, cwd=temp, check=True, timeout=60)
