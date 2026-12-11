#!/bin/sh
# Lane 1 host tests (compiles are Lane 2; see spec 002).
set -e
cd "$(dirname "$0")/../.."
g++ -std=c++17 -Wall -Wextra -Werror -O2 -o /tmp/test_milker_ota tests/host/test_milker_ota.cpp
/tmp/test_milker_ota
python3 tests/host/test_release.py
python3 tests/host/test_consistency.py
python3 tests/host/test_valve_timestamp.py
