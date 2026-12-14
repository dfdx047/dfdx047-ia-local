Quero que você projete, construa, valide e empacote do zero um aplicativo desktop nativo chamado **DFDX047** — uma interface moderna, fluida e ultraleve (inspirada no Claude Desktop + Claude Code) para operar minha stack local de IA em `"/mnt/jogos/IA Local"`, tanto para **uso diário como chat pessoal multimodal** quanto como **agente local com acesso ao PC e projetos**. O alvo inicial é **CachyOS (Arch Linux, KDE Plasma 6 Wayland)**, com arquitetura limpa já preparada para **macOS** no futuro.

---

### Restrições Críticas de Hardware e Desempenho (Invioláveis)
- **Hardware atual:** CachyOS Linux (KDE Plasma Wayland), CPU x86-64 com AVX2/AVX-512, RTX 4080 SUPER (`16 GiB` VRAM), `30 GiB` RAM.
- **Orçamento real de memória:** o servidor `Basalt-Ada` (`Qwen4-35B-A3B` 256k `int8` + DFlash2 + Engram Q8_0) já consome ~`15,0–15,4 GiB` de VRAM e ~`25–26 GiB` de RAM em repouso, deixando ~`540 MiB` de VRAM e ~`4 GiB` de RAM disponíveis.
- **PROIBIDO usar Electron, Chromium, CEF, Playwright/browser headless residente ou qualquer engine web embutida.**
- **Stack obrigatória:** **C++20 + Qt 6 (Qt Quick / QML + Qt Quick Controls 2 + Qt Network + Qt Multimedia + SQLite3)** compilado com **CMake + Ninja**.
- **Orçamento-alvo do app `DFDX047`:**
  - `< 120 MiB` de RAM em sessão ativa de chat (em repouso, sem transcrição rodando).
  - `< 50 MiB` de VRAM no modo acelerado padrão, com modo opcional **"Zero VRAM"** (`QSG_RHI_BACKEND=software` via flag `--software-render` e toggle nas configurações) para liberar 100% da GPU quando necessário.
- **Empacotamento:** **NÃO** gerar Flatpak nem AppImage. Criar empacotamento nativo Arch Linux via **`PKGBUILD` local** + script `./install-local.sh` (`makepkg -si`) para instalar nativamente via `pacman` (`/usr/bin/dfdx047-ai`, `.desktop` no menu do KDE e ícone SVG próprio), mantendo o `CMakeLists.txt` preparado para gerar `.app` bundle no macOS no futuro.

---

### Fase 0 — Inspeção Somente Leitura (Obrigatória antes de escrever código)
Antes de criar qualquer arquivo, inspecione em modo somente leitura a estrutura real em `"/mnt/jogos/IA Local"` e `~/.config/opencode/opencode.json`:
1. Leia `"/mnt/jogos/IA Local/scripts/ia-qwen4"`, `ia-stop`, `ia-update` e `basalt_watch_updates.py` (NÃO modifique nenhum script nem o patch `configs/basalt_ada_073_legacy_compat.patch` sem necessidade; o app deve integrá-los com segurança).
2. Verifique os arquivos existentes em `"/mnt/jogos/IA Local/modelos/"` (`.basalt` e `.prof`), `"/mnt/jogos/IA Local/configs/"` (`update_state.json`, `OPENCODE_CORE_RULES.md`, `OPENCODE_COMPOSE_RULES.md`, patches), `"/mnt/jogos/IA Local/benchmarks/"` e `"/mnt/jogos/IA Local/cache/ia-qwen4.log"`.
3. Verifique os pacotes Qt 6 e ferramentas de build já instalados no CachyOS (`cmake`, `ninja`, `qt6-base`, `qt6-declarative`, `qt6-multimedia`, `qt6-shadertools`, `qt6-svg`, `sqlite`, `ripgrep`, `whisper.cpp` ou ferramentas para compilá-lo em CPU) e informe o que precisar ser instalado.
4. Crie o repositório Git em `"/mnt/jogos/IA Local/app/dfdx047"` (com commits organizados por fase) e **salve este prompt integralmente** em `docs/MASTER_PROMPT.md` logo no primeiro commit.

