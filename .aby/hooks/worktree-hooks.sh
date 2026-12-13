#!/usr/bin/env bash
# worktree-hooks.sh — example project hook for creating and closing worktrees.
#
# Copy to .aby/hooks/worktree-hooks.sh and adapt to the project.
# Called by:
#   aby create-worktree, aby prepare-worktree       → setup   <worktree-path> <repo-root>
#   aby close-worktree (aby:zamknac-worktree)       → cleanup <worktree-path> <repo-root>

set -euo pipefail

ACTION="${1:-}"        # "setup" or "cleanup"
WORKTREE_PATH="${2:-}" # absolute path to the worktree
REPO_ROOT="${3:-}"     # absolute path to the main repo

if [ -z "$ACTION" ] || [ -z "$WORKTREE_PATH" ] || [ -z "$REPO_ROOT" ]; then
  echo "Użycie: $0 <setup|cleanup> <worktree-path> <repo-root>" >&2
  exit 1
fi

# Helper: symlinks a gitignored resource from the main repo into the worktree.
symlink_into() {
  local src="$1" dst_rel="$2"
  local dst="${WORKTREE_PATH}/${dst_rel}"
  if [ ! -e "$src" ]; then
    echo "  ⏭  $dst_rel: brak źródła ($src) — pomijam"
    return
  fi
  mkdir -p "$(dirname "$dst")"
  rm -rf "$dst"
  ln -sf "$src" "$dst"
  echo "  🔗 $dst_rel → $src"
}

