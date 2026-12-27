# Shared by the scripts that work on the NAS; source it after setting SCRIPT_NAME.
# shellcheck shell=bash

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
readonly REPO
readonly NAS_HOST="${NAS_HOST:-ds220}"
readonly APP_DIR="/volume2/docker/garmin-sync"
readonly HEALTH_URL="http://127.0.0.1:8090/api/health"
readonly HEALTH_TIMEOUT_S=3
readonly SSH_OPTIONS=(-o BatchMode=yes -o ConnectTimeout=5)

fail() {
  echo "$SCRIPT_NAME: $1" >&2
  exit 1
}

nas() {
  ssh -n "${SSH_OPTIONS[@]}" "$NAS_HOST" "$1"
}

nas_with_input() {
  ssh "${SSH_OPTIONS[@]}" "$NAS_HOST" "$1"
}

# Prints the health answer of the service
nas_health() {
  nas "curl -fsS --max-time $HEALTH_TIMEOUT_S $HEALTH_URL"
}

require_local_tools() {
  local tool
  for tool in "$@"; do
    command -v "$tool" > /dev/null || fail "$tool not found; install it on this computer"
  done
}

require_nas_connection() {
  nas true || fail "cannot connect to $NAS_HOST over ssh; set NAS_HOST or check the ssh key"
}
