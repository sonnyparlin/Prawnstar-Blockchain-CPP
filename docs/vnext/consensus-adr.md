# ADR: consensus integration gate

Status: **proposed, no production consensus selected or implemented**.
The single configured signer in protocol v2 is a deterministic development
test harness. It cannot provide distributed finality or fault tolerance. Do
not expose it to real balances or public validators.

## Decision to make

Keep Prawnstar's application ledger, account rules, transaction signatures,
native currency, genesis, wallets and state commitments under C++ ownership.
Evaluate adoption of a separately maintained BFT consensus engine rather than
building another ad hoc staking lottery. A separate process with a stable
application protocol is preferred for evaluation, but requires owner approval
if it introduces a non-C++ production dependency. If an all-C++ stack is
mandatory, evaluate maintained native engines with comparable guarantees;
do not select an unaudited homegrown protocol just to satisfy a language
preference. Finality, validator membership, voting power, staking and
punishment rules remain unapproved.

CometBFT is the first candidate for a **disposable** integration spike, not a
selected or endorsed production dependency. Its documented application API
separates proposals, deterministic finalization and persistence. The
integration must use a reviewed pinned release, not the upstream main branch;
confirm licensing, supported release lifecycle, security advisories, dependency
maintenance and operational constraints at the actual selection gate.

Primary reference: upstream
[application requirements](https://github.com/cometbft/cometbft/blob/main/spec/abci/abci%2B%2B_app_requirements.md),
[basic concepts](https://github.com/cometbft/cometbft/blob/main/spec/abci/abci%2B%2B_basic_concepts.md),
and [protocol specification index](https://github.com/cometbft/cometbft/blob/main/spec/README.md).
These are architectural references; pin and verify exact interfaces at
implementation time.

## Adapter contract

- Genesis identity commits to the network's application and consensus
  parameters. Validators agree on identical immutable initial state.
- Proposal validation runs the same pure ledger transition against committed
  state as final execution. An invalid proposal is rejected, with no write.
- The consensus layer orders and finalizes a batch and supplies authorized
  proposer identity. The C++ service validates signed intents, checks
  nonces, computes the resulting root, and prepares a candidate.
- A finalized state is persisted at the consensus engine's required commit
  boundary before durable acknowledgement. Queries see committed state only.
  Restart reports the exact committed height/root and resumes verified replay.
- Chain state and transaction validity cannot depend on local mempool
  contents, wall-clock reads, local wallet keys or network responses.
- Mempool, proposal and finalization paths use bounded byte and transaction
  limits. No network path may directly mutate the ledger.
- Replace the v2 fixed validator fee destination with a deterministic,
  genesis-committed mapping to the finalized proposer, or an approved
  alternative. Do not change fees, emission, staking or slashing silently.

## Spike acceptance gate

1. Reproducible isolated four-node simulation: same ordered committed
   transactions, height, root and supply on every healthy node.
2. Invalid signature, wrong-chain transaction, duplicate nonce, double spend,
   invalid proposal and inconsistent application hash rejected.
3. Crash/restart at each prepare/finalize/commit boundary; replay never
   duplicates transfers. A corrupt store fails closed.
4. Simulate delay, partition, equivocation and loss of a validator; verify
   the documented consensus safety/liveness assumptions and no conflicting
   application finality. Record test topology and limitations.
5. Measure bounded CPU/memory/disk under malicious inputs; test authenticated
   peers, validator key separation and recovery procedure.
6. Review language/dependency/operational trade-offs with owner, pin chosen
   engine and obtain independent security review before a public testnet.

No CometBFT service, validator set, dependency, public network or monetary
settings are introduced by this ADR. The development journal and pure ledger
can be tested independently of the eventual choice.