# Helper: inverse of symlink_into — removes a symlink created by setup, but
# ONLY if it actually points into REPO_ROOT. Safeguard against deleting someone's
# regular file/directory with the same name. `aby close-worktree` removes the worktree with
# --force, which unlinks the symlink and leaves its target intact, so it does not need this;
# a manual `git worktree remove` without --force stops on a symlink missing from .gitignore.
cleanup_symlink() {
  local dst_rel="$1"
  local dst="${WORKTREE_PATH}/${dst_rel}"
  if [ ! -L "$dst" ]; then
    return
  fi
  # readlink without -f: setup stores the target as ${REPO_ROOT}/..., while -f would resolve the
  # whole link chain outside REPO_ROOT and the safeguard would skip the symlink. A target with a
  # ".." segment could escape REPO_ROOT despite a matching prefix, so we skip it.
  case "$(readlink "$dst" 2>/dev/null || true)" in
    */../*|*/..)
      echo "  ⏭  $dst_rel: cel symlinku zawiera .. — pomijam (bezpiecznik)"
      ;;
    "${REPO_ROOT}"/*|"${REPO_ROOT}")
      rm -f "$dst"
      echo "  🗑  $dst_rel (symlink → REPO_ROOT)"
      ;;
    *)
      echo "  ⏭  $dst_rel: symlink nie wskazuje do REPO_ROOT — pomijam (bezpiecznik)"
      ;;
  esac
}

# Helper: stops processes whose working directory is in the worktree (dev server, watcher) —
# without it closing leaves an orphaned server on a deleted directory. Skips this hook and its
# ancestors (the agent closing the worktree). SIGTERM, up to WORKTREE_STOP_GRACE_SECONDS (5 s) to
# exit, then SIGKILL; a process alive even after SIGKILL is a hook error (code 1), so
# aby close-worktree does not delete the directory from under a running process.
stop_worktree_processes() {
  local pids=()
  mapfile -t pids < <(worktree_process_ids)
  [ "${#pids[@]}" -eq 0 ] && return 0
  echo "  ⏹  procesy w worktree (${pids[*]}) — SIGTERM"
  kill -TERM "${pids[@]}" 2>/dev/null || true
  wait_for_exit "${WORKTREE_STOP_GRACE_SECONDS:-5}" "${pids[@]}" && return 0
  echo "  ⏹  procesy nadal działają po SIGTERM — SIGKILL"
  kill -KILL "${pids[@]}" 2>/dev/null || true
  wait_for_exit 1 "${pids[@]}" && return 0
  echo "✗ procesy worktree przeżyły SIGKILL (${pids[*]}) — zatrzymaj je ręcznie i ponów zamykanie" >&2
  return 1
}

# Helper: waits up to <seconds> s until none of the given PIDs is alive; code 1 if any survived.
# A zombie (Z/X in /proc/<pid>/stat) counts as ended, unlike for `kill -0`: a killed orphan stays
# a zombie until its new parent reaps it, which in CI can take long or never happen.
# The deadline is wall-clock time, not a count of `sleep 0.1` rounds: under heavy load every
# round takes far longer than 0.1 s and a round count stretched the wait several times over.
# EPOCHREALTIME's decimal separator follows the locale (a comma in pl_PL), so non-digits go.
wait_for_exit() {
  local deadline=$(( ${EPOCHREALTIME//[!0-9]/} + $1 * 1000000 )) pid stat alive
  shift
  while :; do
    alive=""
    for pid in "$@"; do
      { read -r stat < "/proc/$pid/stat"; } 2>/dev/null || continue
      stat="${stat##*) }"
      case "${stat%% *}" in Z|X) ;; *) alive=1 ;; esac
    done
    [ -z "$alive" ] && return 0
    [ "${EPOCHREALTIME//[!0-9]/}" -ge "$deadline" ] && return 1
    sleep 0.1
  done
}

# Helper: PIDs of processes with cwd in WORKTREE_PATH (or below), minus this process and ancestors.
worktree_process_ids() {
  local protected link pid cwd
  protected=" $(ancestor_pids "$BASHPID") "
  for link in /proc/[0-9]*/cwd; do
    pid="${link#/proc/}"
    pid="${pid%/cwd}"
    cwd="$(readlink "$link" 2>/dev/null)" || continue
    case "$cwd" in
      "$WORKTREE_PATH"|"$WORKTREE_PATH"/*) ;;
      *) continue ;;
    esac
    case "$protected" in
      *" $pid "*) ;;
      *) echo "$pid" ;;
    esac
  done
}

# Helper: the given PID and all its ancestors up to init, space-separated.
ancestor_pids() {
  local pid="$1" parent
  while [ -n "$pid" ] && [ "$pid" -gt 1 ]; do
    printf '%s ' "$pid"
    parent="$(awk '/^PPid:/ { print $2 }' "/proc/$pid/status" 2>/dev/null)" || break
    pid="$parent"
  done
}

case "$ACTION" in
  setup)
    echo "→ Symlinki (przykład — dostosuj do projektu)"
    # Local aby settings (gitignored) — shared by all worktrees.
    symlink_into "${REPO_ROOT}/.aby/settings.local.json" ".aby/settings.local.json"

    # --- Example: .agents for skills ---
    # symlink_into "${REPO_ROOT}/.agents" ".agents"

    # --- Example: .config for various configurations ---
    # symlink_into "${REPO_ROOT}/.config" ".config"

    # --- Example: .env from local + shared storage ---
    # echo "→ Buduję .env"
    # env_target="${WORKTREE_PATH}/.env"
    # : > "$env_target"
    # [ -f "${REPO_ROOT}/.env" ] && cat "${REPO_ROOT}/.env" >> "$env_target"
    # SHARED_ENV="/path/to/shared/.env"
    # [ -f "$SHARED_ENV" ] && cat "$SHARED_ENV" >> "$env_target"
    # chmod 600 "$env_target"

    # --- Example: Node.js project ---
    # symlink_into "${REPO_ROOT}/node_modules" "node_modules"

    # --- Example: Python (.venv) ---
    # symlink_into "${REPO_ROOT}/.venv" ".venv"

    # --- Example: Go (vendor) ---
    # symlink_into "${REPO_ROOT}/vendor" "vendor"

    # --- Example: Beads dolt-server.port ---
    # symlink_into "${REPO_ROOT}/.beads/dolt-server.port" ".beads/dolt-server.port"

    echo "  ✓ setup hooks zakończony"
    ;;

  cleanup)
    # Dev server and other processes with cwd in the worktree — before deleting the directory.
    stop_worktree_processes
    # Every symlink_into in setup has a matching cleanup_symlink here, so a manual
    # `git worktree remove` without --force does not stop on it.
    cleanup_symlink ".aby/settings.local.json"

    # --- Example: .agents for skills ---
    # cleanup_symlink ".agents"

    # --- Example: .config for various configurations ---
    # cleanup_symlink ".config"

    # --- Example: Node.js project ---
    # cleanup_symlink "node_modules"

    # --- Example: Python (.venv) ---
    # cleanup_symlink ".venv"

    # --- Example: Go (vendor) ---
    # cleanup_symlink "vendor"

    # --- Example: Beads dolt-server.port ---
    # cleanup_symlink ".beads/dolt-server.port"

    echo "  ✓ cleanup hooks zakończony"
    ;;

  *)
    echo "✗ Nieznana akcja: $ACTION (oczekiwano setup|cleanup)" >&2
    exit 1
    ;;
esac
