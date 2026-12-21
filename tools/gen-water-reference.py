#!/usr/bin/env python3
"""Verify the frozen water-spawn reference against the pinned pristine donor
and the independent mathematical rule. Does NOT generate reference by
altering source via script: tests/water-reference.c is the frozen artifact.

Checks:
  * Donor checkout is at pinned commit 2e5f5864...
  * Materialized actor z_en_encount1.c is byte-identical to pristine
  * Frozen tests/water-reference.c contains both the original predicate
    (floorY < playerY - depth) and the water-surface predicate
    (floorY < playerY + depth) as independent mathematical rules.
"""
import hashlib, subprocess, sys
from pathlib import Path

PIN = "2e5f586466b95fd64eb82914a1fc5e83e3de3f94"
ACTOR_SHA = "62f8c576132f1d0682a2816481ed3d9992a52a12b082cda67bd1501bf4b7f6fa"
ORIGINAL_PRED = "(floorY < (player->actor.world.pos.y - player->actor.depthInWater))"
WATER_PRED = "(floorY < player->actor.world.pos.y + player->actor.depthInWater)"

def main() -> int:
    donor = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("build/donor")
    reference = Path(sys.argv[2]) if len(sys.argv) > 2 else Path("tests/water-reference.c")

    head = subprocess.check_output(["git", "-C", str(donor), "rev-parse", "HEAD"], text=True).strip()
    if head != PIN:
        raise SystemExit(f"wrong donor commit: {head}")

    actor = donor / "src" / "overlays" / "actors" / "ovl_En_Encount1" / "z_en_encount1.c"
    pristine = subprocess.check_output(["git", "-C", str(donor), "show", PIN + ":" + str(actor.relative_to(donor))])
    if hashlib.sha256(pristine).hexdigest() != ACTOR_SHA:
        raise SystemExit("unexpected pristine actor SHA")
    if actor.read_bytes() != pristine:
        raise SystemExit("materialized actor is not the pinned pristine source")

    text = reference.read_text()
    if ORIGINAL_PRED not in text:
        raise SystemExit("frozen reference missing original predicate (floorY < playerY - depth)")
    if WATER_PRED not in text:
        raise SystemExit("frozen reference missing water-surface predicate (floorY < playerY + depth)")
    # Both reference entry points must be present.
    for name in ("reference_original_water_spawn", "reference_water_spawn"):
        if f"{name}(" not in text:
            raise SystemExit(f"frozen reference missing {name}")
    print("PASS: water reference frozen, provenance verified, mathematical rule present")
    return 0

if __name__ == "__main__":
    sys.exit(main())
