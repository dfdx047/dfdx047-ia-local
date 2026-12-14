# Changelog — DFDX047

Todas as alterações notáveis do aplicativo **DFDX047** são registradas cronologicamente neste arquivo.

## [0.4.0] — 2026-12-14 (Fase 3)
### Adicionado
- **Scanner de Modelos e Perfis (`ModelScanner` + `ServerView.qml`):** detecção automática de `.basalt` e `.prof`, presets salvos com troca em 1 clique, editor visual de flags (`--max-context`, `--kv`, `--ram-reserve-mib`, `--vram-reserve-mib`, `--ple-io`, `--resident-experts`, `--drafter`, `--spec`, `--vision`, esforço) e alerta visual de proximidade ao teto de 30 GiB RAM / 16 GiB VRAM.
- **Atualizações (`UpdateManager` + `UpdatesView.qml`):** integração com `update_state.json`, `basalt_watch_updates.py --once --json`, timer opcional de 6h com badge discreto, `ia-update --restart` com log ao vivo e seção própria para recompilar/reinstalar o `DFDX047` via `./scripts/install-local.sh`.
- **Benchmarks (`BenchParser` + `BenchRunner` + `BenchChart.qml` + `BenchmarksView.qml`):** leitura dos logs em `benchmarks/`, tabela comparativa, gráfico leve Antes × Depois em Qt Quick Canvas e executor integrado do `basalt-bench` com pausa segura (`ia-stop`) e oferta de religamento ao final.
- **Backup, Restauração & Notas (`BackupManager` + `scripts/backup-dfdx047.sh` + `scripts/restore-dfdx047.sh` + `BackupIdeasView.qml`):** pacotes `.tar.zst` + `.sha256` contendo snapshot SQLite, memórias em Markdown, `settings.json` e `docs/`, espelho automático opcional e editor integrado de `docs/ROADMAP_IDEAS.md`.
- Atualização completa de `docs/ARCHITECTURE.md`.

## [0.3.0] — 2026-12-14 (Fase 2)
### Adicionado
- **Projetos e Memória em 2 Camadas (`MemoryManager` + `MarkdownExporter`):** suporte completo a projetos (com `working_dir`, arquivo de regras e modo de permissão) e 4 modos de isolamento (`project_only`, `global_and_project`, `global_only`, `off`) com espelho automático em Markdown.
- **Multimodal (`ComposerBar`):** Drag & Drop de imagens (`PNG`, `JPG`, `WEBP`) e vídeos (`MP4`, `MKV`, `WEBM`), botão anexar e `Ctrl+V` de prints do clipboard com miniaturas e remoção individual.
- **Digitação por Voz Local (`AudioRecorder` + `WhisperWorker` + `scripts/setup-whisper-cpu.sh`):** gravação nativa 16 kHz mono com barra de nível de voz em tempo real, transcrição via `whisper.cpp` estritamente em CPU (`0 MiB` VRAM) e encerramento imediato do worker após concluir (retorno imediato ao orçamento base de RAM).
- **Pesquisa Web Nativa (`WebTools` + `HtmlToMarkdown`):** busca sem navegador via DuckDuckGo HTML/Lite (zero API key) + suporte a SearXNG, Brave Search e Tavily, extração HTML→Markdown com timeout rígido (10s) e limite de download (2 MiB), e chips de fontes clicáveis na UI.
- **Agente Local Enxuto (`ToolRegistry` + `AgentRunner` + `ToolCallCard.qml`):** ferramentas `read_file`, `write_file`, `edit_file`, `list_dir`, `search_text` (via `rg`), `run_shell` (com truncamento de saída em 16 KiB), `save_memory`, `web_search` e `fetch_webpage`, timeline animada e aprovação inline configurável por projeto.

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
