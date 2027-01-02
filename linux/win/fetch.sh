# usage: fetch NAME SHA256 URL [ANOTHER URL]     A download that was cut off doesn't count, as it gets its name only at the end.
# As in linux/get-tools.sh; sourced by the scripts that fetch, with $dl as the folder.
fetch() {
  [ -f $dl/$1 ] || { echo "  downloading $1"; { curl -fsSL --retry 3 -o $dl/$1.part "$3" || curl -fsSL --retry 3 -o $dl/$1.part "${4:-$3}"; } && mv $dl/$1.part $dl/$1; } || return 1
  echo "$2  $dl/$1" | sha256sum -c --quiet || { echo "  $dl/$1 is not the expected file. Delete it and try again."; return 1; }
}
