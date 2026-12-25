#!/usr/bin/env python3
"""Host PCM determinism gate over the real SDL submit and runtime pump code."""
from __future__ import annotations

import hashlib
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def compile_probe(tmp: Path, sanitizers: bool) -> Path:
    binary = tmp / ("pcm-probe-san" if sanitizers else "pcm-probe")
    flags = ["-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror"]
    if sanitizers:
        flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    cmd = [
        *shlex.split(os.environ.get("CC", "cc")),
        *flags,
        "-I" + str(ROOT / "contracts/sdl2"),
        "-I" + str(ROOT / "contracts"),
        "-I" + str(ROOT / "port"),
        str(ROOT / "port/banana_audio.c"),
        str(ROOT / "port/runtime_audio.c"),
        str(ROOT / "tests/phase3_pcm_fixture.c"),
        "-Wl,--wrap=SDL_QueueAudio",
        "-Wl,--wrap=SDL_PauseAudioDevice",
        "-l:libSDL2-2.0.so.0",
        "-lm",
        "-o", str(binary),
    ]
    subprocess.run(cmd, check=True, cwd=ROOT)
    return binary


def run(binary: Path, tmp: Path, telemetry: int, repetition: int) -> tuple[str, str, int]:
    raw = tmp / f"pcm-t{telemetry}-r{repetition}.s16le"
    env = os.environ.copy()
    env.update({
        "SDL_AUDIODRIVER": "dummy",
        "RGDS_P3_TELEMETRY": str(telemetry),
        "P3_PCM_CAPTURE": str(raw),
    })
    env.pop("RGDS_P3_PROFILE", None)
    proc = subprocess.run([str(binary)], env=env, cwd=ROOT,
                          text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE)
    if proc.returncode:
        raise RuntimeError(f"PCM probe failed ({proc.returncode}): "
                           f"{proc.stdout}{proc.stderr}")
    data = raw.read_bytes()
    if len(data) % 4:
        raise AssertionError(f"non-stereo PCM16 capture length: {len(data)}")
    return hashlib.sha256(data).hexdigest(), proc.stdout.strip(), len(data) // 4


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="p3-pcm-") as td:
        tmp = Path(td)
        try:
            binary = compile_probe(tmp, sanitizers=True)
            sanitizer = "ASan+UBSan"
        except (subprocess.CalledProcessError, OSError) as exc:
            print(f"SKIP sanitizer build ({exc}); compiling strict unsanitized fixture")
            binary = compile_probe(tmp, sanitizers=False)
            sanitizer = "none"

        results = {(mode, rep): run(binary, tmp, mode, rep)
                   for mode in (0, 1) for rep in range(3)}
        baseline = results[(0, 0)]
        expected_sha, expected_counters, expected_frames = baseline
        def operational(counters: str) -> str:
            return " ".join(part for part in counters.split()
                            if not part.startswith("queue_observations="))
        for key, result in results.items():
            if (result[0] != expected_sha or result[2] != expected_frames
                    or operational(result[1]) != operational(expected_counters)):
                raise AssertionError(
                    f"PCM/counters/order differ at telemetry={key[0]} repeat={key[1]}: "
                    f"{result} != {baseline}"
                )
        digest, counters, frames = baseline
        print("PASS: PCM16 stereo submission stream is byte-identical across "
              "telemetry 0/1 and 3 fresh-process repetitions")
        print(f"sha256={digest}")
        print(f"captured_frames={frames} captured_bytes={frames * 4}")
        print(f"counters={counters}")
        print("note=queue_observations is telemetry-only (0 when telemetry=0); "
              "submit/drop/resync/underrun/pump counters match")
        print(f"compiler_flags=-std=c11 -O1 -g -Wall -Wextra -Werror sanitizer={sanitizer}")
        print("coverage=real banana_audio.c SDL_QueueAudio wrapper->SDL dummy; "
              "real runtime_audio.c pump/scheduler; synthetic PCM generator")


if __name__ == "__main__":
    main()
