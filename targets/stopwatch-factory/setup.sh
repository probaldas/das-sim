#!/bin/zsh
# One-time setup for the factory firmware target (run from this folder).
#  1. clones M5Stack's M5StopWatch-UserDemo next to the Projects folder,
#  2. fetches its components (its own fetch_repos.py),
#  3. bakes its images the way its CMake build does (tools/asset_baker).
set -e
ROOT=${0:A:h}/../../../stopwatch-factory
SRC=$ROOT/src
OUT=$ROOT/generated/stopwatch_assets
[[ -d $SRC ]] || git clone https://github.com/m5stack/M5StopWatch-UserDemo.git "$SRC"
python3 "$SRC/fetch_repos.py"
mkdir -p "$OUT"
imgs=(alarm_icon go_home_guide icon_badge icon_bat_lightning icon_clock icon_fft icon_imu
      icon_indicator_left icon_indicator_right icon_lucky_wheel icon_setup icon_stopwatch
      icon_watch_face icon_fluidbox watch_face/classic/classic_hour_hand
      watch_face/classic/classic_minute_hand watch_face/classic/classic_second_hand)
for d in {0..9}; do imgs+=(watch_face/big_number/big_number_$d); done
for a in $imgs; do
  python3 "$SRC/tools/asset_baker/bake_image.py" "$SRC/main/assets/images/$a.pam" "$OUT/${a:t}.h" --rgb565-swapped
done
python3 "$SRC/tools/asset_baker/bake_classic_dial.py" "$OUT/classic_dial.h" --rgb565-swapped
echo "Ready: pio run -t exec"
