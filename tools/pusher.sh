#!/usr/bin/env bash
# Formats, commits and pushes the current branch, then follows its CI run to the end (docs/ARCHITECTURE.md § 6).
# For the owner: agents never push (CLAUDE.md).
#
#   tools/pusher.sh                  format, commit everything with a message made from the changes, push, watch CI
#   tools/pusher.sh "what changed"   the same with your own message ("v<version>: " is put in front)
#   tools/pusher.sh -y ...           don't ask before committing and pushing
#
# The message made for you is "v<version>: <topics>": the ### headings the commit adds to CHANGELOG.md, else the
# bold leads of the bullets it adds there, else the parts of the tree it touches. Its body lists those bullets and
# the files. Answer "e" at the prompt to edit it first.
#
# A push to main whose version (tools/version.sh) has no tag yet is a release: CI tags it and publishes it, so the
# script says beforehand whether this push releases or only builds. Ctrl-C while watching leaves the run going.
set -euo pipefail

die() { echo "pusher.sh: $*" >&2; exit 1; }
say() { echo "pusher.sh: $*"; }
# Stops after the changes were staged: unstages them again (the files themselves keep the formatting).
abort() { git reset -q; die "$*"; }

yes=false
if [ "${1:-}" = "-y" ]; then yes=true; shift; fi
message="$*"

cd "$(dirname "$0")/.."
command -v gh > /dev/null || die "needs the GitHub CLI (gh): https://cli.github.com"
$yes || [ -t 0 ] || die "not a terminal: run with -y to go ahead without asking"
branch=$(git symbolic-ref --short -q HEAD) || die "not on a branch"
version=$(tools/version.sh)
base=$(tools/version.sh --base)
tag="v$version"

# Joins its input lines with ", ", at most four of them.
join_topics() {
    awk 'NF && !seen[$0]++' | head -n 5 | awk '{ a[NR] = $0 } END {
        for (i = 1; i <= NR && i <= 4; i++) printf "%s%s", (i > 1 ? ", " : ""), a[i]
        if (NR > 4) printf " and more" }'
}

# The commit message made from the staged changes.
auto_message() {
    local log bullets topics files
    log=$(git diff --cached -U0 -- CHANGELOG.md)
    # A bullet's bold lead ("**Boarding starts when you start it**, ...") or, without one, its first line.
    bullets=$(sed -n 's/^+- //p' <<< "$log" |
        sed -E 's/^\*\*([^*]+)\*\*.*/\1/; s/\*\*//g; s/`//g; s/[ .:;,]+$//')
    topics=$(sed -n 's/^+### //p' <<< "$log" | join_topics)
    [ -n "$topics" ] || topics=$(join_topics <<< "$bullets")
    if [ -z "$topics" ]; then
        # The parts of the tree: an aircraft module by its id, a src/ library by its folder, the rest by kind.
        topics=$(git diff --cached --name-only | awk -F/ '
            $1 == "src" && $2 == "aircraft" && NF > 3 { print $3; next }
            $1 == "src" && NF > 2 { print $2; next }
            $1 == "tests" { print "tests"; next }
            $1 == "tools" { print "tools"; next }
            $1 == ".github" { print "CI"; next }
            $1 == "data" { print "data"; next }
            $1 == "docs" || $0 ~ /\.md$/ { print "docs"; next }
            $1 == "cmake" || $1 ~ /^CMake/ { print "build"; next }
            { print $NF }' | join_topics)
    fi
    files=$(git diff --cached --name-status | head -n 30)
    printf 'v%s: %s\n' "$version" "${topics:-update}"
    [ -z "$bullets" ] || printf '\n%s\n' "$(sed 's/^/- /' <<< "$bullets")"
    printf '\nFiles:\n%s\n' "$files"
}

# 1. Format to spec: clang-format for the C++ sources, then no whitespace errors (.editorconfig; Markdown keeps its
# two-space line breaks).
tools/format.sh
git add -A
git diff --cached --check -- . ':(exclude)*.md' ||
    abort "whitespace errors above (trailing spaces, CR line ends): fix them and run again"

# 2. What CI will do with this push.
found=0
git ls-remote --exit-code --tags origin "refs/tags/$tag" > /dev/null || found=$?
[ "$found" -le 2 ] || abort "can't reach origin"
if [ "$branch" != main ]; then
    plan="build and test only (branch $branch, not main)"
elif [ "$found" -eq 0 ]; then
    plan="build and test only ($tag is already released)"
    # CLAUDE.md rule 6: a change under src/ or data/ needs a new version.
    if git rev-parse -q --verify "refs/tags/$tag" > /dev/null && ! git diff --cached --quiet "$tag" -- src data; then
        say "warning: src/ or data/ changed since $tag. Bump XN_PRERELEASE in CMakeLists.txt to release it"
    fi
else
    grep -q "^## $base\$" CHANGELOG.md || abort "CHANGELOG.md has no '## $base' section, so CI would refuse to release"
    case $version in
        *-rc.*) plan="RELEASE $tag as a prerelease (release candidate)" ;;
        *) plan="RELEASE $tag as the latest release (final)" ;;
    esac
fi

# 3. Commit.
commit=false
edit=()
if ! git diff --cached --quiet; then
    commit=true
    if [ -n "$message" ]; then
        case $message in v[0-9]*) ;; *) message="v$version: $message" ;; esac
    else
        message=$(auto_message)
    fi
    echo "----"
    echo "$message"
    echo "----"
    say "commit on $branch"
fi
say "CI will $plan"
if ! $yes; then
    read -r -p "pusher.sh: go ahead? [y/N, e = edit the message first] " answer
    case $answer in
        [yY]*) ;;
        [eE]*) edit=(-e) ;;
        *) abort "stopped; nothing was committed or pushed" ;;
    esac
fi
if $commit; then git commit -q ${edit[@]+"${edit[@]}"} -m "$message"; fi

# 4. Push. Already pushed: start a build by hand instead (workflow_dispatch builds and tests, never releases).
sha=$(git rev-parse HEAD)
runs() { gh run list --workflow build.yml --commit "$sha" --json databaseId --jq '.[].databaseId'; }
before=$(runs) # the commit's earlier runs, so the one this push starts is told apart
if [ "$(git ls-remote origin "refs/heads/$branch" | cut -f1)" = "$sha" ]; then
    say "origin/$branch is already at ${sha:0:7}: starting a build-only run"
    gh workflow run build.yml --ref "$branch"
else
    git push -u origin "$branch"
fi

# 5. Follow the run.
run=""
for _ in $(seq 30); do
    run=$(runs | grep -vxF -e "${before:-none}" | head -n 1 || true)
    [ -n "$run" ] && break
    sleep 2
done
[ -n "$run" ] || die "no CI run for ${sha:0:7} after a minute: see 'gh run list'"
gh run watch "$run" --exit-status --interval 15 || die "CI failed: 'gh run view $run --log-failed' shows why"
say "CI passed"
if [[ $plan == RELEASE* ]]; then
    say "released: $(gh release view "$tag" --json url --jq .url)"
fi
