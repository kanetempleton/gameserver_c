#!/bin/bash
# Builds the game server: ./compile.sh  ->  ./main
# Needs gcc (Debian/Ubuntu: sudo apt-get install build-essential).
set -e
cd "$(dirname "$0")"
SOURCES=$(find . -name '*.c' -not -path './test/*' | sort)
gcc -O2 -Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function \
    -pthread -o main $SOURCES -lm
echo "built ./main"
