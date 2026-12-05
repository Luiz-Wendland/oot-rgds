# Building from Source

This repository contains the source used for the device-test package. Original build revision: `45db199f39602d969aca70f3393a5c0a2aec13d7`; the [v1.0.0 tag](https://github.com/Luiz-Wendland/oot-rgds/tree/v1.0.0) identifies the local source snapshot. No other maintainer repository is required for the current source build. See [development history](development/README.md).

## Prerequisites and build

- Linux host, C11 compiler, Python 3, SDL2 and Mesa EGL/GLES for host tests.
- Banana OS 0.6.0 AArch64 SDK and the donor revision in [`donor.lock`](../donor.lock).

Run `make test` for host regression checks. The [P2 build workflow](../.github/workflows/p2-gpu-regression.yml) records the source-only compilation and packaging commands. See the [native build guide](NATIVE-BUILD.md) and [ROM-free build guide](ROM-FREE-BUILD.md).

## Verify a package

Run from the matching source checkout, using the actual installation archive, not the outer Actions archive:

```sh
python3 -B tools/audit_package.py /path/to/oot-rgds-plus-p2-candidate.zip
```

Package verification does not establish physical compatibility or permission to distribute. See [Release review](release-review.md) and [Development](development/README.md).
