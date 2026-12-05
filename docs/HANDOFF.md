# Historical development handoff — 2026-12-04

Historical record only. The current source and build instructions are in [Building](building.md) and [Development](development/README.md). The old branch names below are retained as historical identifiers, not branches required to build this repository.

## Historical source of truth

**Current integration work:** `feat/romfree-build`, descended from the
unified P0 and P1.6 history. See [ROM-FREE-BUILD.md](ROM-FREE-BUILD.md)
for the mandatory independent-build gate before P2. The branch below
remains the historical pre-P1 baseline; it is not the current candidate.

- Historical development snapshot (before the standalone release repository).
- Active integrated candidate: `feat/unified-candidate`.
- This branch includes the unified phases 1–7 and the P0 provenance/reset-test
  correction `6b9594805c5945b2d6f8497c76f035316c3452e2`.
- The five later commits from `feat/autosave-conventional-luna` have been
  integrated into this branch. That work adds guarded autosave serialization,
  policy/transaction fixtures, and the donor integration patch `0098`.
- The accepted physical-play baseline remains the separate SHA and build
  recorded in [APPROVED-BASELINE.md](APPROVED-BASELINE.md). Do not treat this
  development candidate as a release or as a newly device-tested build.

## Implemented in the integrated candidate

The phase commits integrate:

1. Distribution preparation, cache verification, storage layout, and dual-screen
   preparation UI.
2. Interactive dual-screen Items/Gear/Quest/Map and HUD/touch ownership.
3. Suspend/resume, controller remapping and input options, and separate
   Master/Music/SFX volume channels.
4. EN/PT-BR settings and dialogue/convenience options, plus Giant Knife and
   Silver Rupee fixes.
5. Save-related groundwork, settings, and regression fixtures.
6. Top-screen presentation filters and expanded performance-overlay metrics.
7. The eight-category special menu, vanilla preset, and button navigation.

The unified-candidate lineage also contains native overlay provenance sealing
and reset integration coverage. Commit `6b95948` makes the reset test derive
the overlay inventory from the candidate's verified provenance pair and reject
an audit that differs from the sealed recipe. This correction is an ancestor of
the current branch.

### Autosave work now integrated

- Autosave remains experimental and disabled in ordinary builds, including
  when a stale settings file requests it.
- Every trigger uses the current safety gate: valid loaded save and active slot,
  normal gameplay, living player, and no cutscene, transition, pause, dialogue,
  or temporary state.
- The policy supports periodic, event-triggered (cooldown-limited), and orderly
  exit triggers. The current interval is 120 seconds at 20 Hz; event cooldown
  is 5 seconds.
- Donor integration calls the canonical `Play_SaveSceneFlags` and
  `Sram_WriteSave` path for the verified active slot rather than introducing a
  second save serializer.
- Backup writing uses temporary files, flush/fsync, atomic rename, directory
  sync, and a rotating `.bak` recovery copy. Failure-injection fixtures cover
  the transaction.
- Patch `0098` and static-structure fixture cover the donor hook. This does not
  mean the donor runtime patch has been applied to a private full-game build.

## Roadmap and open validation

1. Finish autosave eligibility/scheduling and exit semantics; complete the
   independent ROM-free review and the existing P0 gates before considering any
   runtime enablement. Keep the feature off by default.
2. Design real save states only after auditing the Miyoo ARM32 codec against the
   ARM64 runtime: dependencies, safe-point/quiescence order, memory/actor/overlay
   capture, validation, GLES/audio reconstruction, and interpolation re-anchoring.
   Obtain the required design review before implementation.
3. Audit the remaining Miyoo fixes and the eight feature areas against the RG DS
   Plus, including a physical-device checklist.
4. Preserve the release/distribution blockers in
   [DONOR-CONSOLIDATION.md](DONOR-CONSOLIDATION.md): ROM-derived embedded data,
   extraction/provenance/license review, clean packaging, and installation.
5. Revalidate gameplay, physical input/touch, audio, suspend/resume, performance,
   and any changed behavior on the actual device before claiming hardware
   acceptance. Existing baseline results apply only to their recorded SHA.

## Approved autosave design constraints

- Never autosave during death/zero health, loading or scene transition, cutscene,
  pause, dialogue, minigame/temporary override, or before a valid save has loaded.
- Bind serialization to the currently active save slot; do not copy a cached
  save context or overwrite a neighboring slot.
- Reuse the donor's canonical serializer and SRAM write path.
- Make disk replacement transactional and retain a recovery backup.
- Keep the option hidden/inactive in normal builds and off until ROM-free tests,
  review, and explicit runtime validation are complete.
- The Miyoo comparison informed the design but is not proof of RG DS runtime
  behavior.

## Verification and audit performed for this handoff

- `make test` on the autosave source branch passed, including phase 3/4/5,
  settings, SDL/GLES, and ROM-free tool fixtures. It ran without QEMU.
- `tests/donor_autosave_patch_fixture.py` passed its static patch-structure
  check. This does not compile the patch against the private donor tree.
- Commit `6b95948` is an ancestor of this branch. Its test change verifies the
  candidate/recipe provenance pair and binds the supplied audit to the sealed
  recipe; the integration test itself was not run here because its command
  requires QEMU.
- The tracked tree and the five autosave commits were checked for ROM/save/
  executable/archive/credential file types and suspicious paths. No ROM,
  extracted proprietary assets, executables, saves, credential files, or
  private runtime artifacts were found in the content to be pushed. The tracked
  payload is source, patches, fixtures, and documentation. No new binary or
  release artifact was created.
- Local untracked tool/session state was intentionally left untouched and
  excluded from staging and publication.
- No QEMU, installed build, release workflow, or Swarm recovery was used.

## Next steps for the receiving ChatGPT session

1. Open this branch and read `README.md`, `docs/APPROVED-BASELINE.md`,
   `docs/DONOR-CONSOLIDATION.md`, and the autosave-related source/fixtures.
2. Check the branch head and CI status before making changes; do not infer a
   physical pass from ROM-free tests.
3. Continue the autosave roadmap with focused policy/transaction tests and
   independent review, keeping runtime enablement disabled.
4. Only after the design gate, begin save-state feasibility work. Do not use the
   private ROM, saves, installed build, or QEMU unless explicitly authorized.
5. Keep generated assets, ROMs, executables, saves, logs containing private
   data, and local device captures out of GitHub.

## P0 continuation

Use [P0 private candidate](P0-PRIVATE-CANDIDATE.md) for the fresh local
build, frozen evidence, independent review, strict seal and clean host
preparation. The current P0 CI is ROM-free; no new full link or physical
acceptance is implied. Do not edit the baseline merely to pass CI.

## P1 stop gate

See [P1 build gate](P1-BUILD-GATE.md). Do not start P1.5 from a partial census.
A new P1 runtime change requires a full private link for its exact source.
The earlier physical baseline is historical, not evidence for P1.
