# Changelog — DFDX047

Todas as alterações notáveis do aplicativo **DFDX047** são registradas cronologicamente neste arquivo.

## [1.5.0] — 2027-01-01 (Motor Local de Voz & Clonagem · Qwen3-TTS 1.7B + Correção MOSS-SFX)
### Adicionado
- **Motor Isolado de Voz (`Qwen3-TTS 1.7B`, porta `8003`, Apache 2.0):**
  - Ambiente Python 3.12 isolado em `"/mnt/jogos/IA Local/voz/.venv"` (`torch 2.11.0+cu128`, `transformers 4.57.3`, `qwen-tts 0.1.1`), modelos oficiais `Qwen3-TTS-12Hz-1.7B-VoiceDesign`, `Qwen3-TTS-12Hz-1.7B-Base` e `Qwen3-TTS-Tokenizer-12Hz` em `HF_HOME="/mnt/jogos/IA Local/cache/hf"` (zero escrita em `/` ou `~/.cache/huggingface`).
  - API HTTP local `voz/server.py` (`GET /health`, `GET /v1/models`, `POST /v1/voice/design`, `POST /v1/voice/clone`, `GET/POST/DELETE /v1/voices`, `POST /v1/unload`, `GET /v1/audio`) com lazy-load + troca limpa anti-leak (`~4,1 GiB` VRAM, RTF `0,65–0,68`), cache de speaker prompt (`create_voice_clone_prompt`), chunking automático de textos longos e saída WAV 24-bit em `24 kHz` ou `48 kHz` (DaVinci Resolve).
  - Scripts e Hub: novo `ia-voz` (symlink `~/.local/bin/ia-voz`), encerramento no `ia-stop`, registro do motor `voz` no `dfdx047-hub` (`8079`) com exclusão mútua estrita na GPU e regra UFW LAN `8003` no `ia-finalizar-sudo.sh`.
- **Aba `Voz` no Estúdio + Seletor + Configurações (`StudioView.qml` + `StudioController` + `HubClient` + `SettingsView.qml` + `AppSettings`):**
  - Nova 5ª sub-aba **`Voz`** no Estúdio Multimídia com banner de ativação em 1 clique, alternância rápida entre **Criar Voz (`VoiceDesign`)** (com 5 presets PT-BR) e **Clonar Voz (`Base`)** (personagens salvos, importação de `.wav/.mp3` via `NativeFileDialog`, `ref_text` e toggle *Modo rápido só embedding*).
  - Fluxo completo **Criar Voz → Salvar como Personagem (1 clique) → Clonar Falas**, player integrado `QtMultimedia`, biblioteca de personagens gerenciável e histórico `Recentes`.
  - Configurações dedicadas para o motor de Voz: URL configurável com derivação automática Local (`127.0.0.1:8003`) / Remoto (`<host>:8003` para Mac mini M4), botão **Testar `/health`**, idioma padrão (`Portuguese`), sample rate padrão (`48 kHz` / `24 kHz`) e pasta de exportação.
  - Botão *"Ouvir em voz alta"* do Chat preservado 100% em CPU (`Piper TTS` / `say`, `0 MiB` VRAM).
### Corrigido
- **MOSS-SoundEffect (`8002`) / `dfdx047-hub`:** corrigido falso alerta de erro (`código -15`) exibido quando `ia-stop` encerrava `sfx_api.py` via `SIGTERM` fora do Hub; adicionado handler limpo de `SIGTERM` em `sfx_api.py`, suporte a `--skip-stop` em `ia-sfx`, symlink `~/.local/bin/ia-sfx` e detecção de encerramento gracioso em `dfdx047_hub.py`.

## [1.4.1] — 2026-12-29 (Paridade Total Qwen4 vs. Muse Glimmer 1.5 no Chat, `reasoning_effort` Dinâmico, Amostragem, Contexto & Trim)
### Adicionado e Aprimorado
- **Escolha do Motor LLM ao Enviar Mensagem no Chat (`AppSettings` + `AppController` + `ChatView.qml` + `SettingsView.qml` + `Sidebar.qml`):**
  - Nova preferência persistida `defaultChatEngine` (`"ask"` padrão **Perguntar ao enviar**, `"qwen4"`, `"glimmer"`, `"last"` **Último LLM usado**) e `lastActiveLlmEngine` atualizada automaticamente sempre que Qwen4 ou Muse Glimmer 1.5 fica online, com seletor limpo na aba **Configurações → Geral**.
  - Banner do Chat atualizado para refletir o estado real (*"Nenhum motor LLM ativo"* ou *"Motor ativo: \<Motor\>"*) com **dois botões de 1 clique**: **`Iniciar Qwen4`** e **`Iniciar Glimmer`**.
  - Novo diálogo compacto em `GlassSurface` (**"Qual motor iniciar para esta conversa?"**) quando `defaultChatEngine == "ask"` e nenhum LLM está ativo: segura mensagem e anexos sem perdê-los, oferece botões destacados para **Qwen4-35B-A3B** e **Muse Glimmer 1.5**, checkbox *"Lembrar como padrão do Chat"* e **Cancelar** devolvendo o rascunho + anexos intactos ao composer.
  - Auto-disparo garantido da mensagem pendente assim que o motor escolhido via `dfdx047-hub` responde pronto em `GET /v1/models`.
- **Níveis de `reasoning_effort` Conscientes do Motor + Gerador de Títulos no Glimmer (`ComposerBar.qml` + `AppController` + `ChatTitleGenerator` + OpenCode):**
  - Seletor do composer alterna dinamicamente entre **`off | low | high | xhigh`** no Qwen4 e **`low | medium | high | xhigh`** no Muse Glimmer 1.5 (com tooltip explicando que o Glimmer mantém pensamento ativo mesmo em `low`), convertendo automaticamente `off → low` ao ir para Glimmer e `medium → high` ao ir para Qwen4.
  - `ChatTitleGenerator` adaptado para Glimmer (`reasoning_effort: "low"`, `max_tokens: 448`, extração exclusiva de `content` ignorando `reasoning_content` e preservação do fallback local em caso de vazio).
  - Adicionada variante `"medium": { "reasoningEffort": "medium" }` em `~/.config/opencode/opencode.json` (validado com `opencode debug config`).
