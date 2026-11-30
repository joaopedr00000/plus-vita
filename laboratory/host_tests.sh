#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
failed=0
run() {
  echo "TEST $*"
  if "$@"; then echo "PASS $*"; else echo "FAIL $*"; failed=$((failed+1)); fi
}
# Real reorder source, virtual complete-frame arrivals with reproducible faults.
if cc -std=c11 -O2 -Wall -Wextra -Werror -fsanitize=undefined -fno-sanitize-recover=all -Ivita-client/src/platform laboratory/reorder_matrix.c vita-client/src/platform/video_reorder.c -o "$out/matrix"; then
  run "$out/matrix"
else failed=$((failed+1)); fi
for t in present_slots media_recovery pcm_transition audio_repair adaptive_stream stream_options region_policy update_policy update_handoff update_direct_transaction beta_library_update; do
  echo "COMPILE $t"
  if cc -std=c11 -O2 -Wall -Wextra -Werror "vita-client/tests/test_$t.c" -o "$out/$t"; then
    run "$out/$t"
  else failed=$((failed+1)); fi
done
if cc -std=c11 -O2 -Wall -Wextra -Werror -Ivita-client/src/platform vita-client/tests/video_reorder_test.c vita-client/src/platform/video_reorder.c -o "$out/reorder"; then
  run "$out/reorder"
else failed=$((failed+1)); fi
for t in audio-queue app-workflow app-controls app-text app-font app-account-integration app-catalogue app-preview app-recovery app-branding deferred-log h264-config app-covers app-freetype; do
  run sh "tools/test-$t.sh"
done
echo "HOST_END failed=$failed"
test "$failed" -eq 0
