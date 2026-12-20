#!/bin/sh
# Run from any directory. Only write under build/lab01.
set -eu
src=$(CDPATH='' cd "$(dirname "$0")" && pwd)
mkdir -p "$src/../../build/lab01"
cd "$src/../../build/lab01"
compile() {
    name=$1
    shift
    "${CXX:-g++}" -std=c++20 -O3 -pthread -ffp-contract=off -I"$src/include" \
        "$src/$name.cpp" -o "$name" "$@"
}

case ${1:-preview} in
    check)
        for test in optics_test fluid-test optimize; do
            compile "$test"
            "./$test" > "$test.log"
            echo "$test passed"
        done
        ;;
    water)
        compile water -fopenmp -march=native
        OMP_NUM_THREADS=4 ./water 3 cache .04 96 > water.csv
        ;;
    preview|sequence)
        compile lab
        if [ "${1:-preview}" = sequence ]; then
            node "$src/asset.mjs" 24
            ./lab 540 10 24 3 13 > motion.csv
            ./lab 540 32 24 3 2 > glass.csv
        else
            node "$src/asset.mjs" 1
            ./lab 320 4 1 3 15 > preview.csv
        fi
        ;;
    *) echo "Usage: sh run.sh [check|preview|sequence|water]" >&2; exit 2 ;;
esac
echo "Output: $PWD"
