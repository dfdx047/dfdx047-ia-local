# Sincronização DFDX047 — PC CachyOS ↔ Mac mini M4

## 1. Primeira configuração no Mac mini M4
Pré-requisitos (via Homebrew):
```bash
brew install cmake ninja qt sqlite
```

Clonar o repositório privado:
```bash
git clone https://github.com/dfdx047/dfdx047-ia-local.git ~/dfdx047
cd ~/dfdx047
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build -j
```

## 2. Atualização rápida no Mac mini M4
```bash
cd ~/dfdx047 && git pull --ff-only && cmake --build build -j
```

## 3. Conectar o Mac ao PC CachyOS (LAN)
No **DFDX047** do Mac, abra **Configurações → Geral → Conexão**:
- Marque **Usar servidor remoto**
- **Host / URL:** `192.168.1.76` | **Porta:** `8080`
- **URL do Hub (PC/Mac):** `http://192.168.1.76:8079`
- **Token do Hub:** copie o valor exibido no PC com `cat "/mnt/jogos/IA Local/configs/hub_token"` (nunca versionado no Git).

## 4. Espelho de Scripts Operacionais (`ops/`)
Os scripts em `ops/` espelham os scripts limpos em `"/mnt/jogos/IA Local/scripts/"`, `"/mnt/jogos/IA Local/sfx/server/"` e `"/mnt/jogos/IA Local/voz/"` (sem segredos, sem pesos, sem caches):
- `ia-qwen4`, `ia-glimmer`, `ia-img`, `ia-video`, `ia-music`, `ia-sfx`, `sfx_api.py`, `ia-voz`, `voz_server.py`, `ia-stop`, `ia-update-all`, `dfdx047_hub.py`, `dfdx047-hub.service.template`.
- Portas LAN (UFW `192.168.1.0/24`): Hub `8079`, Qwen4/Glimmer `8080`, Imagem/Vídeo `8081`, Música `8001`, Efeitos SFX `8002`, Voz Qwen3-TTS `8003`.
