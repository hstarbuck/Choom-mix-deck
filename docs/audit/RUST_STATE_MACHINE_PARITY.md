# RUST-04 — AutoMix state machine and startup differential

**Labels:** AUDIT-RUST, AUDIT-REALTIME, AUDIT-QUALITY  
**Status:** Verified on Windows and Ubuntu.  
**Workflow:** [#52263195536](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52263195536)  
**Tested commit:** `628306b0a2a9873937d63fcc409738980f7271d0`

## Scope

The Rust candidate was extended beyond the first six timing primitives to cover the production `AutoMixStateMachine`, `chooseAutoMixStartupPlan` and `autoMixStoppedDeckIsManualPause` rules from `src/engine/AutoMixCore.h`.

Coverage includes:
- every state-machine event sequence of length one, two and three;
- 1,200 deterministic-seed longer event sequences up to twelve events;
- hold/resume restoration, takeover, stop, fail and reset restrictions;
- all two-deck loaded/playing/index combinations across empty, valid, boundary and out-of-range crate sizes;
- all sixteen manual-pause boolean combinations;
- the previous timing, tempo, handoff, envelope and transition-window corpus.

## Result

**7,458 deterministic differential cases passed on each platform.** The C++ reference and Rust candidate agreed within 1e-10 relative/absolute tolerance. State-machine acceptance traces were compared as exact string tokens so a different accepted/rejected event sequence cannot be hidden by numeric parsing.

The workflow also passed the Rust unit tests, release builds and the per-primitive benchmark step on Windows Server 2022 and Ubuntu 24.04.

## Interpretation

This establishes behavioural parity for the covered pure AutoMixCore functions and state/startup rules over the tested input domain. It does not establish parity for the higher-level application controller, message-thread timers, asynchronous deck loading, real playback, audio callback deadlines or device I/O. The Rust candidate remains a separate audit executable and is not linked into CHOOM.

Full machine-readable evidence is in [RUST-04.json](results/RUST-04.json).
