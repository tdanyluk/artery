#!/bin/bash
# Names the first Clang that is new enough: 19, as the window's code uses #embed. Ubuntu 24.04 has 18 as its usual one.
for c in clang clang-23 clang-22 clang-21 clang-20 clang-19; do
  command -v $c > /dev/null && [ "$(echo __clang_major__ | $c -E -P -x c -)" -ge 19 ] && { echo $c; exit; }
done
exit 1
