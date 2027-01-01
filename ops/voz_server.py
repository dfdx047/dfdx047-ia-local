#!/usr/bin/env python3
"""Qwen3-TTS local HTTP inference server for DFDX047 (port 8003).

Provides VoiceDesign (create voices from text descriptions) and Base (3s+ voice cloning
with persistent character library & cached speaker prompts) using Apache 2.0 Qwen3-TTS 1.7B models.
All caches remain strictly inside /mnt/jogos/IA Local/ (zero writes to / or ~/.cache/huggingface).
"""
from __future__ import annotations

import asyncio
import base64
import gc
import json
import os
import re
import secrets
import shutil
import signal
import subprocess
import tempfile
import threading
import time
import traceback
from contextlib import asynccontextmanager
from datetime import datetime, timezone
from pathlib import Path
from typing import Any
from urllib.parse import quote

import numpy as np
import soundfile as sf
import torch
import uvicorn
from fastapi import FastAPI, File, Form, HTTPException, Query, Request, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse
from pydantic import BaseModel, Field

BASE_DIR = Path("/mnt/jogos/IA Local")
VOZ_DIR = BASE_DIR / "voz"
VOICES_DIR = Path(os.environ.get("VOZ_VOICES_DIR", str(VOZ_DIR / "voices")))
DEFAULT_OUTPUT_DIR = Path(os.environ.get("VOZ_DEFAULT_OUTPUT_DIR", str(VOZ_DIR / "outputs")))
EXPORTS_VOZ_DIR = BASE_DIR / "exports" / "voz"

MODEL_VOICE_DESIGN = os.environ.get("VOZ_MODEL_DESIGN", "Qwen/Qwen3-TTS-12Hz-1.7B-VoiceDesign")
MODEL_BASE = os.environ.get("VOZ_MODEL_BASE", "Qwen/Qwen3-TTS-12Hz-1.7B-Base")
MODEL_TOKENIZER = "Qwen/Qwen3-TTS-Tokenizer-12Hz"

BIND_HOST = os.environ.get("VOZ_API_HOST", "0.0.0.0")
BIND_PORT = int(os.environ.get("VOZ_API_PORT", "8003"))

SUPPORTED_LANGUAGES = [
    "Portuguese",
    "English",
    "Spanish",
    "French",
    "German",
    "Italian",
    "Japanese",
    "Korean",
    "Chinese",
    "Russian",
    "Auto",
]

_LANG_ALIASES: dict[str, str] = {
    "pt": "Portuguese",
    "pt-br": "Portuguese",
    "pt_br": "Portuguese",
    "portugues": "Portuguese",
    "português": "Portuguese",
    "portuguese": "Portuguese",
    "en": "English",
    "en-us": "English",
    "ingles": "English",
    "inglês": "English",
    "english": "English",
    "es": "Spanish",
    "espanhol": "Spanish",
    "español": "Spanish",
    "spanish": "Spanish",
    "fr": "French",
    "frances": "French",
    "francês": "French",
    "french": "French",
    "de": "German",
    "alemao": "German",
    "alemão": "German",
    "german": "German",
    "it": "Italian",
    "italiano": "Italian",
    "italian": "Italian",
    "ja": "Japanese",
    "jp": "Japanese",
    "japones": "Japanese",
    "japonês": "Japanese",
    "japanese": "Japanese",
    "ko": "Korean",
    "kr": "Korean",
    "coreano": "Korean",
    "korean": "Korean",
    "zh": "Chinese",
    "chines": "Chinese",
    "chinês": "Chinese",
    "chinese": "Chinese",
    "ru": "Russian",
    "russo": "Russian",
    "russian": "Russian",
    "auto": "Auto",
}

_STATE_LOCK = threading.Lock()
_INFER_LOCK = threading.Lock()
_ALLOWED_DIRS: set[Path] = {
    DEFAULT_OUTPUT_DIR.resolve(),
    VOICES_DIR.resolve(),
    (BASE_DIR / "exports").resolve(),
    EXPORTS_VOZ_DIR.resolve(),
}


def _detect_preferred_attn() -> str:
    forced = os.environ.get("VOZ_ATTN_IMPL", "").strip().lower()
    if forced in ("flash_attention_2", "sdpa", "eager"):
        return forced
    try:
        import flash_attn  # noqa: F401
        if torch.cuda.is_available():
            return "flash_attention_2"
    except Exception:
        pass
    return "sdpa"


_RUNTIME: dict[str, Any] = {
    "model": None,
    "loaded_kind": "none",  # none | voice_design | base
    "active_model_id": "",
    "loading": False,
    "error": "",
    "load_time_s": 0.0,
    "attn_implementation": _detect_preferred_attn(),
    "device": "cuda:0" if torch.cuda.is_available() else "cpu",
    "dtype": "bfloat16" if torch.cuda.is_available() else "float32",
    "sample_rate": 24000,
}

# In-memory speaker prompt cache for Base model: (voice_id, x_vector_only) -> prompt_items
_CLONE_PROMPT_CACHE: dict[tuple[str, bool], Any] = {}


