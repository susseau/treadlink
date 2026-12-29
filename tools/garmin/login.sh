#!/usr/bin/env bash
# Signs in to Garmin in the browser on this computer and stores the token on the NAS.
# Usage: [NAS_HOST=<ssh host>] tools/garmin/login.sh
set -euo pipefail

readonly SCRIPT_NAME=login
# shellcheck source=tools/garmin/nas.sh
source "$(dirname "${BASH_SOURCE[0]}")/nas.sh"

readonly DATA_DIR="$APP_DIR/data"
readonly TOKEN_FILE="$DATA_DIR/token.json"

main() {
  [[ $# -eq 0 ]] || fail "takes no arguments; set NAS_HOST to choose the NAS"
  require_local_tools go jq
  require_nas

  local token
  token="$(go -C "$REPO/garmin-sync" run ./cmd/login)" ||
    fail "login failed; the token on $NAS_HOST is unchanged"
  [[ -n "$token" ]] || fail "login gave no token; the token on $NAS_HOST is unchanged"

  store_token "$token"
  report_status
}

require_nas() {
  require_nas_connection
  nas "test -d $DATA_DIR" ||
    fail "no $DATA_DIR on $NAS_HOST; deploy garmin-sync first, as README describes"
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
  health="$(nas_health)" ||
    fail "token saved, but the service on $NAS_HOST does not answer"
  status="$(jq -r '.status // empty' <<< "$health")" ||
    fail "token saved, but the service on $NAS_HOST gave an unknown answer"
  echo "Service status on $NAS_HOST: ${status:-unknown}"
  [[ "$status" == ok ]] || fail "token saved, but the service does not report ok"
}

main "$@"