- **Paridade Completa de Amostragem, Contexto, Compactação e Trim de VRAM (`AppSettings` + `LlmClient` + `ServerManager` + `AppController` + `HubClient`):**
  - Padrões recomendados por motor ao clicar **Restaurar Padrão** (sem sobrescrever ajustes manuais salvos): **Qwen4** `1.0 / 0.95 / top_k 20` (`0.70 / 0.80 / 20` em `off`) e **Muse Glimmer 1.5** `1.0 / 0.95 / top_k 64`, com aviso visual e guarda mínima (`>= 512`) contra `max_tokens` muito baixo no Glimmer.
  - Leitura real de `context_length` / `meta.n_ctx` e detecção automática de arquitetura via `reasoning.supported_efforts` em `GET /v1/models` (`LlmClient` + `ServerManager`), garantindo janela efetiva e contagem exata de `usage.prompt_tokens` mesmo sem `dfdx047-hub`.
  - Compactação manual e auto-compact (`~88%`) no Glimmer usando `reasoning_effort: "low"` e `max_tokens: 3072`, extraindo apenas `content` final (ignorando `reasoning_content`), preservando o fallback determinístico local e disparando `POST /v1/trim`.
  - Corrigido disparo redundante de `HubClient::refreshStatus()` em `settingsChanged` (agora dispara apenas quando `hubUrl` ou `hubToken` mudam).
- **Testes, Orçamento & Empacotamento:**
  - Nova suíte `test_glimmer_parity_v141` (`17/17` suítes `ctest` 100% verdes), validação real ao vivo em `127.0.0.1:8080` com `ia-glimmer`, `0` warnings QML, `< 125 MiB` RSS e `0 MiB` VRAM em `--software-render`, zero `QtWebEngine`/Chromium e espelho `ops/` sincronizado.

## [1.4.0] — 2026-12-29 (Muse Glimmer 1.5 Dense STQ + Barra de Ações Estilo Gemini no Chat + Piper TTS PT-BR CPU)
### Adicionado
- **Suporte Completo ao Muse Glimmer 1.5 (Dense 30B STQ 3.00bpw-Attn3.50, Apache 2.0):**
  - Motor **`glimmer`** (`Muse Glimmer 1.5`) registrado no `dfdx047-hub` (porta `8079`, log `cache/ia-glimmer.log`, exclusão mútua estrita na RTX 4080 SUPER via `ia-stop`), no seletor expansível `EngineSwitcherPopover.qml`, `HubClient`, `Sidebar.qml` e auto-switch inteligente do `AppController` (preservando `glimmer` ativo ao enviar mensagens no chat).
  - Aba **Benchmarks (`BenchmarksView.qml` + `BenchRunner`)** atualizada com seletor de preset **Qwen4-35B-A3B (MoE)** vs **Muse Glimmer 1.5 (Dense STQ)** usando as flags corretas para cada arquitetura.
  - Scripts operacionais atualizados e espelhados em `ops/`: `ia-glimmer`, `ia-update` (build unificado `qwen4exp;museglimmer` em `sm_89` + validação dupla + rollback atômico), `dfdx047_hub.py`, `ia-update-all` e `ia-finalizar-sudo.sh`.
- **Barra de Ações Estilo Gemini no Rodapé das Mensagens (`MessageBubble.qml` + `SpeechController` + `Database` + `AppController` + `FileExporter`):**
  - Barra discreta e fluida abaixo de cada mensagem concluída do assistente (oculta durante streaming; fade-in suave ao finalizar), com 4 novos ícones SVG vetoriais (`volume-2.svg`, `git-branch.svg`, `file-down.svg`, `share-2.svg`) via `SvgIconProvider` e integração harmônica com **Regenerar**:
    1. **Copiar:** cópia 1-clique em Markdown limpo com feedback visual imediato (*"Copiado"* por 1,5 s) + opções secundárias **"Copiar com formatação rica (HTML)"** (`QMimeData::setHtml` + `setText`) e **"Copiar texto simples (sem Markdown)"**.
    2. **Ouvir em voz alta (`SpeechController`, 100% CPU / `0 MiB` VRAM, offline):** limpeza inteligente de Markdown (omissão natural de blocos de código e tabelas), **Piper TTS** neural PT-BR (`pt_BR-faber-medium.onnx` em `/mnt/jogos/IA Local/modelos/tts/`) via `pw-play`/`aplay` no Linux (fallback `espeak-ng`/`spd-say`) e `say` nativo (voz `Luciana` PT-BR) no macOS, com encerramento imediato sem processos órfãos ao trocar de mensagem/chat ou fechar o app.
    3. **Ramificar em nova conversa (`Database::branchChatFromMessage`):** fork transacional real no SQLite herdando projeto, memória, contexto e âncora de compactação, clonando em ordem cronológica até a mensagem escolhida sem alterar o chat original e alternando automaticamente para o novo chat.
    4. **Exportar para documento:** menu popover compacto exportando para **Markdown (`.md`)**, **PDF (`.pdf`)**, **Word (`.docx`)**, **HTML estilizado (`.html`)** e **Texto puro (`.txt`)** via `NativeFileDialog`, com ações rápidas **"Abrir arquivo"** e **"Abrir pasta"** no banner de confirmação.
    5. **Compartilhar:** menu compacto com cópia rica HTML, texto simples, **Cartão HTML compartilhável** autônomo (tema claro/escuro responsivo) e **Exportar conversa até aqui (`.md` / `.html`)**.
- **Testes, Orçamento de Memória & Empacotamento:**
  - Nova suíte `test_message_actions_v140` + expansão do `test_ui_e2e` (`16/16` suítes `ctest` 100% verdes, `0` warnings QML, `< 125 MiB` RSS e `0 MiB` VRAM em `--software-render`, zero `QtWebEngine`/Chromium).

## [1.3.0] — 2026-12-23 (Motor Local de Efeitos Sonoros SFX · MOSS-SoundEffect v2.0 48 kHz / 24-bit)
### Adicionado
- **Motor Isolado de SFX (`MOSS-SoundEffect-v2.0`, porta `8002`, Apache 2.0):**
  - Ambiente isolado em `"/mnt/jogos/IA Local/sfx/"` (venv Python 3.12 CUDA 12.8, modelo `OpenMOSS-Team/MOSS-SoundEffect-v2.0` baixado localmente, caches `HF_HOME`/`TORCH_HOME`/`TRITON_CACHE_DIR` isolados com zero escrita em `/` ou `~/.cache/huggingface`).
  - Servidor FastAPI leve `sfx_api.py` (`GET /health`, `GET /v1/models`, `POST /v1/sfx/generate`, `GET /v1/audio?path=...` para streaming remoto no Mac mini M4), gerenciamento de VRAM por estágio (`vram_management_enabled=True`) seguro em 16 GB VRAM, `TORCHDYNAMO_DISABLE=1`, liberação `torch.cuda.empty_cache()` entre requisições, exportação nativa **WAV 48 kHz / 24-bit (`pcm_s24le`)** pronta para o DaVinci Resolve e corte opcional de silêncio nas pontas via `ffmpeg silenceremove`.
  - Integração operacional completa: novo launcher `ia-sfx`, encerramento limpo no `ia-stop`, motor `sfx` (`moss-sfx-v2`, porta `8002`) com troca exclusiva anti-OOM no `dfdx047-hub`, verificação/atualização no `ia-update-all` e regra UFW LAN `8002` (`"DFDX047 MOSS-SFX"`) no `ia-finalizar-sudo.sh`.
