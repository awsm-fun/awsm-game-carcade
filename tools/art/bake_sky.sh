#!/bin/sh
# From tools/art/sky.py to what the renderer loads, in media/original/sky/. With
# `blue` or `white`: from blue_sky.py or white_sky.py, as blue_*.ktx2 or white_*.ktx2,
# with smaller reflections.
#
# the sky you see, its reflections and its light. Needs Blender, filament's cmgen, and the renderer's
# awsm-renderer-env-bake, which is not on crates.io:
#   cargo install --git https://github.com/awsm-fun/awsm-renderer awsm-renderer-env-bake-cli
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out="$here/../../media/original/sky"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"
if [ -n "${1:-}" ]; then
  script=$1_sky.py name=$1_ shine=64
else
  script=sky.py name= shine=128
fi
blender -b --python-exit-code 1 --python "$here/$script" -- "$work/sky.hdr" >/dev/null
cd "$work"
cmgen -q -s 512 -f exr -x seen sky.hdr
cmgen -q -s $shine -f exr --ibl-ld=shine sky.hdr
cmgen -q -s 32 -f exr --ibl-irradiance=light sky.hdr
faces() { dirname "$(find "$1" -name "$2" | head -1)"; }
# Not block-compressed: phones can't read BC6H. On its way, the sky is a ninth of its size or less.
bake() { awsm-renderer-env-bake --format rg11b10 --out "$1" "$2" "$3"; }
bake a --skybox-faces "$(faces seen '*px.exr')"
bake b --specular-faces "$(faces shine 'm0_px.exr')"
bake c --irradiance-faces "$(faces light 'i_px.exr')"
cp a/skybox.ktx2 "$out/${name}sky.ktx2"
cp b/env.ktx2 "$out/${name}reflections.ktx2"
cp c/irradiance.ktx2 "$out/${name}light.ktx2"
ls -l "$out" | awk 'NR > 1 { print $5, $9 }'
