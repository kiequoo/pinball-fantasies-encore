#!/bin/sh
# Everything that needs the original games' files, as CI runs it (and as anyone who has them can): the tests on each
# release of Fantasies, with their absence a failure, and the recorded Dreams games beside PD.EXE.
# (ENCORE_ILLUSIONS: the native Illusions tables play a whole game each, as the others do; their absence is a failure too)
#   ENCORE_DATA_1994=.. ENCORE_DATA_DELUXE=.. ENCORE_DREAMS=.. ENCORE_DREAMS_1993=.. tools/ci/run-data-tests.sh <build dir>
# (the variables fetch-testdata.sh prints)
set -eu
build=${1:?build directory}
: "${ENCORE_DATA_1994:?}" "${ENCORE_DATA_DELUXE:?}" "${ENCORE_DREAMS:?}" "${ENCORE_DREAMS_1993:?}" "${ENCORE_ILLUSIONS:?}"
here=$(cd "$(dirname "$0")/../.." && pwd)
for data in "$ENCORE_DATA_1994" "$ENCORE_DATA_DELUXE"; do
  echo "== tests with Fantasies from $(basename "$data")"
  ENCORE_REQUIRE_DATA=1 ENCORE_DATA="$data" ctest --test-dir "$build" --output-on-failure
done
echo "== the recorded Dreams games beside PD.EXE"
"$here/tools/oracle/check-dreams-replays.sh" "$build" "$ENCORE_DREAMS" "$ENCORE_DREAMS_1993"
