#!/bin/sh
# Tests for .github/scripts/progress.sh. Run with `pnpm test:ci-scripts`.
# CI runs this file before it runs the script, on every pull request (documentation-only ones
# included), so a broken check cannot pass progress files it should refuse.

set -u
here=$(cd "$(dirname "$0")" && pwd)
script="$here/progress.sh"
failures=0
passes=0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

ok() { passes=$((passes + 1)); echo "ok   $1"; }
no() { failures=$((failures + 1)); echo "FAIL $1"; }

# fixture <dir>: a progress folder with one phase file, a README, the waiting list and the backlog.
fixture() {
  mkdir -p "$1"
  cat >"$1/phase-9-test.md" <<'EOF'
# Phase 9: Test

Plan: docs/plans/test.md

<!-- progress:summary:start -->
<!-- progress:summary:end -->

## Tasks

- [x] 1.1 First. Done in #1. (was #10)

- [x] 1.2 Second. Done in #2. (was #11)

- [ ] 1.3 Third. (was #12)

## Open follow-ups

- [ ] must: a broken thing. (was #20)

- [ ] later: idea one. (was #21)

- [ ] later: idea two. (was #22)

- [x] later: a fixed idea. Done in #3. (was #23)

## Done

#30 An old thing (closed 2026-12-01, completed)
- an archive line that looks like a list item but is not checked
EOF
  cat >"$1/README.md" <<'EOF'
# Progress

<!-- progress:summary:start -->
<!-- progress:summary:end -->

## Releases
EOF
  cat >"$1/waiting-on-owner.md" <<'EOF'
# Waiting on the owner

## Decisions

- [ ] (since 2026-12-01) Pick a name. (was #40)

## Owner actions

- [ ] (since 2026-12-02) Add the key. (was #41)

- [x] (since 2026-11-01) Old action. Done 2026-12-03. (was #42)
EOF
  cat >"$1/backlog.md" <<'EOF'
# Backlog

## Open

- [ ] must: unplaced bug. (was #50)

## Done

#51 Something (closed 2026-12-01, completed)
EOF
}

# block <file>: the lines between the summary markers.
block() { awk '/<!-- progress:summary:end -->/{f=0} f{print} /<!-- progress:summary:start -->/{f=1}' "$1"; }

echo "Counts and percentages"
d="$work/counts"; fixture "$d"
sh "$script" --write "$d" >/dev/null
want='**Tasks: 2 of 3 done (66%). Open must-fix: 1. Open later: 2.**'
[ "$(block "$d/phase-9-test.md")" = "$want" ] && ok "counts and percentage" || no "counts and percentage (got '$(block "$d/phase-9-test.md")')"

d="$work/empty"; fixture "$d"
awk '/^- \[[ x]\] 1\./{next} {print}' "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
sh "$script" --write "$d" >/dev/null
want='**No tasks yet. Open must-fix: 1. Open later: 2.**'
[ "$(block "$d/phase-9-test.md")" = "$want" ] && ok "empty phase" || no "empty phase (got '$(block "$d/phase-9-test.md")')"

echo "README table"
d="$work/readme"; fixture "$d"
sed 's/^# Phase 9: Test/# Phase 0: Zero/' "$d/phase-9-test.md" >"$d/phase-0-zero.md"
sh "$script" --write "$d" >/dev/null
want='| Phase | Tasks done | Progress | Open must-fix | Open later |
|---|---|---|---|---|
| [Phase 0: Zero](phase-0-zero.md) | 2 of 3 | 66% | 1 | 2 |
| [Phase 9: Test](phase-9-test.md) | 2 of 3 | 66% | 1 | 2 |

Waiting on the owner: 2 open ([waiting-on-owner.md](waiting-on-owner.md)). Backlog: 1 must-fix, 0 later ([backlog.md](backlog.md)).'
[ "$(block "$d/README.md")" = "$want" ] && ok "readme table" || { no "readme table"; block "$d/README.md"; }

echo "Problems --check must report"
d="$work/stale"; fixture "$d"; sh "$script" --write "$d" >/dev/null
sed 's/2 of 3 done/3 of 3 done/' "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "phase-9-test.md: generated block out of date; run sh .github/scripts/progress.sh --write" &&
  ok "stale block fails" || no "stale block fails (exit $code: $out)"

d="$work/stale-readme"; fixture "$d"; sh "$script" --write "$d" >/dev/null
sed 's/^- \[ \] 1.3/- [x] 1.3/' "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "README.md: generated block out of date" &&
  ok "a tick without --write fails on the phase file and the README" || no "a tick without --write fails (exit $code: $out)"

d="$work/badtask"; fixture "$d"; sh "$script" --write "$d" >/dev/null
sed 's/^- \[ \] 1.3/- [?] 1.3/' "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "phase-9-test.md:15:" && ok "bad task line fails with its line number" || no "bad task line fails (exit $code: $out)"

d="$work/norating"; fixture "$d"; sh "$script" --write "$d" >/dev/null
sed 's/^- \[ \] later: idea one/- [ ] idea one/' "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "must: or later:" && ok "follow-up without rating fails" || no "follow-up without rating fails (exit $code: $out)"

d="$work/backlograting"; fixture "$d"; sh "$script" --write "$d" >/dev/null
sed 's/^- \[ \] must: unplaced/- [ ] unplaced/' "$d/backlog.md" >"$d/t" && mv "$d/t" "$d/backlog.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "backlog.md:5:" && ok "backlog line without rating fails" || no "backlog line without rating fails (exit $code: $out)"

d="$work/badwait"; fixture "$d"; sh "$script" --write "$d" >/dev/null
sed 's/^- \[ \] (since 2026-12-01)/- [] (since 2026-12-01)/' "$d/waiting-on-owner.md" >"$d/t" && mv "$d/t" "$d/waiting-on-owner.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "waiting-on-owner.md:5:" && ok "bad waiting line fails" || no "bad waiting line fails (exit $code: $out)"

d="$work/nomarkers"; fixture "$d"
grep -v "progress:summary" "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "phase-9-test.md: missing the progress:summary markers" && ok "missing markers fail" || no "missing markers fail (exit $code: $out)"

d="$work/nofile"; fixture "$d"; rm "$d/backlog.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "backlog.md: missing" && ok "a missing required file fails" || no "a missing required file fails (exit $code: $out)"

d="$work/nophase"; mkdir -p "$d"; fixture "$d"; rm "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "no phase files" && ok "a folder without phase files fails" || no "a folder without phase files fails (exit $code: $out)"

echo "Writing"
d="$work/idem"; fixture "$d"
sh "$script" --write "$d" >/dev/null; cp -R "$d" "$work/idem-first"
sh "$script" --write "$d" >/dev/null
if diff -r "$d" "$work/idem-first" >/dev/null && sh "$script" --check "$d" >/dev/null 2>&1; then ok "write is idempotent and then checks clean"; else no "write is idempotent and then checks clean"; fi

d="$work/crlf"; fixture "$d"
awk '{printf "%s\r\n", $0}' "$d/phase-9-test.md" >"$d/t" && mv "$d/t" "$d/phase-9-test.md"
out=$(sh "$script" --check "$d" 2>&1); code=$?
[ "$code" -eq 1 ] && printf '%s' "$out" | grep -q "Windows line endings" && ok "Windows line endings fail" || no "Windows line endings fail (exit $code: $out)"

echo "Usage"
sh "$script" >/dev/null 2>&1; code=$?
[ "$code" -eq 2 ] && ok "no option exits 2" || no "no option exits 2 (got $code)"
sh "$script" --bogus >/dev/null 2>&1; code=$?
[ "$code" -eq 2 ] && ok "an unknown option exits 2" || no "an unknown option exits 2 (got $code)"
sh "$script" --check "$work/does-not-exist" >/dev/null 2>&1; code=$?
[ "$code" -eq 2 ] && ok "a missing folder exits 2" || no "a missing folder exits 2 (got $code)"

echo "Merging"
repo="$work/repo"
g() { git -C "$repo" -c user.name=test -c user.email=test@example.com -c core.hooksPath=/dev/null "$@"; }
git init -q -b base "$repo"
printf '## Tasks\n\n- [ ] 1.1 A. (was #1)\n\n- [ ] 1.2 B. (was #2)\n\n- [ ] 1.3 C. (was #3)\n' >"$repo/p.md"
g add p.md && g commit -qm base
g checkout -qb a && sed 's/^- \[ \] 1.1/- [x] 1.1/' "$repo/p.md" >"$repo/t" && mv "$repo/t" "$repo/p.md" && g commit -qam a
g checkout -q base && g checkout -qb b && sed 's/^- \[ \] 1.2/- [x] 1.2/' "$repo/p.md" >"$repo/t" && mv "$repo/t" "$repo/p.md" && g commit -qam b
g checkout -q base && g merge -q a
if g merge -q --no-edit b >/dev/null 2>&1 && [ "$(grep -c '^- \[x\]' "$repo/p.md")" -eq 2 ]; then
  ok "neighbouring ticks merge cleanly"
else
  no "neighbouring ticks merge cleanly"
fi

echo
echo "$passes passed, $failures failed"
[ "$failures" -eq 0 ]
