# CHOOM MIX DECK — maintainer and release operations guide

This is the operational reference for repository maintenance, verification records and Windows releases. It complements [README.md](../README.md), [AUDIT_STATUS.md](AUDIT_STATUS.md), [BUILD_WINDOWS.md](BUILD_WINDOWS.md) and [CHANGELOG.md](../CHANGELOG.md).

## 1. Source-of-truth hierarchy

When records disagree, use this authority order and correct lower-authority summaries:

1. Published GitHub Release asset metadata for the uploaded file's exact size and SHA-256.
2. Git ref resolution (refs/tags/vX.Y.Z) for the commit a release tag actually names.
3. The release workflow run and logs for what CI built and verified.
4. The root VERSION file and source commit for the current development line.
5. README, changelog and supporting documentation as human-readable summaries.

Never infer an uploaded ZIP checksum from a local build, Actions artifact, filename, release notes or previous README. Never infer a tag's commit from a release object's target_commitish field: resolve the actual Git tag ref. An annotated tag may first resolve to a tag object; follow it to its commit.

## 2. Terms and definitions

| Term | Meaning | What it does not prove |
|---|---|---|
| Source version | Value in the root VERSION file on a branch/commit | That a release has been published |
| Release tag | Git ref such as v0.1.8 | That its assets or workflow succeeded |
| Tag target / source commit | Commit reached by resolving the release tag ref | That current main still points there |
| Release object | GitHub release-page metadata and description | target_commitish is not authoritative tag resolution |
| Release asset | Uploaded ZIP or sidecar attached to a GitHub Release | A CI artifact or local package with a similar name |
| Asset digest | SHA-256 reported for the exact uploaded asset | A checksum of another build or stale sidecar |
| Actions artifact | Temporary workflow output retained under Actions policy | The durable public download |
| PR-head CI | Checks against the pull request's proposed commit | Post-merge mainline verification |
| Mainline CI | Checks after changes reach main | Physical device or performer acceptance |
| Application self-test | Automated tests invoked by the executable | Full UI interaction, live playback or hardware coverage |
| UI smoke | Launches a real window, constructs and paints the component tree | Mouse-driven end-to-end testing |
| Manual acceptance | A person exercised stated behaviour on a stated setup | Universal compatibility or automated reproducibility |
| Speaker fill | Maps a stereo programme into additional speaker outputs | Discrete multichannel source decoding |

## 3. Repository administration snapshot

Checked against GitHub on **29 December 2026**:

