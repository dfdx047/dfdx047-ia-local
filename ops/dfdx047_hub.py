#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 DFD (dfdx047)
# Additional terms under GPLv3 Section 7(b) apply to DFD (dfdx047) contributions; see NOTICE.

"""dfdx047-hub — Lightweight local & remote control hub for DFDX047 multimodal engines.

Pure Python stdlib (~12 MiB RAM, 0 MiB VRAM). Listens on 0.0.0.0:8079.
Protected by Bearer token stored in /mnt/jogos/IA Local/configs/hub_token.
"""
from __future__ import annotations

import datetime as dt
import json
import os
import secrets
import shutil
import signal
import subprocess
import threading
import time
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

BASE_DIR = Path("/mnt/jogos/IA Local")
SCRIPTS_DIR = BASE_DIR / "scripts"
CONFIGS_DIR = BASE_DIR / "configs"
CACHE_DIR = BASE_DIR / "cache"
TOKEN_FILE = CONFIGS_DIR / "hub_token"
ACTIVE_FILE = CONFIGS_DIR / "active_engine.json"
UPDATES_STATE_FILE = CONFIGS_DIR / "updates_all_state.json"
UPDATE_LOG_FILE = CACHE_DIR / "ia-update-all.log"

BIND_HOST = os.environ.get("DFDX_HUB_HOST", "0.0.0.0")
BIND_PORT = int(os.environ.get("DFDX_HUB_PORT", "8079"))

_SWITCH_LOCK = threading.Lock()
_UPDATE_LOCK = threading.Lock()
_PROC_LOCK = threading.Lock()
_STATUS_STATE: dict[str, Any] = {"switching": False, "last_error": "", "last_action": ""}
_LAUNCH_TRACK: dict[str, Any] = {
    "gen": 0,
    "proc": None,
    "engine": "",
    "profile": "",
    "port": 0,
    "log_path": None,
}
_UPDATE_JOB: dict[str, Any] = {"running": False, "target": "", "exit_code": None, "started_at": ""}


def extract_error_from_log(log_path: Path | None) -> str:
    if log_path is None or not log_path.exists():
        return ""
    tail = tail_file(log_path, 16384)
    if not tail:
        return ""
    # Limit inspection to the most recent launch section to avoid stale errors
    marker = "[dfdx047-hub] Starting "
    idx = tail.rfind(marker)
    if idx != -1:
        tail = tail[idx:]
    lines = [ln.strip() for ln in tail.splitlines() if ln.strip()]
    patterns = (
        "[server] error:",
        "basalt: error:",
        "basalt error:",
        "erro:",
        "error:",
        "traceback (most recent call last):",
        "cuda out of memory",
        "address already in use",
        "out of memory",
        "ram ran out loading",
        "lower --max-context",
    )
    for ln in reversed(lines):
        low = ln.lower()
        if "userwarning:" in low or "futurewarning:" in low or "deprecationwarning:" in low:
            continue
        if any(p in low for p in patterns):
            if ln.startswith("[server] error:"):
                ln = ln[len("[server] error:"):].strip()
            return ln[:260]
    return ""


def write_active_state(engine: str, profile: str, port: int) -> None:
    try:
        CONFIGS_DIR.mkdir(parents=True, exist_ok=True)
        ACTIVE_FILE.write_text(
            json.dumps({"engine": engine, "profile": profile, "port": port, "updated_at": now_iso()}) + "\n",
            encoding="utf-8",
        )
    except OSError:
        pass


def now_iso() -> str:
    return dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def ensure_token() -> str:
    CONFIGS_DIR.mkdir(parents=True, exist_ok=True)
    if TOKEN_FILE.exists():
        tok = TOKEN_FILE.read_text(encoding="utf-8").strip()
        if len(tok) >= 16:
            return tok
    tok = secrets.token_urlsafe(24)
    TOKEN_FILE.write_text(tok + "\n", encoding="utf-8")
    try:
        os.chmod(TOKEN_FILE, 0o600)
    except OSError:
        pass
    return tok


