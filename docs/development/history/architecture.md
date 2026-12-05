# Development retrospective: why OoT RGDS took this route

This port was not the first attempt to run native Ocarina of Time on the RG DS Plus. It was the result of repeatedly building, installing, testing, diagnosing and sometimes abandoning approaches that looked promising in isolation. The objective was never merely an ELF that links or a screenshot at the title screen: it was faithful gameplay, two usable displays, normal saves, reasonable performance and a player-side asset preparation flow on the Mali-G52/Panfrost handheld.

The maintainer performed repeated physical trials on Banana OS 0.5.3.6, 0.6.0 and 0.6.0.1. The following is a retrospective of the tested paths, not a ranking of upstream projects or a claim that the present release is flawless. Original revision identifiers are historical metadata. No other maintainer repository is required to read this record.

## 1. The Miyoo software port: a valuable working reference

The first native approach adapted [oot-miyoomini](https://github.com/cacuracaptors/oot-miyoomini), a very useful port designed around ARM32/NEON CPU rasterization on hardware without a 3D GPU. The old RG DS adaptation used USA Rev 1.1, an ARMHF runtime, 4:3 upper display presentation and an AArch64 audio helper. The game ran on the handheld, making this a real behavioral reference, not a failed idea.

However, its original platform assumptions, CPU rendering and 32-bit data layouts were a poor match for our objective of native AArch64, GPU-accelerated 20/30/60 presentation and an integrated lower-screen interface. This is why we did not try to turn that port into the final product by indefinitely adding wrappers. The donor's menu, behavioral fixes and reconstruction ideas remained useful; its USA 1.1 memory layout and cartridge data cannot simply be reused with USA 1.0.

## 2. RGDS64: building the GPU path from the ground up

The next experiment was a reusable GLES renderer for N64-native workloads, with Fast3D command interpretation, combiner, texture tiles, depth, color targets and playback of captured display lists. The RG DS Plus ran the synthetic hardware suite in 0.92 s, and six captured cases rendered at 320×240. Those were genuine milestones. But successful replay was not successful gameplay. Blending, depth and fog were still approximate; Link's shadow and Kakariko's appearance differed from the software reference.

The first standalone KMSDRM presentation failed at the first swap. Banana OS's SDL offscreen/GBM path worked, including a 600-frame mixed capture workload at 27.85 ms/frame (about 35.9 capture frames/s). This was not a gameplay benchmark. We learned that a reusable renderer must prove both game semantics and firmware ownership, not just GPU throughput.

## 3. The ARM32 game plus ARM64 GPU worker: the price of a bridge

To reach gameplay while avoiding an immediate ABI migration, an ARMHF game communicated with an AArch64 GPU process through shared memory. The bridge was deliberately designed to avoid full per-task RAM copies. It did reach playable scenes.

Getting there required multiple physical installations and fixes: a menu-to-gameplay S2DEX background operation was initially missing; later an unsupported fill target ended the session after 96 s and 2,079 tasks. Portrait/preview targets, color/depth aliases, synchronization and native audio opening needed separate work. In a subsequent live session the game reached 3,993 tasks/presents, but the trace still recorded 10,532 depth readbacks and about 1.09 GB of cumulative static mirroring. Later batching reduced the observed readbacks per task in an unmatched session. Horizontal discontinuities and flicker were reported; asynchronous scanout captures could not establish their cause. The lower backlight was also powered off by the firmware's launcher and had to be restored through its existing routine.

This was a genuine technical achievement, but the split runtime added cross-process synchronization, memory ownership, target lifetime and failure-recovery complexity to every subsequent fix. It did not offer a convincing route to stable interpolated 60 Hz gameplay. Retain the lessons, not the bridge.

## 4. Direct ARM64 conversion of the Miyoo-derived runtime

Removing IPC exposed a second problem: a whole-game ARM64 port is not just a recompile. Original N64 addresses and commands remain 32-bit, while host pointers are 64-bit. Audio tasks, relocations, VROM, overlays and S2DEX fields required independent validation. The first direct diagnostic boot aborted with stack smashing in the audio thread. A follow-up progressed further, then rejected an S2DEX background after JPEG decode. Those were concrete hardware failures despite successful build gates.

The RGDS64 Normal, Next, Foundation and Resident variants improved parts of fidelity and provided useful A/B controls. Next removed glitches observed in one session, but fog still failed and another session required ending a nonresponsive game over SSH. A Foundation experimental RDP raster mode was severely slow on the device even at a 20 Hz target. We did not establish the precise cause of every freeze, fog defect or scanout symptom.

We also evaluated a Dobra dual-panel integration and interpolated replay. A short fixed Kokiri test (same experimental Zelda/renderer build, 30 s per profile) reported 28.64 host FPS for Candidate versus 34.69 for Replay. This was an improvement within that one experiment, not an acceptable 60 FPS result or a general benchmark. There was still substantial architectural work between a working replay and a dependable product.

See [legacy experiment records](legacy-experiments.md) for the retained measurements and limitations. The common renderer and dual-display research are not failures as independent projects; they are no longer the production dependency of this game.

## 5. Ship of Harkinian / Shipwright: a separate credible route

We also investigated a native Shipwright/libultraship build, with an ARM64 ELF, Fast3D/GLES integration, stacked-panel support, VBO experiments and an OTR/O2R asset workflow. A source-only link was a useful proof. The available records do not establish a representative physical gameplay A/B against the final port or sustained 60 FPS.

Shipwright is an excellent independent project. For this particular target, adopting its entire engine, asset archive/mod ecosystem and C++ runtime would introduce another large integration surface, while still requiring a bespoke lower-screen UI and handheld tuning. We chose not to merge that engine into the C native runtime. Its separation of runtime and player-owned game assets, diagnostics and renderer references remained instructive.

## 6. A new foundation: the native OoT 3DS port

The decisive change was to start from [Andresac90's OOT-64-3DS-Port](https://github.com/Andresac90/OOT-64-3DS-Port), pinned at `2e5f586466b95fd64eb82914a1fc5e83e3de3f94`. It already provided a native game integration, a two-screen design and interpolation. We could adapt those working concepts rather than rebuild them around a shared renderer or an IPC bridge. The target uses USA 1.0 and native ARM64 Linux, with GLES/Panfrost instead of the 3DS graphics backend.

This was not an instant success. Early device builds showed an inverted Nintendo logo, no lower-screen output and a crash before gameplay. VROM and animation data, 32-bit game command layouts, audio DMA, actor initialization, platform ownership and actual touchscreen/input integration had to be repaired. The [first device report](report-1.md), [GPU and input report](gpu-overlay.md), [ABI notes](../../NATIVE-ABI.md), [local validation chronology](../../LOCAL-CANDIDATE-VALIDATION.md) and [integration audit](../../INTEGRATION-AUDIT.md) preserve that work.

The integrated native build `da9d639` was the first accepted playable foundation in this development line: 640×480 with simple_ondemand felt good to the maintainer; 3,977 game updates completed with no reported platform failure and exit status 0. Several windows reported 57–59 host swaps/s; slower windows were about 51–54. This was a qualitative gameplay acceptance, not a guarantee of locked 60 FPS or complete game coverage. See the [accepted baseline](../../APPROVED-BASELINE.md).

## 7. Fidelity and optimization were still hard

Preserving a canonical 320×240 color/depth path, one native game update at 20 Hz and real intermediate poses allowed the upper presentation target to vary without tying it to lower-screen dimensions. Culling across the replay poses, fog, depth/decal rules, alpha coverage, combiner, TMEM/tile sampling, framebuffer aliases and particles still demanded careful game-specific work. We did not trade fidelity for a synthetic benchmark: a flat-RGB diagnostic can appear much faster while effectively removing the scene's material rendering.

On the physical P1.10 benchmark, the normal renderer reached roughly 59 host swaps/s at 320×240. At 640×480 it achieved 53.48 in Kakariko, 39.82 in Zora's Domain and 52.79 in Hyrule Field; at 1024×768 those figures fell to 31.36, 18.76 and 28.24. Estimated fragment-engine load in Zora's Domain approached saturation at higher resolutions; vertex/tiler activity remained low. This is why simply changing CPU optimization flags or moving more work into another renderer is not a sound general solution.

Later P2 work itself revealed a regression: a predictive frame-budget policy rejected intermediate poses that could fit. The synthetic reproducer yielded 201 swaps with the policy and 300 without in five seconds; on the device the user reported recovery of earlier perceived cadence after turning it off, not a new speedup. Free-play medians with the budget off were 58.65 at 320×240, 55.79 at 640×480 and 44.15 at 1024×768 with a 60 target, with different scenes. Audio queue starvation and visible flicker under overload also required attention. See [controlled benchmarks](report-3.md), [profiling](report-4.md), [audio and flicker](report-5.md) and [P2 regression](report-7.md). None of these host swap counts independently measures panel scanout.

## 8. Distribution: from a private linked game to player-side preparation

A working ELF built with a ROM was not sufficient for distribution. The old fixed native layout, inline data and extraction pipeline needed a separation between code, structural recipes and player-owned game data. Work included checked reservations, overlay and VROM restoration, typed layouts, a verified runtime/recipe pair, durable first-launch cache creation, save isolation and exact archive verification. Cold-start display problems were real too: a hotfix restored the second panel but progress presentation still required work. See [preparation report](report-6.md), [ROM-free build](../../ROM-FREE-BUILD.md), [donor consolidation](../../DONOR-CONSOLIDATION.md) and [release review](../../release-review.md). Source-only compilation is a technical milestone, not proof that every byte is cleared for public redistribution.

## 9. Why this is the selected technical approach

| Design decision | Why it is preferred for this product |
| --- | --- |
| Native AArch64 game with a single integrated runtime | Avoids ARMHF/worker IPC and lets the game, renderer, audio and resource lifetimes share one controlled platform boundary. |
| Preserve the 3DS donor's game-specific interpolation and interface design | Starts with the semantics of the actual game; avoids inventing a second generic N64 runtime and an unrelated lower-screen UI. |
| GLES/Panfrost and firmware-owned display handling | Uses the GPU and existing Linux platform instead of replacing them with CPU rasterization, 3DS/PICA emulation or kernel changes. |
| Canonical game state and independent presentation targets | Retains original 20 Hz simulation, useful pause/depth behavior and two screens while providing optional 20/30/60 presentation. |
| Targeted, evidence-driven optimization | Retain exactness, reject unproven experimental policies, keep measurements separate from visual correctness. |
| Runtime plus player-side ROM preparation | Reduces build-time dependence on game data and gives users a repeatable installation and update flow. |

This is the strongest **engineering foundation for the intended RG DS Plus product** among the approaches we explored. It is not a claim that every other project is slower, that every scene now achieves 60 FPS, or that the present package has passed a matched benchmark against all previous builds. The original developers deserve credit for the work that made this possible. A future change must demonstrate a concrete benefit on this handheld rather than reopen an abandoned architecture by default.

Current entry points: [performance](../../performance.md), [development](../README.md), [local history](README.md), [release review](../../release-review.md).