---

### Arquitetura e Funcionalidades Obrigatórias do App **DFDX047**

#### 1. Design Visual e Experiência (Moderno, Fluido e Leve)
- **Identidade:** Marca **DFDX047** no cabeçalho/sidebar, abertura instantânea, ícone SVG minimalista próprio.
- **Visual:** Estética escura sofisticada inspirada no Claude Desktop (paleta neutra quente/grafite com acento sutil, alto contraste legível, tipografia limpa para prosa e fonte monoespaçada para código, zero blur pesado de janela).
- **Animações fluidas em QML (60+ fps, leves):**
  - Transições suaves de sidebar, troca de abas e entrada de mensagens.
  - **Indicador animado de geração & raciocínio:** bloco colapsável *"Pensando..."* com animação sutil durante o streaming do reasoning (`reasoning_content`) e contador ao vivo de `tok/s` e tempo decorrido.
  - **Timeline animada de Tool Calls e Pesquisas:** cartões expansíveis mostrando cada ação em tempo real (*Pesquisando na web...*, *Lendo arquivo...*, *Executando comando...* → estado *Concluído* / *Erro* com resumo compacto e saída expansível).
  - Renderização limpa de Markdown (títulos, listas, tabelas, blocos de código com syntax highlight e botão copiar).

#### 2. Projetos e Sistema de Memória em 2 Camadas (Estilo Claude + Claude Code)
- **Uso duplo fluido:**
  - **Chats Avulsos (uso diário):** para conversar, tirar dúvidas, pesquisar na web, ditar ideias ou analisar imagens/vídeos rapidamente.
  - **Projetos:** cada projeto tem nome, descrição, pasta raiz opcional no PC (`working_dir`), arquivo de instruções opcional (ex.: vincular `OPENCODE_CORE_RULES.md` ou `OPENCODE_COMPOSE_RULES.md`) e múltiplos chats internos.
- **Memória Persistente (SQLite + espelho/exportação em Markdown legível):**
  - **Memória Global:** fatos e preferências válidos em qualquer lugar.
  - **Memória por Projeto:** estritamente isolada por `project_id`.
- **Isolamento Granular (controle visual por Projeto e override por Chat):**
  - **Isolado do Projeto:** o chat enxerga SOMENTE memórias daquele projeto (zero vazamento de/para outros projetos ou memória global).
  - **Global + Projeto:** combina as duas camadas.
  - **Somente Global:** padrão para chats avulsos fora de projeto.
  - **Sem Memória:** sessão limpa/efêmera.
- **Gerenciador Visual de Memórias:** tela/drawer para visualizar, buscar, criar, editar, fixar ou apagar memórias manualmente, além de ferramenta `save_memory` para a IA salvar memórias com indicação clara na UI de onde foram gravadas (Global vs Projeto X).

#### 3. Chat Multimodal + Digitação por Voz Embutida (STT Local Ultraleve)
- **Multimodal (Arrastar e Soltar + Clipboard):** arrastar imagens (`PNG`, `JPG`, `WEBP`) e vídeos (`MP4`, `MKV`, `WEBM`) direto para o chat, botão anexar e `Ctrl+V` para prints, com miniatura, tamanho e remoção individual, enviando no formato multimodal compatível com o `Basalt-Ada` (`images=on`, `video=on` via FFmpeg 9).
- **Digitação por Voz Embutida (0 VRAM / 0 RAM ociosa):**
  - Botão de **Microfone** direto na caixa de entrada do chat + atalho configurável (modo clique para iniciar/parar e opção segurar para falar).
  - Captura de áudio nativa (Qt Multimedia / PipeWire no Linux; CoreAudio no futuro macOS), com seletor de dispositivo de microfone e **animação leve de nível de voz / onda** durante a gravação.
  - **Transcrição local estritamente em CPU sob demanda** usando `whisper.cpp` (compilado com CPU AVX2/AVX-512, **sem CUDA / 0 MiB de VRAM**), baixando/armazenando o modelo quantizado em `"/mnt/jogos/IA Local/cache/stt/"` (padrão recomendado: `ggml-small-q5_1.bin` para excelente português, com opção de trocar para `base-q5_1` ou `medium-q5_0` nas configurações, e idioma padrão `pt` com opção `auto`).
  - **Regra de memória obrigatória:** o worker de transcrição só carrega o modelo quando o usuário grava e **encerra/libera a memória imediatamente após concluir** (ou após timeout curto configurável, padrão `0s`/imediato), garantindo que a RAM volte ao orçamento base sem disputar memória com o `Basalt-Ada`.
  - Insere o texto transcrito diretamente no campo de mensagem para o usuário revisar ou enviar (com opção "Enviar automaticamente ao terminar de ditar").
