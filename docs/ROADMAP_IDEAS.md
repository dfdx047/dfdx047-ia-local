# Roadmap & Ideias Futuras — DFDX047

Backlog vivo de ideias e melhorias para o aplicativo **DFDX047**. Pode ser editado diretamente pela aba **Backup & Notas / Ideias** ou neste arquivo Markdown.

## Ideias Planejadas
- [ ] **macOS Apple Silicon Support:** Completar `MacPlatform` com `Metal` RHI, leitura de Unified Memory via `sysctl`/`vm_stat`, captura CoreAudio e conexão via túnel SSH/LAN ao servidor Basalt-Ada Linux.
- [ ] **Atalhos Globais Wayland (KGlobalAccel / xdg-desktop-portal):** Atalho global para abrir janela rápida e iniciar ditado de qualquer tela.
- [ ] **Comparação Lado a Lado de Modelos/Presets:** Modo split no chat para testar a mesma pergunta em diferentes esforços (`low` vs `high` vs `xhigh`) ou diferentes perfis `.basalt`.
- [ ] **Indexação Semântica Leve de Projeto:** Cache opcional em SQLite FTS5 para busca instantânea em projetos grandes sem gastar contexto.
- [ ] **Exportação de Conversas:** Exportar thread completa (com reasoning e tool calls) para Markdown ou JSON.
