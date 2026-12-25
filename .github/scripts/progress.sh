#!/bin/sh
# Generates and checks the numbers in the progress files (docs/progress; see the PR-first workflow section of AGENTS.md).
#
#   sh .github/scripts/progress.sh --write [DIR]   rewrite every generated block in place
#   sh .github/scripts/progress.sh --check [DIR]   fail if a block is out of date or a line is malformed
#
# DIR defaults to docs/progress. Exit 0 when clean, 1 when there are problems (one line each),
# 2 for bad usage. --write writes nothing while any line is malformed.
#
# The files:
#   phase-*.md            "# <title>", the summary markers, "## Tasks" (lines "- [ ] <text>" or
#                         "- [x] <text>"), "## Open follow-ups" (lines "- [ ] must: <text>",
#                         "- [ ] later: <text>", or the same with [x]); other sections are free text
#   backlog.md            "## Open" with the follow-up format
#   waiting-on-owner.md   any "- [" line is "- [ ] <text>" (open) or "- [x] <text>" (done)
#   README.md             the summary markers, filled with the table of phases
#
# The generated blocks sit between "<!-- progress:summary:start -->" and
# "<!-- progress:summary:end -->"; nobody edits them by hand. On a rebase conflict inside one,
# run --write again instead of merging by hand. Tests: progress.test.sh.

set -u
LC_ALL=C
export LC_ALL

START='<!-- progress:summary:start -->'
END='<!-- progress:summary:end -->'

usage() {
  echo "usage: sh .github/scripts/progress.sh --check|--write [DIR]" >&2
  exit 2
}

[ $# -ge 1 ] || usage
mode=$1
case "$mode" in
  --check | --write) ;;
  *) usage ;;