- **Controles visuais rápidos na barra do chat:**
  - Seletor de **Esforço de Raciocínio**: `off` | `low` | `high` | `xhigh`.
  - Toggle rápido **Pesquisa Web** (liga/desliga acesso à internet no turno/chat).
  - Toggle rápido **Modo Agente (PC)** (Chat Puro vs Agente com ferramentas locais).
  - Seletor/slider de **Janela de Contexto efetiva** (respeitando o limite ativo do servidor, até `262144`, com indicador visual de ocupação do contexto).
  - Popover de amostragem (`temperature`, `top_p`, `top_k`, `max_tokens`) e botão rápido **Trim VRAM** (`POST /v1/trim`).
  - Streaming SSE real (`/v1/chat/completions`), botão **Parar**, regenerar, editar e copiar.

#### 4. Pesquisa Web Nativa (Sem Navegador Embutido)
- **Zero Chromium / Zero browser residente:** toda busca e leitura web é feita via C++ (`Qt Network`), consumindo poucos megabytes apenas durante a requisição.
- **Ferramentas Web para o Qwen4 (ativas quando "Pesquisa Web" estiver ligado):**
  1. `web_search(query, max_results)`: provedor padrão **sem necessidade de API key** (DuckDuckGo HTML/Lite com parsing robusto e fallback configurável para instância SearXNG local/remota) + suporte opcional nas configurações para **Brave Search API** ou **Tavily API** caso o usuário queira inserir chave no futuro.
  2. `fetch_webpage(url)`: requisição HTTP/HTTPS nativa com User-Agent limpo, limite de redirecionamentos, timeout rígido (`10s`), limite máximo de download, extração de conteúdo principal HTML→Markdown/texto limpo (removendo `<script>`, `<style>`, menus e lixo) e truncamento inteligente para não inflar o contexto.
- **Transparência na UI:** exibe chips/fontes clicáveis abaixo das respostas que usaram busca web; clicar num link abre no navegador padrão do sistema via `QDesktopServices::openUrl`.

#### 5. Acesso ao PC (Agente Local Enxuto — Otimizado para Qwen4-35B-A3B)
- **Regra de engenharia crítica:** o `Qwen4-35B-A3B` perde disciplina com system prompts inflados ou excesso de ferramentas. Manter o harness **curto, direto e enxuto**:
  1. `read_file` (com suporte a intervalo de linhas)
  2. `write_file` / `edit_file` (patch preciso)
  3. `list_dir` e `search_text` (via `rg` / ripgrep)
  4. `run_shell` (execução no `working_dir` do projeto, timeout configurável, truncamento de stdout gigante para evitar OOM e estouro de contexto)
  5. `save_memory` (respeitando o escopo de memória ativo do chat)
  6. `web_search` e `fetch_webpage` (injetadas apenas quando o toggle de Pesquisa Web estiver ativo)
- **Permissões configuráveis por projeto:**
  - *Perguntar tudo* (aprovação inline na UI para escrita e shell).
  - *Leitura livre / Confirmar escrita e shell* (padrão recomendado).
  - *Autônomo no projeto* (executa sem pausa dentro do `working_dir`, pedindo confirmação fora dele ou em comandos destrutivos).

