#!/bin/bash
# Miniatury do kafelkowego menu (assets/ui/miniatury/*.jpg) - renderowane przez sama gre (headless).
# Uzycie: tools/miniatury.sh   (z katalogu projektu, po zbudowaniu build/er75sim)
set -e
OUT=assets/ui/miniatury; TMP=$(mktemp -d); mkdir -p "$OUT"
r() {  # nazwa, parametry...
    local n=$1; shift
    local args=()
    for kv in "$@"; do args+=(--set "$kv"); done
    ./build/er75sim --headless --width 1280 --height 720 --dt 0.0333 --frames 60 --screenshot "$TMP/$n.png" \
        --set hud=0 "${args[@]}" > /dev/null 2>&1
    python3 -c "from PIL import Image; Image.open('$TMP/$n.png').convert('RGB').resize((480,270), Image.LANCZOS).save('$OUT/$n.jpg', quality=86)"
    echo "$n"
}
IC="vehicle=1 coaches=5 autostart=1 s=2050 camera=orbit orbit=-2.35,0.09,40,45"
r poj_er75        vehicle=0 autostart=1 s=840 camera=orbit orbit=2.4,0.10,24,-24 time=13
r poj_vectron     vehicle=1 coaches=0 autostart=1 s=840 camera=orbit orbit=2.45,0.10,30,0 time=13
r poj_vectron_ic  $IC time=13
r start_zajezdnia vehicle=0 s=215 camera=orbit orbit=2.2,0.30,60,0 time=13
r start_1         vehicle=0 s=840 camera=orbit orbit=1.9,0.35,70,0 time=13
r start_2         vehicle=0 s=3630 camera=orbit orbit=1.9,0.35,70,0 time=13
r start_3         vehicle=0 s=9430 camera=orbit orbit=1.9,0.35,70,0 time=13
i=0; for t in 5.5 8 13 16.5 19.6 22.5; do r pora_$i $IC time=$t; i=$((i+1)); done
i=0; for cl in 0.08 0.45 0.9; do r pogoda_$i $IC time=15 clouds=$cl; i=$((i+1)); done
r stan_zimny      vehicle=1 coaches=0 camera=cab time=13
r stan_gotowy     vehicle=1 coaches=0 autostart=1 camera=cab time=13
r menu_nowa       vehicle=1 coaches=5 autostart=1 s=2050 camera=orbit orbit=-2.5,0.10,44,40 time=19.3
r menu_poradnik   vehicle=0 autostart=1 camera=cab time=13
r menu_ustawienia vehicle=0 s=9430 camera=orbit orbit=1.6,0.5,140,0 time=8
rm -rf "$TMP"
