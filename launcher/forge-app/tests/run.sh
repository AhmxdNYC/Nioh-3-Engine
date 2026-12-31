#!/usr/bin/env bash
# All tests of the app, in groups side by side: every group is a program of its own, because the core keeps some things for the whole
# program. The last group is everything the others do not name, and the sum has to be the number of tests there are: none gets lost.
#   tests/run.sh [Debug|Release]      DOTNET names another dotnet; DOTNET_BUILD one that may use the network to restore packages.
set -u
cd "$(dirname "$0")/.."
config=${1:-Debug} run=${DOTNET:-dotnet} out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
groups=("Pictures DialogTests MenuTests" "SettingsPageTests StartTests" "HotkeysPageTests KeysOnlyTests" "ShellTests UninstallTests" "SavesPageTests OutfitTests SendTests" "ToolsPageTests FoldersPageTests" "ModListTests OneModTests InstallTests SearchTests" "WindowTests CommandLineTests ClickTests ProgramTests")
alone="SpeedTests"  # measures time: runs after the others, not beside them

for program in "$run" "${DOTNET_BUILD:-$run}"; do
  $program --version > "$out/version" 2>&1 && continue
  echo "The tests need the .NET 10 SDK, and \"$program\" does not start one:" >&2
  sed -n 1,3p "$out/version" >&2
  echo "Install it, or name it: DOTNET=/path/to/dotnet tests/run.sh" >&2
  exit 1
done

${DOTNET_BUILD:-$run} build tests -c "$config" -v quiet --nologo > "$out/build" 2>&1 || { cat "$out/build"; exit 1; }
start=$SECONDS filters=() rest=""
for group in "${groups[@]}" "$alone"; do
  filter=""
  for name in $group; do
    filter+="${filter:+|}FullyQualifiedName~.$name."
    rest+="${rest:+&}FullyQualifiedName!~.$name."
  done
  filters+=("$filter")
done
filters+=("$rest")
group() { $run test tests -c "$config" --no-build --nologo --filter "${filters[$1]}" > "$out/$1" 2>&1; }
for i in "${!filters[@]}"; do
  [[ $i == "${#groups[@]}" ]] || group "$i" &
done
$run test tests -c "$config" --no-build --nologo --list-tests > "$out/all" 2>&1 &
wait
group "${#groups[@]}"
want=$(grep -c '^    Forge\.App\.Tests\.' "$out/all") ran=0 failed=0 skipped=0 bad=0
for i in "${!filters[@]}"; do
  line=$(grep -E '^(Passed|Failed)! ' "$out/$i") || line="group $i did not finish"
  echo "$line"
  [[ $line == Passed!* ]] || { bad=1; grep -vE '^\s+at (Avalonia|Xunit|System)' "$out/$i"; }
  failed=$((failed + $(sed -nE 's/.*Failed: *([0-9]+),.*/\1/p' <<< "$line" | grep . || echo 0)))
  skipped=$((skipped + $(sed -nE 's/.*Skipped: *([0-9]+),.*/\1/p' <<< "$line" | grep . || echo 0)))
  ran=$((ran + $(sed -nE 's/.*Total: *([0-9]+).*/\1/p' <<< "$line" | grep . || echo 0)))
done
text="$((ran - failed - skipped)) of $want passed"
[[ $failed == 0 ]] || text+=", $failed failed"
[[ $skipped == 0 ]] || text+=", $skipped skipped (only for the other system)"
[[ $ran == "$want" ]] || text+=", $((want - ran)) did not run"
echo "$text, $((SECONDS - start)) s"
[[ $bad == 0 && $ran == "$want" && $want -gt 0 ]]