HUB_TOKEN = ensure_token()


def catalog_entries() -> list[dict[str, Any]]:
    img_m = BASE_DIR / "imagem" / "modelos"
    vid_m = BASE_DIR / "video" / "modelos"
    mus_m = BASE_DIR / "musica" / "modelos"
    sfx_m = BASE_DIR / "sfx" / "modelos"
    return [
        {
            "engine": "qwen4",
            "profile": "qwen4-256k",
            "name": "Qwen4-35B-A3B",
            "category": "Texto / Código",
            "port": 8080,
            "vram_est_gb": 15.0,
            "license": "Apache 2.0",
            "description": "Basalt-Ada sm_89 · 256k ctx · DFlash2 · Visão",
            "installed": (BASE_DIR / "servidor" / "Basalt-Ada" / "bin" / "basalt").exists()
                         and (BASE_DIR / "modelos" / "Qwen4-35B-A3B-UD-Q5_K_XL-engramQ8.basalt").exists(),
        },
        {
            "engine": "glimmer",
            "profile": "glimmer-256k",
            "name": "Muse Glimmer 1.5",
            "category": "Texto / Visão (Dense STQ)",
            "port": 8080,
            "vram_est_gb": 13.5,
            "license": "Apache 2.0",
            "description": "Basalt-Ada sm_89 · Dense 30B STQ 3.0bpw · 256k · DFlash2 · ViT-G/14",
            "installed": (BASE_DIR / "servidor" / "Basalt-Ada" / "bin" / "basalt").exists()
                         and (BASE_DIR / "modelos" / "Muse-Glimmer-1.5-30B-STQ-3.00bpw-Attn3.50.basalt").exists(),
        },
        {
            "engine": "image",
            "profile": "z-image-turbo",
            "name": "Z-Image-Turbo",
            "category": "Imagem",
            "port": 8081,
            "vram_est_gb": 10.0,
            "license": "Apache 2.0",
            "description": "Geração rápida (8-9 steps) · Thumbnails YouTube",
            "installed": (img_m / "z_image_turbo-Q8_0.gguf").exists(),
        },
        {
            "engine": "image",
            "profile": "flux-klein",
            "name": "FLUX.2-klein-4B",
            "category": "Imagem / Edição",
            "port": 8081,
            "vram_est_gb": 9.0,
            "license": "Apache 2.0",
            "description": "Geração + Edição de thumbnails (4 steps, Q8_0)",
            "installed": (img_m / "flux-2-klein-4b-Q8_0.gguf").exists(),
        },
        {
            "engine": "video",
            "profile": "wan22",
            "name": "Wan 2.2 TI2V-5B",
            "category": "Vídeo",
            "port": 8081,
            "vram_est_gb": 13.0,
            "license": "Apache 2.0",
            "description": "Texto → Vídeo & Imagem → Vídeo (seguro em 16 GB)",
            "installed": (vid_m / "Wan2.2-TI2V-5B-Q8_0.gguf").exists(),
        },
        {
            "engine": "music",
            "profile": "acestep-xl",
            "name": "ACE-Step 1.5 XL (4B)",
            "category": "Música Instrumental",
            "port": 8001,
            "vram_est_gb": 15.0,
            "license": "MIT",
            "description": "XL-Turbo 4B + 5Hz LM 1.7B · Instrumental (8 steps)",
            "installed": (mus_m / "acestep-v15-xl-turbo").exists(),
        },
        {
            "engine": "sfx",
            "profile": "moss-sfx-v2",
            "name": "Efeitos (SFX) · MOSS v2.0",
            "category": "Efeitos Sonoros (48 kHz)",
            "port": 8002,
            "vram_est_gb": 11.5,
            "license": "Apache 2.0",
            "description": "DiT 1.3B + DAC 48 kHz + Qwen3-1.7B · Até 30 s",
            "installed": (sfx_m / "MOSS-SoundEffect-v2.0" / "model_index.json").exists(),
        },
        {
            "engine": "voz",
            "profile": "qwen3-tts",
            "name": "Voz · Qwen3-TTS 1.7B",
            "category": "Voz & Clonagem (PT-BR)",
            "port": 8003,
            "vram_est_gb": 4.2,
            "license": "Apache 2.0",
            "description": "VoiceDesign + Base Clone (3s+) · 24/48 kHz · Apache 2.0",
            "installed": (BASE_DIR / "voz" / "server.py").exists()
                         and (BASE_DIR / "voz" / ".venv" / "bin" / "python").exists(),
        },
    ]


