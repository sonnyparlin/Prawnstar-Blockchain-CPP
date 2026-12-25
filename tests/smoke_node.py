#!/usr/bin/env python3
"""Start a disposable local node and verify read-only HTTP containment."""
from pathlib import Path
import os
import json
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
import socket

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from init_devnet import initialize


def local_port():
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        return listener.getsockname()[1]


with tempfile.TemporaryDirectory(prefix="prawnstar-node-") as temp:
    devdir = initialize(Path(temp) / "keys")
    env = {**os.environ, "PRAWNSTAR_DEVNET_DIR": str(devdir)}
    port, api = local_port(), local_port()
    while api == port:
        api = local_port()
    # Test a master instance; no remote connection and no transaction submission.
    log = Path(temp) / "node.log"
    with log.open("w") as output:
        node = subprocess.Popen([sys.argv[1], "127.0.0.1", str(port), str(api)],
                                env=env, cwd=temp, stdout=output, stderr=subprocess.STDOUT)
        try:
            url = f"http://127.0.0.1:{api}"
            deadline = time.monotonic() + 12
            while time.monotonic() < deadline:
                if node.poll() is not None:
                    raise RuntimeError("node exited during startup")
                try:
                    with urllib.request.urlopen(url + "/info", timeout=1) as response:
                        assert response.status == 200
                    break
                except (OSError, urllib.error.URLError):
                    time.sleep(0.2)
            else:
                raise RuntimeError("node did not start")
            with urllib.request.urlopen(url + "/ledger", timeout=2) as response:
                ledger = json.load(response)
                assert ledger["developmentOnly"] is True
                assert ledger["supply"] == "1000000" and ledger["fee"] == "1"
                assert ledger["height"] == "0" and len(ledger["stateRoot"]) == 64
            with urllib.request.urlopen(url + "/nodewallet", timeout=2) as response:
                wallet = json.load(response)
                assert wallet["amount"] == "0" and wallet["nonce"] == "0"
                assert wallet["unit"] == "atomic" and wallet["stakingEnabled"] is False
            request = urllib.request.Request(url + "/transact", data=b"{}", method="POST")
            try:
                urllib.request.urlopen(request, timeout=2)
            except urllib.error.HTTPError as error:
                assert error.code == 410, error.code
            else:
                raise RuntimeError("unsigned signing endpoint unexpectedly accepted request")
            print("Loopback API started; legacy signing endpoint returned 410")
        finally:
            node.terminate()
            try:
                node.wait(timeout=4)
            except subprocess.TimeoutExpired:
                node.kill()
                node.wait()
            print(log.read_text(encoding="utf-8", errors="replace"))
