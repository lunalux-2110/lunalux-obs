# Sourced by the bench scripts that name a machine or a converter. The
# fleet is described once, in the engine repo's scripts/fleet.env (see
# its scripts/fleet.env.example and docs/bench.md); this finds it:
# $LUNALUX_ENGINE, else ../lunalux-engine beside this checkout.
_obs_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
_engine="${LUNALUX_ENGINE:-$_obs_root/../lunalux-engine}"
# A task worktree sits one level deeper (worktrees/<name>).
[ -f "$_engine/scripts/lib-fleet.sh" ] || _engine="$_obs_root/../../lunalux-engine"
if [ ! -f "$_engine/scripts/lib-fleet.sh" ]; then
    echo "fleet: $_engine/scripts/lib-fleet.sh not found — set LUNALUX_ENGINE to the engine checkout" >&2
    return 1 2>/dev/null || exit 1
fi
# shellcheck source=/dev/null
. "$_engine/scripts/lib-fleet.sh" || return 1 2>/dev/null || exit 1
unset _obs_root _engine
