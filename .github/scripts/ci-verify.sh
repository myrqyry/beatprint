#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
[[ "${TARGET:?}" == linux-x86_64 && "${OBS_VERSION:?}" == 32.2.0 &&
   "${MODULE:?}" == jkps-overlay && "${PUBLIC_NAME:?}" == beatprint ]]
engine="${OBS_CI_ENGINE_ROOT:?Missing verified shared engine}"
[[ "$(git -C "$engine" rev-parse HEAD)" == "${ENGINE_REVISION:?Missing engine revision}" ]]
export PYTHONDONTWRITEBYTECODE=1
if [[ "${GITHUB_ACTIONS:-}" == true ]]; then
    sudo apt-get install -y --no-install-recommends libxi-dev libxtst-dev libevdev-dev libcairo2-dev libpango1.0-dev librsvg2-dev libcurl4-openssl-dev libboost-dev fonts-dejavu-core
fi
PYTHONPATH="$engine/scripts" python3 "$root/.github/scripts/test-ci-adapter.py"
exec python3 "$engine/scripts/standard_linux.py" "$root"
