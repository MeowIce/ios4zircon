#!/usr/bin/env bash
# Re-check every row of REFS.md against GitHub. Exit 1 on any drift, naming the repo, branch and both commits.
set -euo pipefail
cd "$(dirname "$0")/.."
fail=0
while IFS='|' read -r _ repo branch commit _; do
	repo=$(echo "$repo" | sed -E 's/.*\[([^]]+)\].*/\1/')
	branch=$(echo "$branch" | tr -d ' `')
	commit=$(echo "$commit" | tr -d '` ')
	[ -n "$repo" ] || continue
	[[ "$repo" == */* ]] || continue
	live=$(git ls-remote "https://github.com/$repo" "refs/heads/$branch" | cut -f1)
	if [ "$live" != "$commit" ]; then
		echo "DRIFT $repo $branch: REFS.md has $commit, GitHub has ${live:-missing}"
		fail=1
	fi
done < <(grep -E '^\| \[[^]]+\]\(https://github.com/' REFS.md)
if [ "$fail" = 0 ]; then echo "REFS.md: all rows match GitHub"; fi
exit "$fail"
