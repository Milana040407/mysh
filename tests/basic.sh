#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
./mysh -c 'echo hello' | grep -qx hello
./mysh -c 'echo hello | wc -c' | grep -qx 6
./mysh -c 'false || echo yes' | grep -qx yes
./mysh -c '(echo one; echo two) | wc -l' | grep -qx 2
./mysh -c 'echo first > test-output'
grep -qx first test-output
./mysh -c 'echo second >> test-output'
tail -n 1 test-output | grep -qx second
./mysh -c 'sleep 0.05 & wait; echo waited' | grep -qx waited
rm -f test-output
echo "basic tests passed"
