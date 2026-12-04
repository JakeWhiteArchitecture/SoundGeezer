#!/bin/sh
# Draw every SoundGeezer screen on this computer, using the device's own
# drawing code, and save them as pictures in docs/screens/.
#
# Usage:  sh firmware/preview_screens.sh
#
# Needs g++ and the Adafruit GFX library.  PlatformIO downloads that library
# the first time the firmware is built; or point GFX_DIR at a copy of
# https://github.com/adafruit/Adafruit-GFX-Library yourself.
# The pictures are saved as .pbm; if Python with Pillow is installed they are
# also turned into one PNG sheet.
set -e
cd "$(dirname "$0")"

if [ -z "$GFX_DIR" ]; then
    GFX_DIR=".pio/libdeps/soundgeezer/Adafruit GFX Library"
fi
[ -d "$GFX_DIR/src" ] && GFX_DIR="$GFX_DIR/src"   # newer versions keep the code in src/
if [ ! -f "$GFX_DIR/Adafruit_GFX.cpp" ]; then
    echo "Cannot find the Adafruit GFX library in: $GFX_DIR"
    echo "Build the firmware once (pio run), or set GFX_DIR to a copy of the library."
    exit 1
fi

OUT=test/host_build/preview
mkdir -p "$OUT" ../docs/screens
g++ -std=c++17 -w -DARDUINO=10800 -Itest/preview/shim -I"$GFX_DIR" -Isrc \
    test/preview/preview_screens.cpp src/screen_draw.cpp "$GFX_DIR/Adafruit_GFX.cpp" \
    -o test/host_build/preview_screens
./test/host_build/preview_screens "$OUT"

if python3 -c "import PIL" 2>/dev/null; then
    python3 test/preview/make_sheet.py "$OUT" ../docs/screens/screens.png
else
    echo "Python with Pillow not found: the .pbm pictures are in firmware/$OUT"
fi