esac
[ $# -le 2 ] || usage
dir=${2:-docs/progress}
[ -d "$dir" ] || {
  echo "progress.sh: $dir is not a folder" >&2
  exit 2
}

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
problems="$tmp/problems"
: >"$problems"

problem() { printf '%s\n' "$1" >>"$problems"; }

# scan <kind> <file>: prints "PROBLEM <text>" lines, then one "COUNT done total must later open".
scan() {
  awk -v kind="$1" -v file="$2" '
    BEGIN { done = 0; total = 0; must = 0; later = 0; open = 0; sec = "" }
    /\r$/ && !crlf { print "PROBLEM " file ": Windows line endings (CRLF); save it with LF line endings"; crlf = 1 }
    /^## / { sec = substr($0, 4); sub(/[ \t]+$/, "", sec); next }
    kind == "phase" && sec == "Tasks" && /^- / {
      if ($0 ~ /^- \[x\] [^ ]/) { done++; total++ }
      else if ($0 ~ /^- \[ \] [^ ]/) { total++ }
      else print "PROBLEM " file ":" NR ": a task line must be \"- [ ] <text>\" or \"- [x] <text>\""
      next
    }
    ((kind == "phase" && sec == "Open follow-ups") || (kind == "backlog" && sec == "Open")) && /^- / {
      if ($0 ~ /^- \[ \] must: [^ ]/) must++
      else if ($0 ~ /^- \[ \] later: [^ ]/) later++
      else if ($0 !~ /^- \[x\] (must|later): [^ ]/)
        print "PROBLEM " file ":" NR ": a follow-up line must be \"- [ ] must: <text>\" or \"- [ ] later: <text>\" (each one says must: or later:)"
      next
    }
    kind == "waiting" && /^- \[/ {
      if ($0 ~ /^- \[ \] [^ ]/) open++
      else if ($0 !~ /^- \[x\] [^ ]/) print "PROBLEM " file ":" NR ": a line must be \"- [ ] <text>\" (open) or \"- [x] <text>\" (done)"
      next
    }
    END { print "COUNT " done " " total " " must " " later " " open }
  ' "$2"
}

# counts <scan output> <field 1-5>: one number from the COUNT line.
count() { printf '%s\n' "$1" | awk -v n="$2" '$1 == "COUNT" { print $(n + 1) }'; }

# keep_problems <scan output>: file the PROBLEM lines.
keep_problems() { printf '%s\n' "$1" | sed -n 's/^PROBLEM //p' >>"$problems"; }

# markers_ok <file>: exactly one start marker, then exactly one end marker after it.
markers_ok() {
  awk -v s="$START" -v e="$END" '
    $0 == s { ns++; if (!sl) sl = NR } $0 == e { ne++; if (!el) el = NR }
    END { exit !(ns == 1 && ne == 1 && sl < el) }
  ' "$1"
}

# with_block <file> <block file> <out>: the file with the block between its markers replaced.
with_block() {
  awk -v s="$START" -v e="$END" -v blockfile="$2" '
    $0 == s { print; while ((getline line < blockfile) > 0) print line; skip = 1; next }
    $0 == e { skip = 0 }
    !skip { print }
  ' "$1" >"$3"
}

for required in README.md waiting-on-owner.md backlog.md; do
  [ -f "$dir/$required" ] || problem "$dir/$required: missing"
done

wait_open=0
if [ -f "$dir/waiting-on-owner.md" ]; then
  out=$(scan waiting "$dir/waiting-on-owner.md"); keep_problems "$out"
  wait_open=$(count "$out" 5)
fi
backlog_must=0
backlog_later=0
if [ -f "$dir/backlog.md" ]; then
  out=$(scan backlog "$dir/backlog.md"); keep_problems "$out"
  backlog_must=$(count "$out" 3)
  backlog_later=$(count "$out" 4)
fi

rows="$tmp/rows"
: >"$rows"
: >"$tmp/generated"
phases=0
for f in "$dir"/phase-*.md; do
  [ -f "$f" ] || continue
  phases=$((phases + 1))
  name=$(basename "$f")
  title=$(sed -n 's/^# //p' "$f" | head -n 1)
  [ -n "$title" ] || problem "$f: missing its \"# <title>\" line"
  out=$(scan phase "$f"); keep_problems "$out"
  d=$(count "$out" 1); t=$(count "$out" 2); m=$(count "$out" 3); l=$(count "$out" 4)
  if [ "$t" -eq 0 ]; then
    pct=0
    printf '**No tasks yet. Open must-fix: %s. Open later: %s.**\n' "$m" "$l" >"$tmp/block"
  else
    pct=$((100 * d / t))
    printf '**Tasks: %s of %s done (%s%%). Open must-fix: %s. Open later: %s.**\n' "$d" "$t" "$pct" "$m" "$l" >"$tmp/block"
  fi
  printf '| [%s](%s) | %s of %s | %s%% | %s | %s |\n' "$title" "$name" "$d" "$t" "$pct" "$m" "$l" >>"$rows"
  if markers_ok "$f"; then
    with_block "$f" "$tmp/block" "$tmp/$name.new"
    printf '%s\n' "$f" >>"$tmp/generated"
  else
    problem "$f: missing the progress:summary markers (one start line, then one end line)"
  fi
done
[ "$phases" -gt 0 ] || problem "$dir: no phase files (phase-*.md)"

if [ -f "$dir/README.md" ]; then
  {
    echo '| Phase | Tasks done | Progress | Open must-fix | Open later |'
    echo '|---|---|---|---|---|'
    cat "$rows"
    echo
    printf 'Waiting on the owner: %s open ([waiting-on-owner.md](waiting-on-owner.md)). Backlog: %s must-fix, %s later ([backlog.md](backlog.md)).\n' \
      "$wait_open" "$backlog_must" "$backlog_later"
  } >"$tmp/block"
  if markers_ok "$dir/README.md"; then
    with_block "$dir/README.md" "$tmp/block" "$tmp/README.md.new"
    printf '%s\n' "$dir/README.md" >>"$tmp/generated"
  else
    problem "$dir/README.md: missing the progress:summary markers (one start line, then one end line)"
  fi
fi

if [ "$mode" = --write ]; then
  if [ -s "$problems" ]; then
    cat "$problems"
    echo "progress.sh: nothing written; fix the lines above first"
    exit 1
  fi
  while IFS= read -r f; do
    cmp -s "$f" "$tmp/$(basename "$f").new" || cp "$tmp/$(basename "$f").new" "$f"
  done <"$tmp/generated"
  echo "progress.sh: generated blocks up to date in $dir"
  exit 0
fi

while IFS= read -r f; do
  cmp -s "$f" "$tmp/$(basename "$f").new" ||
    problem "$f: generated block out of date; run sh .github/scripts/progress.sh --write"
done <"$tmp/generated"
if [ -s "$problems" ]; then
  cat "$problems"
  exit 1
fi
echo "progress.sh: $dir is up to date ($phases phase files)"
