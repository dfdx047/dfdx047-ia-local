# Relatório Completo de Validação, Benchmarks e Avaliação Complexa — DFDX047

**Data:** 2026-12-14  
**Versão avaliada:** `dfdx047-ai 1.0.1` | Motor: `Basalt-Ada` (`134b43880e`, `sm_89`) | Modelo: `Qwen4-35B-A3B-UD-Q5_K_XL-engramQ8.basalt`  
**Hardware:** CachyOS Linux (Wayland), CPU 24 threads (AVX2/AVX-512), RTX 4080 SUPER (16376 MiB VRAM), 30 GiB RAM.

---

## 1. Correções Aplicadas na Auditoria de Botões e Controles
- **`DarkComboBox.qml` e `DarkSpinBox.qml`:** substituídos todos os `ComboBox`/`SpinBox` no estilo `Basic` para garantir fundo escuro legível, popups com alto contraste e `onActivated: function(idx)` seguro.
- **`MessageBubble.qml`:** corrigido `visible` do botão **Regenerar** usando `ListView.view && index === (ListView.view.count - 1)` e estilizado o botão **Salvar e Reenviar**.
- **`AppController.cpp`:** aplicado corte real de janela em `buildApiMessages()` respeitando `m_currentContextLimit` (mantendo sempre `system` + turnos mais recentes dentro do orçamento).
- **`LlmClient.cpp`:** protegida leitura residual quando `abort()` encerra a reply (`!m_aborted && reply->isOpen()`).

---

## 2. Validação Automatizada de UI & Funcionalidades Ao Vivo

### 2.1 Suíte CTest (`7/7` passando — 100%)
1. `test_memory_isolation` — Passou (isolamento `project_only`, `global_and_project`, `global_only`, `off` + espelho Markdown).
2. `test_sse_parser` — Passou (chunks SSE partidos, `: keep-alive`, `reasoning_content`, `content`, `tool_calls`, `usage`/`timings`, `[DONE]`).
3. `test_web_tools` — Passou (`HtmlToMarkdown`, `<pre>` preservado, truncamento, parser DuckDuckGo).
4. `test_stt_lifecycle` — Passou (worker CPU on-demand e liberação imediata pós-término).
5. `test_bench_parser` — Passou (leitura dos logs reais em `/mnt/jogos/IA Local/benchmarks/`).
6. `test_backup_restore` — Passou (backup `.tar.zst` + SHA-256 → destruição → restauração integral SQLite/settings/docs).
7. `test_ui_e2e` — Passou (carregamento real do binário `dfdx047-ai --ui-smoke-test` nas 7 abas com **0 warnings/erros QML**, CRUD de projetos/chats/memórias, persistência de `temp`/`top_p`/`top_k`/`max_tokens`/`effort`, `ModelScanner`, `BenchRunner`, `UpdateManager`, `ToolRegistry`).

### 2.2 Funcionalidades Reais Testadas Ao Vivo contra `Basalt-Ada` (`127.0.0.1:8080`)
| Funcionalidade / Botão | Resultado | Evidência Observada |
|---|---|---|
| `/health` & `/v1/models` | **PASS** | `loaded=true`, `max_context=262144`, modelo `local` |
| **Trim VRAM** (`POST /v1/trim`) | **PASS** | HTTP 200 (`Trim VRAM/RAM concluído (HTTP 200)`) |
| **Parar Geração** (`LlmClient::abort()`) | **PASS** | Interrompido após 1º delta (`finishReason=aborted`) |
| **Multimodal (Imagem PNG)** | **PASS** | Leu exatamente `"DFDX047-OK-94"` e identificou círculo `"vermelha"` |
| **Agente PC (Autônomo)** | **PASS** | Executou `read_file` → `write_file` (`output.txt = 4291`) → `list_dir` |
| **Agente PC (Aprovação Inline)** | **PASS** | Disparou `awaiting_approval`, `approvePending()` gravou `approved.txt` |
| **Pesquisa Web Nativa (`WebTools`)** | **PASS** | DuckDuckGo retornou 3 resultados; `fetch_webpage("https://example.com")` OK |
| **Verificar Atualizações** | **PASS** | `basalt_watch_updates.py --once --json` (`1 atualização(ões) detectada(s).`) |

---

## 3. Benchmarks Reais de Engine (`basalt-bench`) para os Perfis do DFDX047

Execuções reais (`-p 16384 -t conv,struct,prose --seed 42`) salvas em `/mnt/jogos/IA Local/benchmarks/dfdx047/`:

