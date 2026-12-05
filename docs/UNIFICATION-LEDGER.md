# Unification ledger — issue #2

Snapshot of remote refs on 2026-12-04, at code commit `40c9fdc9499b9b6190c4c69c4098440b47de47db`
before adding this ledger. This is a **proposal**, not authorization
to delete or archive anything.

## Two distinct baselines

- Physical playtest: `validation/rgds-special-menu`, commit
  `da9d639fefff12aa754b44581687dee48fce0f94`, reported approved at
  640×480 with simple_ondemand. The branch name was supplied by the
  user and is absent from the remote branch listing; the commit is
  retrievable and an ancestor of the active line. Preserve the installed
  build and its local inputs. The approved commit is tagged
  `rgds-plus-playtest-da9d639`; [the acceptance record](APPROVED-BASELINE.md)
  explains why this is the product baseline and lists the evidence limits.
- Active official development: `refactor/native-consolidation`.
  The previously audited checkpoint 540344d0db7aac403905d67b753693335010772f
  was 22 commits ahead of da9d639, zero behind. It was 28 ahead of the
  integrated candidate 766e4fc. Every one of the other nine remote
  branches is an ancestor: no exclusive commit remains to merge.
  All five agents' work is already included by ancestry; their conflicts
  were resolved in the integration commits. This is not a guarantee
  that every old implementation or experimental option is retained.

The active candidate has not passed the complete private-link,
clean-install, or comparative physical gates merely by including the
approved commit.

## Exact branch inventory and proposed preservation refs

No tag was returned by `git/matching-refs/tags` in any of the five repos.
No release was returned by the releases listing. The current default
of oot-rgds-native is experimental/bananaos-gles, not the active line.
Do not switch defaults yet. Tags below are proposed names, not existing
refs. Before any removal, recheck current refs, create and verify the
agreed tags and offline backups (including private refs); never force-push
or rewrite the only copy. For repositories proposed for archiving, the
non-destructive archive keeps all existing branches and commits.

### oot-rgds-native (10 remote branches)

| Branch | Exact HEAD | Classification | Preservation plan |
| --- | --- | --- | --- |
| `agent2/lower-panel-hud-touch` | `689fda0a418b6c6ab9b5ab794dc1f203e88ceb05` | Historical; already ancestor of active candidate | Proposed tag archive/agent2/lower-panel-hud-touch |
| `agent3/input-audio-d2a07fe` | `484e15686e8c32c7bf00a9033f8ba48438a82bcf` | Historical; already ancestor of active candidate | Proposed tag archive/agent3/input-audio-d2a07fe |
| `agent5/performance-overlay` | `9b8d63a9d80777eb84c20786ad5a23c2269a9370` | Historical; already ancestor of active candidate | Proposed tag archive/agent5/performance-overlay |
| `agents/01-graphics-fidelity` | `5bc51b2456ac2614f65da6d82d0bbf31cfee10bc` | Historical; already ancestor of active candidate | Proposed tag archive/agents/01-graphics-fidelity |
| `experimental/agent4-settings` | `7381c1e0e1f9b69617a71491a00875ea6f7cf4d0` | Historical; already ancestor of active candidate | Proposed tag archive/experimental/agent4-settings |
| `experimental/bananaos-gles` | `3f110ef64dbe77464c6d75b72ed3bdb239dea1c3` | Historical; already ancestor of active candidate | Proposed tag archive/experimental/bananaos-gles |
| `experimental/native-abi` | `e7d91d68228021c8ed247ab48bf54f62090925b4` | Historical; already ancestor of active candidate | Proposed tag archive/experimental/native-abi |
| `integration/rgds-fidelity-menu` | `a698ac4b22547d1eb56de0f46b22668a1ca2d5af` | Historical; already ancestor of active candidate | Proposed tag archive/integration/rgds-fidelity-menu |
| `integration/rgds-fidelity-menu-candidate-20261203` | `766e4fcf4b064ec3e075df55aa594e0b456d21a2` | Historical; already ancestor of active candidate | Proposed tag archive/integration/rgds-fidelity-menu-candidate-20261203 |
| `refactor/native-consolidation` | `40c9fdc9499b9b6190c4c69c4098440b47de47db` | Active official candidate; do not promote yet | Keep branch |

