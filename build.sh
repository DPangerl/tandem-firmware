#!/bin/sh
# Builds app/build/tandem.fwsc on fm1-base (needs Docker). Flashes nothing.
set -eu
cd "$(dirname "$0")"
BASE=.fm1-base
PIN=6701f09b64f5ae2ec0f1a79f69b8b72af5f19bd5
[ -d $BASE ] || git clone -q https://github.com/charlesvestal/fm1-base $BASE
# ours on top of it: the fonts, the update screen, and a brightness of its own for every light, and whether the screen still takes a picture
git -C $BASE checkout -q -f $PIN
git -C $BASE submodule update --init -q -f
git -C $BASE apply "$PWD/patches/fonts.patch" "$PWD/patches/lights.patch"
git -C $BASE/bsp apply "$PWD/patches/update-screen.patch" "$PWD/patches/light-levels.patch" "$PWD/patches/screen.patch"
export X0X_FONTSET=tandem X0X_FONT_DIRS="$PWD/app/fonts"
$BASE/tools/setup_toolchain.sh --only jieli,ac79-sdk
[ -d $BASE/.venv ] || python3 -m venv $BASE/.venv
$BASE/.venv/bin/pip install -q "pillow==$(awk -F'"' '/^name = "pillow"/{getline; print $2}' $BASE/uv.lock)"
$BASE/.venv/bin/python $BASE/tools/build.py app "$@"
