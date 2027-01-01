#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

set -euo pipefail

ARCHIVE_PATH="${1:?Uso: restore-dfdx047.sh <backup.tar.zst> <data_dir> <repo_dir>}"
DATA_DIR="${2:-/mnt/jogos/IA Local/app/dfdx047/data}"
REPO_DIR="${3:-/mnt/jogos/IA Local/app/dfdx047}"

if [ ! -f "${ARCHIVE_PATH}" ]; then
  echo "[DFDX047 Restore] Erro: arquivo não encontrado: ${ARCHIVE_PATH}" >&2
  exit 1
fi

ARCHIVE_DIR="$(dirname "${ARCHIVE_PATH}")"
ARCHIVE_FILE="$(basename "${ARCHIVE_PATH}")"
if [ -f "${ARCHIVE_PATH}.sha256" ]; then
  echo "[DFDX047 Restore] Validando checksum SHA-256..."
  (
    cd "${ARCHIVE_DIR}"
    sha256sum -c "${ARCHIVE_FILE}.sha256"
  )
fi

TS="$(date +%Y%m%d_%H%M%S)"
mkdir -p "${DATA_DIR}" "${REPO_DIR}/docs"
STAGE="${DATA_DIR}/.restore_stage_${TS}"
mkdir -p "${STAGE}"

cleanup() {
  rm -rf "${STAGE}"
}
trap cleanup EXIT

tar --zstd -xf "${ARCHIVE_PATH}" -C "${STAGE}"

if [ -f "${DATA_DIR}/dfdx047.db" ]; then
  cp -f "${DATA_DIR}/dfdx047.db" "${DATA_DIR}/dfdx047.db.pre-restore"
fi
rm -f "${DATA_DIR}/dfdx047.db-wal" "${DATA_DIR}/dfdx047.db-shm"

if [ -f "${STAGE}/data/dfdx047.db" ]; then
  cp -f "${STAGE}/data/dfdx047.db" "${DATA_DIR}/dfdx047.db"
fi
if [ -f "${STAGE}/data/settings.json" ]; then
  cp -f "${STAGE}/data/settings.json" "${DATA_DIR}/settings.json"
fi
if [ -d "${STAGE}/data/memories_export" ]; then
  rm -rf "${DATA_DIR}/memories_export"
  cp -a "${STAGE}/data/memories_export" "${DATA_DIR}/memories_export"
fi
if [ -d "${STAGE}/docs" ]; then
  cp -a "${STAGE}/docs/." "${REPO_DIR}/docs/"
fi

echo "[DFDX047 Restore] Restauração concluída com sucesso a partir de ${ARCHIVE_FILE}."
