#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

"""MOSS-SoundEffect-v2.0 local HTTP inference server for DFDX047 (port 8002).

Loads OpenMOSS-Team/MOSS-SoundEffect-v2.0 strictly from local storage and exports
clean 48 kHz / 24-bit PCM WAV files ready for DaVinci Resolve.
"""
from __future__ import annotations

import asyncio
import gc
import os
import re
import secrets
import shutil
import signal
import subprocess
import threading
import time
import traceback
from contextlib import asynccontextmanager
from datetime import datetime
from pathlib import Path
from typing import Any
from urllib.parse import quote

import numpy as np
import soundfile as sf
import torch
import uvicorn
from fastapi import FastAPI, HTTPException, Query, Request
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse
from pydantic import BaseModel, Field

BASE_DIR = Path("/mnt/jogos/IA Local")
SFX_DIR = BASE_DIR / "sfx"
MODEL_DIR = Path(os.environ.get("SFX_MODEL_DIR", str(SFX_DIR / "modelos" / "MOSS-SoundEffect-v2.0")))
DEFAULT_OUTPUT_DIR = Path(os.environ.get("SFX_DEFAULT_OUTPUT_DIR", str(BASE_DIR / "exports" / "sfx")))
MODEL_NAME = "OpenMOSS-Team/MOSS-SoundEffect-v2.0"
BIND_HOST = os.environ.get("SFX_API_HOST", "0.0.0.0")
BIND_PORT = int(os.environ.get("SFX_API_PORT", "8002"))

_STATE_LOCK = threading.Lock()
_INFER_LOCK = threading.Lock()
_ALLOWED_DIRS: set[Path] = {
    DEFAULT_OUTPUT_DIR.resolve(),
    (BASE_DIR / "exports").resolve(),
}

_RUNTIME: dict[str, Any] = {
    "pipe": None,
    "loaded": False,
    "loading": True,
    "error": "",
    "load_time_s": 0.0,
    "sample_rate": 48000,
    "device": "cuda" if torch.cuda.is_available() else "cpu",
    "torchdynamo_disabled": os.environ.get("TORCHDYNAMO_DISABLE", "0") == "1",
}


def _slugify(text: str, max_len: int = 36) -> str:
    clean = re.sub(r"[^a-zA-Z0-9]+", "_", text.strip().lower()).strip("_")
    if not clean:
        return "sfx"
    return clean[:max_len].rstrip("_") or "sfx"


def _load_pipeline_sync() -> None:
    t0 = time.perf_counter()
    try:
        if not MODEL_DIR.is_dir():
            raise FileNotFoundError(f"Diretório do modelo não encontrado: {MODEL_DIR}")
        from moss_soundeffect_v2 import MossSoundEffectPipeline

        device = "cuda" if torch.cuda.is_available() else "cpu"
        dtype = torch.bfloat16 if device == "cuda" else torch.float32
        print(
            f"[sfx_api] Carregando {MODEL_NAME} de {MODEL_DIR} "
            f"(device={device}, dtype={dtype}, TORCHDYNAMO_DISABLE={os.environ.get('TORCHDYNAMO_DISABLE', '0')})...",
            flush=True,
        )
        pipe = MossSoundEffectPipeline.from_pretrained(
            str(MODEL_DIR),
            torch_dtype=dtype,
            device=device,
            local_files_only=True,
        )
        if device == "cuda":
            # Enable stage-wise CPU<->GPU VRAM management built into WanAudioPipeline
            # (text_encoder -> dit -> vae) so 30s 48kHz DAC decode stays well under 16 GB VRAM
            # while keeping native DiT/RoPE dtypes 100% untouched.
            pipe.engine.vram_management_enabled = True
            pipe.engine.load_models_to_device([])
            gc.collect()
            torch.cuda.empty_cache()
        elapsed = time.perf_counter() - t0
        with _STATE_LOCK:
            _RUNTIME["pipe"] = pipe
            _RUNTIME["loaded"] = True
            _RUNTIME["loading"] = False
            _RUNTIME["error"] = ""
            _RUNTIME["load_time_s"] = round(elapsed, 2)
            _RUNTIME["sample_rate"] = int(getattr(pipe, "sample_rate", 48000))
        print(f"[sfx_api] Modelo carregado em {elapsed:.2f}s (48 kHz nativo).", flush=True)
    except Exception as exc:
        with _STATE_LOCK:
            _RUNTIME["pipe"] = None
            _RUNTIME["loaded"] = False
            _RUNTIME["loading"] = False
            _RUNTIME["error"] = str(exc)
        print(f"[sfx_api] ERRO ao carregar modelo: {exc}", flush=True)


