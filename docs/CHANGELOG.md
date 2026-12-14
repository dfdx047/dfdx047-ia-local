# Changelog — DFDX047

Todas as alterações notáveis do aplicativo **DFDX047** são registradas cronologicamente neste arquivo.

## [1.0.4] — 2026-12-14 (Agente & Terminal 100% Irrestritos + Capacidade Total do Modelo & `xhigh`)
### Alterado e Liberado
- **Terminal & Agente sem Limitações (`ToolRegistry`, `AgentRunner`, `AppController`):**
  - Modo **Agente** (`agent`) agora executa **qualquer** comando bash (`run_shell`) e operação de arquivo sem bloqueios nem confirmações por comando, suportando `working_dir` opcional e padrão global `agent`.
  - Removido o limite de 16 passos do loop do agente (`AppController`) — executa quantos passos forem necessários até concluir (interrompível a qualquer momento pelo botão **Parar**, que encerra imediatamente o processo shell ativo via `m_activeProcess`).
  - Removidos timeout padrão de 30s/teto de 180s no `run_shell` (`timeout_sec = 0` = sem timeout), teto de 16 KiB de saída/leitura (elevado para guarda de RAM de 512 KiB), limite de 300 entradas no `list_dir`, limite de 80 matches no `rg`, e tetos de 12–36 KiB para instruções/arquivos de contexto de projetos.
- **Capacidade Total do Modelo & `xhigh` (`LlmClient`, `AppSettings`, `ChatView`):**
  - `maxTokens` padrão alterado para `0` (**Ilimitado** — envia `max_tokens: 0` para o Basalt-Ada usar 100% da janela de contexto restante até `262144` tokens, evitando corte prematuro de pensamento `xhigh` pelo `answer-room: auto`).
  - Envio explícito de `reasoning_budget_tokens: 0` (sem teto artificial de pensamento) e `chat_template_kwargs: {enable_thinking: true, preserve_reasoning: true}` nos modos `low`/`high`/`xhigh` (e `reasoning_effort: "none"` em `off`), preservando `reasoning_content` entre turnos.
  - Seletor `Max Tok:` em `ChatView.qml` ampliado para `0 (Ilimitado)` até `262144`.

## [1.0.3] — 2026-12-14 (Temas Liquid Glass & Sólido, Cor Predominante, Sidebar Ultra-Limpa & Projetos)
### Adicionado e Refinado
- **Sistema de Temas Dinâmicos (`AppSettings` + `Theme.qml` + `GlassSurface.qml`):**
  - **Liquid Glass (Novo Padrão):** estética fumê escura inspirada em vidro líquido, ultraleve (zero `MultiEffect`/`FastBlur`), com superfícies translúcidas em camadas, borda especular de `1px`, brilho atmosférico discreto, micro-animações (`140ms`, `Easing.OutCubic`) e controle de intensidade/opacidade (`glassOpacity`).
  - **Blur real do KDE Plasma Wayland (KWin):** integração opcional via `KF6::WindowSystem` (`KWindowEffects::enableBlurBehind`, habilitada por padrão em modo GPU com fallback limpo em `--software-render` e compilação resiliente sem a lib).
  - **Tema Sólido (Opcional):** preserva o tema grafite escuro sólido clássico.
  - **Cor Predominante Personalizável (ambos os temas):** 7 presets curados (*Âmbar*, *Gelo*, *Safira*, *Esmeralda*, *Violeta*, *Quartzo*, *Grafite*) + seletor Hex/`ColorDialog`, com derivação automática de `accentHover`, `accentMuted`, `accentBorder`, `accentText`, tint de vidro e contraste automático `textOnAccent` (WCAG) refletido em tempo real em `SvgIconProvider`, `BenchChart` e todos os componentes QML.