- **Aba `Efeitos (SFX)` no Estúdio Multimídia (`StudioView.qml` + `StudioController` + `HubClient` + `AppSettings`):**
  - 4ª sub-aba **`Efeitos (SFX)`** no topo direito do Estúdio com novo ícone vetorial `waveform.svg` (`SvgIconProvider`).
  - 8 chips rápidos de categoria para edição no DaVinci Resolve (*Whoosh / Transição*, *UI / Clique / Pop*, *Papel / Foley*, *Impacto / Hit*, *Riser / Tensão*, *Glitch / Tech*, *Câmera / Tape*, *Ambiente*), caixa de prompt ampla rolável (`SmoothWheelHandler`), duração `1.0–30.0 s` com chips rápidos (`1.5s`, `3s`, `5s`, `10s`, `20s`, `30s`), presets de qualidade (`30`/`50`/`100` steps), variações em lote (`1..4`), toggle *"Aparar silêncio nas pontas"*, Ajustes Avançados recolhidos (`Steps`, `CFG Scale 4.0`, `Sigma Shift 5.0`, `Seed`) e pasta de saída configurável (`studioSfxOutDir`, padrão `exports/sfx`) com `NativeFileDialog`.
  - Auto-troca inteligente de motor ao clicar em **Gerar SFX**, timeout rígido, reset imediato de `busy` em erro, cancelamento instantâneo (`QNetworkReply::abort()`), player nativo `QtMultimedia` (Play/Pause, Loop, barra de progresso, volume, audição 1-clique das variações do lote, `Abrir Pasta`, `Salvar como...` e lista `Recentes`) e download transparente via `/v1/audio` no Mac mini M4.
- **Hub Unificado & Atualizações (`EngineSwitcherPopover.qml` + `UpdatesView.qml`):**
  - Adicionado **`Efeitos (SFX) · MOSS v2.0`** no seletor expansível de motores da sidebar (com auto-switch de volta ao `Qwen4` ao enviar mensagem no Chat) e card **`MOSS-SoundEffect v2.0 (SFX)`** no painel **Motores Multimodais (Hub Unificado)** em grade 2×2.
  - Espelho operacional atualizado em `ops/` (`ia-sfx`, `sfx_api.py`, `dfdx047_hub.py`, `ia-stop`, `ia-update-all`, `MAC_SYNC.md`).
- **Testes, Blindagem Visual & Orçamento de Memória:**
  - `15/15` suítes `ctest` 100% verdes (incluindo `test_multimodal_hub_studio` expandido para SFX + E2E QML em `1280×820` e `940×620` nos temas `Liquid Glass` e `Sólido` com `0` warnings/erros QML); `git diff` vazio nos 6 arquivos visuais travados; `126,5 MiB` RSS (`57,7 MiB` PSS) e `0 MiB` VRAM em `--software-render`, zero `QtWebEngine`/Chromium.

## [1.2.0] — 2026-12-22 (Mover Chats entre Projetos & Títulos Inteligentes Automáticos)
### Adicionado
- **Mover Chat para um Projeto (`Database` + `AppController` + `MoveChatPopover.qml` + `Sidebar.qml` + `ChatView.qml`):**
  - Nova operação transacional `moveChatToProject(chatId, targetProjectId)` no SQLite atualizando `chats.project_id` e todos os `artifacts.project_id` daquele chat atomicamente (`NULL`/vazio para **Chats Avulsos (Geral)**), com validação de existência e no-op seguro quando já está no destino.
  - Sincronização imediata ao mover o chat aberto: alterna o filtro/projeto ativo na sidebar, recarrega instruções Markdown, `working_dir`, arquivos de contexto, artefatos e escopo de memória do projeto de destino e exibe feedback discreto (*"Chat movido para \<Projeto\>"*).
  - Novo popover flutuante em `GlassSurface` (`MoveChatPopover.qml`), acessível tanto na **Sidebar** (botão rápido `folder` e menu de contexto/ações de cada conversa) quanto no **cabeçalho do chat aberto** (`ChatView.qml`), com lista rolável (`SmoothWheelHandler`), indicador `check` no destino atual e aviso discreto quando ainda não há projetos.
- **Títulos Inteligentes Automáticos Estilo Claude / Gemini (`ChatTitleGenerator` + `AppController` + `Database`):**
  - Helper C++ `ChatTitleGenerator` com fallback heurístico imediato para novos chats (limpa caminhos `/home/.../Projeto`, URLs YouTube/GitHub e preenchimentos iniciais, capitaliza e corta em limite de palavra).
  - Geração automática em segundo plano via Qwen4 após concluir o 1º turno (`stream: false`, `reasoning_effort: "off"`, `temperature: 0.25`, `max_tokens: 28`, sem `tools`, timeout rígido de `12s`, requisição HTTP totalmente isolada sem interferir em `isGenerating`).
  - Sanitização rigorosa (`<think>...</think>`, aspas, markdown, prefixos `Título:`/`Assunto:`, pontuação final, limite elegante ~46 caracteres em fronteira de palavra) e migração SQLite não-destrutiva (`title_manual`, `title_generated`) protegendo chats renomeados manualmente contra sobrescrita.
  - Ação sob demanda **"Gerar título com IA"** no menu de ações de cada conversa na `Sidebar.qml` para organizar títulos antigos com 1 clique.
- **Testes & Qualidade:**
  - Nova suíte `test_move_chat_and_smart_titles` (`15/15` suítes `ctest` verdes) cobrindo SQLite/persistência, sincronização de contexto ativo, sanitização/heurísticas, mock HTTP (`QTcpServer`) com `title_manual`/HTTP 500/timeout e UI E2E QML com `0` warnings em `1280×820` e `940×620` (`Liquid Glass` e `Sólido`); `117,4 MiB` RSS e `0 MiB` VRAM em `--software-render`.