@asynccontextmanager
async def lifespan(_app: FastAPI):
    DEFAULT_OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    loader = threading.Thread(target=_load_pipeline_sync, name="moss-sfx-loader", daemon=True)
    loader.start()
    yield
    with _STATE_LOCK:
        _RUNTIME["pipe"] = None
        _RUNTIME["loaded"] = False
    gc.collect()
    if torch.cuda.is_available():
        torch.cuda.empty_cache()


app = FastAPI(title="DFDX047 MOSS-SoundEffect v2.0 API", version="1.3.0", lifespan=lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["GET", "POST", "OPTIONS"],
    allow_headers=["*"],
)


class GenerateSfxRequest(BaseModel):
    prompt: str = Field(..., min_length=1, max_length=1200)
    seconds: float = Field(default=5.0, ge=1.0, le=30.0)
    num_inference_steps: int = Field(default=50, ge=20, le=100)
    cfg_scale: float = Field(default=4.0, ge=1.0, le=15.0)
    sigma_shift: float = Field(default=5.0, ge=1.0, le=15.0)
    seed: int = Field(default=-1)
    batch_size: int = Field(default=1, ge=1, le=4)
    trim_silence: bool = Field(default=True)
    output_dir: str = Field(default=str(DEFAULT_OUTPUT_DIR))


def _trim_silence_ffmpeg(wav_path: Path, sample_rate: int = 48000) -> tuple[bool, float]:
    """Trim leading and trailing silence while preserving 48 kHz / 24-bit PCM WAV."""
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        info = sf.info(str(wav_path))
        return False, float(info.duration)

    tmp_out = wav_path.with_suffix(".trim.wav")
    # Forward trim leading silence -> reverse -> trim trailing silence -> reverse back.
    # Leave a small 35ms breath pad (start_silence=0.035) so transients/tails stay natural.
    af = (
        "silenceremove=start_periods=1:start_duration=0.02:start_threshold=-48dB:start_silence=0.035,"
        "areverse,"
        "silenceremove=start_periods=1:start_duration=0.02:start_threshold=-48dB:start_silence=0.06,"
        "areverse"
    )
    cmd = [
        ffmpeg,
        "-hide_banner",
        "-loglevel",
        "error",
        "-y",
        "-i",
        str(wav_path),
        "-af",
        af,
        "-ar",
        str(sample_rate),
        "-c:a",
        "pcm_s24le",
        str(tmp_out),
    ]
    try:
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
        if res.returncode == 0 and tmp_out.is_file() and tmp_out.stat().st_size > 1024:
            info_new = sf.info(str(tmp_out))
            if info_new.duration >= 0.15:
                tmp_out.replace(wav_path)
                return True, float(info_new.duration)
    except Exception:
        pass
    finally:
        if tmp_out.exists():
            try:
                tmp_out.unlink()
            except OSError:
                pass
    info_orig = sf.info(str(wav_path))
    return False, float(info_orig.duration)


