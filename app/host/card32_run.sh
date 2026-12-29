#!/bin/bash
# WSL: one run of card32_test.sh in its own scratch folder, output to the file named ($1, beside host/)
cd "$(dirname "$0")/.."
CARD32_B="$HOME/prism_app_host/card32_solo" bash host/card32_test.sh > "$1" 2>&1
rc=$?
echo "exit $rc" >> "$1"
exit $rc
