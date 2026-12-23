#!/bin/sh
# Host tests (compiles are Lane 2/3; see specs 002/003).
set -e
cd "$(dirname "$0")/../.."
g++ -std=c++17 -Wall -Wextra -Werror -O2 -o /tmp/test_milker_ota tests/host/test_milker_ota.cpp
/tmp/test_milker_ota
g++ -std=c++17 -Wall -Wextra -Werror -O2 -o /tmp/test_milker_actuator tests/host/test_milker_actuator.cpp
/tmp/test_milker_actuator
g++ -std=c++17 -Wall -Wextra -Werror -O2 -o /tmp/test_milker_bond tests/host/test_milker_bond.cpp
/tmp/test_milker_bond
g++ -std=c++17 -Wall -Wextra -Werror -O2 -o /tmp/test_milker_reboot tests/host/test_milker_reboot.cpp
/tmp/test_milker_reboot
g++ -std=c++17 -Wall -Wextra -Werror -O2 -o /tmp/test_milker_fault tests/host/test_milker_fault.cpp
/tmp/test_milker_fault
python3 tests/host/test_release.py
python3 tests/host/test_consistency.py
python3 tests/host/test_valve_timestamp.py
python3 tests/host/test_smp_f4.py