#### 6. Aba de Servidor, Modelos e Telemetria (Substituindo Atalhos de Terminal)
- **Perfis de Conexão:**
  - **Local Gerenciado (`Basalt-Ada`):** controla início/parada/reinício integrando-se a `"/mnt/jogos/IA Local"` (respeitando `ia-stop`, logs em `cache/ia-qwen4.log` e flags seguras).
  - **Remoto (OpenAI/Anthropic-compatible):** host/porta/API Key configuráveis (ex.: túnel SSH `http://127.0.0.1:8080/v1` ou LAN `http://192.168.1.76:8080/v1`), preparando o uso no Mac.
- **Troca Prática de Modelos e Presets Visuais:**
  - Scanner automático de `"/mnt/jogos/IA Local/modelos/"` listando `.basalt` e `.prof`.
  - Configuração visual de flags: Contexto (`32k`, `64k`, `128k`, `256k` ou custom), KV Cache (`int8`, `k8v4`), `--ram-reserve-mib` (`3072`, `4096`, `5120`, `6144`), `--vram-reserve-mib`, `--ple-io direct`, `--resident-experts`, `--drafter dflash2`, `--spec`, `--vision dynamic`, esforço padrão.
  - **Perfis salvos** para trocar modelo/configuração com 1 clique, com alerta visual se o preset ficar perto do teto de `30 GiB RAM` / `16 GiB VRAM`.
- **Telemetria Leve em Tempo Real:** polling de 2 s (pausado com janela oculta/minimizada) mostrando `/health`, VRAM (`nvidia-smi`), RAM (`/proc/meminfo`), `tok/s`, viewer ao vivo de `ia-qwen4.log` e botões **Iniciar / Reiniciar / Parar / Trim VRAM**.

#### 7. Aba de Atualizações (Basalt-Ada + Evolução do Próprio DFDX047)
- **Seção 1 — Motor `Basalt-Ada`:**
  - Lê `"/mnt/jogos/IA Local/configs/update_state.json"` e commit atual de `"/mnt/jogos/IA Local/servidor/Basalt-Ada"`.
  - Botão **"Verificar Atualizações"** (`ia-update --check` / `basalt_watch_updates.py`), toggle de **verificação periódica automática** com badge discreto (sem aplicar sozinho) e botão **"Atualizar Basalt-Ada"** rodando `ia-update --restart` com log ao vivo (preservando backup pareado, smoke test, rollback e patches locais).
- **Seção 2 — Aplicativo `DFDX047` (Fácil de Evoluir):**
  - Mostra versão/commit Git atual do `DFDX047` e histórico resumido vindo de `docs/CHANGELOG.md`.
  - Botão **"Recompilar e Reinstalar Localmente"** executando `./install-local.sh` (com log ao vivo e backup do `.pkg.tar.zst` anterior em `backups/pkg_prev/` para rollback em 1 comando caso uma edição nova quebre algo).

#### 8. Aba de Benchmarks (`basalt-bench`)
- Leitor automático dos resultados existentes em `"/mnt/jogos/IA Local/benchmarks/"` (parseando `pp`, `tg conv`, `tg struct`, `tg prose`, `acc`, `dl`, pico VRAM, pico RAM, spill SSD).
- Tabela comparativa + gráfico leve (Qt Quick Canvas/Shapes) para comparar **Antes × Depois**.
- Executor integrado de novos benchmarks (`basalt-bench`), pausando o servidor ativo (`ia-stop`) com aviso prévio, salvando os logs organizados em `"/mnt/jogos/IA Local/benchmarks/"` e oferecendo religar o servidor ao final.

#### 9. Documentação Viva, Registro de Ideias e Backup de Segurança (Anti-Perda / Nuvem)
- **Pasta `docs/` obrigatória e mantida sempre atualizada no repositório (`"/mnt/jogos/IA Local/app/dfdx047/docs/"`):**
  - `docs/MASTER_PROMPT.md` — este prompt mestre completo (sempre atualizado quando grandes features forem adicionadas).
  - `docs/ARCHITECTURE.md` — mapa de módulos, banco SQLite, fluxo STT, busca web, `PlatformBridge` e build.
  - `docs/CHANGELOG.md` — registro cronológico de cada versão, melhoria e correção adicionada ao app.
  - `docs/ROADMAP_IDEAS.md` — backlog vivo de ideias futuras (com suporte para o usuário anotar novas ideias direto pela aba **Backup & Notas / Ideias** ou por arquivo Markdown).
