#!/bin/sh
# From tools/art/sky.py to what the renderer loads, in media/original/sky/. With
# `blue`: from blue_sky.py, as blue_*.ktx2, smaller and without a sharp one.
#
# the sky you see (a small one first, a sharp one that follows), its reflections
# and its light. Needs Blender, filament's cmgen, and the renderer's
# awsm-renderer-env-bake, which is not on crates.io:
#   cargo install --git https://github.com/awsm-fun/awsm-renderer awsm-renderer-env-bake-cli
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out="$here/../../media/original/sky"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"
if [ "${1:-}" = blue ]; then
  script=blue_sky.py name=blue_ shine=64
else
  script=sky.py name= shine=128
fi
blender -b --python-exit-code 1 --python "$here/$script" -- "$work/sky.hdr" >/dev/null
cd "$work"
cmgen -q -s 128 -f exr -x small sky.hdr
cmgen -q -s 512 -f exr -x sharp sky.hdr
cmgen -q -s $shine -f exr --ibl-ld=shine sky.hdr
cmgen -q -s 32 -f exr --ibl-irradiance=light sky.hdr
faces() { dirname "$(find "$1" -name "$2" | head -1)"; }
# Not block-compressed: phones can't read BC6H.
bake() { awsm-renderer-env-bake --format rg11b10 --out "$1" "$2" "$3"; }
bake a --skybox-faces "$(faces small '*px.exr')"
bake b --skybox-faces "$(faces sharp '*px.exr')"
bake c --specular-faces "$(faces shine 'm0_px.exr')"
bake d --irradiance-faces "$(faces light 'i_px.exr')"
cp a/skybox.ktx2 "$out/${name}sky_small.ktx2"
[ -n "$name" ] || cp b/skybox.ktx2 "$out/sky.ktx2"
cp c/env.ktx2 "$out/${name}reflections.ktx2"
cp d/irradiance.ktx2 "$out/${name}light.ktx2"
ls -l "$out" | awk 'NR > 1 { print $5, $9 }'