def _now_iso() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def _slugify(text: str, max_len: int = 32) -> str:
    clean = re.sub(r"[^a-zA-Z0-9]+", "_", text.strip().lower()).strip("_")
    return (clean[:max_len].rstrip("_")) or "voz"


def _normalize_language(lang: str | None) -> str:
    if not lang:
        return "Portuguese"
    key = lang.strip().lower()
    if key in _LANG_ALIASES:
        return _LANG_ALIASES[key]
    for supported in SUPPORTED_LANGUAGES:
        if supported.lower() == key:
            return supported
    return "Portuguese"


def _read_vram_mib() -> dict[str, int]:
    if not torch.cuda.is_available():
        return {"used_mib": 0, "free_mib": 0, "total_mib": 0, "allocated_mib": 0}
    try:
        free_b, total_b = torch.cuda.mem_get_info(0)
        used_b = total_b - free_b
        alloc_b = torch.cuda.memory_allocated(0)
        return {
            "used_mib": int(used_b // (1024 * 1024)),
            "free_mib": int(free_b // (1024 * 1024)),
            "total_mib": int(total_b // (1024 * 1024)),
            "allocated_mib": int(alloc_b // (1024 * 1024)),
        }
    except Exception:
        return {"used_mib": 0, "free_mib": 0, "total_mib": 0, "allocated_mib": 0}


def _cleanup_cuda() -> None:
    gc.collect()
    if torch.cuda.is_available():
        torch.cuda.empty_cache()
        try:
            torch.cuda.ipc_collect()
        except Exception:
            pass


def _unload_model_locked() -> None:
    """Must be called with _INFER_LOCK held."""
    with _STATE_LOCK:
        old = _RUNTIME["model"]
        _RUNTIME["model"] = None
        _RUNTIME["loaded_kind"] = "none"
        _RUNTIME["active_model_id"] = ""
    _CLONE_PROMPT_CACHE.clear()
    if old is not None:
        del old
    _cleanup_cuda()


def _resolve_local_model_path(model_id: str) -> str:
    """Resolve HF repo ID to its local snapshot directory so loading works 100% offline."""
    p = Path(model_id)
    if p.is_dir():
        return str(p)
    try:
        from huggingface_hub import snapshot_download
        return snapshot_download(repo_id=model_id, local_files_only=True)
    except Exception:
        return model_id


def _ensure_model_locked(kind: str) -> tuple[Any, float, bool]:
    """Ensure requested model ('voice_design' or 'base') is loaded on GPU.
    Unloads the previous model cleanly first to guarantee low VRAM footprint and zero leaks.
    Returns (model, load_time_s, swapped_or_loaded).
    """
    with _STATE_LOCK:
        if _RUNTIME["model"] is not None and _RUNTIME["loaded_kind"] == kind:
            return _RUNTIME["model"], 0.0, False

    if _RUNTIME["model"] is not None:
        print(f"[voz_api] Descarregando modelo anterior ({_RUNTIME['loaded_kind']}) antes de carregar {kind}...", flush=True)
        _unload_model_locked()

    model_id = MODEL_VOICE_DESIGN if kind == "voice_design" else MODEL_BASE
    model_path = _resolve_local_model_path(model_id)
    device = "cuda:0" if torch.cuda.is_available() else "cpu"
    dtype = torch.bfloat16 if device.startswith("cuda") else torch.float32
    preferred_attn = _detect_preferred_attn()
    candidates = [preferred_attn] if preferred_attn == "sdpa" else [preferred_attn, "sdpa"]

    with _STATE_LOCK:
        _RUNTIME["loading"] = True
        _RUNTIME["error"] = ""

    from qwen_tts import Qwen3TTSModel

    t0 = time.perf_counter()
    last_exc: Exception | None = None
    loaded_model = None
    active_attn = "sdpa"

    for attn_impl in candidates:
        try:
            print(
                f"[voz_api] Carregando {model_id} de {model_path} (kind={kind}, device={device}, dtype={dtype}, attn={attn_impl})...",
                flush=True,
            )
            load_kwargs: dict[str, Any] = {
                "device_map": device,
                "dtype": dtype,
                "attn_implementation": attn_impl,
            }
            if Path(model_path).is_dir() or os.environ.get("HF_HUB_OFFLINE", "0") == "1":
                load_kwargs["local_files_only"] = True
            loaded_model = Qwen3TTSModel.from_pretrained(model_path, **load_kwargs)
            active_attn = attn_impl
            break
        except Exception as exc:
            last_exc = exc
            print(f"[voz_api] Aviso: falha ao carregar com attn_implementation={attn_impl}: {exc}", flush=True)
            _cleanup_cuda()

    if loaded_model is None:
        with _STATE_LOCK:
            _RUNTIME["loading"] = False
            _RUNTIME["error"] = str(last_exc) if last_exc else "Falha desconhecida ao carregar modelo."
        raise RuntimeError(f"Falha ao carregar {model_id}: {last_exc}")

    elapsed = round(time.perf_counter() - t0, 3)
    with _STATE_LOCK:
        _RUNTIME["model"] = loaded_model
        _RUNTIME["loaded_kind"] = kind
        _RUNTIME["active_model_id"] = model_id
        _RUNTIME["loading"] = False
        _RUNTIME["error"] = ""
        _RUNTIME["load_time_s"] = elapsed
        _RUNTIME["attn_implementation"] = active_attn
        _RUNTIME["device"] = device
        _RUNTIME["dtype"] = "bfloat16" if dtype == torch.bfloat16 else "float32"

    vram = _read_vram_mib()
    print(
        f"[voz_api] Modelo {kind} ({model_id}) carregado em {elapsed:.2f}s | "
        f"attn={active_attn} | VRAM={vram['used_mib']} MiB / {vram['total_mib']} MiB",
        flush=True,
    )
    return loaded_model, elapsed, True


def _split_text_chunks(text: str, max_chars: int = 280) -> list[str]:
    """Split long narration text into clean sentence chunks so generation never stalls."""
    cleaned = re.sub(r"\s+", " ", text.strip())
    if not cleaned:
        return []
    if len(cleaned) <= max_chars:
        return [cleaned]

    # Split on sentence boundaries first
    raw_sentences = re.split(r"(?<=[.!?…;:])\s+", cleaned)
    chunks: list[str] = []
    cur = ""

    for sent in raw_sentences:
        sent = sent.strip()
        if not sent:
            continue
        if len(sent) > max_chars:
            # Break overly long sentence by commas or words
            sub_parts = re.split(r"(?<=,)\s+", sent)
            for part in sub_parts:
                part = part.strip()
                if not part:
                    continue
                if len(part) > max_chars:
                    words = part.split()
                    buf = ""
                    for w in words:
                        if buf and len(buf) + 1 + len(w) > max_chars:
                            chunks.append(buf)
                            buf = w
                        else:
                            buf = f"{buf} {w}".strip()
                    if buf:
                        if cur and len(cur) + 1 + len(buf) <= max_chars:
                            cur = f"{cur} {buf}".strip()
                        else:
                            if cur:
                                chunks.append(cur)
                            cur = buf
                elif cur and len(cur) + 1 + len(part) <= max_chars:
                    cur = f"{cur} {part}".strip()
                else:
                    if cur:
                        chunks.append(cur)
                    cur = part
        elif cur and len(cur) + 1 + len(sent) <= max_chars:
            cur = f"{cur} {sent}".strip()
        else:
            if cur:
                chunks.append(cur)
            cur = sent

    if cur:
        chunks.append(cur)
    return chunks or [cleaned]


def _concat_wavs(wavs: list[np.ndarray], sr: int, pause_ms: int = 120, fade_ms: int = 10) -> np.ndarray:
    """Concatenate chunk waveforms with gentle micro-fades and natural inter-sentence pause."""
    pieces: list[np.ndarray] = []
    fade_n = max(1, int(sr * fade_ms / 1000))
    pause = np.zeros(int(sr * pause_ms / 1000), dtype=np.float32)

    for idx, w in enumerate(wavs):
        arr = np.asarray(w, dtype=np.float32).squeeze()
        if arr.ndim > 1:
            arr = arr.mean(axis=0 if arr.shape[0] <= 2 else -1).astype(np.float32)
        arr = np.nan_to_num(arr, nan=0.0, posinf=1.0, neginf=-1.0)
        if arr.size == 0:
            continue
        if arr.size > fade_n * 2:
            ramp = 0.5 * (1.0 - np.cos(np.linspace(0.0, np.pi, fade_n, dtype=np.float32)))
            arr = arr.copy()
            arr[:fade_n] *= ramp
            arr[-fade_n:] *= ramp[::-1]
        if idx > 0 and pause.size > 0:
            pieces.append(pause)
        pieces.append(arr)

    if not pieces:
        return np.zeros(int(sr * 0.25), dtype=np.float32)
    merged = np.concatenate(pieces)
    peak = float(np.max(np.abs(merged))) if merged.size > 0 else 0.0
    if peak > 0.98:
        merged = merged * (0.98 / peak)
    return merged


def _resample_wav_file(in_path: Path, out_path: Path, target_sr: int) -> None:
    """High-quality resample to 48 kHz (24-bit PCM WAV) using ffmpeg or scipy fallback."""
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg:
        tmp = out_path.with_suffix(".rs.wav")
        cmd = [
            ffmpeg,
            "-hide_banner",
            "-loglevel",
            "error",
            "-y",
            "-i",
            str(in_path),
            "-ar",
            str(target_sr),
            "-ac",
            "1",
            "-c:a",
            "pcm_s24le",
            str(tmp),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=45)
        if res.returncode == 0 and tmp.is_file() and tmp.stat().st_size > 256:
            tmp.replace(out_path)
            return
        if tmp.exists():
            try:
                tmp.unlink()
            except OSError:
                pass
    # Fallback: scipy.signal.resample_poly
    from scipy.signal import resample_poly
    data, sr = sf.read(str(in_path), dtype="float32")
    if sr != target_sr:
        from math import gcd
        g = gcd(sr, target_sr)
        data = resample_poly(data, target_sr // g, sr // g).astype(np.float32)
    sf.write(str(out_path), data, target_sr, subtype="PCM_24", format="WAV")


def _convert_reference_to_wav(src_path: Path, dst_wav: Path) -> tuple[float, int]:
    """Convert any uploaded/imported audio (wav/mp3/flac/ogg/m4a) to clean mono 24 kHz PCM WAV."""
    dst_wav.parent.mkdir(parents=True, exist_ok=True)
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg:
        cmd = [
            ffmpeg,
            "-hide_banner",
            "-loglevel",
            "error",
            "-y",
            "-i",
            str(src_path),
            "-ar",
            "24000",
            "-ac",
            "1",
            "-c:a",
            "pcm_s16le",
            str(dst_wav),
        ]
        res = subprocess.run(cmd, capture_output=True, text=True, timeout=45)
        if res.returncode != 0 or not dst_wav.is_file():
            raise RuntimeError(f"ffmpeg falhou ao converter áudio de referência: {res.stderr.strip()}")
    else:
        data, sr = sf.read(str(src_path), dtype="float32")
        if data.ndim > 1:
            data = data.mean(axis=1)
        sf.write(str(dst_wav), data, sr, subtype="PCM_16", format="WAV")

    info = sf.info(str(dst_wav))
    if info.duration < 0.8:
        raise RuntimeError(f"Áudio de referência muito curto ({info.duration:.2f}s). Recomendado >= 3s.")
    return round(float(info.duration), 3), int(info.samplerate)


def _save_output_wav(audio: np.ndarray, native_sr: int, target_sr: int, out_path: Path) -> dict[str, Any]:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(out_path), audio, native_sr, subtype="PCM_24", format="WAV")
    if target_sr != native_sr:
        _resample_wav_file(out_path, out_path, target_sr)
    info = sf.info(str(out_path))
    return {
        "path": str(out_path),
        "filename": out_path.name,
        "url": f"/v1/audio?path={quote(str(out_path), safe='')}",
        "duration_s": round(float(info.duration), 3),
        "size_bytes": out_path.stat().st_size,
        "sample_rate": int(info.samplerate),
        "channels": int(info.channels),
        "bit_depth": 24,
    }


def _set_seed(seed: int) -> None:
    torch.manual_seed(seed)
    if torch.cuda.is_available():
        torch.cuda.manual_seed_all(seed)
    np.random.seed(seed % (2**32 - 1))


def _list_saved_voices() -> list[dict[str, Any]]:
    VOICES_DIR.mkdir(parents=True, exist_ok=True)
    items: list[dict[str, Any]] = []
    for meta_file in sorted(VOICES_DIR.glob("*.json"), key=lambda p: p.stat().st_mtime, reverse=True):
        try:
            data = json.loads(meta_file.read_text(encoding="utf-8"))
            wav_path = VOICES_DIR / f"{data['id']}.wav"
            if not wav_path.is_file():
                continue
            data["ref_audio_path"] = str(wav_path)
            data["ref_audio_url"] = f"/v1/audio?path={quote(str(wav_path), safe='')}"
            items.append(data)
        except Exception:
            continue
    return items


def _get_voice_record(voice_id: str) -> dict[str, Any] | None:
    clean_id = re.sub(r"[^a-zA-Z0-9_-]", "", voice_id.strip())
    if not clean_id:
        return None
    meta_file = VOICES_DIR / f"{clean_id}.json"
    wav_file = VOICES_DIR / f"{clean_id}.wav"
    if not meta_file.is_file() or not wav_file.is_file():
        return None
    try:
        data = json.loads(meta_file.read_text(encoding="utf-8"))
        data["ref_audio_path"] = str(wav_file)
        data["ref_audio_url"] = f"/v1/audio?path={quote(str(wav_file), safe='')}"
        return data
    except Exception:
        return None


def _design_sync(
    text: str,
    instruct: str,
    language: str,
    seed: int,
    target_sr: int,
    out_dir: Path,
) -> dict[str, Any]:
    chunks = _split_text_chunks(text)
    with _INFER_LOCK:
        try:
            model, load_time_s, _ = _ensure_model_locked("voice_design")
            t_gen = time.perf_counter()
            wavs_out: list[np.ndarray] = []
            native_sr = 24000
            for idx, chunk in enumerate(chunks):
                _set_seed(int((seed + idx) % (2**31 - 1)))
                with torch.inference_mode():
                    chunk_wavs, sr = model.generate_voice_design(
                        text=chunk,
                        language=language,
                        instruct=instruct,
                        non_streaming_mode=True,
                    )
                native_sr = int(sr)
                if chunk_wavs:
                    wavs_out.append(chunk_wavs[0])
            gen_elapsed_s = round(time.perf_counter() - t_gen, 3)
            merged = _concat_wavs(wavs_out, native_sr)
        finally:
            _cleanup_cuda()

    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    slug = _slugify(instruct or text)
    out_path = out_dir / f"voz_design_{stamp}_{slug}.wav"
    file_meta = _save_output_wav(merged, native_sr, target_sr, out_path)
    dur = max(0.001, float(file_meta["duration_s"]))
    rtf = round(gen_elapsed_s / dur, 3)
    return {
        "ok": True,
        "mode": "voice_design",
        "model": MODEL_VOICE_DESIGN,
        "attn_implementation": _RUNTIME["attn_implementation"],
        "language": language,
        "instruct": instruct,
        "text": text,
        "seed": seed,
        "chunks": len(chunks),
        "load_time_s": load_time_s,
        "elapsed_s": gen_elapsed_s,
        "duration_s": file_meta["duration_s"],
        "rtf": rtf,
        "sample_rate": file_meta["sample_rate"],
        "bit_depth": 24,
        "vram": _read_vram_mib(),
        "file": file_meta,
    }


def _clone_sync(
    text: str,
    language: str,
    seed: int,
    target_sr: int,
    out_dir: Path,
    voice_id: str = "",
    ref_audio_path: Path | None = None,
    ref_text: str = "",
    x_vector_only_mode: bool = False,
    voice_name: str = "",
) -> dict[str, Any]:
    chunks = _split_text_chunks(text)
    effective_xvec = bool(x_vector_only_mode or not ref_text.strip())
    cache_hit = False

    with _INFER_LOCK:
        try:
            model, load_time_s, _ = _ensure_model_locked("base")
            t_gen = time.perf_counter()

            prompt_items = None
            cache_key = (voice_id, effective_xvec) if voice_id else None
            if cache_key and cache_key in _CLONE_PROMPT_CACHE:
                prompt_items = _CLONE_PROMPT_CACHE[cache_key]
                cache_hit = True
            else:
                if ref_audio_path is None or not ref_audio_path.is_file():
                    raise FileNotFoundError("Áudio de referência não encontrado para clonagem.")
                ref_wav, ref_sr = sf.read(str(ref_audio_path), dtype="float32")
                if ref_wav.ndim > 1:
                    ref_wav = ref_wav.mean(axis=1).astype(np.float32)
                with torch.inference_mode():
                    prompt_items = model.create_voice_clone_prompt(
                        ref_audio=(ref_wav, int(ref_sr)),
                        ref_text=None if effective_xvec else ref_text.strip(),
                        x_vector_only_mode=effective_xvec,
                    )
                if cache_key:
                    _CLONE_PROMPT_CACHE[cache_key] = prompt_items

            wavs_out: list[np.ndarray] = []
            native_sr = 24000
            for idx, chunk in enumerate(chunks):
                _set_seed(int((seed + idx) % (2**31 - 1)))
                with torch.inference_mode():
                    chunk_wavs, sr = model.generate_voice_clone(
                        text=chunk,
                        language=language,
                        voice_clone_prompt=prompt_items,
                        non_streaming_mode=True,
                    )
                native_sr = int(sr)
                if chunk_wavs:
                    wavs_out.append(chunk_wavs[0])
            gen_elapsed_s = round(time.perf_counter() - t_gen, 3)
            merged = _concat_wavs(wavs_out, native_sr)
        finally:
            _cleanup_cuda()

    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    slug = _slugify(voice_name or voice_id or text)
    out_path = out_dir / f"voz_clone_{stamp}_{slug}.wav"
    file_meta = _save_output_wav(merged, native_sr, target_sr, out_path)
    dur = max(0.001, float(file_meta["duration_s"]))
    rtf = round(gen_elapsed_s / dur, 3)
    return {
        "ok": True,
        "mode": "voice_clone",
        "model": MODEL_BASE,
        "attn_implementation": _RUNTIME["attn_implementation"],
        "voice_id": voice_id,
        "voice_name": voice_name,
        "x_vector_only_mode": effective_xvec,
        "prompt_cached": cache_hit,
        "language": language,
        "text": text,
        "seed": seed,
        "chunks": len(chunks),
        "load_time_s": load_time_s,
        "elapsed_s": gen_elapsed_s,
        "duration_s": file_meta["duration_s"],
        "rtf": rtf,
        "sample_rate": file_meta["sample_rate"],
        "bit_depth": 24,
        "vram": _read_vram_mib(),
        "file": file_meta,
    }


@asynccontextmanager
async def lifespan(_app: FastAPI):
    VOICES_DIR.mkdir(parents=True, exist_ok=True)
    DEFAULT_OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    EXPORTS_VOZ_DIR.mkdir(parents=True, exist_ok=True)
    print(
        f"[voz_api] Pronto em http://{BIND_HOST}:{BIND_PORT} (lazy-load ativado | "
        f"attn={_RUNTIME['attn_implementation']} | device={_RUNTIME['device']} | "
        f"HF_HOME={os.environ.get('HF_HOME', '')})",
        flush=True,
    )
    yield
    with _INFER_LOCK:
        _unload_model_locked()


app = FastAPI(title="DFDX047 Qwen3-TTS Voice Studio API", version="1.5.0", lifespan=lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["GET", "POST", "DELETE", "OPTIONS"],
    allow_headers=["*"],
)


class VoiceDesignRequest(BaseModel):
    text: str = Field(..., min_length=1, max_length=6000)
    instruct: str = Field(default="", max_length=1500)
    language: str = Field(default="Portuguese")
    seed: int = Field(default=-1)
    sample_rate: int = Field(default=24000)
    output_dir: str = Field(default="")


class VoiceCloneJsonRequest(BaseModel):
    text: str = Field(..., min_length=1, max_length=6000)
    voice_id: str = Field(default="")
    ref_audio_path: str = Field(default="")
    ref_audio_b64: str = Field(default="")
    ref_audio_filename: str = Field(default="ref.wav")
    ref_text: str = Field(default="")
    x_vector_only_mode: bool = Field(default=False)
    language: str = Field(default="Portuguese")
    seed: int = Field(default=-1)
    sample_rate: int = Field(default=24000)
    output_dir: str = Field(default="")


class SaveVoiceJsonRequest(BaseModel):
    name: str = Field(..., min_length=1, max_length=80)
    source_audio_path: str = Field(default="")
    audio_b64: str = Field(default="")
    filename: str = Field(default="voice.wav")
    ref_text: str = Field(default="", max_length=4000)
    instruct: str = Field(default="", max_length=1500)
    language: str = Field(default="Portuguese")
    notes: str = Field(default="", max_length=1000)


@app.get("/health")
def health() -> dict[str, Any]:
    with _STATE_LOCK:
        loaded_kind = str(_RUNTIME["loaded_kind"])
        active_id = str(_RUNTIME["active_model_id"])
        loading = bool(_RUNTIME["loading"])
        err = str(_RUNTIME["error"])
        load_time = float(_RUNTIME["load_time_s"])
        attn = str(_RUNTIME["attn_implementation"])
        device = str(_RUNTIME["device"])
        dtype = str(_RUNTIME["dtype"])
    vram = _read_vram_mib()
    status = "loading" if loading else ("error" if err else "ready")
    return {
        "ok": not bool(err),
        "status": status,
        "loaded": True,  # Server is ready to serve lazy-loaded models immediately
        "loading": loading,
        "loaded_model": loaded_kind,
        "active_model_id": active_id,
        "models": {
            "voice_design": MODEL_VOICE_DESIGN,
            "base": MODEL_BASE,
            "tokenizer": MODEL_TOKENIZER,
        },
        "attn_implementation": attn,
        "device": device,
        "dtype": dtype,
        "load_time_s": load_time,
        "vram_used_mib": vram["used_mib"],
        "vram_free_mib": vram["free_mib"],
        "vram_total_mib": vram["total_mib"],
        "vram_allocated_mib": vram["allocated_mib"],
        "cached_prompts": len(_CLONE_PROMPT_CACHE),
        "voices_count": len(_list_saved_voices()),
        "supported_languages": SUPPORTED_LANGUAGES,
        "error": err,
    }


@app.get("/v1/models")
def list_models() -> dict[str, Any]:
    h = health()
    return {
        "object": "list",
        "status": h["status"],
        "loaded_model": h["loaded_model"],
        "attn_implementation": h["attn_implementation"],
        "data": [
            {
                "id": MODEL_VOICE_DESIGN,
                "name": "Qwen3-TTS 1.7B VoiceDesign",
                "mode": "voice_design",
                "license": "Apache-2.0",
                "sample_rate": 24000,
                "active": h["loaded_model"] == "voice_design",
            },
            {
                "id": MODEL_BASE,
                "name": "Qwen3-TTS 1.7B Base (Clone)",
                "mode": "voice_clone",
                "license": "Apache-2.0",
                "sample_rate": 24000,
                "active": h["loaded_model"] == "base",
            },
        ],
    }


@app.post("/v1/unload")
async def unload_model() -> dict[str, Any]:
    def _do() -> None:
        with _INFER_LOCK:
            _unload_model_locked()

    await asyncio.to_thread(_do)
    return {"ok": True, "loaded_model": "none", "vram": _read_vram_mib()}


def _resolve_output_dir(raw_dir: str) -> Path:
    out_dir = Path(raw_dir.strip() or str(DEFAULT_OUTPUT_DIR)).expanduser().resolve()
    try:
        out_dir.mkdir(parents=True, exist_ok=True)
    except OSError as exc:
        raise HTTPException(status_code=400, detail=f"Pasta de saída inválida ({out_dir}): {exc}") from exc
    _ALLOWED_DIRS.add(out_dir)
    return out_dir


def _normalize_sr(sr: int) -> int:
    return 48000 if int(sr) >= 44100 else 24000


@app.post("/v1/voice/design")
async def voice_design(req: VoiceDesignRequest) -> dict[str, Any]:
    text = req.text.strip()
    if not text:
        raise HTTPException(status_code=400, detail="Texto da fala vazio.")
    instruct = req.instruct.strip()
    language = _normalize_language(req.language)
    seed = int(req.seed) if int(req.seed) >= 0 else secrets.randbelow(2**31 - 1)
    target_sr = _normalize_sr(req.sample_rate)
    out_dir = _resolve_output_dir(req.output_dir)

    try:
        return await asyncio.to_thread(_design_sync, text, instruct, language, seed, target_sr, out_dir)
    except HTTPException:
        raise
    except Exception as exc:
        print(f"[voz_api] ERRO em /v1/voice/design: {exc}\n{traceback.format_exc()}", flush=True)
        raise HTTPException(status_code=500, detail=f"Erro na criação de voz (VoiceDesign): {exc}") from exc


@app.post("/v1/voice/clone")
async def voice_clone(request: Request) -> dict[str, Any]:
    content_type = (request.headers.get("content-type") or "").lower()
    tmp_files: list[Path] = []
    try:
        if "multipart/form-data" in content_type:
            form = await request.form()
            text = str(form.get("text") or "").strip()
            voice_id = str(form.get("voice_id") or "").strip()
            ref_text = str(form.get("ref_text") or "").strip()
            x_vec = str(form.get("x_vector_only_mode") or "false").strip().lower() in ("1", "true", "yes", "on")
            language = _normalize_language(str(form.get("language") or "Portuguese"))
            seed_raw = int(str(form.get("seed") or "-1"))
            target_sr = _normalize_sr(int(str(form.get("sample_rate") or "24000")))
            out_dir = _resolve_output_dir(str(form.get("output_dir") or ""))
            ref_audio_path: Path | None = None
            upload = form.get("ref_audio")
            if upload is not None and hasattr(upload, "read"):
                raw_bytes = await upload.read()
                if raw_bytes:
                    suffix = Path(getattr(upload, "filename", "ref.wav") or "ref.wav").suffix or ".wav"
                    tmp_in = Path(tempfile.mkstemp(prefix="voz_ref_in_", suffix=suffix, dir=str(VOZ_DIR / "cache" / "tmp"))[1])
                    tmp_wav = tmp_in.with_suffix(".norm.wav")
                    tmp_files.extend([tmp_in, tmp_wav])
                    tmp_in.write_bytes(raw_bytes)
                    await asyncio.to_thread(_convert_reference_to_wav, tmp_in, tmp_wav)
                    ref_audio_path = tmp_wav
        else:
            raw_json = await request.json()
            req = VoiceCloneJsonRequest(**raw_json)
            text = req.text.strip()
            voice_id = req.voice_id.strip()
            ref_text = req.ref_text.strip()
            x_vec = bool(req.x_vector_only_mode)
            language = _normalize_language(req.language)
            seed_raw = int(req.seed)
            target_sr = _normalize_sr(req.sample_rate)
            out_dir = _resolve_output_dir(req.output_dir)
            ref_audio_path = None
            if req.ref_audio_b64.strip():
                raw_b64 = req.ref_audio_b64.strip()
                if "," in raw_b64[:80] and "base64" in raw_b64[:80].lower():
                    raw_b64 = raw_b64.split(",", 1)[1]
                raw_bytes = base64.b64decode(raw_b64)
                suffix = Path(req.ref_audio_filename or "ref.wav").suffix or ".wav"
                tmp_in = Path(tempfile.mkstemp(prefix="voz_ref_b64_", suffix=suffix, dir=str(VOZ_DIR / "cache" / "tmp"))[1])
                tmp_wav = tmp_in.with_suffix(".norm.wav")
                tmp_files.extend([tmp_in, tmp_wav])
                tmp_in.write_bytes(raw_bytes)
                await asyncio.to_thread(_convert_reference_to_wav, tmp_in, tmp_wav)
                ref_audio_path = tmp_wav
            elif req.ref_audio_path.strip():
                src = Path(req.ref_audio_path.strip()).expanduser().resolve()
                if not src.is_file():
                    raise HTTPException(status_code=404, detail=f"Áudio de referência não encontrado: {src}")
                tmp_wav = Path(tempfile.mkstemp(prefix="voz_ref_p_", suffix=".wav", dir=str(VOZ_DIR / "cache" / "tmp"))[1])
                tmp_files.append(tmp_wav)
                await asyncio.to_thread(_convert_reference_to_wav, src, tmp_wav)
                ref_audio_path = tmp_wav

        if not text:
            raise HTTPException(status_code=400, detail="Texto da fala vazio.")

        voice_name = ""
        if voice_id and ref_audio_path is None:
            rec = _get_voice_record(voice_id)
            if rec is None:
                raise HTTPException(status_code=404, detail=f"Personagem/voz não encontrado: {voice_id}")
            ref_audio_path = Path(rec["ref_audio_path"])
            voice_name = str(rec.get("name", voice_id))
            if not ref_text:
                ref_text = str(rec.get("ref_text", "")).strip()
        elif ref_audio_path is None:
            raise HTTPException(status_code=400, detail="Informe voice_id de um personagem salvo ou envie ref_audio.")

        seed = seed_raw if seed_raw >= 0 else secrets.randbelow(2**31 - 1)
        return await asyncio.to_thread(
            _clone_sync,
            text,
            language,
            seed,
            target_sr,
            out_dir,
            voice_id,
            ref_audio_path,
            ref_text,
            x_vec,
            voice_name,
        )
    except HTTPException:
        raise
    except Exception as exc:
        print(f"[voz_api] ERRO em /v1/voice/clone: {exc}\n{traceback.format_exc()}", flush=True)
        raise HTTPException(status_code=500, detail=f"Erro na clonagem de voz (Base): {exc}") from exc
    finally:
        for tf in tmp_files:
            if tf.exists():
                try:
                    tf.unlink()
                except OSError:
                    pass


@app.get("/v1/voices")
def list_voices() -> dict[str, Any]:
    voices = _list_saved_voices()
    return {"ok": True, "count": len(voices), "voices": voices}


@app.post("/v1/voices")
async def save_voice(request: Request) -> dict[str, Any]:
    content_type = (request.headers.get("content-type") or "").lower()
    tmp_in: Path | None = None
    try:
        if "multipart/form-data" in content_type:
            form = await request.form()
            name = str(form.get("name") or "").strip()
            ref_text = str(form.get("ref_text") or "").strip()
            instruct = str(form.get("instruct") or "").strip()
            language = _normalize_language(str(form.get("language") or "Portuguese"))
            notes = str(form.get("notes") or "").strip()
            source_path_str = str(form.get("source_audio_path") or "").strip()
            upload = form.get("audio") or form.get("ref_audio")
            if upload is not None and hasattr(upload, "read"):
                raw_bytes = await upload.read()
                suffix = Path(getattr(upload, "filename", "voice.wav") or "voice.wav").suffix or ".wav"
                tmp_in = Path(tempfile.mkstemp(prefix="voz_save_", suffix=suffix, dir=str(VOZ_DIR / "cache" / "tmp"))[1])
                tmp_in.write_bytes(raw_bytes)
                src_path = tmp_in
            elif source_path_str:
                src_path = Path(source_path_str).expanduser().resolve()
            else:
                raise HTTPException(status_code=400, detail="Envie o arquivo de áudio ou source_audio_path.")
        else:
            raw_json = await request.json()
            req = SaveVoiceJsonRequest(**raw_json)
            name = req.name.strip()
            ref_text = req.ref_text.strip()
            instruct = req.instruct.strip()
            language = _normalize_language(req.language)
            notes = req.notes.strip()
            if req.audio_b64.strip():
                raw_b64 = req.audio_b64.strip()
                if "," in raw_b64[:80] and "base64" in raw_b64[:80].lower():
                    raw_b64 = raw_b64.split(",", 1)[1]
                raw_bytes = base64.b64decode(raw_b64)
                suffix = Path(req.filename or "voice.wav").suffix or ".wav"
                tmp_in = Path(tempfile.mkstemp(prefix="voz_save_b64_", suffix=suffix, dir=str(VOZ_DIR / "cache" / "tmp"))[1])
                tmp_in.write_bytes(raw_bytes)
                src_path = tmp_in
            elif req.source_audio_path.strip():
                src_path = Path(req.source_audio_path.strip()).expanduser().resolve()
            else:
                raise HTTPException(status_code=400, detail="Informe source_audio_path ou audio_b64.")

        if not name:
            raise HTTPException(status_code=400, detail="Nome do personagem/voz é obrigatório.")
        if not src_path.is_file():
            raise HTTPException(status_code=404, detail=f"Áudio de origem não encontrado: {src_path}")

        VOICES_DIR.mkdir(parents=True, exist_ok=True)
        voice_id = f"{_slugify(name, 24)}_{secrets.token_hex(3)}"
        dst_wav = VOICES_DIR / f"{voice_id}.wav"
        dst_json = VOICES_DIR / f"{voice_id}.json"
        dur_s, sr = await asyncio.to_thread(_convert_reference_to_wav, src_path, dst_wav)

        record = {
            "id": voice_id,
            "name": name,
            "language": language,
            "ref_text": ref_text,
            "instruct": instruct,
            "notes": notes,
            "duration_s": dur_s,
            "sample_rate": sr,
            "created_at": _now_iso(),
            "ref_audio_path": str(dst_wav),
            "ref_audio_url": f"/v1/audio?path={quote(str(dst_wav), safe='')}",
        }
        dst_json.write_text(json.dumps(record, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        return {"ok": True, "voice": record}
    except HTTPException:
        raise
    except Exception as exc:
        print(f"[voz_api] ERRO ao salvar personagem: {exc}\n{traceback.format_exc()}", flush=True)
        raise HTTPException(status_code=500, detail=f"Erro ao salvar personagem: {exc}") from exc
    finally:
        if tmp_in is not None and tmp_in.exists():
            try:
                tmp_in.unlink()
            except OSError:
                pass


@app.delete("/v1/voices/{voice_id}")
def delete_voice(voice_id: str) -> dict[str, Any]:
    clean_id = re.sub(r"[^a-zA-Z0-9_-]", "", voice_id.strip())
    if not clean_id:
        raise HTTPException(status_code=400, detail="ID de voz inválido.")
    meta_file = VOICES_DIR / f"{clean_id}.json"
    wav_file = VOICES_DIR / f"{clean_id}.wav"
    if not meta_file.exists() and not wav_file.exists():
        raise HTTPException(status_code=404, detail=f"Voz não encontrada: {clean_id}")
    for p in (meta_file, wav_file):
        if p.exists():
            try:
                p.unlink()
            except OSError:
                pass
    for k in [key for key in list(_CLONE_PROMPT_CACHE.keys()) if key[0] == clean_id]:
        _CLONE_PROMPT_CACHE.pop(k, None)
    return {"ok": True, "deleted": clean_id}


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
    (VOZ_DIR / "cache" / "tmp").mkdir(parents=True, exist_ok=True)
    config = uvicorn.Config(app, host=BIND_HOST, port=BIND_PORT, log_level="info", access_log=True)
    server = uvicorn.Server(config)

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