## [1.1.1] — 2026-12-22 (Polimento do Estúdio, Player de Vídeo Embutido, Música XL 4B Instrumental, Imagens Inline no Chat & Auto-Switch)
### Adicionado e Aprimorado
- **Estúdio — Perfis por Capacidade & Auto-Troca (`StudioController` + `StudioView.qml`):**
  - `Editar Thumbnail` lista apenas perfis compatíveis com edição (`flux-klein`), removendo `z-image-turbo` da edição e ajustando automaticamente perfil/banner ao alternar modos.
  - Auto-troca automática de motor via `dfdx047-hub` ao clicar em **Gerar / Editar** (mostrando status claro até o motor subir e disparando a geração automaticamente).
  - Fim de travamentos infinitos em *"estágio preparando"*: qualquer erro HTTP, rejeição de API, falha de polling ou timeout libera `busy` imediatamente; **Cancelar** aborta `QNetworkReply::abort()` na hora.
- **Estúdio — Usabilidade, Drag & Drop & Seletor Nativo (`NativeFileDialog`):**
  - Novo helper C++ nativo `NativeFileDialog` (`QFileDialog` nativo via portal KDE/Dolphin no Linux e Finder no macOS — nunca `DontUseNativeDialog`) para escolher imagens, pastas de saída e *"Salvar como..."*.
  - Caixas de Prompt ampliadas (~5–6 linhas visíveis, rolagem interna `SmoothWheelHandler`, sem limite curto), **DropArea** (Arrastar e Soltar) em *Editar Thumbnail* e *Vídeo I2V*, **Pasta de Saída** configurável por sub-aba (persistida em `AppSettings`), presets de **Prompt Negativo** (*Padrão Qualidade*, *Sem cara de IA 3D*, *Limpar*) e rótulos claros em **Sampler** / **Scheduler** (`euler` + `discrete`).
- **Player de Vídeo Nativo & Música Simplificada (100% Instrumental XL 4B):**
  - Player de vídeo embutido na aba **Vídeo** (`QtMultimedia` `MediaPlayer` + `VideoOutput`) com Play/Pause, seek bar, tempo atual/total, Loop, mudo/volume, *Abrir no Player Externo* e *Abrir Pasta*.
  - Aba **Música** simplificada para **100% instrumental** usando exclusivamente **`ACE-Step 1.5 XL (4B)`** (removido modelo 2B e toggle vocal/letra), mantendo *Tom / Escala*, *BPM*, *Duração* e novos chips **Jazz**, **DnB** e **House**.
- **Chat — Imagens Inline Estilo Claude/Gemini & Auto-Switch p/ Qwen4:**
  - Nova ferramenta `present_image(path, title?)` e suporte a `source_path` em `export_file` com persistência em SQLite; `MessageBubble.qml` exibe preview inline clicável (com lightbox fullscreen) + botões **`Salvar como...`**, **`Abrir`** e **`Pasta`**.
  - Auto-troca automática para o `Qwen4` (`Basalt-Ada`) somente ao **enviar uma mensagem** no Chat (clicar na aba Chat não interrompe o motor atual).
- **Operações & Sync Mac (`ops/`):**
  - Espelho limpo dos scripts operacionais + `ops/MAC_SYNC.md` versionado no repositório privado (zero tokens/modelos/caches rastreados).

## [1.1.0] — 2026-12-22 (Ecossistema Multimodal & Hub Unificado)
### Adicionado
- Estúdio Multimídia nativo (`StudioView.qml`): Imagem & Thumbnail (`Z-Image-Turbo` / `FLUX.2-klein-4B`), Vídeo (`Wan 2.2 TI2V-5B`) e Música (`ACE-Step 1.5`) com player nativo e Ajustes Avançados.
- Seletor expansível de motores no rodapé da sidebar (`EngineSwitcherPopover.qml`) integrado ao `dfdx047-hub` (PC e Mac).
- Painel unificado de atualizações para `Basalt-Ada`, `stable-diffusion.cpp` e `ACE-Step-1.5`.

## [1.0.9] — 2026-12-17 (Correção Cirúrgica do Auto-Compact: Máquina de Estados com Continuação Garantida & Preservação de KV Cache)
### Corrigido e Refinado
- **Máquina de Estados Explícita com Continuação Garantida (`AppController` + `LlmClient` + `Database`):**
  - Introduzida máquina de fases explícita (`TurnPhase`: `Idle` → `Compacting` → `Streaming` → `ExecutingTools` → `Idle`) e estrutura `PendingContinuation` (`None` | `ResumeUserTurn(chatId, userMessageId)` | `ResumeAgentStep(chatId, stepIndex)`) protegidas por geração monotônica (`m_compactionGeneration`).
  - Isolamento completo do reply de resumo (`LlmClient::requestCompactionSummary` com flags por-reply e guarda de geração) e bloqueio de handlers `streamFinished`/`streamError` durante `Compacting`, impedindo que o término do resumo encerre `isGenerating` ou bloqueie a retomada.
  - Commit atômico no SQLite (`Database::commitCompactionAtomic`) persistindo `compacted_before_message_id`, `compaction_summary`, `compaction_count`, `context_tokens_used` e divisor visual em uma única transação `BEGIN IMMEDIATE ... COMMIT`.
  - Disparo limitado de `POST /v1/trim` (`LlmClient::trimVramBounded`, teto `450 ms`, nunca travando nem abortando se falhar) seguido de retomada garantida via `QMetaObject::invokeMethod(..., Qt::QueuedConnection)` em `resumePendingContinuation()` — tanto no caminho de resumo via LLM quanto no fallback determinístico local (HTTP 4xx/5xx, queda de socket/`SIGKILL`, stream truncado ou timeout).
  - Logs diagnósticos estruturados (`[AutoCompact] trigger`, `[AutoCompact] summary ok/fallback`, `[AutoCompact] persisted`, `[AutoCompact] resuming user turn / agent step`).
- **Resumo Seguro e Rápido com Preservação de KV Cache (`AppController` + `LlmClient`):**
  - `buildCompactionSummaryPrompt()` agora reaproveita exatamente o prefixo já cacheado no `Basalt-Ada` (`system prompt` + histórico ativo até antes da mensagem pendente do usuário, ou passos concluídos no `MidAgentStep`), acrescentando apenas uma solicitação curta de resumo estruturado ao final com `reasoning_effort = "none"` (`enable_thinking = false`), `max_tokens = 1536`, `temperature = 0.2`, sem ferramentas e timeout rígido de `35s`.
  - Fast-path seguro para Camada 3 (Compactação Determinística Local em C++) quando `currentTokens + 2048 >= effectiveContextLimit` ou quando o resumo via modelo falha/trunca/expira, sem jamais abortar o turno em andamento.
