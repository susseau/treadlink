#!/usr/bin/env bash
# Builds garmin-sync, sends it to the NAS and waits until the NAS runs the new version.
# Usage: [NAS_HOST=<ssh host>] tools/garmin/deploy.sh
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
readonly REPO
readonly NAS_HOST="${NAS_HOST:-ds220}"
readonly APP_DIR="/volume2/docker/garmin-sync"
# A command run over ssh on Synology does not have /usr/local/bin in PATH
readonly DOCKER="/usr/local/bin/docker"
readonly HEALTH_URL="http://127.0.0.1:8090/api/health"
readonly SSH_OPTIONS=(-o BatchMode=yes -o ConnectTimeout=5)
readonly HEALTH_TIMEOUT_S=3
readonly LOG_LINES=50
readonly WAIT_ATTEMPTS="${DEPLOY_WAIT_ATTEMPTS:-30}"
readonly WAIT_INTERVAL_S="${DEPLOY_WAIT_INTERVAL_S:-2}"

main() {
  [[ $# -eq 0 ]] || fail "takes no arguments; set NAS_HOST to choose the NAS"
  require_wait_settings
  require_clean_tree
  require_local_tools

  local version image
  version="$(deployed_version)"
  image="localhost/garmin-sync:$version"
  require_nas

  echo "Building $image..."
  podman build --platform linux/amd64 --build-arg "VERSION=$version" -t "$image" \
    "$REPO/garmin-sync" || fail "image build failed"
  echo "Sending $image to $NAS_HOST..."
  podman save "$image" | nas_with_input "$DOCKER load" || fail "sending the image failed"

  start_version "$version"
  wait_for_version "$version"
}

fail() {
  echo "deploy: $1" >&2
  exit 1
}

nas() {
  ssh -n "${SSH_OPTIONS[@]}" "$NAS_HOST" "$1"
}

nas_with_input() {
  ssh "${SSH_OPTIONS[@]}" "$NAS_HOST" "$1"
}

require_wait_settings() {
  # Bash arithmetic reads a leading zero as an octal number
  [[ "$WAIT_ATTEMPTS" =~ ^[1-9][0-9]*$ ]] ||
    fail "DEPLOY_WAIT_ATTEMPTS must be a whole number above 0, without leading zeros"
  [[ "$WAIT_INTERVAL_S" =~ ^[0-9]+$ ]] ||
    fail "DEPLOY_WAIT_INTERVAL_S must be a whole number of seconds"
}

require_clean_tree() {
  local changes
  changes="$(git -C "$REPO" status --porcelain)" || fail "git status failed"
  [[ -z "$changes" ]] ||
    fail "uncommitted changes; commit them first, the version names a commit"
}

require_local_tools() {
  local tool
  for tool in podman jq; do
    command -v "$tool" > /dev/null || fail "$tool not found; install it on this computer"
  done
}

require_nas() {
  nas true || fail "cannot connect to $NAS_HOST over ssh; set NAS_HOST or check the ssh key"
  nas "$DOCKER compose version" > /dev/null ||
    fail "$DOCKER compose does not work on $NAS_HOST"
  nas "test -r $APP_DIR/garmin-sync.env" ||
    fail "cannot read $APP_DIR/garmin-sync.env on $NAS_HOST; create it as README describes"
}

deployed_version() {
  local commit version
  commit="$(git -C "$REPO" rev-parse --short HEAD)" || fail "git rev-parse failed"
  version="$(< "$REPO/VERSION")-$commit" || fail "cannot read $REPO/VERSION"
  # The version becomes a part of commands run on the NAS
  [[ "$version" =~ ^[0-9A-Za-z._-]+$ ]] || fail "invalid version: $version"
  echo "$version"
}

start_version() {
  local version="$1"
  nas "mkdir -p $APP_DIR/data && chmod 700 $APP_DIR/data" ||
    fail "cannot prepare $APP_DIR/data on $NAS_HOST"
  write_nas_file compose.yaml < "$REPO/garmin-sync/deploy/compose.yaml"
  write_nas_file .env <<< "GARMIN_SYNC_VERSION=$version"
  nas "cd $APP_DIR && $DOCKER compose up -d" || fail "starting the container failed"
}

# The rename keeps the old file whole when the connection breaks
write_nas_file() {
  local file="$APP_DIR/$1"
  nas_with_input "cat > $file.new && mv $file.new $file" ||
    fail "cannot write $file on $NAS_HOST"
}

wait_for_version() {
  local expected="$1" health="" attempt
  for ((attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)); do
    sleep "$WAIT_INTERVAL_S"
    health="$(nas "curl -fsS --max-time $HEALTH_TIMEOUT_S $HEALTH_URL" || true)"
    if [[ "$(health_field version "$health")" == "$expected" ]]; then
      report_success "$expected" "$(health_field status "$health")"
      return 0
    fi
  done
  nas "$DOCKER logs --tail $LOG_LINES garmin-sync" >&2 || true
  fail "$NAS_HOST does not run $expected (last health answer: ${health:-no answer})"
}

# Prints nothing for an answer that is not JSON, such as an error page
health_field() {
  jq -r --arg field "$1" '.[$field] // empty' <<< "$2" 2> /dev/null || true
}

report_success() {
  local version="$1" status="$2"
  echo "Running $version on $NAS_HOST"
  if [[ "$status" == login_required ]]; then
    echo "Garmin login required; run tools/garmin/login.sh"
  fi
}

main "$@"
