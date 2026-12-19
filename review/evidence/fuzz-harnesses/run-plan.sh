#!/bin/bash
# Runs fuzz harnesses one after another, two at a time, in libFuzzer's fork mode, the way they were
# run for the review. Nothing here is specific to one machine:
#
#   BIN=<folder with the fuzz_* programs> SEEDS=<folder written by make_seeds> RUN=<work folder> \
#   PLAN="docxml:600:r1 xopp:600:r1 roundtrip_qink:900:r1" ./run-plan.sh
#
# Each PLAN item is name:seconds:label. Per item: corpus in $RUN/corpus/<name>, log in
# $RUN/logs/<name>.<label>.log, failing inputs in $RUN/crashes/<name>/, one line in
# $RUN/summary.tsv. "touch $RUN/STOP" ends the plan after the pair that is running.
# Run it as an unprivileged user: a fuzzed reader must not be able to write files as root.
# QINK_FUZZ_KNOWN (default: differs-pattern) names the property kinds that are known and not
# reported again (see README.md).
set -u
: "${BIN:?folder with the fuzz_* programs}" "${SEEDS:?folder with the seed inputs}" "${RUN:?work folder}" "${PLAN:?name:seconds:label ...}"
declare -A SEED=( [qink_open]=qink [qink_wrapped]=wrap [docxml]=docxml [xopp]=xopp [xoj]=xoj [xmlpieces]=docxml
  [gzip]=gzip [clipboard]=clipboard [image]=image [pdf]=pdf [recovery_json]=json [background]=background
  [numbertext]= [render]=wrap [roundtrip_qink]=wrap [roundtrip_xoj]=xoj [roundtrip_xopp]=xopp )
declare -A MAXLEN=( [pdf]=262144 [numbertext]=64 [background]=4096 [recovery_json]=16384 [image]=131072 )
mkdir -p "$RUN/logs"
one() {
  n=$1; secs=$2; r=$3; len=${MAXLEN[$n]:-65536}
  mkdir -p "$RUN/corpus/$n" "$RUN/crashes/$n"
  s=${SEED[$n]}; [ -n "$s" ] && cp -n "$SEEDS/$s"/* "$RUN/corpus/$n/" 2>/dev/null
  start=$(date +%s)
  QT_QPA_PLATFORM=offscreen QINK_FUZZ_KNOWN=${QINK_FUZZ_KNOWN-differs-pattern} \
  ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:symbolize=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  nice -n 19 "$BIN/fuzz_$n" "$RUN/corpus/$n" -max_total_time=$secs -timeout=25 -rss_limit_mb=3072 \
    -malloc_limit_mb=2048 -max_len=$len -fork=1 -ignore_crashes=1 -ignore_ooms=1 -ignore_timeouts=1 \
    -artifact_prefix="$RUN/crashes/$n/" -print_final_stats=1 > "$RUN/logs/$n.$r.log" 2>&1
  end=$(date +%s)
  execs=$(grep -o "#[0-9]*: cov" "$RUN/logs/$n.$r.log" | tail -1 | tr -dc 0-9)
  printf "%s\trun %s\t%s s\texecs %s\tcrash files %s\tcorpus %s\n" $n $r $((end-start)) "${execs:-?}" \
    "$(ls "$RUN/crashes/$n" | wc -l)" "$(ls "$RUN/corpus/$n" | wc -l)" >> "$RUN/summary.tsv"
}
for item in $PLAN; do
  [ -e "$RUN/STOP" ] && break
  IFS=: read n secs r <<< "$item"
  while [ $(jobs -rp | wc -l) -ge 2 ]; do sleep 5; done
  one $n $secs $r &
done
wait
echo "plan done $(date -u +%H:%M:%S)" >> "$RUN/summary.tsv"