def read_gpu_info() -> dict[str, Any]:
    if not shutil.which("nvidia-smi"):
        return {"available": False, "name": "", "used_mib": 0, "free_mib": 0, "total_mib": 0, "temp_c": 0}
    try:
        r = subprocess.run(
            [
                "nvidia-smi",
                "--query-gpu=name,memory.used,memory.free,memory.total,temperature.gpu",
                "--format=csv,noheader,nounits",
            ],
            capture_output=True,
            text=True,
            timeout=3,
        )
        if r.returncode != 0 or not r.stdout.strip():
            return {"available": False, "name": "", "used_mib": 0, "free_mib": 0, "total_mib": 0, "temp_c": 0}
        parts = [p.strip() for p in r.stdout.strip().splitlines()[0].split(",")]
        return {
            "available": True,
            "name": parts[0],
            "used_mib": int(float(parts[1])),
            "free_mib": int(float(parts[2])),
            "total_mib": int(float(parts[3])),
            "temp_c": int(float(parts[4])),
        }
    except Exception:
        return {"available": False, "name": "", "used_mib": 0, "free_mib": 0, "total_mib": 0, "temp_c": 0}


def read_ram_info() -> dict[str, Any]:
    info: dict[str, int] = {}
    try:
        with open("/proc/meminfo", "r", encoding="utf-8") as f:
            for line in f:
                k, _, rest = line.partition(":")
                tok = rest.strip().split()
                if tok and tok[0].isdigit():
                    info[k] = int(tok[0])
    except OSError:
        return {"used_mib": 0, "free_mib": 0, "total_mib": 0}
    total = info.get("MemTotal", 0) // 1024
    avail = info.get("MemAvailable", 0) // 1024
    return {"used_mib": max(0, total - avail), "free_mib": avail, "total_mib": total}


def http_probe(url: str, timeout: float = 1.0) -> tuple[bool, dict[str, Any]]:
    try:
        with urllib.request.urlopen(url, timeout=timeout) as resp:
            raw = resp.read().decode("utf-8", errors="replace")
            if resp.status == 200:
                try:
                    return True, json.loads(raw)
                except Exception:
                    return True, {}
    except Exception:
        pass
    return False, {}


def read_active_state() -> dict[str, Any]:
    if ACTIVE_FILE.exists():
        try:
            return json.loads(ACTIVE_FILE.read_text(encoding="utf-8"))
        except Exception:
            pass
    return {"engine": "offline", "profile": "", "port": 0, "updated_at": ""}


def proc_running(pattern: str, exact: bool = True) -> bool:
    cmd = ["pgrep", "-x", pattern] if exact else ["pgrep", "-f", pattern]
    try:
        return subprocess.run(cmd, capture_output=True, timeout=2).returncode == 0
    except Exception:
        return False


