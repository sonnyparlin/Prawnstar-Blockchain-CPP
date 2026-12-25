"""Read the current local node's development balance without hardcoded keys."""
import json
from urllib.request import urlopen

with urlopen("http://127.0.0.1:8001/nodewallet", timeout=3) as response:
    wallet = json.load(response)
    print("Development wallet balance:", wallet["amount"])