def _save_wav_24bit(waveform: torch.Tensor, out_path: Path, sample_rate: int, trim_silence: bool) -> dict[str, Any]:
    wav = waveform.detach().cpu().to(torch.float32)
    if wav.ndim == 3:
        wav = wav[0]
    if wav.ndim == 2:
        # (C, T) -> (T, C) for soundfile; mono (1, T) saved cleanly as 1-channel WAV
        channels = wav.shape[0]
        arr = wav.transpose(0, 1).numpy() if channels > 1 else wav[0].numpy()
    else:
        channels = 1
        arr = wav.numpy()

    # Prevent digital clipping before 24-bit PCM quantization
    arr = np.nan_to_num(arr, nan=0.0, posinf=1.0, neginf=-1.0)
    peak = float(np.max(np.abs(arr))) if arr.size > 0 else 0.0
    if peak > 0.99:
        arr = arr * (0.99 / peak)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(out_path), arr, sample_rate, subtype="PCM_24", format="WAV")

    trimmed = False
    if trim_silence:
        trimmed, duration_s = _trim_silence_ffmpeg(out_path, sample_rate=sample_rate)
    else:
        duration_s = float(sf.info(str(out_path)).duration)

    info = sf.info(str(out_path))
    return {
        "path": str(out_path),
        "filename": out_path.name,
        "url": f"/v1/audio?path={quote(str(out_path), safe='')}",
        "duration_s": round(duration_s, 3),
        "size_bytes": out_path.stat().st_size,
        "sample_rate": int(info.samplerate),
        "channels": int(info.channels),
        "bit_depth": 24,
        "trimmed": trimmed,
    }


def _generate_one_sync(
    pipe: Any,
    prompt: str,
    seconds: float,
    num_inference_steps: int,
    cfg_scale: float,
    sigma_shift: float,
    seed: int,
) -> torch.Tensor:
    with _INFER_LOCK:
        try:
            audio = pipe(
                prompt=prompt,
                seconds=seconds,
                num_inference_steps=num_inference_steps,
                cfg_scale=cfg_scale,
                sigma_shift=sigma_shift,
                seed=seed,
                progress_bar_cmd=lambda x, **kwargs: x,
            )
            return audio.detach().cpu()
        finally:
            if torch.cuda.is_available():
                torch.cuda.empty_cache()
                torch.cuda.ipc_collect()


@app.get("/health")
def health() -> dict[str, Any]:
    with _STATE_LOCK:
        loaded = bool(_RUNTIME["loaded"])
        loading = bool(_RUNTIME["loading"])
        err = str(_RUNTIME["error"])
        load_time = float(_RUNTIME["load_time_s"])
        sr = int(_RUNTIME["sample_rate"])
        device = str(_RUNTIME["device"])
        dyn_off = bool(_RUNTIME["torchdynamo_disabled"])
    status = "loaded" if loaded else ("loading" if loading else "error")
    return {
        "ok": loaded or loading,
        "status": status,
        "loaded": loaded,
        "loading": loading,
        "model": MODEL_NAME,
        "sample_rate": sr,
        "device": device,
        "load_time_s": load_time,
        "torchdynamo_disabled": dyn_off,
        "error": err,
    }


@app.get("/v1/models")
def list_models() -> dict[str, Any]:
    h = health()
    return {
        "object": "list",
        "status": h["status"],
        "loaded": h["loaded"],
        "loading": h["loading"],
        "data": [
            {
                "id": MODEL_NAME,
                "name": "MOSS-SoundEffect-v2.0",
                "object": "model",
                "owned_by": "OpenMOSS-Team",
                "license": "Apache-2.0",
                "sample_rate": h["sample_rate"],
                "max_seconds": 30.0,
                "status": h["status"],
            }
        ],
    }