def detect_runtime_status() -> dict[str, Any]:
    saved = read_active_state()
    engine = saved.get("engine", "offline")
    profile = saved.get("profile", "")
    port = int(saved.get("port", 0) or 0)
    healthy = False
    loading = False
    detail: dict[str, Any] = {}

    if proc_running("basalt", exact=True):
        is_glimmer = proc_running("Muse-Glimmer", exact=False) or proc_running("ia-glimmer", exact=False)
        if is_glimmer or (engine == "glimmer" and not proc_running("Qwen4", exact=False)):
            engine = "glimmer"
            profile = "glimmer-256k"
        else:
            engine = "qwen4"
            profile = "qwen4-256k"
        port = 8080
        ok, d = http_probe("http://127.0.0.1:8080/health")
        healthy = bool(ok and d.get("loaded", True))
        loading = bool(ok and d.get("loading", False)) or (not ok)
        detail = d
    elif proc_running("sd-server", exact=True):
        port = 8081
        ok, d = http_probe("http://127.0.0.1:8081/sdcpp/v1/capabilities")
        if ok:
            modes = d.get("supported_modes", [])
            if "vid_gen" in modes:
                engine = "video"
                profile = "wan22"
            elif engine not in ("image", "video"):
                engine = "image"
            healthy = True
            detail = {"modes": modes, "model": d.get("model", {})}
        else:
            loading = True
            if engine not in ("image", "video"):
                engine = "image"
    elif proc_running("bin/acestep-api", exact=False) or proc_running(r"acestep\.api_server", exact=False):
        engine = "music"
        profile = "acestep-xl"
        port = 8001
        ok, d = http_probe("http://127.0.0.1:8001/health")
        healthy = ok
        loading = not ok
        detail = d
    elif proc_running(r"sfx/server/sfx_api\.py", exact=False):
        engine = "sfx"
        profile = "moss-sfx-v2"
        port = 8002
        ok, d = http_probe("http://127.0.0.1:8002/health")
        healthy = bool(ok and d.get("loaded", False))
        loading = bool(ok and d.get("loading", False)) or (not ok)
        detail = d
    elif proc_running(r"voz/server\.py", exact=False):
        engine = "voz"
        profile = "qwen3-tts"
        port = 8003
        ok, d = http_probe("http://127.0.0.1:8003/health")
        healthy = bool(ok and d.get("ok", False))
        loading = bool(ok and d.get("loading", False)) or (not ok)
        detail = d
    else:
        with _PROC_LOCK:
            tr_proc = _LAUNCH_TRACK["proc"]
            tr_eng = _LAUNCH_TRACK["engine"]
            tr_prof = _LAUNCH_TRACK["profile"]
            tr_port = _LAUNCH_TRACK["port"]
        if tr_proc is not None and tr_proc.poll() is None and tr_eng:
            engine = tr_eng
            profile = tr_prof
            port = int(tr_port or 0)
            healthy = False
            loading = True
        else:
            engine = "offline"
            profile = ""
            port = 0

    if healthy and _STATUS_STATE["last_error"]:
        _STATUS_STATE["last_error"] = ""

    return {
        "engine": engine,
        "profile": profile,
        "port": port,
        "healthy": healthy,
        "loading": loading,
        "switching": _STATUS_STATE["switching"],
        "last_error": _STATUS_STATE["last_error"],
        "last_action": _STATUS_STATE["last_action"],
        "detail": detail,
        "gpu": read_gpu_info(),
        "ram": read_ram_info(),
        "timestamp": now_iso(),
    }


