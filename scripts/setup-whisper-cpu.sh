#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

set -euo pipefail

STT_DIR="${1:-/mnt/jogos/IA Local/cache/stt}"
MODEL_KEY="${2:-small-q5_1}"
SRC_DIR="${STT_DIR}/whisper.cpp-src"
BUILD_DIR="${STT_DIR}/whisper.cpp-build"
BIN_DIR="${STT_DIR}/bin"

mkdir -p "${STT_DIR}" "${BIN_DIR}"

echo "[DFDX047 STT] Preparando whisper.cpp CPU-only (AVX2/AVX-512, 0 MiB VRAM)..."
if [ ! -d "${SRC_DIR}/.git" ]; then
  git clone --depth 1 https://github.com/ggml-org/whisper.cpp.git "${SRC_DIR}"
else
  git -C "${SRC_DIR}" pull --ff-only || true
fi

cmake -S "${SRC_DIR}" -B "${BUILD_DIR}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DGGML_CUDA=OFF \
  -DGGML_VULKAN=OFF \
  -DGGML_OPENCL=OFF \
  -DGGML_NATIVE=ON \
  -DBUILD_SHARED_LIBS=OFF \
  -DWHISPER_BUILD_TESTS=OFF \
  -DWHISPER_BUILD_EXAMPLES=ON \
  -DWHISPER_SDL2=OFF

cmake --build "${BUILD_DIR}" --target whisper-cli -j

if [ -x "${BUILD_DIR}/bin/whisper-cli" ]; then
  cp -f "${BUILD_DIR}/bin/whisper-cli" "${BIN_DIR}/whisper-cli"
elif [ -x "${BUILD_DIR}/whisper-cli" ]; then
  cp -f "${BUILD_DIR}/whisper-cli" "${BIN_DIR}/whisper-cli"
else
  FOUND_BIN=$(find "${BUILD_DIR}" -type f -name "whisper-cli" -executable | head -n 1)
  cp -f "${FOUND_BIN}" "${BIN_DIR}/whisper-cli"
fi
chmod +x "${BIN_DIR}/whisper-cli"

case "${MODEL_KEY}" in
  base-q5_1)   MODEL_FILE="ggml-base-q5_1.bin" ;;
  medium-q5_0) MODEL_FILE="ggml-medium-q5_0.bin" ;;
  *)           MODEL_FILE="ggml-small-q5_1.bin" ;;
esac

MODEL_PATH="${STT_DIR}/${MODEL_FILE}"
if [ ! -s "${MODEL_PATH}" ]; then
  URL="https://huggingface.co/ggerganov/whisper.cpp/resolve/main/${MODEL_FILE}"
  echo "[DFDX047 STT] Baixando ${MODEL_FILE}..."
  curl -fL --progress-bar "${URL}" -o "${MODEL_PATH}.part"
  mv -f "${MODEL_PATH}.part" "${MODEL_PATH}"
fi

echo "[DFDX047 STT] Pronto: ${BIN_DIR}/whisper-cli | Modelo: ${MODEL_PATH}"
