#!/usr/bin/env bash
# Tests tools/garmin/login.sh against fake go and ssh; the fake NAS is a temporary
# directory, removed on exit. Run: bash tools/garmin/login.test.sh
set -uo pipefail

SCRIPT="$(cd "$(dirname "$0")" && pwd)/login.sh"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
failures=0

readonly REPO="$WORK/repo"
readonly NAS="$WORK/nas"
readonly NAS_DATA="$NAS/volume2/docker/garmin-sync/data"
readonly CALLS="$WORK/calls"
readonly SSH_INPUT="$WORK/ssh-input"
readonly OLD_TOKEN='{"access_token":"access-old","refresh_token":"refresh-old"}'
readonly NEW_TOKEN='{"access_token":"access-new","refresh_token":"refresh-new"}'

write_stub() {
  mkdir -p "$(dirname "$1")"
  cat > "$1"
  chmod +x "$1"
}

# Every fake logs its call and rejects arguments it does not expect.
make_local_tools() {
  write_stub "$WORK/bin/go" <<'EOF'
#!/bin/bash
echo "go $*" >> "$CALLS"
if [[ "$*" != "-C $REPO/garmin-sync run ./cmd/login" ]]; then
  echo "unexpected go $*" >&2
  exit 99
fi
printf '%s' "$FAKE_LOGIN_OUTPUT"
exit "${FAKE_LOGIN_CODE:-0}"
EOF
  # Runs the remote command inside $NAS, where only the tools of make_nas exist.
  # A broken connection delivers a part of the input, and the remote cat still succeeds.
  write_stub "$WORK/bin/ssh" <<'EOF'
#!/bin/bash
reject() { echo "unexpected ssh $*" >&2; exit 99; }
all="$*"
options=""
has_input=1
while [[ "${1:-}" == -* ]]; do
  case "$1" in
    -n) has_input=0; shift ;;
    -o) options+=" $2"; shift 2 ;;
    *) reject "$all" ;;
  esac