def launch_engine(engine: str, profile: str) -> tuple[bool, str, int]:
    if engine == "qwen4":
        profile = profile or "qwen4-256k"
        cmd = [str(SCRIPTS_DIR / "ia-qwen4"), "8080", "--no-watch", "--skip-stop"]
        log_path = BASE_DIR / "cache" / "ia-qwen4.log"
        port = 8080
    elif engine == "glimmer":
        profile = profile or "glimmer-256k"
        cmd = [str(SCRIPTS_DIR / "ia-glimmer"), "8080", "--no-watch", "--skip-stop"]
        log_path = BASE_DIR / "cache" / "ia-glimmer.log"
        port = 8080
    elif engine == "image":
        prof = profile if profile in ("z-image-turbo", "flux-klein") else "z-image-turbo"
        cmd = [str(SCRIPTS_DIR / "ia-img"), prof]
        log_path = BASE_DIR / "imagem" / "logs" / "sd-server.log"
        port = 8081
    elif engine == "video":
        cmd = [str(SCRIPTS_DIR / "ia-video")]
        log_path = BASE_DIR / "video" / "logs" / "sd-server.log"
        port = 8081
    elif engine == "music":
        prof = "acestep-xl"
        cmd = [str(SCRIPTS_DIR / "ia-music"), prof]
        log_path = BASE_DIR / "musica" / "logs" / "acestep-api.log"
        port = 8001
    elif engine == "sfx":
        prof = "moss-sfx-v2"
        cmd = [str(SCRIPTS_DIR / "ia-sfx"), prof, "--skip-stop"]
        log_path = BASE_DIR / "sfx" / "logs" / "sfx-api.log"
        port = 8002
    elif engine in ("voz", "voice"):
        engine = "voz"
        prof = "qwen3-tts"
        cmd = [str(SCRIPTS_DIR / "ia-voz"), prof, "--skip-stop"]
        log_path = BASE_DIR / "cache" / "ia-voz.log"
        port = 8003
    else:
        return False, f"Motor inválido: {engine}", 0

    script_path = Path(cmd[0])
    if not script_path.exists():
        return False, f"Script não encontrado: {script_path}", 0

    log_path.parent.mkdir(parents=True, exist_ok=True)
    with _SWITCH_LOCK:
        _STATUS_STATE["switching"] = True
        _STATUS_STATE["last_error"] = ""
        _STATUS_STATE["last_action"] = f"switching->{engine}:{profile}"
    with _PROC_LOCK:
        _LAUNCH_TRACK["gen"] += 1
        gen = _LAUNCH_TRACK["gen"]
        _LAUNCH_TRACK["proc"] = None
        _LAUNCH_TRACK["engine"] = ""
        _LAUNCH_TRACK["profile"] = ""
        _LAUNCH_TRACK["port"] = 0
        _LAUNCH_TRACK["log_path"] = None

    try:
        # Run ia-stop synchronously first so VRAM is definitely free
        subprocess.run([str(SCRIPTS_DIR / "ia-stop")], capture_output=True, text=True, timeout=30)
        write_active_state(engine, profile, port)
        with open(log_path, "wb") as lf:
            lf.write(f"[dfdx047-hub] Starting {' '.join(cmd)} at {now_iso()}\n".encode("utf-8"))
        lf_app = open(log_path, "ab", buffering=0)
        proc = subprocess.Popen(
            cmd,
            stdout=lf_app,
            stderr=subprocess.STDOUT,
            stdin=subprocess.DEVNULL,
            start_new_session=True,
            close_fds=True,
        )
        lf_app.close()
        with _PROC_LOCK:
            _LAUNCH_TRACK["proc"] = proc
            _LAUNCH_TRACK["engine"] = engine
            _LAUNCH_TRACK["profile"] = profile
            _LAUNCH_TRACK["port"] = port
            _LAUNCH_TRACK["log_path"] = log_path

        def _watch_proc(watch_gen: int, watch_proc: subprocess.Popen, watch_eng: str, watch_log: Path) -> None:
            try:
                rc = watch_proc.wait()
            except Exception:
                return
            time.sleep(0.15)
            with _PROC_LOCK:
                if _LAUNCH_TRACK["gen"] != watch_gen:
                    return
                _LAUNCH_TRACK["proc"] = None
            err_msg = extract_error_from_log(watch_log)
            graceful_stop = rc in (0, -signal.SIGTERM, -signal.SIGINT, 143, 130)
            if err_msg:
                _STATUS_STATE["last_error"] = err_msg
                _STATUS_STATE["last_action"] = f"failed->{watch_eng}"
            elif graceful_stop:
                _STATUS_STATE["last_error"] = ""
                _STATUS_STATE["last_action"] = f"stopped->{watch_eng}"
            elif rc == -signal.SIGKILL or rc == 137:
                _STATUS_STATE["last_error"] = f"Motor {watch_eng} foi encerrado abruptamente (SIGKILL/OOM, código {rc}). Verifique {watch_log.name}."
                _STATUS_STATE["last_action"] = f"failed->{watch_eng}"
            else:
                _STATUS_STATE["last_error"] = f"Motor {watch_eng} encerrou com erro (código {rc}). Verifique {watch_log.name}."
                _STATUS_STATE["last_action"] = f"failed->{watch_eng}"
            write_active_state("offline", "", 0)

        threading.Thread(target=_watch_proc, args=(gen, proc, engine, log_path), daemon=True).start()
        return True, f"Iniciando {engine} ({profile}) na porta {port}", port
    except Exception as exc:
        _STATUS_STATE["last_error"] = str(exc)
        return False, str(exc), 0
    finally:
        with _SWITCH_LOCK:
            _STATUS_STATE["switching"] = False