- **Proteção Rigorosa do Corte & Anti-"Se Perder" (`AppController`):**
  - Invariante duro garantindo que `compacted_before_message_id` **nunca** engole `pendingUserMessageId` (excluindo-a do pool compactável e do `enforcePostCompactionBudget`).
  - Orçamento rígido da cauda mantida pós-compactação garantindo queda imediata e expressiva de contexto (ex.: `234k → < 30k`) com injeção explícita do `[Resumo de Continuidade]` no payload retomado e sanitização `sanitizeToolSequence()` impedindo pares `assistant(tool_calls) → tool(result)` partidos ou `tool` órfãos.
- **Feedback Visual Durante `Compacting` & Cancelamento Instantâneo (`ChatView.qml` + `AppController`):**
  - Banner `compactingStatusBanner` atualizado com indicador pulsante discreto, texto dinâmico (`"Compactando contexto (234k → ...) e salvando na memória..."`) e dica `Esc para parar`; botão **Parar** permanece ativo sem piscar em toda a transição `Compacting` → `Streaming` e cancela imediatamente resumo, `/v1/trim` e continuação pendente em `< 300 ms`.
- **Validação & Orçamento de Memória:**
  - `tests/test_context_autocompact.cpp` expandido para `13` casos (`QTcpServer` HTTP mock real) cobrindo os 5 cenários ponta a ponta obrigatórios (`234k` resumo OK + KV prefix reuse + auto-resume sem flicker, HTTP 500 / queda de socket `SIGKILL` / stream truncado com fallback + auto-resume, auto-compact mid-agent com fallback + retomada automática do passo 2, 2ª mensagem pós-compactação sem vazamento pré-corte e cancelamento via `stopGeneration()` em `< 300 ms`).
  - `13/13` suítes `ctest` 100% verdes, `0` warnings QML/C++; memória em `--software-render`: `111.1 MiB` RSS (`< 125 MiB`) e `0 MiB` VRAM.

## [1.0.8] — 2026-12-16 (Auto-Compact em 3 Camadas, Checkpoint de Memória, Trava Rígida de Contexto & Correção de Contagem 471k)
### Corrigido e Adicionado
- **Correção da Causa Raiz do Estouro para `471k` (`AppController` + `LlmClient`):**
  - Eliminada a dupla contagem em `estimateFullPayloadTokens()` (que somava `m_messageModel` + `toolCallsJson` históricos nunca reenviados + `m_activeTurnConversation` não limpo ao encerrar/errar um turno) e garantida limpeza imediata de `m_activeTurnConversation` ao finalizar, errar ou parar um turno.
  - Calibração exata de `usedContextTokens`: substituição direta `prompt_tokens + completion_tokens` ao receber `usage` do servidor (jamais acúmulo `+= prompt_tokens` entre passos), soma apenas de deltas reais de novas mensagens/anexos/tool results, e recálculo imediato pós-compactação refletindo exclusivamente o próximo payload ativo.
  - Adicionado **Pre-Flight Context Guard** antes de todo envio do usuário e antes de cada passo interno do loop do `AgentRunner`, impedindo estouros silenciosos acima de `256k` durante tarefas autônomas longas.
- **Configurações de Auto-Compact (`AppSettings` + `SettingsView.qml`):**
  - Novas propriedades persistidas em `settings.json` e expostas em `Configurações → Geral`: `autoCompactEnabled` (`true`), `autoCompactThresholdPercent` (`88%` ≈ `230.686` tokens em `262.144`, escalando automaticamente para `128k`/`64k`), `autoCompactFixedTokens` (`0` = automático por `%`, limitado a `effectiveContextLimit - 16384`), `autoCompactSaveToMemory` (`true`) e `autoCompactKeepRecentMessages` (`4`).
- **Auto-Compact em 3 Camadas + Checkpoint Deduplicado na Memória (`AppController` + `LlmClient` + `Database` + `MemoryManager`):**
  - **Camada 1 (Resumo Estruturado Assíncrono & Memória):** chamada não-bloqueante ao `Basalt-Ada` (`reasoning_effort = "low"`, `max_tokens = 2048`, sem ferramentas) gerando resumo de continuidade em 5 seções e salvando/atualizando checkpoint deduplicado (`[Checkpoint de Sessão — <título>]` via tag `compaction:<chat_id>`) no escopo correto (**Projeto** em chats de projeto; **Global** em chats avulsos; **zero vazamento** em modo `off`).
  - **Camada 2 (Compactação Não-Destrutiva no SQLite & `/v1/trim`):** migração SQLite não-destrutiva adicionando `compacted_before_message_id`, `compaction_summary`, `compaction_count` e `last_compacted_at` em `chats`; preservação integral do histórico antigo na tela com inserção de marcador visual `role = "compaction"`, liberação assíncrona de KV cache via `POST /v1/trim` silencioso e retomada automática do próximo passo do `AgentRunner` sem intervenção manual.
  - **Camada 3 (Fallback Determinístico Local & Trava Rígida):** teto `hardLimit = effectiveContextLimit - outputReserve` (`245.760` em `262.144`); em caso de falha/timeout da chamada de resumo ou salto brusco acima de `hardLimit`, compactação determinística instantânea em C++ condensa saídas grandes de ferramentas para `[saída de tool compactada: ...]`, extrai resumo local, descarta grupos antigos preservando atomicamente pares `assistant(tool_calls) → tool(result)` até `< hardLimit * 0.75`. Invariante duro em `LlmClient::sendChatCompletion()` (`enforceContextCeiling`) impede qualquer requisição estimada acima de `effectiveContextLimit`.
- **Controles de UI (`ChatView.qml` + `MessageBubble.qml` + `SettingsView.qml`):**
  - Popover superior de Contexto exibe o gatilho ativo de auto-compact e novo botão **"Compactar agora"**; banner discreto informa compactação assíncrona em andamento.
  - Card divisor visual expansível (`compactionDividerCard`, lazy-loaded via `Loader`) no `MessageBubble.qml` exibindo redução de tokens (`antes → depois`), badge *"Resumo salvo na memória"* e leitura expansível do resumo gerado.
