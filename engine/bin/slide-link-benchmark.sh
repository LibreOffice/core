#!/usr/bin/env bash
# Runs the slide link benchmark, CppunitTest_sd_slide_link_benchmark, at full size, one case in
# one process, and collects the numbers each case reports. With --perf it also records each case
# with perf and draws flame graphs.
#
# usage: engine/bin/slide-link-benchmark.sh [--perf] [--scale <percent>] [--output <directory>]
#                                           [<test name>...]
#
#   --perf     Record each case with perf and write flame graphs. This needs perf, and
#              flamegraph.pl and stackcollapse-perf.pl on the PATH or in $FLAMEGRAPH_DIR,
#              which is a checkout of https://github.com/brendangregg/FlameGraph. Recording
#              needs /proc/sys/kernel/perf_event_paranoid to be 2 or lower.
#   --scale    The size of the generated presentations, as a percentage. The default is 100.
#   --output   Where the results go. The default is slide-link-benchmark-<date> in the
#              current directory.
#   test name  The cases to run, such as testRefreshBigSourceOneSlideChanged. The default is
#              every case.
#
# The results are results.csv, with one line for each number as <case>,<metric>,<value>, and with
# --perf one directory for each case that holds the flame graphs:
#
#   <case>[-<variant>]-whole.svg     everything the test process did, the setup included
#   <case>[-<variant>]-export.svg    writing the slides out of the source
#   <case>[-<variant>]-insert.svg    inserting the slides as links
#   <case>[-<variant>]-refresh.svg   refreshing the links
#   <case>[-<variant>]-hashes.svg    computing the content hashes of the slides
#
# A case that refreshes slide links is recorded once for each variant, "all" and "changed", so
# that the two do not mix in one graph. See the comment on the class SlideLinkBenchmark.
set -euo pipefail

ENGINE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TEST=CppunitTest_sd_slide_link_benchmark
SOURCE="$ENGINE/sd/qa/unit/SlideLinkBenchmark.cxx"

PERF=false
SCALE=100
OUTPUT="$PWD/slide-link-benchmark-$(date +%Y%m%d-%H%M%S)"
CASES=()
while [ $# -gt 0 ]; do
    case "$1" in
        --perf) PERF=true ;;
        --scale) SCALE="$2"; shift ;;
        --output) OUTPUT="$2"; shift ;;
        -h|--help) sed -n '2,29p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; exit 0 ;;
        -*) echo "unknown option: $1" >&2; exit 2 ;;
        *) CASES+=("$1") ;;
    esac
    shift
done

