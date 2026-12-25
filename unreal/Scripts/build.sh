#!/bin/sh
# Compiles Orbit. Usage: Scripts/build.sh [OrbitEditor | Orbit] [Development | Shipping]
set -eu
exec "$(dirname "$0")/gate.sh" "$(dirname "$0")/stage.sh" "$@"
