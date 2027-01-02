#!/bin/sh
# Fixed jobs only. The conventional reader never opens a packed file.
# Keep the five weights-only outputs, discard the much larger paired traces.
set -eu
export OPENBLAS_NUM_THREADS=1 OMP_NUM_THREADS=1
bin=$1
source=$2
dir=$3
# Check all persistent paths up front, including outputs written by
# later processes. Direct binary invocations guard their own arguments.
for out in before.mesh restored.dense control.dense after.mesh after.dense; do
    file=$dir/$out
    if [ -L "$file" ] || [ "$source" -ef "$file" ] ||
       { [ "$#" = 4 ] && [ "$4" -ef "$file" ]; }; then
        echo "refusing aliased output $file" >&2
        exit 1
    fi
    for other in before.mesh restored.dense control.dense after.mesh after.dense; do
        if [ "$out" != "$other" ] && [ "$file" -ef "$dir/$other" ]; then
            echo "refusing shared output $file" >&2
            exit 1
        fi
    done
done
mkdir -p "$dir"
tmp=$(mktemp -d)
trap 'rm -f "$tmp/dense" "$tmp/mesh" "$tmp/bad" "$tmp/rejected" "$tmp/repacked"; rmdir "$tmp"' EXIT

pair() {
    cmp "$tmp/dense" "$tmp/mesh"
    printf '%s matched ' "$1"
    sha256sum < "$tmp/dense"
}

# A fresh process and an identical stream for each arm, including after
# restoring the adapted model. No training corpus is supplied to inference.
readout() {
    "$bin/ordinary" "$infer" "$1" "$tmp/dense"
    "$bin/structured" "$infer" "$2" "$tmp/mesh"
    pair "$3-infer"
    if [ "$infer" = infer ]; then
        "$bin/ordinary" validate "$1" "$tmp/dense" "$data"
        "$bin/structured" validate "$2" "$tmp/mesh" "$data"
        pair "$3-validate"
    fi
}

infer=preview
if [ "$#" = 4 ]; then
    data=$4
    infer=infer
fi
"$bin/convert" pack "$source" "$dir/before.mesh"
"$bin/convert" unpack "$dir/before.mesh" "$dir/restored.dense"
cmp "$source" "$dir/restored.dense"
echo "initial dense round trip matched"
readout "$source" "$dir/before.mesh" before
if [ "$infer" = infer ]; then
    "$bin/ordinary" adapt "$source" "$tmp/dense" "$data" "$dir/control.dense"
    "$bin/structured" adapt "$dir/before.mesh" "$tmp/mesh" "$data" "$dir/after.mesh"
else
    "$bin/ordinary" excerpt "$source" "$tmp/dense" "$dir/control.dense"
    "$bin/structured" excerpt "$dir/before.mesh" "$tmp/mesh" "$dir/after.mesh"
fi
pair adapt
"$bin/convert" unpack "$dir/after.mesh" "$dir/after.dense"
cmp "$dir/control.dense" "$dir/after.dense"
"$bin/convert" pack "$dir/after.dense" "$tmp/repacked"
cmp "$dir/after.mesh" "$tmp/repacked"
rm -f "$tmp/repacked"
echo "updated dense and Mesh round trips matched"
"$bin/changes" "$source" "$dir/after.dense"
readout "$dir/after.dense" "$dir/after.mesh" after

# Wrong layout, short file, trailing byte and a full-sized damaged image.
reject() {
    if "$bin/convert" pack "$1" "$tmp/rejected" 2>/dev/null; then exit 1; fi
    test ! -e "$tmp/rejected"
}
reject "$dir/before.mesh"
head -c 256 "$source" > "$tmp/bad"
reject "$tmp/bad"
cat "$source" > "$tmp/bad"
printf x >> "$tmp/bad"
reject "$tmp/bad"
cp "$source" "$tmp/bad"
dd if=/dev/zero of="$tmp/bad" bs=1 seek=8 count=64 conv=notrunc 2>/dev/null
reject "$tmp/bad"
echo "wrong layout, short, trailing and damaged images refused"
printf 'SHA256 in order: original dense, before Mesh, after Mesh, restored updated dense\n'
for path in "$source" "$dir/before.mesh" "$dir/after.mesh" "$dir/after.dense"; do
    sha256sum < "$path"
done
