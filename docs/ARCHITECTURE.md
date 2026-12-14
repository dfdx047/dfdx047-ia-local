# Arquitetura — DFDX047

Documento vivo descrevendo os módulos, persistência e fluxos do aplicativo desktop nativo **DFDX047** (`C++20 + Qt 6 QML`).

## Estrutura de Diretórios (Inicial)
```text
/mnt/jogos/IA Local/app/dfdx047/
├── CMakeLists.txt
├── docs/
│   ├── MASTER_PROMPT.md
│   ├── ARCHITECTURE.md
│   ├── CHANGELOG.md
│   └── ROADMAP_IDEAS.md
├── packaging/arch/
├── resources/icons/
├── scripts/
├── src/
│   ├── core/       # AppSettings, Database (SQLite3), MemoryManager, MarkdownExporter, AppController
│   ├── platform/   # PlatformBridge, LinuxPlatform, MacPlatform
│   ├── network/    # LlmClient, SseParser, WebTools, HtmlToMarkdown
│   ├── server/     # ServerManager, ModelScanner, UpdateManager, BenchParser, BenchRunner, BackupManager
│   ├── stt/        # AudioRecorder, WhisperWorker (CPU sob demanda + auto-unload)
│   ├── agent/      # ToolRegistry, AgentRunner
│   └── qml/        # Interface Qt Quick / QML (Basic style + Theme grafite)
└── tests/          # Testes unitários CTest / QtTest
```

*(Será detalhado conforme a conclusão das Fases 1–4.)*