### oot-rgds-test (14 remote branches)

| Branch | Exact HEAD | Classification | Preservation plan |
| --- | --- | --- | --- |
| `experimental/arm64-local` | `1ab91a48fa86b2b08f5e67a1d301a2e1e3231ed0` | Historical USA 1.1 line | Retain branch in archived repository |
| `experimental/arm64-rgds64` | `6c54a729417d4b8a22024bb0ac4bd0f8066cc30b` | Historical USA 1.1 line | Retain branch in archived repository |
| `experimental/arm64-runtime` | `dcbc8961e7d5dff0b22631b2982269144e18fbc6` | Selective test/tool reference, not runtime | Retain branch in archived repository |
| `experimental/arm64-shared-platform` | `025fab9c2d49923dbf0f9faa53d28af87aafc49d` | Historical USA 1.1 line | Retain branch in archived repository |
| `experimental/bananaos-tiler-ab` | `a8f65104b4ad834b567edca7142f710671c4437d` | Selective test/tool reference, not runtime | Retain branch in archived repository |
| `experimental/gpu-zero-copy` | `5b1f20f249dd95a224eb16ad24dabd8329c12fda` | Historical USA 1.1 line | Retain branch in archived repository |
| `experimental/native-clean` | `458bd092bb0fea63e21b2f9b886b5e077442fbc1` | Historical USA 1.1 line | Retain branch in archived repository |
| `experimental/oot-fidelity-depth` | `80b31ac7c8b0b264b8f106e5c470e6e4273d7191` | Selective test/tool reference, not runtime | Retain branch in archived repository |
| `experimental/rgds64-dobra-fi` | `d94aef2de78b7bdd8856ae92c91764e037388111` | Selective test/tool reference, not runtime | Retain branch in archived repository |
| `experimental/rgds64-native-fi` | `0aa3ab58525561446e29ea85528893df49d48cda` | Selective test/tool reference, not runtime | Retain branch in archived repository |
| `experimental/rgds64-next` | `e2a16d12053a34c0da97da34029939d2b2863d46` | Historical USA 1.1 line | Retain branch in archived repository |
| `fix/arm64-diagnostic-resume` | `f8d5a2f181c2e8105fbff5594507fd54a4d60b46` | Selective test/tool reference, not runtime | Retain branch in archived repository |
| `fix/native-clean-fidelity` | `189ee574a0039f3257b3294ef8379a57e18157b4` | Historical USA 1.1 line | Retain branch in archived repository |
| `main` | `3f46ea67e6d336ea34c2a07cfff26fdb8e15c4d8` | Historical USA 1.1 line | Retain branch in archived repository |

### rgds64 (29 remote branches)

