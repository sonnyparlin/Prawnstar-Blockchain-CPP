# Development ledger protocol v2

Status: implemented for isolated loopback experiments, not a mainnet protocol.
No token name/ticker, coin decimal scale, monetary policy, staking parameters,
validator policy or historical balance migration has been approved. This is a
fresh synthetic chain; v1 signatures, transactions and blocks are not accepted.

## State and genesis

Addresses are `pv1` followed by 64 lowercase hexadecimal digits: SHA-256 of the
uncompressed SEC1 secp256k1 public key point. A state consists of a sorted
address map of (unsigned 64-bit atomic balance, unsigned 64-bit last committed
nonce). Unknown addresses read as (0,0). Receiving funds creates an account.
The initial node fixture credits only the disposable exchange wallet with
1,000,000 **test atomic units**. No issuance, burn, staking or rewards exist
after genesis. The development fee is exactly 1 test atomic unit, paid by the
sender in addition to the receiver's full amount and credited to the single
development proposer. These values are not tokenomics.

All signing and state commitments use the same length-prefixed encoding. A
field is the ASCII decimal length of the following byte string (no leading
zeroes), a colon, then exactly that string, no separator afterward. An integer
is a field containing its unsigned ASCII decimal representation. Text bytes
are the raw UTF-8/ASCII bytes. Hashes are lowercase SHA-256 hex over the complete
encoded sequence, including the domain field.

- Chain ID fields: `prawnstar-devnet-genesis-v2`, authorized proposer address,
  exact fee, maximum block transaction count (100), allocation count, then
  each allocation address and positive balance in ascending address order.
  Duplicate addresses are not supported; the input is a map. Reject overflow.
- State root fields: `prawnstar-devnet-state-v2`, chain ID, genesis supply,
  account count, then each address, balance, nonce in ascending address order.
  Account records are retained after spending, including zero balances.
- Transaction intent fields: `prawnstar-devnet-transaction-v2`, chain ID,
  type (`TRANSFER`), sender address, sender public-key PEM bytes, recipient
  address, amount, fee, nonce, timestamp. Transaction ID is the intent hash;
  an ECDSA secp256k1 signature covers that hash. ID does not include signature
  bytes, so alternate representations cannot bypass the nonce.
- Block fields: `prawnstar-devnet-block-v2`, chain ID, preceding block hash,
  proposer address, resulting state root, height, timestamp, transaction count,
  then for each ordered transaction: the complete encoded intent as one field,
  transaction ID, signature hex. Block hash is the hash of that sequence.
  The configured proposer's signature covers that hash. Genesis has height
  and timestamp zero, previous hash all zeroes, no transactions or signature.

JSON is transport only, not the source of consensus encoding. All amounts,
fees, nonces, heights and timestamps are canonical unsigned decimal **strings**,
not JSON numbers; no signs, fractions, leading zeroes (except "0"), exponent
notation, numeric coercion or values above uint64 maximum. This avoids JS
precision loss beyond 2^53. Unknown, missing and duplicate wire fields are rejected; network and journal
parsers bound JSON size and nesting. Exact
canonical payload bytes are rebuilt locally before verification.

## Transition

Validate chain ID, type, addresses, sender public-key binding, ID, signature,
positive amount, exact fee and next nonce (last + 1, checked). Require sender
balance >= amount + fee with checked addition. Debit amount and fee, advance
nonce exactly once, credit the recipient and fee recipient using checked
addition, including aliased accounts. After a complete ordered batch, verify
total balances equal genesis supply. Failure discards the entire candidate.
No other mutation API exists in the active ledger.

A live block must extend the current tip by exactly one height with the same
chain ID and authorized proposer, nondecreasing timestamp, 1–100 transactions,
a recomputed valid block hash/signature, and the exact post-transition state
root. The block list, ledger and local mempool share one lock. Local production
and incoming blocks use the same acceptance path. Mempool admission previews
the ordered candidate batch, reserving funds and nonces; it never changes
confirmed state. After commitment, pending transactions are rechecked against
the new state. No mempool data affects validation of an incoming block.

## Scope limits and follow-up gates

- Single fixed signer from disposable fixtures; this is **not distributed
  consensus**. The v1 lottery, arbitrary exchange/reward and staking/refund
  paths are not built. All fixture keys on each local instance are disposable.
- In-memory copy-on-validation deliberately favors correctness over throughput.
  Account snapshots and repeated mempool validation are not scalable. Durable
  atomic state, bounded synchronization, resource limits, key custody, peer
  lifecycle and consensus finality are subsequent milestones.
- No network history import or public signed-transaction submission endpoint.
  The optional local journal verifies restart replay; no recovery from
  signer equivocation or a conflicting valid block.
- Timestamp is committed and nondecreasing for blocks, but not a trusted
  external clock or finalized time policy.
- Cryptographic encoding, key/signature canonicality, protocol rules and
  independently generated vectors need review before public testnet.
