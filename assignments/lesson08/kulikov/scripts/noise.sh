#!/bin/bash
set -eu
{
    for ((i=1; i<=2000; i++)); do echo "11:00:00 INFO heartbeat $i"; done
    echo "11:00:01 WARN disk almost full"
    echo "11:00:02 ERROR write failed"
} > build/noise.txt
