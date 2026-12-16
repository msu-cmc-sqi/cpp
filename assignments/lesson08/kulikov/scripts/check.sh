#!/bin/bash
set -eu
bash scripts/noise.sh
out=$(mktemp -d build/run.XXXXXX)
for name in db edge vague tls range level cap noise quiet badtime badlevel broken; do
    input=examples/$name.txt
    set --
    case $name in
        range) set -- 09:00:02 09:00:03 WARN ;;
        level) set -- 00:00:00 23:59:59 ERROR ;;
        noise) input=build/noise.txt ;;
    esac
    echo "$name"
    case $name in
        badtime|badlevel|broken)
            if build/blackbox "$input" "$out/$name.md"; then exit 1; fi
            test ! -e "$out/$name.md" ;;
        *) build/blackbox "$input" "$out/$name.md" "$@" ;;
    esac
done
echo "$out"