- **Validação & Orçamento de Memória:**
  - Nova suíte `tests/test_context_autocompact.cpp` (`13/13` suítes `ctest` 100% verdes, `0` warnings QML/C++): anti-acúmulo de `prompt_tokens` em 6 passos, gatilho automático em `~230k` no envio e no meio do loop do `AgentRunner`, isolamento de memória (Projeto / Global / Off), fallback determinístico em timeout e salto brusco para `300k` preservando pares `tool_call`/`tool_result`, persistência pós-restart do SQLite e E2E real na UI (`--ui-compaction-test`).
  - Memória medida em `--software-render`: `110.9 MiB` RSS (`< 125 MiB`) e `0 MiB` VRAM.

## [1.0.7] — 2026-12-16 (Segmentos Cronológicos em Respostas Multi-Passo & Separação Limpa de Parágrafos)
### Corrigido e Refinado
- **Modelo de Segmentos Cronológicos por Mensagem (`Database` + `MessageModel` + `AppController`):**
  - Nova coluna `messages.segments_json` adicionada via migração SQLite não-destrutiva (`ALTER TABLE messages ADD COLUMN segments_json TEXT NOT NULL DEFAULT '[]'`), preservando `content` e `tool_calls_json` 100% retrocompatíveis para históricos antigos e envio ao LLM.
  - Registro exato da sequência cronológica de blocos por turno (`reasoning` → `text` → `tool` → `text` → `tool` → `text` final) com IDs de ferramenta garantidamente únicos entre passos e persistência incremental via checkpoints SQLite WAL durante streaming e a cada transição de ferramenta.
- **Quebra de Parágrafo Obrigatória no `content` Plano (`AppController`):**
  - Inserção automática de `\n\n` ao concatenar o texto de um novo passo do loop do agente sempre que o buffer anterior não estiver vazio e não terminar com `\n\n`, eliminando texto embolado (`:Latência`, `Cloudflare:Download`, `consistente:## Resultado`) tanto na cópia/busca quanto no histórico.
- **Renderização Cronológica Incremental em `MessageBubble.qml` (+ `MarkdownBlocksView.qml` + `ChatView.qml`):**
  - `ListModel` incremental (`segmentsModel`) exibindo textos intermediários logo acima das ferramentas correspondentes (hierarquia visual sutil e limpa), cartões `ToolCallCard` / artefatos no ponto exato da execução e resposta final separada por divisor sutil (`1px`) com destaque completo (títulos `H1`–`H3`, negrito, listas, tabelas e blocos de código).
  - Segmentos antigos já finalizados nunca são destruídos nem re-parseados durante o streaming do segmento ativo, preservando coalescing (`45 ms`) e rolagem 100% livre.
  - Fallback automático para o layout anterior em mensagens antigas do banco sem `segments_json`.
- **Validação & Orçamento de Memória:**
  - `12/12` suítes `ctest` passando (`100%` verde, `0` warnings QML/C++), incluindo novos testes unitários/SQLite (`testMultiStepChronologicalSegmentsAndParagraphBreaks`) e E2E real na UI (`--ui-multistep-test`) validando ordem visual intercalada, cabeçalho `H2` real (`##` nunca cru), `\n\n` no `content` plano e rolagem livre durante streaming multi-passo.
  - Inspeção visual por screenshot em `1280x820` confirmando separação limpa entre passos intermediários, cartões `run_shell`, divisor e resumo final com tabela Markdown.
  - Memória medida em `--software-render`: `110.8 MiB` RSS (`< 125 MiB`) e `0 MiB` VRAM; latência máxima de heartbeat a `400 tok/s`: `11 ms` (`< 50 ms`).

## [1.0.6] — 2026-12-16 (Toggle de Limite de Passos do Agente & Drag & Drop Universal com Anexo Inteligente)
### Adicionado e Refinado
- **Toggle Liga/Desliga para Limite de Passos do Agente (`AppSettings` + `AppController` + `UiSwitch.qml` + `SettingsView.qml` + `ComposerBar.qml`):**
  - Nova propriedade persistida `agentStepLimitEnabled` (`bool`, padrão `false`), preservando integralmente o controle `agentMaxSteps` existente (`DarkSpinBox` com incremento de 5 em 5, sem substituição por slider).
  - Quando desligado (`false`): o agente executa até concluir a tarefa sem pausa automática por contagem de passos, mantendo intactos o botão **Parar** instantâneo, o truncamento seguro de `stdout` gigante (`12 KiB`) e o checkpoint incremental SQLite WAL.
  - Quando ligado (`true`): respeita `agentMaxSteps` e mantém o banner inline **Continuar (+15 passos)**.
  - Interface em `Configurações → Geral` com `UiSwitch` *"Limitar passos por turno"*, badge *"Ilimitado"* quando desligado e controle numérico `enabled: settings.agentStepLimitEnabled`, além de atalho rápido clicável no menu `+` do `ComposerBar.qml` (*Passos: Ilimitado* / *Passos: N*).
- **Arrastar e Soltar Universal no Chat + Classificador Inteligente de Anexos (`ChatView.qml` + `ComposerBar.qml` + `AttachFileDialog.qml` + `MessageBubble.qml` + `AppController` + `LlmClient`):**
  - `DropArea` universal cobrindo toda a área ativa do chat e do composer (aceitando múltiplos itens arrastados juntos via `urls` com decodificação completa de espaços e acentos via `QUrl::toLocalFile()`) + overlay leve em `GlassSurface` (*"Solte para anexar ao chat"*).
  - `AttachFileDialog.qml` atualizado para selecionar múltiplos arquivos com filtro padrão **"Todos os arquivos (*)"**.
  - Classificador assíncrono em `QThreadPool` (`prepareAttachmentsAsync` / `prepareAttachmentFromPath`) com limiar configurável `inlineFileMaxKb` em `AppSettings` (padrão `64 KiB`, editável em `Configurações → Geral`):
    - **Imagens e Vídeos** (`png`, `jpg`, `jpeg`, `webp`, `gif`, `mp4`, `mkv`, `webm`, `mov`): fluxo multimodal preservado para `Basalt-Ada`.
    - **Texto / Código / Documentos UTF-8** (incluindo arquivos sem extensão válidos como `PKGBUILD`, `Makefile`, `Dockerfile`): `<= inlineFileMaxKb` anexado como **Conteúdo**; `> inlineFileMaxKb` convertido automaticamente em **Só caminho** sem carregar o arquivo inteiro em RAM, exibindo dica sutil.
    - **Pastas e Binários** (`.pdf`, `.apk`, `.zip`, `.so`, `.basalt`, `.dex`, `.bin`, etc.): anexados como **Pasta** ou **Só caminho** sem tentar leitura como texto.
  - Chips interativos com troca manual 1-clique **`Conteúdo` ↔ `Só caminho`** (para arquivos de texto), botão `×`, tooltip com caminho completo no disco, envio formatado limpo ao `Qwen4` e recálculo imediato da barra de contexto superior.
