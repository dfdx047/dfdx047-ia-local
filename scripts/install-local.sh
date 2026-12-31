#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
ARCH_DIR="${REPO_DIR}/packaging/arch"
PKG_PREV_DIR="${REPO_DIR}/backups/pkg_prev"

export DFDX047_REPO_ROOT="${REPO_DIR}"
export BUILDDIR="${REPO_DIR}/build-pkg"
export PKGDEST="${ARCH_DIR}"

mkdir -p "${PKG_PREV_DIR}" "${BUILDDIR}"

# Backup previous .pkg.tar.zst packages for quick 1-command rollback
shopt -s nullglob
for old_pkg in "${ARCH_DIR}"/*.pkg.tar.zst; do
  cp -f "${old_pkg}" "${PKG_PREV_DIR}/"
  rm -f "${old_pkg}"
done
shopt -u nullglob

echo "[DFDX047 Pkg] Compilando e validando pacote nativo Arch Linux via makepkg..."
(
  cd "${ARCH_DIR}"
  makepkg -sf --noconfirm
)

NEW_PKG="$(ls -1t "${ARCH_DIR}"/*.pkg.tar.zst | head -n 1)"
echo "[DFDX047 Pkg] Pacote gerado: ${NEW_PKG}"

if [ "${DFDX047_BUILD_ONLY:-0}" = "1" ]; then
  echo "[DFDX047 Pkg] Modo build-only ativo; pulando pacman -U."
  exit 0
fi

if sudo -n true 2>/dev/null; then
  sudo pacman -U --noconfirm "${NEW_PKG}"
elif [ -t 0 ]; then
  sudo pacman -U --noconfirm "${NEW_PKG}"
elif command -v pkexec >/dev/null 2>&1 && { [ -n "${WAYLAND_DISPLAY:-}" ] || [ -n "${DISPLAY:-}" ]; }; then
  pkexec pacman -U --noconfirm "${NEW_PKG}"
else
  echo "[DFDX047 Pkg] AVISO: pacman -U requer senha interativa. Execute manualmente:"
  echo "  sudo pacman -U \"${NEW_PKG}\""
  exit 2
fi

echo "[DFDX047 Pkg] DFDX047 instalado nativamente via pacman!"
