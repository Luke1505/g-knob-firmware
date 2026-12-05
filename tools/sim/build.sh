#!/bin/sh
# Aufruf: tools/sim/build.sh <Ausgabeordner>
set -eu
here=$(cd "$(dirname "$0")" && pwd); root=$here/../..; out=$(mkdir -p "$1" && cd "$1" && pwd)
lv=$root/firmware/managed_components/lvgl__lvgl; cj=$root/firmware/managed_components/espressif__cjson/cJSON
inc="-DLV_CONF_INCLUDE_SIMPLE -I$here -I$here/stubs -I$lv -I$lv/include -I$root/firmware/main -I$cj"
mkdir -p "$out/obj"
if [ ! -f "$out/liblv.a" ]; then
  find "$lv/src" -name '*.c' | xargs -P "$(nproc)" -I{} sh -c 'gcc -O1 -w '"$inc"' -c "$1" -o "'"$out"'/obj/$(echo "$1" | md5sum | cut -c1-16).o"' _ {}
  ar rcs "$out/liblv.a" "$out"/obj/*.o
fi
(cd "$lv/tests/src/test_files/fonts" && ld -r -b binary -o "$out/font.o" Montserrat-Bold.ttf)
gcc -O1 -g -Wall -Wno-deprecated-declarations -Wno-unused-value -fsanitize=address,undefined -fno-sanitize-recover=undefined $inc -o "$out/sim" "$here/sim.c" "$root"/firmware/main/ui.c "$root"/firmware/main/fonts.c "$root"/firmware/main/widgets.c \
  "$root"/firmware/main/ha_model.c "$root"/firmware/main/ha_menu.c "$cj/cJSON.c" "$out/font.o" "$out/liblv.a" -lm -z noexecstack
rm -f "$out"/*.ppm
(cd "$out" && TZ=Europe/Berlin ASAN_OPTIONS=detect_leaks=0 ./sim)