- **Correção de Robustez E2E (`src/main.cpp`):**
  - Eliminada captura de variáveis de bloco por referência (`stack-use-after-scope`) nos drivers `QTimer` dos modos de teste automatizado (`--ui-scroll-test`, `--ui-inspector-test`, `--ui-smoke-test`, `--ui-stress-test` e novo `--ui-usability-test`).
- **Validação & Orçamento de Memória:**
  - `12/12` suítes `ctest` passando (`100%` verde, `0` warnings QML/C++), cobrindo `agentStepLimitEnabled` (`false` e `true`), classificador universal de anexos, `QDropEvent` real no `ChatView`, toggle 1-clique e recálculo da barra de contexto.
  - Memória medida em `--software-render`: `110.0 MiB` RSS (`< 125 MiB`) e `0 MiB` VRAM.

## [1.0.5] — 2026-12-16 (Estabilidade Cirúrgica, Streaming 400 tok/s sem Travamentos, Anti-Perda SQLite WAL, Circuit Breakers & Barra de Contexto Real)
### Corrigido e Refatorado
- **Zero Trabalho Pesado na Thread Principal (`AgentRunner` + `ToolRegistry` + `WebTools`):**
  - Removidas todas as chamadas síncronas bloqueantes (`waitForFinished`) do fluxo de ferramentas e cancelamento: `run_shell` e `search_text` (`rg`) rodam em `QProcess` 100% assíncrono isolado por grupo de processos (`setsid()` / PGID), leitura incremental com buffer limitado em RAM e timeout não-bloqueante configurável (padrão `60s`).
  - Operações de arquivo (`read_file`, `write_file`, `edit_file`, `list_dir`), preparação de diffs de aprovação e conversão HTML→Markdown pesada (`WebTools`) movidas para worker threads (`QThreadPool` + `Qt::QueuedConnection`) com proteção por geração atômica (`std::atomic<uint64_t>`).
- **Coalescing de Streaming (~22 Hz) & Renderização Incremental (`AppController` + `MessageModel` + `MarkdownBlocksView.qml` + `MessageBubble.qml` + `ToolCallCard.qml`):**
  - Deltas SSE de `content` e `reasoning_content` acumulados em buffers C++ e enviados ao QML em lotes fixos de `45 ms` (com flush imediato ao encerrar/parar/acionar ferramentas).
  - `MarkdownBlocksView.qml` congelando blocos concluídos em `ListModel` incremental (sem destruir/recriar delegates anteriores) e renderizando a cauda ativa em `PlainText` leve durante streaming, aplicando formatação rica final ao fechar o turno.
  - Bloco *"Pensando..."* (`MessageBubble.qml`) e detalhes de `ToolCallCard.qml` sob `Loader` preguiçoso (0 custo de layout quando recolhidos), com prévia visual de 20 linhas + botão *"Ver saída completa"* sob demanda.
- **Rolagem 100% Livre Durante Streaming (`ChatView.qml` + `SmoothWheelHandler.qml`):**
  - Removido o loop de `positionViewAtEnd()` em `onContentHeightChanged` e a reativação indevida em `onNearBottomChanged`.
  - Qualquer rolagem para cima (roda do mouse, touchpad, arraste ou barra de rolagem) desliga `autoFollow` imediatamente e nunca puxa o usuário de volta; o acompanhamento do rodapé ocorre apenas no ritmo do flush (`45 ms`) quando `autoFollow` está ativo.
- **Botão "Parar" Instantâneo (`< 250 ms`) & Atalho `Esc` (`AppController` + `ChatView.qml` + `ComposerBar.qml`):**
  - Aborta imediatamente o `QNetworkReply` SSE, mata todo o process group filho (`SIGTERM` no `-PGID` + fallback assíncrono `SIGKILL` após `1s`, sem processos órfãos), interrompe o loop via flag atômica, persiste o conteúdo parcial com badge *"Interrompido pelo usuário"* e destrava a entrada na hora.
- **Persistência Incremental Anti-Perda no SQLite WAL (`Database` + `AppController`):**
  - `PRAGMA journal_mode=WAL`, `PRAGMA synchronous=NORMAL` e `PRAGMA busy_timeout=5000`; coluna `messages.status` (`done` | `streaming` | `interrupted` | `error`) via migração não-destrutiva.
  - Mensagem do usuário salva antes de chamar a API; resposta do assistente inserida como `streaming` com checkpoint automático a cada `2s` e imediatamente após cada tool call; recuperação automática para `interrupted` ao reabrir após fechamento forçado ou queda de energia.
- **Circuit Breakers do Modo Agente (`AppController` + `ToolRegistry` + `AppSettings` + `SettingsView.qml` + `ChatView.qml`):**
  - Limite configurável de passos por turno em `Configurações → Geral` (padrão `25`; `0` = ilimitado) com pausa limpa e banner inline **"Continuar (+15 passos)"**.
  - Timeout padrão de comandos shell configurável (padrão `60s`; `0` = ilimitado).
  - Corte rígido de saída de ferramentas (`ToolRegistry::truncateToolOutput`, teto padrão `12 KiB` preservando início + fim e contagem de linhas omitidas).
  - Detector de loop travado: pausa automática após `3×` erros idênticos consecutivos na mesma ferramenta.
- **Barra e Contador Real de Contexto (`SseParser` + `LlmClient` + `AppController` + `Database` + `ChatView.qml`):**
  - Captura do chunk `usage` (`stream_options.include_usage: true`, `choices: []`) emitido pelo `Basalt-Ada` (`prompt_tokens`, `completion_tokens`, `cached_tokens`, `reasoning_tokens`), calibrando `usedContextTokens` e persistindo por chat no SQLite (`last_prompt_tokens`, `last_completion_tokens`, `context_tokens_used`).
  - Atualização imediata ao enviar mensagem, anexar mídia, a cada flush (`45 ms`) de streaming e após tool calls; barra visual com largura mínima visível (`>= 3px` quando `> 0`), transições suaves de cor (`< 70%` destaque, `70%–89%` âmbar, `>= 90%` vermelho) e detalhamento completo (Usado real/estimado, Limite efetivo, Ocupação `%` e Restante) no popover superior.
