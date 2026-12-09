#!/usr/bin/env bash
# Fetch AgIsoStack++ (MIT) at the version this project is tested with into
# third_party/AgIsoStack-plus-plus. Safe to run again.
set -euo pipefail

REPO_URL="https://github.com/Open-Agriculture/AgIsoStack-plus-plus.git"
# Tested revision (2026-11-24). Update deliberately and re-run the tests.
REVISION="686efa49a46b83923deae52631d3aa4bf6942297"

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="${ROOT}/third_party/AgIsoStack-plus-plus"

if [ ! -d "${DEST}/.git" ]; then
  mkdir -p "$(dirname "${DEST}")"
  git clone --filter=blob:none "${REPO_URL}" "${DEST}"
fi
git -C "${DEST}" fetch --quiet origin "${REVISION}" || git -C "${DEST}" fetch --quiet origin
git -C "${DEST}" -c advice.detachedHead=false checkout --quiet "${REVISION}"
echo "AgIsoStack++ ready at ${DEST} ($(git -C "${DEST}" rev-parse --short HEAD))"
