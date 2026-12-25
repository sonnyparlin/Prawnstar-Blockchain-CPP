#!/usr/bin/env python3
"""Independent Python/OpenSSL loopback block, API containment and restart."""
from contextlib import contextmanager
from pathlib import Path
import hashlib
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
from init_devnet import initialize


def local_port():
    with socket.socket() as listener:
        listener.bind(("127.0.0.1", 0))
        return listener.getsockname()[1]


def query(url, path):
    with urllib.request.urlopen(url + path, timeout=2) as response:
        return json.load(response)


def digest(value):
    return hashlib.sha256(value).hexdigest()


def encode(*fields):
    pieces = []
    for value in fields:
        raw = value if isinstance(value, bytes) else str(value).encode("utf-8")
        pieces.append(str(len(raw)).encode("ascii") + b":" + raw)
    return b"".join(pieces)


def identity(key):
    pem = subprocess.check_output(["openssl", "pkey", "-in", str(key), "-pubout"], timeout=5)
    der = subprocess.check_output(["openssl", "pkey", "-in", str(key), "-pubout", "-outform", "DER"], timeout=5)
    # Generated secp256k1 fixtures use the 65-byte uncompressed SEC1 point.
    assert der[-65] == 4
    return "pv1" + digest(der[-65:]), pem.decode("ascii")


def sign(key, payload):
    return subprocess.check_output(["openssl", "dgst", "-sha256", "-sign", str(key)],
                                   input=payload, timeout=5).hex()


@contextmanager
def running_node(temp, env):
    port, api = local_port(), local_port()
    while api == port:
        api = local_port()
    log = Path(temp) / "node.log"
    with log.open("w") as output:
        node = subprocess.Popen([sys.argv[1], "127.0.0.1", str(port), str(api)],
                                env=env, cwd=temp, stdout=output, stderr=subprocess.STDOUT)
        try:
            url = f"http://127.0.0.1:{api}"
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                if node.poll() is not None:
                    raise RuntimeError("node exited during startup")
                try:
                    query(url, "/ledger")
                    with socket.create_connection(("127.0.0.1", port), timeout=1):
                        pass
                    break
                except (OSError, urllib.error.URLError):
                    time.sleep(0.1)
            else:
                raise RuntimeError("node did not start")
            yield url, port
        finally:
            node.terminate()
            try:
                node.wait(timeout=3)
            except subprocess.TimeoutExpired:
                node.kill()
                node.wait()
            print(log.read_text(encoding="utf-8", errors="replace"))


def send_block(port, block):
    raw = json.dumps({"Message": {"Type": "BLOCK", "data": json.dumps(block)}}).encode("utf-8")
    with socket.create_connection(("127.0.0.1", port), timeout=2) as connection:
        connection.sendall(f"{len(raw):020d}".encode("ascii") + raw)


with tempfile.TemporaryDirectory(prefix="prawnstar-node-") as temp:
    devdir = initialize(Path(temp) / "keys")
    journal = Path(temp) / "journal"
    journal.mkdir(mode=0o700)
    env = {**os.environ, "PRAWNSTAR_DEVNET_DIR": str(devdir),
           "PRAWNSTAR_DEVNET_DATA_DIR": str(journal)}
    faucet_key = devdir / "exchange.pem"
    proposer_key = devdir / "genesisNode.pem"
    faucet, pem = identity(faucet_key)
    proposer, _ = identity(proposer_key)
    recipient, _ = identity(devdir / "alice.pem")

    with running_node(temp, env) as (url, port):
        initial = query(url, "/ledger")
        assert initial["developmentOnly"] is True and initial["persistent"] is True
        assert initial["storageHealthy"] is True and initial["supply"] == "1000000"
        assert initial["fee"] == "1" and initial["height"] == "0"
        wallet = query(url, "/nodewallet")
        assert wallet["amount"] == "0" and wallet["nonce"] == "0"
        assert wallet["unit"] == "atomic" and wallet["stakingEnabled"] is False
        request = urllib.request.Request(url + "/transact", data=b"{}", method="POST")
        try:
            urllib.request.urlopen(request, timeout=2)
        except urllib.error.HTTPError as error:
            assert error.code == 410, error.code
        else:
            raise RuntimeError("unsigned signing endpoint unexpectedly accepted request")

        chain = initial["chainId"]
        expected_chain = digest(encode("prawnstar-devnet-genesis-v2", proposer, 1, 100, 1, faucet, 1000000))
        assert chain == expected_chain
        genesis = query(url, "/blockchain")["blocks"][0]
        intent = encode("prawnstar-devnet-transaction-v2", chain, "TRANSFER",
                        faucet, pem, recipient, 10, 1, 1, 1)
        tx = {"chainId": chain, "type": "TRANSFER", "senderAddress": faucet,
              "senderPublicKey": pem, "receiverAddress": recipient, "amount": "10",
              "fee": "1", "nonce": "1", "timestamp": "1", "id": digest(intent),
              "signature": sign(faucet_key, intent)}
        accounts = {faucet: (999989, 1), recipient: (10, 0), proposer: (1, 0)}
        state_fields = ["prawnstar-devnet-state-v2", chain, 1000000, len(accounts)]
        for address, (balance, nonce) in sorted(accounts.items()):
            state_fields.extend((address, balance, nonce))
        root = digest(encode(*state_fields))
        header = encode("prawnstar-devnet-block-v2", chain, genesis["hash"], proposer,
                        root, 1, 1, 1, intent, tx["id"], tx["signature"])
        block = {"chainId": chain, "lastHash": genesis["hash"], "hash": digest(header),
                 "forgerAddress": proposer, "stateRoot": root, "timestamp": "1",
                 "blockCount": "1", "signature": sign(proposer_key, header), "transactions": [tx]}
        send_block(port, block)
        deadline = time.monotonic() + 5
        while time.monotonic() < deadline:
            committed = query(url, "/ledger")
            if committed["height"] == "1":
                break
            time.sleep(0.1)
        else:
            raise RuntimeError("signed independent block was not committed")
        assert committed["stateRoot"] == root
        assert query(url, "/wallet/" + recipient)["amount"] == "10"
        assert query(url, "/wallet/" + faucet)["nonce"] == "1"
        assert query(url, "/tx/" + tx["id"]) == tx
        assert (journal / "block-00000000000000000001.json").is_file()

    with running_node(temp, env) as (url, port):
        restored = query(url, "/ledger")
        assert restored["height"] == "1" and restored["stateRoot"] == root
        assert query(url, "/wallet/" + recipient)["amount"] == "10"
        assert query(url, "/wallet/" + faucet)["amount"] == "999989"
        send_block(port, block)  # replay cannot advance state
        time.sleep(0.15)
        assert query(url, "/ledger")["height"] == "1"
    print("Independent signed block accepted, exact state verified, restart replay verified, unsigned signing endpoint disabled")
