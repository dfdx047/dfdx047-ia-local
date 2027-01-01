#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

set -euo pipefail

DATA_DIR="${1:-/mnt/jogos/IA Local/app/dfdx047/data}"
REPO_DIR="${2:-/mnt/jogos/IA Local/app/dfdx047}"
BACKUPS_DIR="${3:-/mnt/jogos/IA Local/backups/dfdx047}"
MIRROR_DIR="${4:-}"

TS="$(date +%Y%m%d_%H%M%S)"
STAGE="${BACKUPS_DIR}/.stage_${TS}"
ARCHIVE_NAME="dfdx047-backup-${TS}.tar.zst"
ARCHIVE_PATH="${BACKUPS_DIR}/${ARCHIVE_NAME}"

mkdir -p "${BACKUPS_DIR}" "${STAGE}/data" "${STAGE}/docs"

cleanup() {
  rm -rf "${STAGE}"
}
trap cleanup EXIT

if [ -f "${DATA_DIR}/dfdx047.db" ]; then
  sqlite3 "${DATA_DIR}/dfdx047.db" ".backup '${STAGE}/data/dfdx047.db'"
fi

if [ -f "${DATA_DIR}/settings.json" ]; then
  cp -a "${DATA_DIR}/settings.json" "${STAGE}/data/settings.json"
fi

if [ -d "${DATA_DIR}/memories_export" ]; then
  cp -a "${DATA_DIR}/memories_export" "${STAGE}/data/memories_export"
fi

if [ -d "${REPO_DIR}/docs" ]; then
  cp -a "${REPO_DIR}/docs/." "${STAGE}/docs/"
fi

tar --zstd -cf "${ARCHIVE_PATH}" -C "${STAGE}" data docs
(
  cd "${BACKUPS_DIR}"
  sha256sum "${ARCHIVE_NAME}" > "${ARCHIVE_NAME}.sha256"
)

echo "[DFDX047 Backup] Gerado: ${ARCHIVE_PATH}"

if [ -n "${MIRROR_DIR}" ]; then
  mkdir -p "${MIRROR_DIR}"
  cp -f "${ARCHIVE_PATH}" "${MIRROR_DIR}/${ARCHIVE_NAME}"
  cp -f "${ARCHIVE_PATH}.sha256" "${MIRROR_DIR}/${ARCHIVE_NAME}.sha256"
  echo "[DFDX047 Backup] Espelho atualizado em: ${MIRROR_DIR}"
fi
