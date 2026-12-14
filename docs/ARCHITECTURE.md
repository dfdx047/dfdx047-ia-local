# Arquitetura — DFDX047

Documento vivo descrevendo os módulos, persistência, fluxos e empacotamento do aplicativo desktop nativo **DFDX047** (`C++20 + Qt 6 QML`).

## 1. Visão Geral e Restrições
- **Zero Web Engine:** Sem Electron, Chromium, CEF ou Playwright. UI inteiramente em `Qt Quick / QML (Basic style)` compilada com AOT (`qmlcachegen`).
- **Orçamento de Memória:** `< 120 MiB` RAM RSS em repouso e `< 50 MiB` VRAM (ou `0 MiB` VRAM com `--software-render` / `QSG_RHI_BACKEND=software`), preservando margem para `Basalt-Ada` (~15.4 GiB VRAM / ~25 GiB RAM).
- **Cross-Platform:** Toda lógica de SO isolada em `src/platform/PlatformBridge` (`LinuxPlatform` ativo + `MacPlatform` stub compilável para Apple Silicon/Metal/CoreAudio).

## 2. Mapa de Módulos (`src/`)
- **`src/core/`**
  - `AppSettings`: centraliza todos os caminhos (`baseDir`, `modelsDir`, `scriptsDir`, `configsDir`, `benchmarksDir`, `cacheDir`, `sttDir`, `backupsDir`, `repoDir`, `dataDir`, `backupMirrorDir`), conexão, amostragem, STT e provedores web, com escrita atômica (`QSaveFile`).
  - `Database`: wrapper RAII para `sqlite3` (WAL mode, `PRAGMA foreign_keys = ON`, `PRAGMA cache_size = -2000`) com tabelas `projects`, `chats`, `messages`, `memories` e `server_profiles`.
  - `MemoryManager` + `MarkdownExporter`: gerencia memória em 2 camadas (`global`, `project`) com 4 modos de isolamento (`project_only`, `global_and_project`, `global_only`, `off`) e exportação contínua para `data/memories_export/*.md`.
  - `MessageModel`: `QAbstractListModel` otimizado para streaming 60+ fps (atualiza apenas a linha ativa).
  - `AppController`: coordena chats, projetos, anexos multimodais (Drag & Drop / `Ctrl+V`), loop de agente multi-turn e estimativa de contexto.
- **`src/platform/`**
  - `PlatformBridge`, `LinuxPlatform` (`/proc/meminfo`, `/proc/self/status`, `nvidia-smi`, `xdg-open`), `MacPlatform` (stub preparado).
- **`src/network/`**
  - `SseParser`: parser incremental OpenAI/Basalt-Ada (`delta.reasoning_content`, `delta.content`, `delta.tool_calls`, `usage`, `timings`, `: keep-alive`, `[DONE]`).
  - `LlmClient`: cliente `QNetworkAccessManager` para `/v1/chat/completions`, `/health`, `/status`, `/v1/models`, `POST /v1/trim`, e encoding multimodal (`image_url` data URI e `video_url` local/base64).
  - `HtmlToMarkdown` + `WebTools`: pesquisa web nativa sem browser (DuckDuckGo HTML/Lite padrão sem API key, SearXNG, Brave, Tavily) e leitura HTML→Markdown com timeout de 10s e teto de 2 MiB.
- **`src/stt/`**
  - `AudioRecorder`: captura PCM 16 kHz mono via `QAudioSource` (PipeWire/Qt Multimedia) com cálculo RMS para onda animada.
  - `WhisperWorker`: executa `whisper-cli` estritamente em CPU (`CUDA_VISIBLE_DEVICES=""`, AVX2/AVX-512) sob demanda e encerra/libera 100% da RAM imediatamente ao finalizar.
- **`src/agent/`**
  - `ToolRegistry` + `AgentRunner`: harness enxuto otimizado para `Qwen4-35B-A3B` (`read_file`, `write_file`, `edit_file`, `list_dir`, `search_text` via `rg`, `run_shell`, `save_memory`, e `web_search`/`fetch_webpage` condicionais) com 3 níveis de permissão (`ask_all`, `read_free`, `autonomous`).
- **`src/server/`**
  - `ServerManager`: start/stop/restart/trim do `Basalt-Ada`, polling 2s (pausado quando minimizado/oculto) e tail de `cache/ia-qwen4.log`.
  - `ModelScanner`: scanner de `.basalt` e `.prof`, presets com 1 clique e alerta visual próximo ao teto de 30 GiB RAM / 16 GiB VRAM.
  - `UpdateManager`: integração com `basalt_watch_updates.py --once --json`, `ia-update --restart` e rebuild local do `DFDX047`.
  - `BenchParser` + `BenchRunner`: parser histórico de `benchmarks/`, gráfico Antes × Depois em Canvas e executor integrado do `basalt-bench`.
  - `BackupManager`: snapshot atômico SQLite + docs + Markdown via `scripts/backup-dfdx047.sh` (`.tar.zst` + `.sha256` + espelho opcional), restauração segura e editor de `docs/ROADMAP_IDEAS.md`.
- **`src/qml/`**
  - Interface Qt Quick em estilo `Basic` (`Theme.qml`, `Main.qml`, `Sidebar.qml`, `ChatView.qml`, `MessageBubble.qml`, `ToolCallCard.qml`, `ComposerBar.qml`, `ProjectsMemoriesView.qml`, `ServerView.qml`, `BenchChart.qml`, `BenchmarksView.qml`, `UpdatesView.qml`, `BackupIdeasView.qml`, `SettingsView.qml`).
