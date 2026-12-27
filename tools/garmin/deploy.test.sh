#!/usr/bin/env bash
# Tests tools/garmin/deploy.sh against fake git, podman and ssh; the fake NAS is a
# temporary directory, removed on exit. Run: bash tools/garmin/deploy.test.sh
set -uo pipefail

SCRIPT="$(cd "$(dirname "$0")" && pwd)/deploy.sh"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
failures=0

readonly REPO="$WORK/repo"
readonly NAS="$WORK/nas"
readonly NAS_APP="$NAS/volume2/docker/garmin-sync"
readonly CALLS="$WORK/calls"
readonly NEW_HEALTH='{"status":"ok","version":"0.1.23-abc1234"}'
readonly OLD_HEALTH='{"status":"ok","version":"0.1.22-aaaaaaa"}'
readonly NO_ANSWER='no answer'

write_stub() {
  mkdir -p "$(dirname "$1")"
  cat > "$1"
  chmod +x "$1"
}

# Every fake logs its call and rejects arguments it does not expect.
make_local_tools() {
  write_stub "$WORK/bin/git" <<'EOF'
#!/bin/bash
echo "git $*" >> "$CALLS"
case "$*" in
  "-C $REPO status --porcelain") printf '%s' "${FAKE_GIT_STATUS:-}" ;;
  "-C $REPO rev-parse --short HEAD") echo abc1234 ;;
  *) echo "unexpected git $*" >&2; exit 99 ;;
esac
EOF
  write_stub "$WORK/bin/podman" <<'EOF'
#!/bin/bash
echo "podman $*" >> "$CALLS"
image=localhost/garmin-sync:0.1.23-abc1234
case "$*" in
  "build --platform linux/amd64 --build-arg VERSION=0.1.23-abc1234 -t $image $REPO/garmin-sync")
    exit "${FAKE_BUILD_CODE:-0}" ;;
  "save $image") echo "archive of $image" ;;
  *) echo "unexpected podman $*" >&2; exit 99 ;;
esac
EOF
  # Runs the remote command inside $NAS, where only the tools of make_nas exist,
  # then logs which deployed files the command changed.
  write_stub "$WORK/bin/ssh" <<'EOF'
#!/bin/bash
reject() { echo "unexpected ssh $*" >&2; exit 99; }
all="$*"
options=""
no_input=""
while [[ "${1:-}" == -* ]]; do
  case "$1" in
    -n) exec < /dev/null; no_input="-n "; shift ;;
    -o) options+=" $2"; shift 2 ;;
    *) reject "$all" ;;
  esac
done
[[ " $options " == *" BatchMode=yes "* && " $options " == *" ConnectTimeout=5 "* ]] || reject "$all"
[[ $# -eq 2 && "$1" == ds220 ]] || reject "$all"
echo "ssh $no_input$2" >> "$CALLS"

command="${2//\/volume2/$NAS/volume2}"
command="${command//\/usr\/local\/bin\/docker/$NAS/usr/local/bin/docker}"
PATH="$NAS/bin" /bin/sh -c "$command"
code=$?
for file in compose.yaml .env; do
  if ! cmp -s "$NAS_APP/$file" "$NAS/seen/$file"; then
    echo "write $file" >> "$CALLS"
    cp "$NAS_APP/$file" "$NAS/seen/$file"
  fi
done
exit "$code"
EOF
}

make_nas() {
  mkdir -p "$NAS/bin" "$NAS/seen" "$NAS_APP/data"
  local tool
  for tool in cat chmod mkdir mv rm; do
    ln -s "$(command -v "$tool")" "$NAS/bin/$tool"
  done
  echo "services: old" > "$NAS_APP/compose.yaml"
  echo "GARMIN_SYNC_VERSION=0.1.22-aaaaaaa" > "$NAS_APP/.env"
  cp "$NAS_APP/compose.yaml" "$NAS_APP/.env" "$NAS/seen/"
  echo "PANEL_ORIGINS=http://tread.local" > "$NAS_APP/garmin-sync.env"
  echo "saved token" > "$NAS_APP/data/token.json"
  chmod 755 "$NAS_APP/data"

  write_stub "$NAS/usr/local/bin/docker" <<'EOF'
#!/bin/bash
PATH=/usr/bin:/bin
echo "docker $*" >> "$CALLS"
case "$*" in
  "compose version") echo "Docker Compose version v2.20.1" ;;
  load)
    [[ "$(cat)" == "archive of localhost/garmin-sync:0.1.23-abc1234" ]] || exit 98
    exit "${FAKE_LOAD_CODE:-0}" ;;
  "compose up -d") [[ "$PWD" == "$NAS_APP" ]] || exit 98 ;;
  "logs --tail 50 garmin-sync") echo "container log line" >&2 ;;
  *) echo "unexpected docker $*" >&2; exit 99 ;;
esac
EOF
  # Each call takes the next line of $WORK/health; the last line repeats
  write_stub "$NAS/bin/curl" <<'EOF'
