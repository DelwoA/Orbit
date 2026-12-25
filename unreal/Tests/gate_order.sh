#!/bin/sh
# Tries Scripts/gate.sh in a queue of its own: of several jobs that wait, the one of the other project comes right after the first of ours.
# Takes about ten seconds: Tests/gate_order.sh
gate="$(cd "$(dirname "$0")/../Scripts" && pwd)/gate.sh"
box=$(mktemp -d)
trap 'rm -rf "$box"' EXIT
export TMPDIR="$box"
unset ORBIT_MY_TURN
failed=0
check() { if [ "$2" = "$3" ]; then echo "  ok     $1"; else echo "  FAILED $1: expected '$3', got '$2'"; failed=1; fi; }
job() { "$gate" sh -c "sleep $2; echo $1 >>$box/order"; }

echo "sleep 1; echo theirs >>$box/order" >"$box/Western.sh"
job ours 3 &
sleep 1
job ours 1 &
job ours 1 &
sleep 0.3
/usr/bin/lockf -k "$box/orbit-heavy.lock" sh "$box/Western.sh" &
sleep 0.3
job ours 1 &
wait
check "one of theirs goes first after one of ours, and nobody is forgotten" "$(tr '\n' ' ' <"$box/order")" "ours theirs ours ours ours "
status=0
"$gate" sh -c 'exit 7' || status=$?
check "the answer of a job arrives" "$status" 7
check "and what is piped into it too" "$(echo words | "$gate" cat)" words
exit $failed