- **Validação & Orçamento de Memória:**
  - Nova suíte `tests/test_responsiveness_and_recovery.cpp` (`12/12` testes `ctest` verdes, `0` warnings QML): estresse real em QML a `~400 tok/s` (`33.6k` chars conteúdo + `12.1k` chars raciocínio) com latência máxima de heartbeat `4 ms` (`< 50 ms`), rolagem livre sob streaming, cancelamento de `sleep 30` em `< 500 ms` com `0` órfãos, recuperação pós-crash WAL, circuit breakers e barra de contexto.
  - Memória medida em `--software-render`: `110.2 MiB` RSS (`< 125 MiB`) e `0 MiB` VRAM.

## [1.0.4] — 2026-12-15 (Painel Lateral Unificado Atividade + Artefatos, Exportação Real, Tipografia Refinada & Calibração de Resposta)
### Adicionado e Refinado
- **Painel Lateral Unificado, Redimensionável e Recolhível (`RightInspectorPanel.qml` + `ChatView.qml`):**
  - Botão toggle dedicado no topo do chat com badge discreto de atividade/contagem e atalhos `Ctrl+\` / `Ctrl+Shift+B`, transição fluida (`160ms`, `Easing.OutCubic`), alça redimensionável e auto-recolhimento inteligente da sidebar em janelas compactas (`940x620`).
  - Toggle persistido em `Configurações → Geral` (*"Abrir painel lateral automaticamente durante ações de código e artefatos"*), respeitando fechamento manual na sessão sem reabrir à força.
- **Aba `Atividade` — Inspeção de Código ao Vivo (`ActivityTracker` + `DiffUtil` + `ActivityTabView.qml`):**
  - Barra de status em tempo real com spinner fino minimalista e resumo concluído (`+X / -Y` linhas).
  - Lista deduplicada de arquivos tocados (`Modificado`, `Criado`, `Lido`) com contadores `+X / -Y`, visualização imediata de **Diff unificado ao vivo** (`DiffViewer.qml`), aba **Conteúdo Atual**, abertura externa de arquivo/pasta, timeline cronológica com duração/saída expansível e aprovação/recusa inline de diffs/comandos pendentes do modo Plano.
  - Persistência leve por chat na tabela SQLite `chat_activities`.
- **Aba `Artefatos` — Versionamento, Prototipagem de Interfaces & Exportação Real (`ArtifactManager` + `ArtifactPreviewServer` + `QmlSandboxBridge` + `FileExporter` + `ArtifactsTabView.qml`):**
  - Migração não-destrutiva no SQLite adicionando `artifacts` e `artifact_versions` com versionamento (`v1`, `v2`...), diff entre versões, renomeação, exclusão, edição manual criando `vN+1` com aviso automático no próximo turno e promoção 1-clique (*"Abrir como Artefato"*) em blocos de código do chat.
  - Ferramentas enxutas `artifact` (`create` | `update` | `patch`) e `export_file` habilitadas em `Chat`/`Plano`/`Agente` (com toggle `Artefatos` em `Configurações → Geral` e no menu `+` do `ComposerBar.qml`), execução automática sem popup e cartões `GlassSurface` compactos no chat.
  - Renderização 100% Qt Quick nativo + servidor HTTP/SSE ultraleve (`127.0.0.1`, `< 1 MiB` RAM, zero `QtWebEngine`/`Chromium`): **HTML/React** com Live Reload SSE + barra de Viewport (`Desktop`/`Tablet 768px`/`Mobile 390px`) e abertura `--app=...`, **QML** ao vivo em sandbox isolado (`QmlSandboxPreview.qml`), **SVG** vetorial via `QSvgRenderer` com zoom `50%–400%`/pan/fundo e **Exportar PNG**, **Markdown** tipográfico, **CSV** com tabela filtrável e editor **Código**/**Diff**.
  - **Exportação de Arquivos Reais** em `exports/<chat_id>/`: nativo C++ (`.html`, `.svg`, `.png` HiDPI 2x, `.md`, `.txt`, `.csv`, `.json`, código-fonte, `.zip`) + worker Python sob demanda (`scripts/export_worker.py`, 0 RAM ociosa) e fallback nativo Qt para `.pdf`, `.docx` e `.xlsx`.
- **Refinamento Tipográfico do Chat (`MarkdownBlocksView.qml` + `MessageBubble.qml`):**
  - Separação clara entre blocos (títulos `H1`–`H3`, parágrafos `lineHeight: 1.55`, listas com espaçamento `6px`, tabelas com borda, blockquotes com barra lateral, separadores `---`), largura máxima confortável (`790px`), badges sutis para código inline e blocos de código contrastados em `GlassSurface` com cabeçalho (`linguagem` + `Abrir como Artefato` + `Copiar`) e rolagem horizontal.
- **Calibração Padrão de Resposta & Amostragem (`AppSettings`, `AppController`, `ChatView.qml`):**
  - Novos defaults: `temperature = 0.60`, `top_p = 0.90`, `top_k = 20` (com migração suave para configs que estavam nos defaults antigos e botão *"Restaurar Padrão"* no popover superior).
  - Diretriz concisa no system prompt base para tom sério, direto, técnico e sem emojis decorativos (toggle *"Estilo direto e sem emojis"* ligado por padrão em `Configurações → Geral`).
- **Terminal & Agente sem Limitações + Capacidade Total & `xhigh` (`ToolRegistry`, `AgentRunner`, `AppController`, `LlmClient`):**
  - Modo **Agente** (`agent`) executa comandos bash (`run_shell`) e operações de arquivo sem bloqueios nem limite de passos/timeout (`timeout_sec = 0`), `maxTokens = 0` (**Ilimitado** até `262144` tokens) e `reasoning_budget_tokens = 0` preservando `reasoning_content` em `xhigh`.
- **Validação & Orçamento de Memória:**
  - `11/11` testes automatizados `ctest` verdes (`test_artifacts`, `test_preview_server`, `test_export_files`, `test_activity_tracker` + `test_ui_e2e` expandido com `0` warnings QML em `1280x820` e `940x620` nos temas `Liquid Glass` e `Sólido`).
  - Memória real medida em `--software-render`: `113.1 MiB` RSS em repouso (`51.5 MiB` PSS) e `118.8 MiB` RSS de pico com painel lateral aberto (`57.1 MiB` PSS) e `0 MiB` VRAM (`ldd` com zero `QtWebEngine`/`Chromium`).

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
