# Changelog — DFDX047

Todas as alterações notáveis do aplicativo **DFDX047** são registradas cronologicamente neste arquivo.

## [0.2.0] — 2026-12-14 (Fase 1)
### Adicionado
- Build system CMake + Ninja em C++20 com Qt 6 (`Quick`, `QuickControls2`, `Network`, `Multimedia`, `Svg`, `SQLite3`) preparado para Linux e macOS `.app`.
- `PlatformBridge` (`LinuxPlatform` completo para `/proc/meminfo`, `/proc/self/status`, `nvidia-smi`, `xdg-open`; `MacPlatform` stub compilável para Apple Silicon).
- `AppSettings` centralizado com persistência atômica (`QSaveFile`) e flag `--software-render` / `QSG_RHI_BACKEND=software` ("Zero VRAM").
- Banco SQLite3 nativo em modo WAL (`cache_size = -2000`) com tabelas `projects`, `chats`, `messages`, `memories` e `server_profiles`.
- `SseParser` e `LlmClient` com streaming SSE real (`/v1/chat/completions`), `reasoning_content`, `tool_calls`, `timings`/`usage`, `/v1/trim`, `/health` e `/status`.
- `ServerManager` com controle do `Basalt-Ada` (`ia-stop`, `basalt serve`, log ao vivo `ia-qwen4.log`) e polling de 2s pausado quando a janela está minimizada/oculta.
- Interface QML base com tema escuro grafite (`Theme.qml`), sidebar animada, chat com bloco colapsável animado *"Pensando..."*, blocos de código com cópia rápida e abas de Servidor e Configurações.

## [0.1.0] — 2026-12-14 (Fase 0)
### Adicionado
- Inicialização do repositório Git em `/mnt/jogos/IA Local/app/dfdx047`.
- Registro integral do prompt mestre em `docs/MASTER_PROMPT.md`.
- Esqueleto inicial de documentação viva (`docs/ARCHITECTURE.md`, `docs/ROADMAP_IDEAS.md`, `docs/CHANGELOG.md`).
- Validação das dependências do sistema no CachyOS (Qt 6.12.1, CMake 4.5.1, Ninja 1.13.2, SQLite 3.54.1, ripgrep 16.0.0, zstd 1.6.0, FFmpeg 9.1, nvidia-smi; `whisper.cpp` identificado para compilação CPU-only).
