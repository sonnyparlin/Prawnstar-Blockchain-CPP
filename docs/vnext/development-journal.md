# Local development journal

Status: implemented, experimental POSIX filesystem backend for isolated
development. Not a production database, backup system, or consensus protocol.

Start with the generated disposable key directory from the README. Create a
separate empty directory private to the local user, one directory per node:

```sh
mkdir -m 700 .prawnstar-devnet-data
export PRAWNSTAR_DEVNET_DATA_DIR="$PWD/.prawnstar-devnet-data"
./build/dev/Prawnstar 127.0.0.1 10001 8001
```

Omit the environment variable for in-memory tests. The persistent path is
opt-in: never point it at wallet keys, existing prototype data or a directory
shared between nodes. Use only a local filesystem supporting POSIX file locks,
hard links and fsync. The operator owns directory setup and backups.

The node acquires an exclusive nonblocking lock, rejects an unprivate or
symlinked journal directory and unexpected entries, and uses fixed-width
height filenames. Genesis is written first. Each block is serialized to a
new private staging file, synced, published without overwriting an existing
height, then the directory is synced. Only after successful publication does
the in-memory ledger commit. If writing fails, the process freezes financial
writes and reports unhealthy storage at /ledger; the last in-memory state
remains unchanged. A publication failure may have uncertain disk visibility;
operator inspection and full validated restart are required, never automatic
rollback or deletion of committed files.

Startup removes an abandoned private staging filename under the exclusive
lock, reads the contiguous bounded sequence, checks exact configured genesis,
and revalidates all block signatures, previous hashes, heights, transactions,
nonces, conservation and state roots using the live validator. A corrupt,
missing interior block or different genesis aborts startup. Mempool contents
are deliberately not persisted. The journal is bounded to 1,000 blocks
(including genesis), 1 MiB per serialized block and 64 MiB total. These
are engineering limits for the local harness, not mainnet protocol limits.

The implementation has no snapshot pruning, authenticated external checkpoint,
database index, distributed recovery, backup policy or cross-filesystem
crash guarantee. It cannot detect deletion of a valid suffix without a trusted
external height/hash checkpoint. Replay remains O(history) with materialized
account state; durability and throughput must be tested on production storage.
Tests simulate interrupted staging writes, existing publication targets, gaps,
bad genesis, bad block commitments and concurrent writer attempts; they are
not a hardware power-loss certification. macOS builds are supported in design
but current CI only exercises Linux.