if [ ${#CASES[@]} -eq 0 ]; then
    mapfile -t CASES < <(sed -n 's/^CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, \(.*\))$/\1/p' "$SOURCE")
fi

if $PERF; then
    PERF_BINARY="${PERF_BINARY:-perf}"
    command -v "$PERF_BINARY" >/dev/null || { echo "perf is not installed" >&2; exit 1; }
    if [ -n "${FLAMEGRAPH_DIR:-}" ]; then
        PATH="$FLAMEGRAPH_DIR:$PATH"
    fi
    for tool in flamegraph.pl stackcollapse-perf.pl; do
        command -v "$tool" >/dev/null || {
            echo "$tool is not on the PATH. Set FLAMEGRAPH_DIR to a checkout of" \
                 "https://github.com/brendangregg/FlameGraph, or install the scripts." >&2
            exit 1
        }
    done
    PARANOID="$(cat /proc/sys/kernel/perf_event_paranoid)"
    if [ "$PARANOID" -gt 2 ] && [ "$(id -u)" -ne 0 ]; then
        echo "perf_event_paranoid is $PARANOID, so perf cannot record here." \
             "Run: sudo sysctl kernel.perf_event_paranoid=2" >&2
        exit 1
    fi
fi

mkdir -p "$OUTPUT"
OUTPUT="$(cd "$OUTPUT" && pwd)"
export SLIDE_LINK_BENCHMARK_SCALE="$SCALE"

# The test is built before anything is measured, by running its smallest case once.
echo ">>> building $TEST"
SLIDE_LINK_BENCHMARK_SCALE=1 make -C "$ENGINE" "$TEST" CPPUNIT_TEST_NAME=testInsert1Slide \
    > "$OUTPUT/build.log" 2>&1 || { tail -40 "$OUTPUT/build.log" >&2; exit 1; }

# Writes the flame graph of the stacks of one folded file that pass through the function $2,
# with that function at the root. No graph is written when no stack passes through it.
draw_stage() {
    local folded="$1" function="$2" svg="$3" title="$4"
    sed -n "s/^.*;\($function;\)/\1/p" "$folded" > "$folded.stage"
    if [ -s "$folded.stage" ]; then
        flamegraph.pl --title "$title" "$folded.stage" > "$svg"
    fi
    rm -f "$folded.stage"
}

# Runs the case $1 on its own and collects its numbers.
measure_case() {
    local name="$1"
    local log="$OUTPUT/$name.log"
    echo ">>> $name"
    SLIDE_LINK_BENCHMARK_OUTPUT="$OUTPUT/results.csv" \
        make -C "$ENGINE" "$TEST" CPPUNIT_TEST_NAME="$name" > "$log" 2>&1 \
        || { tail -40 "$log" >&2; exit 1; }
}

# Records the case $1 with perf and draws its flame graphs. A second argument names the one
# variant of its refresh to run.
record_case() {
    local name="$1" variant="${2:-}"
    local label="$name${variant:+-$variant}"
    local log="$OUTPUT/$label.perf.log"
    echo ">>> $label (perf)"
    local directory="$OUTPUT/$name"
    mkdir -p "$directory"
    local data="$directory/$label.perf.data" folded="$directory/$label.folded"
    # gbuild puts this variable in front of the test runner, so perf records that process alone.
    SLIDE_LINK_BENCHMARK_VARIANT="$variant" \
    SLIDE_LINK_BENCHMARK_OUTPUT="$OUTPUT/results-under-perf.csv" \
        make -C "$ENGINE" "$TEST" CPPUNIT_TEST_NAME="$name" \
        gb_CppunitTest_VALGRINDTOOL="$PERF_BINARY record -o $data --call-graph dwarf,32768 --user-callchains -F 499" \
        > "$log" 2>&1 || { tail -40 "$log" >&2; exit 1; }

    "$PERF_BINARY" script --no-inline -i "$data" 2>> "$log" | stackcollapse-perf.pl > "$folded"
    rm -f "$data"
    flamegraph.pl --title "$label: whole test process" "$folded" > "$directory/$label-whole.svg"
    draw_stage "$folded" 'SdXImpressDocument::exportPages' "$directory/$label-export.svg" \
        "$label: write the slides out of the source"
    draw_stage "$folded" 'SdXImpressDocument::insertPagesFromFile' "$directory/$label-insert.svg" \
        "$label: insert the slides as links"
    draw_stage "$folded" 'sd::SlideLinkManager::RefreshRecords' "$directory/$label-refresh.svg" \
        "$label: refresh the links"
    draw_stage "$folded" 'sd::ComputeSlideContentHashes' "$directory/$label-hashes.svg" \
        "$label: compute the content hashes"
}

for name in "${CASES[@]}"; do
    measure_case "$name"
done

if $PERF; then
    for name in "${CASES[@]}"; do
        # Only a refresh of slide links has two variants. Every other case has the one.
        if sed -n "/^CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, $name)\$/,/^}/p" "$SOURCE" \
            | grep -q runSlideRefresh; then
            record_case "$name" all
            record_case "$name" changed
        else
            record_case "$name"
        fi
    done
fi

echo
echo ">>> results: $OUTPUT/results.csv"
sed 's/^SLIDE_LINK_BENCHMARK,//' "$OUTPUT/results.csv" | column -t -s,
if $PERF; then
    echo
    echo ">>> flame graphs:"
    find "$OUTPUT" -name '*.svg' | sort
fi
