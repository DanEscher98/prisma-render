#!/bin/sh
set -eu
cd "$(dirname "$0")"
out=../../build/nectar
mkdir -p "$out"
case "${1:-benchmark}" in
  benchmark)
    cp take.py "$out/"
    set -- -fPIC -shared -fvisibility=hidden -o "$out/seed.so" ;;
  still)
    set -- -DNECTAR_STILL -o "$out/still" ;;
  *)
    echo "Usage: sh build.sh [benchmark|still]" >&2
    exit 2 ;;
esac
"${CXX:-g++}" -std=c++20 -Iinclude -Iresearch -ffp-contract=off -O3 -pthread create.cpp "$@"
