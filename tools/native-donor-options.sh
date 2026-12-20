#!/usr/bin/env bash
# Sourced after repo, donor and cc are set. Keep standalone ABI probes on
# the same per-source compatibility paths as the production game build.
selected="$(make -s --no-print-directory -C "$donor" -f "$repo/Makefile.native" CC="$cc" ARCH= native-donor-paths)"
donor_options() {
    extra=()
    if grep -Fxq "$1" <<<"$selected"; then
        extra=(-include "$repo/port/native_donor_paths.h")
    fi
    case "$1" in
        src/audio/internal/seqplayer.c) extra+=(-DAudio_SequencePlayerProcessSound=rgds_audio_mix_player);;
        src/audio/internal/playback.c) extra+=(-DAudio_AdsrUpdate=rgds_audio_envelope);;
    esac
}
