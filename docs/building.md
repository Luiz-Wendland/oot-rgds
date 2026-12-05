# Building

The test ZIP was built from [source `45db199`](https://github.com/Luiz-Wendland/oot-rgds-native/commit/45db199f39602d969aca70f3393a5c0a2aec13d7) with the Banana OS 0.6.0 AArch64 SDK and the donor revision in [`donor.lock`](../donor.lock).

- The [P2 build workflow](../.github/workflows/p2-gpu-regression.yml) records the source-only compilation, linking and packaging steps. Use a Linux build host and the pinned donor and SDK from that workflow.
- The [native development guide](NATIVE-BUILD.md) documents the separate local reference build with a player-owned ROM.
- Run `make test` for host regression checks with a C11 compiler, Python, SDL2 and Mesa EGL/GLES.
