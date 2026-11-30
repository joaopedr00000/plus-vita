#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for t in present_slots media_recovery pcm_transition audio_repair adaptive_stream stream_options region_policy update_policy update_handoff update_direct_transaction beta_library_update; do
  echo "TEST $t"
  cc -std=c11 -O2 -Wall -Wextra -Werror "vita-client/tests/test_$t.c" -o "$out/$t"
  "$out/$t"
done
cc -std=c11 -O2 -Wall -Wextra -Werror -Ivita-client/src/platform vita-client/tests/video_reorder_test.c vita-client/src/platform/video_reorder.c -o "$out/reorder"
"$out/reorder"
for t in audio-queue app-workflow app-controls app-text app-font app-account-integration app-catalogue app-preview app-recovery app-branding deferred-log h264-config app-covers app-freetype; do
  echo "TEST $t"
  sh "tools/test-$t.sh"
done
