# Native monolith development rules

Read docs/development/native-monolith.md first. The experimental branch
is not the stable release. Keep changes small and behavior-preserving.
Use direct C source in the ignored materialized donor checkout for
exploration; never commit the donor tree, ROM, extracted retail assets,
saves, generated payloads or private artifacts. Existing patches are
delivery inputs, not the preferred editor surface. No automatic delta
publication until provenance and equivalence gates are in place.

Keep the game ABI, real GBI renderer, GLES/Panfrost, canonical side effects,
20 Hz logic, both displays, saves, and source-only package gates. Prefer
explicit state ownership and narrow module interfaces. Do not add IPC,
Vulkan, generic engine abstractions or speculative hot-path overhead.
Run relevant fixtures and distinguish host/ARM64 tests from physical
hardware validation. Never modify main or publish a release from this branch.