@app.post("/v1/sfx/generate")
async def generate_sfx(req: GenerateSfxRequest, request: Request) -> dict[str, Any]:
    with _STATE_LOCK:
        pipe = _RUNTIME["pipe"]
        loaded = bool(_RUNTIME["loaded"])
        loading = bool(_RUNTIME["loading"])
        err = str(_RUNTIME["error"])
        sr = int(_RUNTIME["sample_rate"])

    if loading:
        raise HTTPException(status_code=503, detail="Modelo MOSS-SoundEffect-v2.0 ainda está carregando na GPU.")
    if not loaded or pipe is None:
        raise HTTPException(status_code=500, detail=f"Modelo indisponível: {err or 'não carregado'}")

    prompt = req.prompt.strip()
    if not prompt:
        raise HTTPException(status_code=400, detail="Prompt vazio.")

    out_dir = Path(req.output_dir.strip() or str(DEFAULT_OUTPUT_DIR)).expanduser().resolve()
    try:
        out_dir.mkdir(parents=True, exist_ok=True)
    except OSError as exc:
        raise HTTPException(status_code=400, detail=f"Pasta de saída inválida ({out_dir}): {exc}") from exc
    _ALLOWED_DIRS.add(out_dir)

    base_seed = int(req.seed) if int(req.seed) >= 0 else secrets.randbelow(2**31 - 1)
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    slug = _slugify(prompt)
    t_start = time.perf_counter()
    files: list[dict[str, Any]] = []

    try:
        for idx in range(req.batch_size):
            if await request.is_disconnected():
                raise HTTPException(status_code=499, detail="Requisição cancelada pelo cliente.")
            seed_i = int((base_seed + idx) % (2**31 - 1))
            audio_cpu = await asyncio.to_thread(
                _generate_one_sync,
                pipe,
                prompt,
                float(req.seconds),
                int(req.num_inference_steps),
                float(req.cfg_scale),
                float(req.sigma_shift),
                seed_i,
            )
            suffix = f"_v{idx + 1}" if req.batch_size > 1 else ""
            out_path = out_dir / f"sfx_{stamp}_{slug}{suffix}.wav"
            meta = await asyncio.to_thread(_save_wav_24bit, audio_cpu, out_path, sr, bool(req.trim_silence))
            meta["seed"] = seed_i
            meta["index"] = idx + 1
            files.append(meta)
            del audio_cpu
    except HTTPException:
        raise
    except Exception as exc:
        print(f"[sfx_api] ERRO na geração de SFX: {exc}\n{traceback.format_exc()}", flush=True)
        raise HTTPException(status_code=500, detail=f"Erro na geração de SFX: {exc}") from exc
    finally:
        gc.collect()
        if torch.cuda.is_available():
            torch.cuda.empty_cache()
            torch.cuda.ipc_collect()

    elapsed_s = round(time.perf_counter() - t_start, 3)
    return {
        "ok": True,
        "model": MODEL_NAME,
        "prompt": prompt,
        "requested_seconds": float(req.seconds),
        "num_inference_steps": int(req.num_inference_steps),
        "cfg_scale": float(req.cfg_scale),
        "sigma_shift": float(req.sigma_shift),
        "seed": base_seed,
        "batch_size": int(req.batch_size),
        "trim_silence": bool(req.trim_silence),
        "sample_rate": sr,
        "bit_depth": 24,
        "elapsed_s": elapsed_s,
        "files": files,
    }


@app.get("/v1/audio")
def get_audio(path: str = Query(..., min_length=1)) -> FileResponse:
    target = Path(path).expanduser().resolve()
    if target.suffix.lower() != ".wav" or not target.is_file():
        raise HTTPException(status_code=404, detail="Arquivo WAV não encontrado.")
    allowed = any(target == d or d in target.parents for d in _ALLOWED_DIRS)
    if not allowed:
        raise HTTPException(status_code=403, detail="Acesso negado ao caminho solicitado.")
    return FileResponse(path=str(target), media_type="audio/wav", filename=target.name)


def main() -> int:
    config = uvicorn.Config(app, host=BIND_HOST, port=BIND_PORT, log_level="info", access_log=True)
    server = uvicorn.Server(config)

    # Handle SIGTERM/SIGINT cleanly and exit 0 after graceful shutdown
    # (uvicorn >= 0.28 re-raises SIGTERM by default, returning -15 to supervisors).
    def _request_shutdown(signum: int, _frame: Any) -> None:
        if server.should_exit:
            server.force_exit = True
        else:
            server.should_exit = True

    server.install_signal_handlers = lambda: None  # type: ignore[method-assign]
    signal.signal(signal.SIGTERM, _request_shutdown)
    signal.signal(signal.SIGINT, _request_shutdown)
    server.run()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
