#!/usr/bin/env bash
# Is this machine busy? Check before any timing run.
echo "host:   $(hostname -s)"
echo "cores:  $(nproc 2>/dev/null || sysctl -n hw.physicalcpu)"
echo "users:  $(who | awk '{print $1}' | sort -u | wc -l | tr -d ' ')"
uptime
echo ""
echo "Load average above ~1.0 means someone else is working. Timing runs"
echo "taken on a busy machine are not trustworthy -- wait, or switch hosts."
