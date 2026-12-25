#!/usr/bin/env bash
# Shared host and ARM64 fixture; use the production actor bindings.
for actor in src/code/z_en_item00.c src/overlays/actors/ovl_En_Tk/z_en_tk.c; do
    donor_options "$actor"
    "$cc" "${flags[@]}" -I"$repo/port" "${extra[@]}" -c "$repo/tests/native-dampe.c" -o "$tmp/${actor##*/}.o"
done
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -Wl,--gc-sections -static -no-pie \
    "$repo/port/native_gameplay.c" "$tmp/z_en_item00.c.o" "$tmp/z_en_tk.c.o" -o "$tmp/dampe"
"$qemu" "$tmp/dampe"
echo 'PASS: Dampe spawn failure, abandonment, toggle, collection and legacy flag'
donor_options src/overlays/actors/ovl_En_G_Switch/z_en_g_switch.c
"$cc" "${flags[@]}" -I"$repo/port" "${extra[@]}" -c "$repo/tests/native-silver.c" -o "$tmp/silver.o"
"$cc" "${flags[@]}" -I"$repo/port" -ffunction-sections -Wl,--gc-sections -static -no-pie \
    "$repo/port/native_gameplay.c" "$tmp/silver.o" -o "$tmp/silver"
"$qemu" "$tmp/silver"
echo 'PASS: ten silver rupee pitches, out-of-range notes and both completion paths'