- Repository: [hstarbuck/Choom-mix-deck](https://github.com/hstarbuck/Choom-mix-deck).
- Default branch: main.
- Main head at the start of this documentation correction: 750fe74caa0922e7dae1617609ba8669a91ac4e0.
- Latest source version: 0.1.8.
- Latest regular published release: [v0.1.8](https://github.com/hstarbuck/Choom-mix-deck/releases/tag/v0.1.8).
- The v0.1.8 tag ref resolves to c03421f65c97db11197e5fb74b56d301e71e38f5.
- The GitHub Release object's target_commitish metadata reports ae308703d70462a46340b022f769e34b9ff78192. This differs from the resolved tag ref and must not be described as the tag target.
- Branch protection was reported disabled for main at this check; required status checks were not enforced by branch protection. This is a dated snapshot, not a permanent guarantee. Recheck repository settings before relying on merge protections.

This guide records observed state, not desired policy. If branch protection, permissions, default branch, workflows or release automation change, update this section with date and evidence.

## 4. v0.1.8 published asset record

The GitHub Release asset metadata was checked directly:

- Asset: CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip
- Published size: **45,752,058 bytes**
- Published SHA-256: ca4c2bb1762b8bbbbd4a9212d89f3c43ab3c7e53f211c10f91da940882447cca
- Sidecar: CHOOM-MIX-DECK-Windows-x64-v0.1.8.zip.sha256
- Release workflow: [#52503437598](https://github.com/hstarbuck/Choom-mix-deck/actions/runs/52503437598)
- Tag-resolved commit: [c03421f](https://github.com/hstarbuck/Choom-mix-deck/commit/c03421f65c97db11197e5fb74b56d301e71e38f5)

These values supersede the incorrect 45,752,063-byte / fab9c199... figures that had propagated into engineering status, build, limitations and test documents. The README correction is recorded in [commit 750fe74](https://github.com/hstarbuck/Choom-mix-deck/commit/750fe74caa0922e7dae1617609ba8669a91ac4e0).

## 5. Maintainer release procedure

### Before preparing a release

1. Confirm intended changes are merged to main; identify the exact feature/fix PRs and merge commits.
2. Check the root VERSION and ensure the planned release version is intentional.
3. Review branch state; do not publish from an unreviewed or partially committed state.
4. Update changelog and current documentation. Keep historical records historical; do not silently rewrite old release claims.
5. Check known limitations and manual acceptance. Distinguish implemented, automated, manually confirmed and outstanding behaviour.
6. Confirm packaging inputs, third-party notices, FFmpeg licence material and version metadata are aligned.

### Candidate and CI verification

1. Open a focused release-preparation PR against main.
2. Verify CI on the exact PR head. Record the full commit SHA and workflow URL.
3. Review Windows application build, self-tests, UI smoke, scanner/fixture tests, staged package launch, relocation and ZIP integrity.
4. Review Linux standalone test results without describing them as a Linux desktop build.
5. Merge only after candidate evidence is understood. Verify post-merge mainline CI against the resulting main commit.
6. A green PR-head run does not prove a different merge commit or later main head passed.

### Publish and reconcile

1. Confirm the release workflow ran for the intended tag and completed successfully.
2. Resolve the actual tag ref to its commit. Record the resolved commit, not merely release target_commitish.
3. Inspect every published asset. Record exact filename, byte size and SHA-256 from asset metadata.
4. Check the sidecar content against the ZIP asset digest. The sidecar is a second representation, not a substitute for checking the asset record.
5. Confirm regular/prerelease status and published timestamp.
6. Update README, AUDIT_STATUS, BUILD_WINDOWS, KNOWN_LIMITATIONS and TEST_CHECKLIST from the same verified asset record. Update CHANGELOG and feature docs where appropriate.
7. Search the repository for stale previous values before closing the release task.

### Corrections after publication

- Do not move a published tag or silently replace a public release asset.
- A documentation-only correction can be committed without rebuilding an unchanged binary.
- A binary/package correction requires a new version and release; preserve the original asset as historical evidence.
- If the release description itself is wrong, correct it through an authorised GitHub release-edit mechanism. A README edit does not change the published release description.
- Record the correction commit and verify the resulting repository state.

## 6. Verification language and sign-off rules

- **Implemented** means source code contains the capability.
- **Covered** means a named automated test exercises the stated path.
- **Passed** means a named test/CI run completed successfully for a stated commit.
- **Manually confirmed** means a human exercised the behaviour on a stated device/setup.
- **Outstanding** means the check has not been reported complete.
- **Not supported** means the capability is not implemented, rather than merely untested.

Do not collapse these into a generic "tested" label. A synthetic channel-map test is not a speaker test; a window smoke is not a drag/drop test; an offline audio render is not a live audio-interface test. Record exact scope and remaining boundary beside each claim.

## 7. Documentation ownership map

| Document | Owns |
|---|---|
| [README](../README.md) | User-facing product description, current download, install/use overview and concise limitations |
| [CHANGELOG](../CHANGELOG.md) | Historical release-by-release changes and original evidence |
| [AUDIT_STATUS](AUDIT_STATUS.md) | Current engineering state, architecture bounds, release lineage and verification snapshot |
| [BUILD_WINDOWS](BUILD_WINDOWS.md) | Supported Windows build, CI scope, packaging, versioning and runtime data locations |
| [KNOWN_LIMITATIONS](KNOWN_LIMITATIONS.md) | Canonical current capability boundaries and verification limits |
| [TEST_CHECKLIST](TEST_CHECKLIST.md) | Automated, manual and outstanding acceptance records |
| [ARCHITECTURE](ARCHITECTURE.md) | Current component, thread and ownership architecture |
| [AUDIO_SOURCE_ARCHITECTURE](AUDIO_SOURCE_ARCHITECTURE.md) | Long-track storage, paging, waveform and MP3 recovery |
| [WORKSPACE_SYSTEM_DESIGN](WORKSPACE_SYSTEM_DESIGN.md) | Workspace behaviour, design contract and remaining roadmap |
| [SURROUND_AUDIO](SURROUND_AUDIO.md) | User setup and speaker routing semantics |

Keep operational procedures here rather than compressing them into README. Link to this guide from README and engineering/build documents.

## 8. Repository hygiene

- Keep changes focused; documentation-only work must not change application source, root version, release tags or binary assets.
- Preserve historical engineering records unless demonstrably wrong; mark superseded findings historical and state their resolution.
- Never invent CI results, device tests, release metadata, issue/PR numbers or commit hashes.
- Use full commit SHAs in durable records and short hashes only as display labels.
- After edits, check local Markdown links, search for stale release values, and compare the final branch diff with intended scope.
- Keep user-facing instructions aligned with the shipped UI. Do not document controls or gestures that are not present.
