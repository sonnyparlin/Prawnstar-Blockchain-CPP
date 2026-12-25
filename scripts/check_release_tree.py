#!/usr/bin/env python3
"""Reject tracked PEM private keys and committed development fixture directories."""
import re
from pathlib import Path
import subprocess

tracked = subprocess.check_output(["git", "ls-files", "-z"]).split(b"\0")
# Split the marker literal so this detector cannot detect its own source.
private_header = re.compile(rb"-----BEGIN " + rb"(?:(?:EC|RSA|DSA|ENCRYPTED|OPENSSH) )?PRIVATE KEY-----")
offenders = []
for raw in tracked:
    if not raw:
        continue
    path = Path(raw.decode("utf-8", errors="surrogateescape"))
    if path.suffix.lower() in {".pem", ".key"} or ".prawnstar-devnet" in path.parts:
        offenders.append(str(path))
        continue
    # Skip generated documentation/assets; checked-in source/configs are still scanned.
    if path.is_file() and path.stat().st_size <= 4_000_000:
        if private_header.search(path.read_bytes()):
            offenders.append(str(path))
if offenders:
    raise SystemExit("Tracked key material or fixture directory: " + ", ".join(offenders))
print("Tracked tree contains no PEM key files or detected private-key markers.")