| Perfil | Contexto / KV | RAM Reserve | `pp16384` (t/s) | `tg conv` (t/s / acc%) | `tg struct` (t/s / acc%) | `tg prose` (t/s / acc%) | Pico VRAM (MiB) | Pico RAM (MiB) |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| **Perfil 1 (`perfil1_256k_int8`)** | `262144` / `int8` | `3072 MiB` | **6829** | **173** (62.2%) | 373 (93.6%) | 146 (51.2%) | **15450** | 26191 |
| **Perfil 2 (`perfil2_64k_k8v4`)** | `65536` / `k8v4` | `5120 MiB` | 5231 | 169 (62.7%) | **387** (93.6%) | **156** (48.4%) | 15508 | **24433** |

*Observação:* o Perfil 1 oferece contexto completo de `256k` e prefill 30% mais rápido (`6829` vs `5231 t/s`); o Perfil 2 reduz o pico de RAM do sistema em **`1758 MiB` (~1.72 GiB)** mantendo geração equivalente ou superior em texto estruturado/prosa.

---

## 4. Avaliação Complexa: Modos de Pensamento × Amostragem (18 Execuções Ao Vivo)

**Critérios dos 3 Testes Complexos:**
1. **T1 — Lógica/Probabilidade Condicional (`7/12` / `58.33%`):** problema com armadilha condicional ("primeira bola NÃO é azul").
2. **T2 — Código C++20 Concorrente (`ThreadSafeLRU<K,V>`):** extraído da resposta e compilado + executado com `g++ -std=c++20 -O2 -pthread` contra testes de capacidade 0, ordem de despejo LRU/MRU e 4 threads concorrentes.
3. **T3 — Auditoria Multi-Bug C++/Qt/SQLite (0–3/3):** identificar e corrigir simultaneamente (a) dangling reference `&localBuf` + `deleteLater`, (b) SQL injection e (c) leak de `sqlite3_finalize` em early-return.

| Configuração | Esforço / Params | T1 (Lógica) | T2 (C++20 `g++` + Exec) | T3 (Bugs) | Vel. Média (`tok/s`) | Tokens Raciocínio (`rtok` T1/T2/T3) | Nota (0–10) |
|---|---|---|---|---|---:|---|---:|
| **1. `off` Determinístico** | `off`, `T=0.0`, `p=1.0`, `k=1`, `max=2048` | PASS (`7/12`) | FAIL (erro compilação C++20) | **3/3** | 235.5 | `0 / 0 / 0` | **7.0 / 10** |
| **2. `low` Balanceado** | `low`, `T=0.6`, `p=0.90`, `k=40`, `max=2560` | PASS (`7/12`) | FAIL (erro compilação `evict_lru`) | **3/3** | 196.1 | `138 / 4 / 737` | **7.3 / 10** |
| **3. `high` Padrão Qwen4** | `high`, `T=1.0`, `p=0.95`, `k=20`, `max=4096` | PASS (`7/12`) | **PASS** (compilou e passou tudo) | **3/3** | 195.5 | `384 / 1099 / 1204` | **9.6 / 10** |
| **4. `high` Frio (Código)** | `high`, `T=0.2`, `p=0.85`, `k=20`, `max=4096` | PASS (`7/12`) | **PASS** (compilou e passou tudo) | **3/3** | 212.0 | `490 / 1825 / 1204` | **9.8 / 10** |
| **5. `xhigh` Máximo** | `xhigh`, `T=1.0`, `p=0.95`, `k=20`, `max=6144` | PASS (`7/12`) | FAIL (erro compilação template) | **3/3** | 197.9 | `353 / 2046 / 1429` | **7.6 / 10** |
| **6. `low` Quente + Cap 1024** | `low`, `T=1.25`, `p=0.98`, `k=60`, `max=1024` | PASS (`7/12`) | **PASS** (compilou e passou tudo) | **3/3** *(cortada em 1024 tok)* | 175.5 | `183 / 43 / 463` | **8.2 / 10** |

### Recomendações Práticas
- **Melhor configuração geral e para código/engenharia (`9.8 / 10`):** `high` + `temperature=0.2, top_p=0.85, top_k=20, max_tokens>=4096` (100% de acerto, código C++20 validado com `g++` e `212.0 tok/s` médios).
- **Melhor configuração para uso geral criativo/misto (`9.6 / 10`):** `high` + `temperature=1.0, top_p=0.95, top_k=20, max_tokens>=4096` (100% de acerto, excelente equilíbrio entre velocidade e profundidade).
- **Uso ultrarrápido / chat direto (`7.0 / 10`):** `off` + `temperature=0.0` (`235.5 tok/s` médios, latência mínima para perguntas diretas e resumos).
- **Armadilha confirmada:** `max_tokens <= 1024` com pensamento ligado (`low`/`high`) pode truncar respostas técnicas no meio do código quando o bloco `<think>` consome ~450+ tokens.
