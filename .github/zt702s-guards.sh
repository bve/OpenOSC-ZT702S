#!/bin/sh
# OpenOSC's code for the ZT703S or ZT706S alone, and the boards' capabilities: one line each, without line numbers.
# zt702s-follow.yml compares this with .github/zt702s-guards.txt, the spots already checked for the ZT-702S.
cd "$(dirname "$0")/.." || exit 1
{
  grep -rE 'OPENOSC_BOARD *(==|!=|<|>)' src include | grep -v 702 | grep -v '^include/openosc/board/current.hpp:' \
    | sed -E 's/^([^:]+):[[:space:]]*/\1: /'
  sed -n '/^struct Capabilities {/,/^};/p' include/openosc/board/capabilities.hpp \
    | grep -E '^ +[A-Za-z:]+ [A-Za-z]+;' | sed -E 's/^ +/capability: /'
} | LC_ALL=C sort