- **Barra Lateral Ultra-Limpa (`Sidebar.qml` + `Main.qml`):**
  - Menu principal reduzido a **3 itens essenciais**: **Chat**, **Projetos** e **Atualizações**, preservando abaixo as seções **PROJETOS**, **FIXADOS** e **CHATS RECENTES**.
  - Rodapé `Basalt Online / Offline` com telemetria compacta (`VRAM`/`RAM`), botão rápido de ligar/parar e **2 botões principais dedicados**: **Servidor** (`ServerView`) e **Ajustes** (`SettingsView`).
- **Central de Configurações Unificada (`SettingsView.qml`):**
  - 5 sub-abas responsivas com `SmoothWheelHandler`: **Geral** (conexão, padrões globais `defaultExecutionMode`/`defaultWebSearch`, VRAM/KWin blur, Voz STT, Pesquisa Web e caminhos), **Temas** (prévia ao vivo + seletor visual + cor predominante), **Memória** (gerenciador global e consolidado), **Benchmarks** (`BenchmarksView` com faixa de KPIs Antes × Depois verde/vermelha) e **Backup & Ideias** (`BackupIdeasView`).
- **Workspace de Projetos Aprimorado (`ProjectsMemoriesView.qml` + SQLite):**
  - Política de memória configurável diretamente por projeto (`project_only`, `global_only`, `global_and_project`, `off`), modo de execução padrão por projeto (`default_execution_mode`), **Página de Instruções Markdown** (`projects.instructions` injetada no system prompt), **Arquivos de Contexto Anexáveis** (`projects.context_files_json` independente de `working_dir`) e visão das memórias isoladas do projeto.
- **Polimento de `ComposerBar.qml` e Orçamento de Memória:**
  - Chips `Chat`/`Plano`/`Agente` e `off`/`low`/`high`/`xhigh` com ícone + largura dinâmica sem nunca truncar com `...` entre `940px` e `1280px+`.
  - Carregamento sob demanda de diálogos (`AttachFileDialog.qml`) e perfil enxuto em `--software-render`: `117.2 MiB` RSS (`57.4 MiB` PSS / `29.1 MiB` Private_Dirty) e `0 MiB` VRAM; `ctest` `7/7` passando com `0` warnings QML.

## [1.0.2] — 2026-12-14 (Modo Plano × Agente Autônomo, Ícones Outline & FastScroll)
### Adicionado e Refinado
- **Modos `Chat` | `Plano` | `Agente` (com persistência global):**
  - **Modo Plano (`plan`):** investiga com ferramentas de leitura e exige confirmação inline para edições/escritas e shell.
  - **Modo Agente (`agent`):** executa automaticamente ferramentas de leitura, escrita, edição e shell sem exigir aprovação manual a cada etapa (mantendo confirmação apenas para comandos destrutivos como `rm -rf`, `sudo`, `mkfs`).
  - Preferência de modo de execução e Pesquisa Web salva automaticamente como padrão global em `settings.json` (`defaultExecutionMode`, `defaultWebSearch`) para todos os chats novos, além de migração automática da coluna `execution_mode` no SQLite.
- **Visual Limpo sem Emojis:** substituídos todos os emojis por 26 ícones vetoriais SVG outline minimalistas (`resources/icons/ui/*.svg` + `OutlineIcon.qml`).
- **Rolagem Rápida (`FastScroll.qml`):** `WheelHandler` com passo ampliado (`~145 px`/detent + suporte a touchpad) e animação curta de 85ms + `maximumFlickVelocity: 5000` em todas as listas e páginas roláveis.
- **Redesign do Composer & Barra Superior (`ComposerBar.qml`, `ChatView.qml`):**
  - Botão **`+`** unificando Anexos (Arquivo/Clipboard), Modos (`Chat`/`Plano`/`Agente`), toggle **Pesquisa Web** e **Trim VRAM** organizados por categoria, com seletor rápido de modo ao lado.
  - Botão de **Microfone** movido para o canto direito, imediatamente ao lado do botão **Enviar / Parar**.
  - Seletor/popover de **Contexto & Amostragem** movido para a barra superior do chat, ao lado do seletor de **Memória**.

