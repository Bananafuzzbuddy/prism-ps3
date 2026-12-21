#!/bin/bash
# 0.97 test 9: Network games, app side, on the PC: the kit's own tests (lr/netsrv/app_ns/host, now against lr/app/src),
# lr/app's ne_cfg_test on the changed ne_cfg.c, the netgames rules, nsrc.c compiling for Linux with -Werror.
set -u -o pipefail
H="$(cd "$(dirname "$0")" && pwd)"; S="${NG_SRC:-$H/../src}"; B="$HOME/prism_app_host/netsrv"; mkdir -p "$B"; rc=0
gcc -O2 -Wall -Wextra -I"$S" "$H/nsrc_test.c" "$S/nsrc_core.c" -o "$B/nsrc_test" && "$B/nsrc_test" | tail -1 || rc=1
gcc -O2 -Wall -I"$S" "$H/nsrc_cfg_test.c" "$S/nsrc_core.c" "$S/ne_cfg.c" -o "$B/nsrc_cfg_test" && "$B/nsrc_cfg_test" | tail -1 || rc=1
gcc -O2 -Wall -I"$S" "$H/ne_cfg_test.c" "$S/ne_cfg.c" -o "$B/ne_cfg_test" && "$B/ne_cfg_test" | tail -1 || rc=1
gcc -O2 -Wall -Wextra -fsanitize=address,undefined -I"$S" "$H/netgames_test.c" "$S/netgames_core.c" "$S/nsrc_core.c" "$S/ne_gate.c" -o "$B/netgames_test" && "$B/netgames_test" | tail -3 || rc=1
gcc -O2 -Wall -Wextra -Werror -I"$S" -c "$S/nsrc.c" -o "$B/nsrc_linux.o" || rc=1
echo "netsrv rc=$rc"; exit $rc