done
echo "ssh $all" >> "$CALLS"
[[ " $options " == *" BatchMode=yes "* && " $options " == *" ConnectTimeout=5 "* ]] || reject "$all"
[[ $# -eq 2 && "$1" == ds220 ]] || reject "$all"
[[ "${FAKE_NAS_OFFLINE:-0}" == 0 ]] || exit 255

command="${2//\/volume2/$NAS/volume2}"
if [[ "$has_input" == 0 ]]; then
  PATH="$NAS/bin" /bin/sh -c "$command" < /dev/null
elif [[ "${FAKE_BROKEN_TRANSFER:-0}" == 1 ]]; then
  head -c 10 | PATH="$NAS/bin" /bin/sh -c "$command"
  exit 255
else
  tee -a "$SSH_INPUT" | PATH="$NAS/bin" /bin/sh -c "$command"
fi
EOF
}

make_nas() {
  mkdir -p "$NAS/bin" "$NAS_DATA"
  local tool
  for tool in cat chmod mv rm; do
    ln -s "$(command -v "$tool")" "$NAS/bin/$tool"
  done
  echo "$OLD_TOKEN" > "$NAS_DATA/token.json"
  # The service accepts only the new token, unless FAKE_STATUS says otherwise
  write_stub "$NAS/bin/curl" <<'EOF'
#!/bin/bash
PATH=/usr/bin:/bin
if [[ "$*" != "-fsS --max-time 3 http://127.0.0.1:8090/api/health" ]]; then
  echo "unexpected curl $*" >&2
  exit 99
fi
status=login_required
if grep -q access-new "$NAS_DATA/token.json"; then status=ok; fi
echo "{\"status\":\"${FAKE_STATUS:-$status}\",\"version\":\"0.1.23-abc1234\"}"
EOF
}

setup() {
  rm -rf "${WORK:?}"/*
  mkdir -p "$REPO/tools/garmin" "$REPO/garmin-sync"
  cp "$SCRIPT" "$(dirname "$SCRIPT")/nas.sh" "$REPO/tools/garmin/"
  make_local_tools
  make_nas
  : > "$CALLS"
  : > "$SSH_INPUT"
}

run_login() {
  (
    cd "$REPO/garmin-sync" || exit 97
    unset NAS_HOST
    export REPO NAS NAS_DATA CALLS SSH_INPUT
    PATH="$WORK/bin:$PATH" FAKE_LOGIN_OUTPUT="${LOGIN_OUTPUT-$NEW_TOKEN}" \
      bash "$REPO/tools/garmin/login.sh" < /dev/null > "$WORK/out" 2> "$WORK/err"
  )
  echo $? > "$WORK/code"
}

check() {
  local name="$1"
  shift
  if "$@"; then
    echo "PASS $name"
  else
    echo "FAIL $name"
    cat "$WORK/out" "$WORK/err"
    failures=$((failures + 1))
  fi
}

exit_code_is() { [[ "$(cat "$WORK/code")" == "$1" ]]; }
# Whole word, because "token" also contains "ok"
output_has_word() { grep -qwF -- "$1" "$WORK/out"; }
error_has() { grep -qF -- "$1" "$WORK/err"; }
ssh_input_is() { [[ "$(cat "$SSH_INPUT")" == "$1" ]]; }
nas_token_is() { [[ "$(cat "$NAS_DATA/token.json")" == "$1" ]]; }
nas_token_mode_is() { [[ "$(stat -c %a "$NAS_DATA/token.json")" == "$1" ]]; }

written_privately_then_renamed() {
  local data=/volume2/docker/garmin-sync/data write rename
  write="$(grep -n "umask 077.*$data/token\.json\.new" "$CALLS")"
  rename="$(grep -n "mv $data/token\.json\.new $data/token\.json\$" "$CALLS")"
  [[ -n "$write" && -n "$rename" && "$write" != *"mv "* && "${write%%:*}" -lt "${rename%%:*}" ]]
}

token_is_not_shown() {
  exit_code_is 0 && ! grep -qE 'access-new|refresh-new' "$CALLS" "$WORK/out" "$WORK/err"
}

# The exit code is part of the check: a script that never ran makes no calls either
failed_without_calls() {
  exit_code_is 1 && ! grep -qE "$1" "$CALLS"
}

test_stores_the_token() {
  setup
  run_login
  check "stores the token: exit 0" exit_code_is 0
  check "stores the token: reports ok" output_has_word ok
  check "stores the token: ssh input" ssh_input_is "$NEW_TOKEN"
  check "stores the token: private file, then a separate rename" written_privately_then_renamed
  check "stores the token: new token on the NAS" nas_token_is "$NEW_TOKEN"
  check "stores the token: only the owner reads it" nas_token_mode_is 600
  check "stores the token: not in arguments or output" token_is_not_shown
}

test_still_login_required() {
  setup
  FAKE_STATUS=login_required run_login
  check "still login_required: exit 1" exit_code_is 1
  check "still login_required: token stored" nas_token_is "$NEW_TOKEN"
}

test_no_data_directory() {
  setup
  rm -r "$NAS_DATA"
  run_login
  check "no data directory: exit 1" exit_code_is 1
  check "no data directory: names the deploy command" error_has "tools/garmin/deploy.sh"
  check "no data directory: no login, nothing written" \
    failed_without_calls '^go |^ssh .*token\.json'
}

test_failed_login_keeps_the_old_token() {
  setup
  FAKE_LOGIN_CODE=1 run_login
  check "failed login keeps the old token: exit 1" exit_code_is 1
  check "failed login keeps the old token: nothing written" \
    failed_without_calls '^ssh .*token\.json'
}

test_empty_token() {
  setup
  LOGIN_OUTPUT="" run_login
  check "empty token: exit 1" exit_code_is 1
  check "empty token: nothing written" failed_without_calls '^ssh .*token\.json'
}

test_failed_transfer() {
  setup
  FAKE_BROKEN_TRANSFER=1 run_login
  check "failed transfer: exit 1" exit_code_is 1
  check "failed transfer: no rename" failed_without_calls '^ssh .*mv '
  check "failed transfer: old token kept" nas_token_is "$OLD_TOKEN"
}

test_nas_out_of_reach() {
  setup
  FAKE_NAS_OFFLINE=1 run_login
  check "NAS out of reach: exit 1" exit_code_is 1
  check "NAS out of reach: no login" failed_without_calls '^go '
}

test_stores_the_token
test_still_login_required
test_no_data_directory
test_failed_login_keeps_the_old_token
test_empty_token
test_failed_transfer
test_nas_out_of_reach

if [[ "$failures" -gt 0 ]]; then
  echo "$failures check(s) failed"
  exit 1
fi
echo "All checks passed"
