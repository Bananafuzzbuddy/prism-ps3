#!/bin/bash
# WSL: bash host/card32_mutants.sh [mutant numbers]   -> card32_mutants_last.txt beside host/, exit code = mutants not caught
cd "$(dirname "$0")/.."
python3 host/card32_mutants.py "$@" > card32_mutants_last.txt 2>&1
rc=$?
echo "exit $rc" >> card32_mutants_last.txt
exit $rc