| Branch | Exact HEAD | Classification | Preservation plan |
| --- | --- | --- | --- |
| `dev` | `4a051de2ea8c2f2264a80e2593277300a9862b10` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/diagnostic-4` | `7a7d35c791e14cf40fcb000659800f79ac16ea32` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/issue-2-384f4c6` | `091ef77d1b7b75f7457d0d1917ae3f3de6956d12` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/issue-2` | `5ce53a51222320902285a3108cce242725908723` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/oot-fi-software-gles` | `1709a2c5609ef23d6273c540b8e4fba32daf3289` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/replay-6986577` | `9a23f51e4185fa9e573a87beeec5ee10304193a3` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/sm64-red-overlay-f2dc3ca` | `3e082672e3374f5aa494c3fc5899423a3a174dde` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `evidence/zc-2ff8cc5` | `7369a447a08a7d4ae7da08ec9b3a52f6dfaadb58` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/bananaos-0.6-sdk` | `307d29b60cfe9f011fc3037b1cedb8bb49c983cf` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/mali-pass-audit` | `4b2e9b92fe129701013a8e18d0c8969e59655001` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/miyoo64-arm64` | `c9e3200f6dfdf758283f1090160b4380276f72c4` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/miyoo64-rgds64` | `3f47ea655ef7dd236542efde46b3f10899219701` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/mk64-arm64-gate` | `52760cb78dfc46a3fb10527227524c2bc98269af` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/native-portability` | `f2dc3cadf090b6157262efa33e162106d5d4db60` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/native-runtime` | `88e438797ef7383081d522b86bcddc13e2feeaf0` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/experimental/native-runtime after consumer audit |
| `experimental/oot-dobra-fi` | `645d365b8898b5e25acfa252553f576fd39b0ef1` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/experimental/oot-dobra-fi after consumer audit |
| `experimental/oot-fidelity-depth` | `2b0c39590ef1936cea755cb59bdb4bd65e2ec9e3` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/experimental/oot-fidelity-depth after consumer audit |
| `experimental/oot-foundation-fi` | `a8171f3893279196d5678b85702da449647ce25b` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/experimental/oot-foundation-fi after consumer audit |
| `experimental/oot-native-60` | `44576e1b911943652b9fd3fad4f1e2b2b62c6d12` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/experimental/oot-native-60 after consumer audit |
| `experimental/oot-native-clean` | `52c5bf7320b398684c97132267ee7bf2a6f05020` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/experimental/oot-native-clean after consumer audit |
| `experimental/rgds64-next` | `4b5181ca72fb981700c80e60114ca3310befc23f` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/rgds64-next-foundation` | `463129a1b266c86e5459f9020904fc158ef35ff2` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/sm64-60fps-arm64` | `741792d129755b719754411ef64f3ff59ca40947` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/sm64-enhancements` | `b874086441fbefb4d8173f6ec2af92c203212de5` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/sm64-native-enhancements` | `12d499020b785501f16d77f340badd93f382dc2b` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `experimental/sm64-rgds-menu` | `e407db544980b0657d39fca16ee7bf32dea9806a` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `fix/mk64-stability-baseline` | `9b194747b851e06186103513bc0ac13f7d13beee` | Shared infrastructure, other game, or evidence; preserve | Keep branch |
| `fix/oot-native-fidelity` | `6e01090353fa6ba002cf7067de34adac677e3c94` | Historical OoT-specific work; selective tests only; verify non-OoT consumers | Proposed tag archive/fix/oot-native-fidelity after consumer audit |
| `main` | `5e2884c1828e22effa8cdbd2db3dcda2863137d7` | Shared infrastructure, other game, or evidence; preserve | Keep branch |

### shipwright-rgds (2 remote branches)

| Branch | Exact HEAD | Classification | Preservation plan |
| --- | --- | --- | --- |
| `dev` | `a0bf49b3fbeede5aa4911b1e9598290d3ac8b013` | Historical alternative engine; reference only | Retain branch in archived repository |
| `main` | `269b16efb964df3abd7d0fabaeed834bc46cdc84` | Historical alternative engine; reference only | Retain branch in archived repository |

### dobra-rgds (4 remote branches)

| Branch | Exact HEAD | Classification | Preservation plan |
| --- | --- | --- | --- |
| `experimental/smoke-package` | `109349161d903e59514612a14fbc993d2d5d73ee` | Independent compositor; preserve | Keep branch |
| `experimental/spanning` | `0637383338512e7d399fdb0a65968509982f901f` | Independent compositor; preserve | Keep branch |
| `feat/span-presentation-modes` | `0ace249105722030847c69f3664ca2652afa51ee` | Independent compositor; preserve | Keep branch |
| `main` | `8dc8194643809ca30d0c62781a1e51421e5b89cc` | Independent compositor; preserve | Keep branch |

## Open PRs and workflows

- oot-rgds-native (private): no open PR; at 540344d the tree has donor-p0.yml,
  integration-rom-free.yml and native-romfree.yml. Commit 12563a1 extends
  the last two to the active line and adds the synthetic consolidation
  fixtures plus the legacy P0 VROM, low-memory and source/asset manifest gates.
  No workflow is disabled. The initial two runs are
  [47321249517](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47321249517) and
  [47321249546](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47321249546).
- oot-rgds-test (public): no open PR; d94aef2 tree has native-clean.yml.
- shipwright-rgds (public): no open PR; a0bf49b tree has build-arm64.yml
  and validation.yml.
- rgds64 (public): PR #8 Foundation (base experimental/rgds64-next,
  head experimental/rgds64-next-foundation); PR #7 MK64 (base
  experimental/mk64-arm64-gate, head fix/mk64-stability-baseline).
  Foundation tree contains bananaos.yml and build.yml. Preserve both PR
  endpoints and common renderer/platform workflows.
- dobra-rgds (public): PR #2 spanning (base experimental/spanning,
  head feat/span-presentation-modes); main tree contains ci.yml.
  Preserve both endpoints and independent maintenance.

Workflow file inventory is at the indicated relevant refs. The connector
does not expose the list of workflow enabled/disabled states; no claim
is made about that status or all historical branch-specific jobs. Recheck
live workflows, external consumers, local clones and permissions before
any archive action.

## Selective reuse — actual code review

1. **Distribution architecture first.** The Miyoo donor at
   [2a7f3799fc56d76db6587f0770b2585de25bf8a5](https://github.com/cacuracaptors/oot-miyoomini/tree/2a7f3799fc56d76db6587f0770b2585de25bf8a5)
   has a first-run cartridge and reconstruction flow: port/cart_build.c,
   port/swapmap.c, tools/oot-romdata-regioes.py, tools/oot-romdata.c,
   port/romdata.c, tools/oot-release.sh. Its concepts (Yaz0, endian
   conversion, local caching, verified region reconstruction) are useful.
   But its USA 1.1 layout, ARM32 addresses and recipe are not compatible.
   Critically, tools/oot-romdata.c::flush_lit writes unmatched bytes
   directly into recipe op 0 and repeated byte values into op 5.
   A byte-exact reconstruction and CRC do **not** establish that the
   recipe excludes ROM-derived data. Do not import those fallbacks or
   copy the old recipe. Use explicit validated ROM offsets/typed
   transformations, checked symbolic relocations and separately
   justified source constants. Fail closed on unexplained bytes.
   Review the recipe, launcher and generated metadata as well as the ELF.
   The current external bundle and restore helpers are *private parity
   experiments*, not the player-ROM preparation path.
2. **Cadence already present.** The current frame_clock.c implements
   20 Hz simulation and 20/30/60 presentation. Miyoo gfx_hook.c explains
   the 30 Hz 1/3, 1, 2/3 cadence, but its deferred software renderer
   and hardware display paths are not needed. Current code uses its
   own equivalent phase schedule and retains a hidden canonical depth
   draw at 30. Commit 40c9fdc adapts the overdue/anchor cases from RGDS64
   [645d365 tests/fi-clock.c](https://github.com/Luiz-Wendland/rgds64/blob/645d365b8898b5e25acfa252553f576fd39b0ef1/tests/fi-clock.c)
   to the current clock fixture (overdue 30 Hz intermediate, forced
   canonical capture, cadence reset). No old runtime is imported.
3. **Graphical regression cases, not engines.** At RGDS64 645d365,
   tests/oot-fog-ucode.c checks fog on vertex load and unequal-W clipping;
   tests/oot-fi-isolation.c checks intermediate poses cannot replace
   canonical state; tests/oot-depth-init.c checks depth readback and
   invalidation. At oot-rgds-test d94aef2, tests/depth-callback-batch.py
   checks batched vs scalar sun and glow depth queries. The current
   donor_renderer_fixture.c already covers fog, textures, pause captures,
   S2DEX backgrounds, lens, canonical depth and replay frustum, and
   gles_fixture.c covers immutable replay and four-resolution canonical
   color/depth. Compare only uncovered vectors and port them to these
   interfaces. Do not resurrect RGDS64 depth tile caching, IPC, or the
   Miyoo renderer without reproducing an actual remaining defect.
   Patch 0051 already preserves triangles and G_CULLDL geometry needed
   by alternate poses; actor draw margin is a different concern and
   should be investigated only if the local gameplay reproduces pop-in.
   The four-resolution fixture also applies the RGDS64 isolation invariant
   to the actual RG DS capture APIs: neither canonical color nor depth can
   be published by either intermediate pose at any preset.
4. **Already integrated, do not duplicate:** 4 presets, paused special
   menu, F1/F2 inputs (physical chord validation belongs to device),
   audio pause, dither/HUD/overlay ownership, 30 Hz pacing, per-client
   GPU metrics. Native panel has pause-page shortcuts; true interactive
   inventory like soh-3ds remains a future feature, not a cleanup task.
   Miyoo save states, new QoL, languages, cheats and a software renderer
   must not expand this refactor. Preserve retail save behavior.
5. **Infrastructure is independent.** Dobra main 8dc8194643809ca30d0c62781a1e51421e5b89cc
   and native tree at 12563a1 have identical blobs for dobra.h
   (62e5560b90a1a99a2fbf7c280364626f5e7dd119), dobra_frame.h
   (e067dfe6fd1689a04fd929dea553e4bcdd35a51b), and dobra_frame.c
   (62616da4c6bfa780d55b4d5f3f66c55140954536).
   Pin their provenance rather than merging Dobra or introducing
   another display owner. The SM64 manifest at
   12d499020b785501f16d77f340badd93f382dc2b and MK64 manifest at
   9b194747b851e06186103513bc0ac13f7d13beee both consume
   rgds_oot_font.h, rgds_oot_footer_font.h and rgds_oot_skin.*.
   They also consume shared menus, input, clock and launch guard; preserve
   notices, PCM, diagnostics and all shared paths. Do not delete by
   filename. There is no need to import Shipwright/LUS or an old RGDS64
   runtime into the native game.

## Acceptance and archive decision

- Keep exactly one OoT product line: the consolidation branch until it
  passes the private-link, QEMU, clean ZIP and comparative device gates.
  The default/main switch is explicitly deferred. Use da9d639 as the
  physical control, not the current experimental ELF.
- After approval, archive oot-rgds-test and shipwright-rgds reversibly,
  retaining all 14 and 2 remote branches. Preserve rgds64 and dobra-rgds
  as projects; only the seven listed OoT-specific RGDS64 refs are
  candidates for historical tags, subject to consumer audit. The nine
  older native branches can eventually be frozen/tagged; do not remove
  them today. Preserve the prior approval ref separately.
- Check the full donor patch stack, host and AArch64 ROM-free regressions,
  full private ARM64 link/asset audit, isolated QEMU title/save/Kokiri,
  separate diagnostic relink, provenance and player-ROM-only clean
  installation before discussing release. Compare identical settings
  against physical da9d639: dual panels, input/touch, frame pacing,
  audible audio, save and resume. Profiling is off by default.
- No public mirror, main promotion, release, ZIP with game data, ROM,
  assets, saves, private ELF, link maps or private captures. Review the
  Git history and license provenance (including donor contributions and
  bundled files) before any future publication. Do not erase credits.
- This ledger does not establish full source-license clearance, a real
  game link, clean runtime/recipe, or physical regression results.
