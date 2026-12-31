#!/bin/sh
# All tests that run on this computer. One line per step; details only for a failure (logs in build/check/).
#   tools/dev/check.sh            everything
#   tools/dev/check.sh app tests  only these steps: yaml tests app layout api arm
set -u
cd "$(dirname "$0")/../.." || exit 2
logs=build/check; mkdir -p "$logs"
steps=${*:-yaml tests app layout api arm}
failed=0
for step in $steps; do
    case "$step" in
        yaml)   set -- tools/dev/check-yaml.rb ;;
        tests)  set -- make -C tests ;;
        app)    set -- make -j8 -C src/app test ;;
        layout) set -- make -C src/app layout ;;
        api)    set -- make -j8 -C src/api ;;
        arm)    set -- make -j8 ;;
        *) echo "unknown step: $step" >&2; exit 2 ;;
    esac
    start=$(date +%s)
    if "$@" > "$logs/$step.log" 2>&1; then
        echo "ok    $step ($(($(date +%s) - start)) s)"
    else
        failed=1
        echo "FAIL  $step ($logs/$step.log)"
        grep -E 'FAIL|error:|Error [0-9]|Assertion|new finding|^layout:' "$logs/$step.log" | head -15
    fi
done
exit $failed