def wait_until_ready(engine: str, timeout_s: int = 90) -> bool:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        st = detect_runtime_status()
        if st["engine"] == engine and st["healthy"]:
            return True
        if st["last_error"] and st["engine"] == "offline" and not st["switching"]:
            return False
        time.sleep(1.0)
    return False


def tail_file(path: Path, max_bytes: int = 16384) -> str:
    if not path.exists():
        return ""
    try:
        sz = path.stat().st_size
        with open(path, "rb") as f:
            if sz > max_bytes:
                f.seek(sz - max_bytes)
            return f.read().decode("utf-8", errors="replace")
    except OSError:
        return ""


def start_update_apply_bg(target: str) -> bool:
    with _UPDATE_LOCK:
        if _UPDATE_JOB["running"]:
            return False
        _UPDATE_JOB["running"] = True
        _UPDATE_JOB["target"] = target
        _UPDATE_JOB["exit_code"] = None
        _UPDATE_JOB["started_at"] = now_iso()

    def _worker():
        CACHE_DIR.mkdir(parents=True, exist_ok=True)
        rc = 1
        try:
            with open(UPDATE_LOG_FILE, "w", encoding="utf-8") as lf:
                lf.write(f"[dfdx047-hub] ia-update-all --apply {target} ({now_iso()})\n")
                lf.flush()
                proc = subprocess.Popen(
                    [str(SCRIPTS_DIR / "ia-update-all"), "--apply", target],
                    stdout=lf,
                    stderr=subprocess.STDOUT,
                    stdin=subprocess.DEVNULL,
                )
                rc = proc.wait()
        except Exception as exc:
            with open(UPDATE_LOG_FILE, "a", encoding="utf-8") as lf:
                lf.write(f"\n[dfdx047-hub] EXCEPTION: {exc}\n")
        finally:
            with _UPDATE_LOCK:
                _UPDATE_JOB["running"] = False
                _UPDATE_JOB["exit_code"] = rc

    t = threading.Thread(target=_worker, daemon=True)
    t.start()
    return True


class HubHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt: str, *args: Any) -> None:
        return  # Keep journal clean

    def _send_json(self, code: int, obj: Any) -> None:
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Headers", "Authorization, Content-Type, X-Hub-Token")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def _check_auth(self) -> bool:
        auth = self.headers.get("Authorization", "")
        x_tok = self.headers.get("X-Hub-Token", "")
        provided = ""
        if auth.lower().startswith("bearer "):
            provided = auth[7:].strip()
        elif x_tok:
            provided = x_tok.strip()
        if provided and secrets.compare_digest(provided, HUB_TOKEN):
            return True
        self._send_json(401, {"ok": False, "error": "Unauthorized: invalid or missing hub token"})
        return False

    def _read_json_body(self) -> dict[str, Any]:
        length = int(self.headers.get("Content-Length", "0") or "0")
        if length <= 0:
            return {}
        raw = self.rfile.read(min(length, 1024 * 1024))
        try:
            data = json.loads(raw.decode("utf-8"))
            return data if isinstance(data, dict) else {}
        except Exception:
            return {}

    def do_OPTIONS(self) -> None:
        self._send_json(200, {"ok": True})

    def do_GET(self) -> None:
        path = self.path.split("?", 1)[0]
        if path == "/api/ping":
            self._send_json(200, {"ok": True, "service": "dfdx047-hub", "version": "1.5.0"})
            return
        if not self._check_auth():
            return
        if path == "/api/status":
            self._send_json(200, detect_runtime_status())
        elif path == "/api/catalog":
            self._send_json(200, {"engines": catalog_entries(), "active": detect_runtime_status()})
        elif path == "/api/updates":
            state: dict[str, Any] = {}
            if UPDATES_STATE_FILE.exists():
                try:
                    state = json.loads(UPDATES_STATE_FILE.read_text(encoding="utf-8"))
                except Exception:
                    state = {}
            state["apply_job"] = dict(_UPDATE_JOB)
            state["apply_log_tail"] = tail_file(UPDATE_LOG_FILE, 12000)
            self._send_json(200, state)
        else:
            self._send_json(404, {"ok": False, "error": "Not found"})

    def do_POST(self) -> None:
        path = self.path.split("?", 1)[0]
        if not self._check_auth():
            return
        body = self._read_json_body()

        if path == "/api/stop":
            with _PROC_LOCK:
                _LAUNCH_TRACK["gen"] += 1
                _LAUNCH_TRACK["proc"] = None
                _LAUNCH_TRACK["engine"] = ""
            with _SWITCH_LOCK:
                _STATUS_STATE["switching"] = True
                _STATUS_STATE["last_error"] = ""
                _STATUS_STATE["last_action"] = "stop"
            try:
                subprocess.run([str(SCRIPTS_DIR / "ia-stop")], capture_output=True, text=True, timeout=30)
            finally:
                with _SWITCH_LOCK:
                    _STATUS_STATE["switching"] = False
            self._send_json(200, {"ok": True, "status": detect_runtime_status()})

        elif path == "/api/switch":
            engine = str(body.get("engine", "")).strip().lower()
            profile = str(body.get("profile", "")).strip()
            wait = bool(body.get("wait", False))
            wait_timeout = int(body.get("timeout", 90) or 90)
            if engine == "offline":
                with _PROC_LOCK:
                    _LAUNCH_TRACK["gen"] += 1
                    _LAUNCH_TRACK["proc"] = None
                    _LAUNCH_TRACK["engine"] = ""
                _STATUS_STATE["last_error"] = ""
                subprocess.run([str(SCRIPTS_DIR / "ia-stop")], capture_output=True, text=True, timeout=30)
                self._send_json(200, {"ok": True, "status": detect_runtime_status()})
                return
            ok, msg, port = launch_engine(engine, profile)
            if not ok:
                self._send_json(400, {"ok": False, "error": msg, "status": detect_runtime_status()})
                return
            ready = wait_until_ready(engine, timeout_s=wait_timeout) if wait else False
            self._send_json(
                200 if (not wait or ready) else 202,
                {"ok": True, "message": msg, "port": port, "ready": ready, "status": detect_runtime_status()},
            )

        elif path == "/api/updates/check":
            r = subprocess.run(
                [str(SCRIPTS_DIR / "ia-update-all"), "--check", "--json"],
                capture_output=True,
                text=True,
                timeout=60,
            )
            try:
                data = json.loads(r.stdout)
                data["apply_job"] = dict(_UPDATE_JOB)
                self._send_json(200, data)
            except Exception:
                self._send_json(500, {"ok": False, "error": r.stderr or r.stdout})

        elif path == "/api/updates/apply":
            target = str(body.get("target", "all")).strip().lower()
            if target not in ("basalt", "sdcpp", "acestep", "sfx", "all"):
                self._send_json(400, {"ok": False, "error": f"Alvo inválido: {target}"})
                return
            if not start_update_apply_bg(target):
                self._send_json(409, {"ok": False, "error": "Já existe uma atualização em andamento."})
                return
            self._send_json(202, {"ok": True, "target": target, "apply_job": dict(_UPDATE_JOB)})
        else:
            self._send_json(404, {"ok": False, "error": "Not found"})


def main() -> int:
    srv = ThreadingHTTPServer((BIND_HOST, BIND_PORT), HubHandler)
    print(f"[dfdx047-hub] Listening on {BIND_HOST}:{BIND_PORT} (token: {TOKEN_FILE})", flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        srv.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
