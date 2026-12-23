#!/usr/bin/env bash
# Signs in to Garmin in the browser on this computer and stores the token on the NAS.
# Usage: [NAS_HOST=<ssh host>] tools/garmin/login.sh
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
readonly REPO
readonly NAS_HOST="${NAS_HOST:-ds220}"
readonly DATA_DIR="/volume2/docker/garmin-sync/data"
readonly TOKEN_FILE="$DATA_DIR/token.json"
readonly HEALTH_URL="http://127.0.0.1:8090/api/health"
readonly SSH_OPTIONS=(-o BatchMode=yes -o ConnectTimeout=5)
readonly HEALTH_TIMEOUT_S=3

main() {
  [[ $# -eq 0 ]] || fail "takes no arguments; set NAS_HOST to choose the NAS"
  require_local_tools
  require_nas

  local token
  token="$(go -C "$REPO/garmin-sync" run ./cmd/login)" ||
    fail "login failed; the token on $NAS_HOST is unchanged"
  [[ -n "$token" ]] || fail "login gave no token; the token on $NAS_HOST is unchanged"

  store_token "$token"
  report_status
}

fail() {
  echo "login: $1" >&2
  exit 1
}

nas() {
  ssh -n "${SSH_OPTIONS[@]}" "$NAS_HOST" "$1"
}

nas_with_input() {
  ssh "${SSH_OPTIONS[@]}" "$NAS_HOST" "$1"
}

require_local_tools() {
  local tool
  for tool in go jq; do
    command -v "$tool" > /dev/null || fail "$tool not found; install it on this computer"
  done
}

require_nas() {
  nas true || fail "cannot connect to $NAS_HOST over ssh; set NAS_HOST or check the ssh key"
  nas "test -d $DATA_DIR" ||
    fail "no $DATA_DIR on $NAS_HOST; run tools/garmin/deploy.sh first"
}

# The rename is a separate command: when the connection breaks, cat on the NAS still
# succeeds with a part of the token.
store_token() {
  printf '%s' "$1" | nas_with_input "umask 077 && cat > $TOKEN_FILE.new" ||
    fail "sending the token failed; the token on $NAS_HOST is unchanged"
  nas "mv $TOKEN_FILE.new $TOKEN_FILE" || fail "cannot replace $TOKEN_FILE on $NAS_HOST"
}

report_status() {
  local health status
  health="$(nas "curl -fsS --max-time $HEALTH_TIMEOUT_S $HEALTH_URL")" ||
    fail "token saved, but the service on $NAS_HOST does not answer"
  status="$(jq -r '.status // empty' <<< "$health")" ||
    fail "token saved, but the service on $NAS_HOST gave an unknown answer"
  echo "Service status on $NAS_HOST: ${status:-unknown}"
  [[ "$status" == ok ]] || fail "token saved, but the service does not report ok"
}

main "$@"
