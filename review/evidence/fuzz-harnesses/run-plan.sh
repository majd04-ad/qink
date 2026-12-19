#!/bin/bash
# Second driver (a02fuzz): each "name:seconds:label" of PLAN once, two at a time, known kinds silenced.
# Logs run/logs/<name>.<label>.log, crashing inputs run/crashes2/<name>/, summary run/summary.tsv.
cd /opt/qink-review/scratch/a02fuzz
BIN=$PWD/hbuild/bin; RUN=$PWD/run
declare -A SEED=( [qink_open]=qink [qink_wrapped]=wrap [docxml]=docxml [xopp]=xopp [xoj]=xoj [xmlpieces]=docxml
  [gzip]=gzip [clipboard]=clipboard [image]=image [pdf]=pdf [recovery_json]=json [background]=background
  [numbertext]= [render]=wrap [roundtrip_qink]=wrap [roundtrip_xoj]=xoj [roundtrip_xopp]=xopp )
declare -A MAXLEN=( [pdf]=262144 [numbertext]=64 [background]=4096 [recovery_json]=16384 [image]=131072 )
one() {
  n=$1; secs=$2; r=$3; len=${MAXLEN[$n]:-65536}
  mkdir -p $RUN/corpus/$n $RUN/crashes2/$n
  s=${SEED[$n]}; [ -n "$s" ] && cp -n seeds/$s/* $RUN/corpus/$n/ 2>/dev/null
  chown -R ubuntu:ubuntu $RUN/corpus/$n $RUN/crashes2/$n
  start=$(date +%s)
  QINK_FUZZ_KNOWN=differs-pattern ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:symbolize=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  nice -n 19 /opt/qink-review/as-user.sh $BIN/fuzz_$n $RUN/corpus/$n -max_total_time=$secs -timeout=25 -rss_limit_mb=3072 \
    -malloc_limit_mb=2048 -max_len=$len -fork=1 -ignore_crashes=1 -ignore_ooms=1 -ignore_timeouts=1 \
    -artifact_prefix=$RUN/crashes2/$n/ -print_final_stats=1 > $RUN/logs/$n.$r.log 2>&1
  end=$(date +%s)
  execs=$(grep -o "#[0-9]*: cov" $RUN/logs/$n.$r.log | tail -1 | tr -dc 0-9)
  printf "%s\trun %s\t%s s\texecs %s\tcrash files %s\tcorpus %s\n" $n $r $((end-start)) "${execs:-?}" \
    "$(ls $RUN/crashes2/$n | wc -l)" "$(ls $RUN/corpus/$n | wc -l)" >> $RUN/summary.tsv
}
for item in $PLAN; do
  [ -e $RUN/STOP2 ] && break
  IFS=: read n secs r <<< "$item"
  while [ $(jobs -rp | wc -l) -ge 2 ]; do sleep 5; done
  one $n $secs $r &
done
wait
echo "drive2 done $(date -u +%H:%M:%S)" >> $RUN/summary.tsv