## [1.0.1] — 2026-12-14 (Auditoria, Benchmarks & Avaliação Complexa)
### Corrigido e Validado
- **Controles QML no estilo `Basic` (`DarkComboBox.qml`, `DarkSpinBox.qml`):** contraste escuro legível em todos os seletores, SpinBoxes e popups; corrigido `visible` reativo do botão **Regenerar** em `MessageBubble.qml`.
- **Enforcing de Janela de Contexto (`AppController::buildApiMessages`):** descarte automático de turnos mais antigos quando ultrapassar `m_currentContextLimit`, mantendo `system` + histórico recente dentro do orçamento.
- **`LlmClient`:** evitada leitura em reply já abortada (`!m_aborted && reply->isOpen()`).
- **Novo teste automatizado `test_ui_e2e`:** valida todas as 7 abas no binário real (`--ui-smoke-test`, 0 warnings QML) + controllers/settings/permissões (`7/7` no `ctest`).
- **Benchmarks e Avaliação Complexa:** registrados em `docs/VALIDATION_REPORT.md` (benchmarks `basalt-bench` para `perfil1_256k_int8` e `perfil2_64k_k8v4`, validação ao vivo de todas as ferramentas/agentes/multimodal/web e matriz de 6 configurações de raciocínio e amostragem).

## [1.0.0] — 2026-12-14 (Fase 4)
### Adicionado
- **Empacotamento Nativo Arch Linux:** `packaging/arch/PKGBUILD`, `packaging/arch/dfdx047-ai.desktop` e `scripts/install-local.sh` com backup automático do `.pkg.tar.zst` anterior em `backups/pkg_prev/`, gerando `dfdx047-ai-1.0.0-1-x86_64.pkg.tar.zst`.
- **Suíte de Testes Unitários Reais (`tests/`, 6/6 passando no `ctest`):**
  - `test_memory_isolation`: isolamento rigoroso (`project_only`, `global_and_project`, `global_only`, `off`) + espelho Markdown.
  - `test_sse_parser`: chunks partidos, `: keep-alive`, `reasoning_content`, `content`, `tool_calls` multi-índice, `usage`/`timings` e `[DONE]`.
  - `test_web_tools`: preservação de `<pre>`, remoção de ruído HTML→Markdown, truncamento e parser DuckDuckGo.
  - `test_stt_lifecycle`: ciclo de transcrição sob demanda e auto-unload imediato (`0s`, sem processo residente).
  - `test_bench_parser`: parsing dos logs reais de `/mnt/jogos/IA Local/benchmarks/`.
  - `test_backup_restore`: ciclo completo `backup-dfdx047.sh` → destruição → `restore-dfdx047.sh` com verificação SHA-256 e integridade SQLite.
- **STT CPU-Only Compilado (`scripts/setup-whisper-cpu.sh`):** `whisper.cpp` (`whisper-cli`) compilado em CPU pura (AVX2/AVX-512, `-DGGML_CUDA=OFF`) + modelo `ggml-small-q5_1.bin` em `/mnt/jogos/IA Local/cache/stt/`.
- **Otimização de Memória & Validação Real em Hardware:** carregamento preguiçoso das abas secundárias via `Loader` e bloqueio de probe CUDA/VAAPI do plugin FFmpeg no startup (`QT_FFMPEG_DECODING_HW_DEVICE_TYPES=none`), alcançando:
  - Modo GPU padrão: `39 MiB` VRAM (`nvidia-smi`), `94.8 MiB` PSS (`56.8 MiB` Private_Dirty; `222.8 MiB` RSS bruto com `.so`s compartilhados da NVIDIA).
  - Modo `--software-render`: `0 MiB` VRAM, `118.7 MiB` RSS (`45.8 MiB` PSS / `24.2 MiB` Private_Dirty), retornando ao mesmo patamar imediatamente após transcrição STT em CPU.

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