- **Sistema de Backup & Recuperação (`scripts/backup-dfdx047.sh` + botão na UI):**
  - Gera um pacote `.tar.zst` datado (com checksum SHA-256) contendo: banco SQLite completo (chats, projetos, memórias globais e por projeto), exportação legível em Markdown das memórias, `settings`/perfis de servidor e toda a pasta `docs/` (incluindo `MASTER_PROMPT.md`, `CHANGELOG.md`, `ROADMAP_IDEAS.md`).
  - Salva em `"/mnt/jogos/IA Local/backups/dfdx047/"` e permite configurar uma **pasta extra de espelho/nuvem** (ex.: pasta sincronizada com Google Drive / rclone / Git remote privado) para cópia automática de segurança contra falha de SSD.
  - Incluir botão/script de **Restaurar Backup** validado por teste.

#### 10. Preparação Cross-Platform (Linux agora, macOS depois)
- Isolar toda lógica específica de SO em `src/platform/` (`PlatformBridge`: `LinuxPlatform` completo agora; `MacPlatform` com stub compilável e comentários para Apple Silicon/Metal/Unified Memory, CoreAudio e servidor remoto).
- Nunca hardcodar caminhos espalhados no código: centralizar tudo em `AppSettings` com detecção automática no CachyOS e edição pela aba Configurações.

---

### Plano de Execução e Validação Obrigatória
Execute em etapas limpas com commits claros no Git (atualizando `docs/CHANGELOG.md` a cada fase):
1. **Fase 0:** Inspecione `"/mnt/jogos/IA Local"`, valide dependências do sistema, inicialize o repo em `"/mnt/jogos/IA Local/app/dfdx047"` com `docs/MASTER_PROMPT.md` e apresente brevemente a árvore de arquivos antes de codar.
2. **Fase 1 (Base, UI & Conexão):** CMake + Qt 6 QML, tema visual **DFDX047**, sidebar animada, `PlatformBridge` (Linux + stub macOS), SQLite, gerenciamento do servidor/telemetria e cliente HTTP/SSE streaming com `Basalt-Ada`.
3. **Fase 2 (Chat, Memória, Voz, Web & Agente):** Projetos, isolamento de memória (Global / Projeto / Híbrido / Off), Drag & Drop multimodal (imagem + vídeo), **digitação por voz (`whisper.cpp` CPU sob demanda + auto-unload)**, **pesquisa web nativa (`web_search` + `fetch_webpage` sem browser)**, controles visuais (`off/low/high/xhigh`, contexto, `/v1/trim`), raciocínio animado e agente local com permissões.
4. **Fase 3 (Modelos, Updater, Benchmarks & Backup):** Scanner de `.basalt`/`.prof` com perfis, painel do `ia-update` + auto-check + rebuild local do `DFDX047`, parser/comparador + executor do `basalt-bench`, aba/script de backup & restauração + espelho de segurança e `docs/` completos.
5. **Fase 4 (Empacotamento Nativo & Testes Reais):**
   - Criar `packaging/arch/PKGBUILD` e `install-local.sh` (`makepkg -si` com backup do pacote anterior), instalar nativamente no CachyOS e validar entrada no menu do KDE.
   - Escrever testes unitários reais: isolamento de memória SQLite, parser SSE/reasoning/tool-calls, parser HTML→Markdown e `web_search`, lifecycle/auto-unload do worker STT, parser do `basalt-bench` e ciclo backup→restore.
   - **Medição real no hardware:** abrir o `dfdx047-ai` conectado ao `Basalt-Ada` ativo e reportar consumo real de **RAM (`ps` RSS)** e **VRAM (`nvidia-smi`)** em modo padrão, em `--software-render`, e antes/durante/após uma transcrição de voz no microfone (confirmando retorno ao orçamento base `< 120 MiB RAM`, `< 50 MiB VRAM` / `0 MiB` em software).

Ao final de cada fase, valide que o build está limpo (`0` erros), os testes passam e só reporte funcionalidades realmente testadas no sistema.