#!/bin/bash
PATH=/usr/bin:/bin
if [[ "$*" != "-fsS --max-time 3 http://127.0.0.1:8090/api/health" ]]; then
  echo "unexpected curl $*" >&2
  exit 99
fi
answer="$(head -n 1 "$HEALTH")"
if [[ "$(wc -l < "$HEALTH")" -gt 1 ]]; then sed -i 1d "$HEALTH"; fi
if [[ "$answer" == "no answer" ]]; then exit 7; fi
echo "$answer"
EOF
}

setup() {
  rm -rf "${WORK:?}"/*
  mkdir -p "$REPO/tools/garmin" "$REPO/garmin-sync/deploy"
  cp "$SCRIPT" "$(dirname "$SCRIPT")/nas.sh" "$REPO/tools/garmin/"
  echo "0.1.23" > "$REPO/VERSION"
  echo "services: new" > "$REPO/garmin-sync/deploy/compose.yaml"
  make_local_tools
  make_nas
  : > "$CALLS"
}

# A PATH with the fakes and only the listed system tools
path_with_only() {
  mkdir -p "$WORK/tools"
  local tool
  for tool in "$@"; do
    ln -s "$(command -v "$tool")" "$WORK/tools/$tool"
  done
  echo "$WORK/bin:$WORK/tools"
}

# Arguments are the consecutive health answers of the NAS; ARGUMENT goes to deploy.sh
run_deploy() {
  printf '%s\n' "$@" > "$WORK/health"
  (
    cd "$REPO/garmin-sync" || exit 97
    unset NAS_HOST
    export REPO NAS NAS_APP CALLS HEALTH="$WORK/health"
    PATH="${TOOLS_PATH:-$WORK/bin:$PATH}" \
      DEPLOY_WAIT_ATTEMPTS="${ATTEMPTS:-2}" DEPLOY_WAIT_INTERVAL_S="${INTERVAL_S:-0}" \
      bash "$REPO/tools/garmin/deploy.sh" ${ARGUMENT:+"$ARGUMENT"} > "$WORK/out" 2> "$WORK/err"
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
output_has() { grep -qF -- "$1" "$WORK/out"; }
error_has() { grep -qF -- "$1" "$WORK/err"; }
error_is() { [[ "$(cat "$WORK/err")" == "$1" ]]; }
same_file() { cmp -s "$1" "$2"; }
nas_env_is() { [[ "$(cat "$NAS_APP/.env")" == "$1" ]]; }
data_mode_is() { [[ "$(stat -c %a "$NAS_APP/data")" == "$1" ]]; }

deployment_steps_are() {
  [[ "$(grep -E '^(podman build|docker load|write|docker compose up)' "$CALLS")" == "$1" ]]
}

ssh_calls_with_input_are() {
  [[ "$(grep '^ssh ' "$CALLS" | grep -v '^ssh -n ')" == "$1" ]]
}

# The exit code is part of the check: a script that never ran makes no calls either
failed_without_calls() {
  exit_code_is 1 && ! grep -qE "^($1)" "$CALLS"
}

deployed_without_touching_token() {
  exit_code_is 0 && grep -q '^ssh ' "$CALLS" && ! grep -q '^ssh .*token\.json' "$CALLS" &&
    [[ "$(cat "$NAS_APP/data/token.json")" == "saved token" ]]
}

test_deploys_the_new_version() {
  setup
  run_deploy "$NEW_HEALTH"
  check "deploys the new version: exit 0" exit_code_is 0
  check "deploys the new version: steps in order" deployment_steps_are \
"podman build --platform linux/amd64 --build-arg VERSION=0.1.23-abc1234 -t localhost/garmin-sync:0.1.23-abc1234 $REPO/garmin-sync
docker load
write compose.yaml
write .env
docker compose up -d"
  check "deploys the new version: compose.yaml from the repo" \
    same_file "$REPO/garmin-sync/deploy/compose.yaml" "$NAS_APP/compose.yaml"
  check "deploys the new version: version in .env" nas_env_is "GARMIN_SYNC_VERSION=0.1.23-abc1234"
  check "deploys the new version: private data directory" data_mode_is 700
}

test_login_required_is_a_success() {
  setup
  run_deploy '{"status":"login_required","version":"0.1.23-abc1234"}'
  check "login_required is a success: exit 0" exit_code_is 0
  check "login_required is a success: names the login command" output_has "tools/garmin/login.sh"
}

test_waits_for_the_new_version() {
  setup
  ATTEMPTS=3 run_deploy "$NO_ANSWER" "$OLD_HEALTH" "$NEW_HEALTH"
  check "waits for the new version: exit 0" exit_code_is 0
}

test_old_version_stays() {
  setup
  run_deploy "$OLD_HEALTH"
  check "old version stays: exit 1" exit_code_is 1
  check "old version stays: last health answer" error_has "$OLD_HEALTH"
  check "old version stays: container logs" error_has "container log line"
}

test_dirty_tree() {
  setup
  FAKE_GIT_STATUS=" M README.md" run_deploy "$NEW_HEALTH"
  check "dirty tree: exit 1" exit_code_is 1
  check "dirty tree: message" error_is \
    "deploy: uncommitted changes; commit them first, the version names a commit"
  check "dirty tree: no podman or ssh" failed_without_calls "podman|ssh"
}

test_missing_configuration() {
  setup
  rm "$NAS_APP/garmin-sync.env"
  run_deploy "$NEW_HEALTH"
  check "missing configuration: exit 1" exit_code_is 1
  check "missing configuration: names the file" \
    error_has "/volume2/docker/garmin-sync/garmin-sync.env"
  check "missing configuration: points to README" error_has "README"
  check "missing configuration: nothing built" failed_without_calls "podman build"
}

test_failed_build() {
  setup
  FAKE_BUILD_CODE=1 run_deploy "$NEW_HEALTH"
  check "failed build: exit 1" exit_code_is 1
  check "failed build: old version kept" failed_without_calls "write .env|docker compose up"
}

test_failed_transfer() {
  setup
  FAKE_LOAD_CODE=1 run_deploy "$NEW_HEALTH"
  check "failed transfer: exit 1" exit_code_is 1
  check "failed transfer: old version kept" failed_without_calls "write .env|docker compose up"
}

test_token_stays() {
  setup
  run_deploy "$NEW_HEALTH"
  check "token stays: no ssh call names it" deployed_without_touching_token
}

test_ssh_without_input_uses_n() {
  setup
  run_deploy "$NEW_HEALTH"
  check "ssh without input uses -n: exit 0" exit_code_is 0
  check "ssh without input uses -n: only these calls read input" ssh_calls_with_input_are \
"ssh /usr/local/bin/docker load
ssh cat > /volume2/docker/garmin-sync/compose.yaml.new && mv /volume2/docker/garmin-sync/compose.yaml.new /volume2/docker/garmin-sync/compose.yaml
ssh cat > /volume2/docker/garmin-sync/.env.new && mv /volume2/docker/garmin-sync/.env.new /volume2/docker/garmin-sync/.env"
}

test_rejects_arguments() {
  setup
  ARGUMENT=other-nas run_deploy "$NEW_HEALTH"
  check "rejects arguments: message" error_is \
    "deploy: takes no arguments; set NAS_HOST to choose the NAS"
  check "rejects arguments: exit 1, no podman or ssh" failed_without_calls "podman|ssh"
}

test_invalid_version() {
  local version
  for version in "0.1.23 x" "0.1;rm"; do
    setup
    echo "$version" > "$REPO/VERSION"
    run_deploy "$NEW_HEALTH"
    check "invalid version '$version': message" error_is \
      "deploy: invalid version: $version-abc1234"
    check "invalid version '$version': exit 1, no podman or ssh" \
      failed_without_calls "podman|ssh"
  done
}

test_missing_jq() {
  setup
  TOOLS_PATH="$(path_with_only bash dirname)" run_deploy "$NEW_HEALTH"
  check "missing jq: message" error_is "deploy: jq not found; install it on this computer"
  check "missing jq: exit 1, no podman or ssh" failed_without_calls "podman|ssh"
}

test_missing_podman() {
  setup
  rm "$WORK/bin/podman"
  TOOLS_PATH="$(path_with_only bash dirname jq)" run_deploy "$NEW_HEALTH"
  check "missing podman: message" error_is \
    "deploy: podman not found; install it on this computer"
  check "missing podman: exit 1, no ssh" failed_without_calls "ssh"
}

test_invalid_wait_settings() {
  local attempts
  for attempts in abc 0 08; do
    setup
    ATTEMPTS="$attempts" run_deploy "$NEW_HEALTH"
    check "invalid wait attempts '$attempts': message" error_is \
      "deploy: DEPLOY_WAIT_ATTEMPTS must be a whole number above 0, without leading zeros"
    check "invalid wait attempts '$attempts': exit 1, no podman or ssh" \
      failed_without_calls "podman|ssh"
  done

  setup
  INTERVAL_S=soon run_deploy "$NEW_HEALTH"
  check "invalid wait interval: message" error_is \
    "deploy: DEPLOY_WAIT_INTERVAL_S must be a whole number of seconds"
  check "invalid wait interval: exit 1, no podman or ssh" failed_without_calls "podman|ssh"
}

test_deploys_the_new_version
test_login_required_is_a_success
test_waits_for_the_new_version
test_old_version_stays
test_dirty_tree
test_missing_configuration
test_failed_build
test_failed_transfer
test_token_stays
test_ssh_without_input_uses_n
test_rejects_arguments
test_invalid_version
test_missing_jq
test_missing_podman
test_invalid_wait_settings

if [[ "$failures" -gt 0 ]]; then
  echo "$failures check(s) failed"
  exit 1
fi
echo "All checks passed"
