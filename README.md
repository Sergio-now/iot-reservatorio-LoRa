# 📡 Sistema IoT LoRa para Monitoramento de Nível e Volume em Reservatórios

[![Heltec ESP32](https://img.shields.io/badge/Hardware-Heltec%20WiFi%20LoRa%2032%20V2-blue?logo=espressif&logoColor=white)](https://heltec.org/)
[![LoRa 915MHz](https://img.shields.io/badge/RF-LoRa%20US915%20(903.9%20MHz)-00A86B)](#)
[![Raspberry Pi 3B](https://img.shields.io/badge/Gateway-Raspberry%20Pi%203B%20%2B%20LR1302-C51A4A?logo=raspberrypi&logoColor=white)](https://www.raspberrypi.com/)
[![Docker](https://img.shields.io/badge/Container-Docker%20%26%20Compose-2496ED?logo=docker&logoColor=white)](https://www.docker.com/)
[![Node-RED](https://img.shields.io/badge/ETL-Node--RED-8F0000?logo=node-red&logoColor=white)](https://nodered.org/)
[![InfluxDB](https://img.shields.io/badge/Database-InfluxDB%20v2.7-22ADF6?logo=influxdb&logoColor=white)](https://www.influxdata.com/)
[![Grafana](https://img.shields.io/badge/Dashboard-Grafana%20v10.4-F46800?logo=grafana&logoColor=white)](https://grafana.com/)
[![Status](https://img.shields.io/badge/Status-Validado%20em%20Campo-success)](#)

Este projeto implementa uma pipeline completa de telemetria e processamento de dados IoT de **longo alcance via LoRa (903.9 MHz / US915)** para medição contínua de **distância (nível de água)** e **cálculo volumétrico** em reservatórios.

A solução substitui o enlace Wi-Fi/MQTT do projeto original ([iot-reservatorio](https://github.com/Sergio-now/iot-reservatorio)) por comunicação **LoRa ponto-a-gateway**: um nó **Heltec WiFi LoRa 32 V2** com sensor ultrassônico **SR04M-2** aplica filtragem digital por **Média Aparada** e transmite pacotes JSON compactos até um concentrador **LR1302-SPI-US915** acoplado a um **Raspberry Pi 3 Model B**. No gateway, o `lora_pkt_fwd` encaminha quadros UDP Semtech diretamente ao **Node-RED** (dispensando broker MQTT para preservar a RAM de 1 GB), persistindo medições e métricas de RF (`rssi_dbm` e `snr_db`) no **InfluxDB v2.7** para visualização em tempo real no **Grafana**.

---

## 📑 Sumário

- [🏛️ Arquitetura do Sistema](#-arquitetura-do-sistema)
- [🔄 Comparativo com o iot-reservatorio](#-comparativo-com-o-iot-reservatorio)
- [🧰 Tecnologias Utilizadas](#-tecnologias-utilizadas)
- [⚡ Engenharia de Hardware e Firmware](#-engenharia-de-hardware-e-firmware)
- [📶 Gateway LoRa (LR1302-SPI-US915)](#-gateway-lora-lr1302-spi-us915)
- [📁 Estrutura de Diretórios](#-estrutura-de-diretórios)
- [🌐 Portas e Serviços da Infraestrutura](#-portas-e-serviços-da-infraestrutura)
- [🚀 Como Executar o Projeto Passo a Passo](#-como-executar-o-projeto-passo-a-passo)
- [💻 Gerenciamento do Ambiente](#-gerenciamento-do-ambiente)
- [🩺 Solução de Problemas](#-solução-de-problemas)
- [👨‍💻 Autoria e Agradecimentos](#-autoria-e-agradecimentos)

---

## 🏛️ Arquitetura do Sistema

```mermaid
flowchart LR
    subgraph Edge ["Nó Sensor (Borda)"]
        S["Sensor SR04M-2"] -->|"UART Serial 9600"| E["Heltec WiFi LoRa 32 V2"]
        E -->|"Média Aparada + Calibração"| E
    end

    subgraph Pi ["Raspberry Pi 3B (Gateway-LoRa)"]
        E -->|"LoRa 903.9 MHz SF7"| HAT["HAT LR1302-SPI + lora_pkt_fwd"]
        HAT -->|"UDP Semtech :1700"| NR["Node-RED :1880"]
        NR -->|"InfluxDB v2 Write"| DB[("InfluxDB v2.7 :8086")]
        DB -->|"Flux Query"| G["Grafana 10.4.2 :3000"]
    end

    classDef hardware fill:#1E293B,stroke:#38BDF8,stroke-width:2px,color:#fff;
    classDef container fill:#0F172A,stroke:#A855F7,stroke-width:2px,color:#fff;
    class S,E,HAT hardware;
    class NR,DB,G container;
```

### Papel de Cada Componente

| Camada | Tecnologia | Função Principal |
| :--- | :--- | :--- |
| **Aquisição / Borda** | Heltec WiFi LoRa 32 V2 + SR04M-2 | Leitura UART (9600 baud), validação de checksum, média aparada, cálculo volumétrico e transmissão LoRa SX1276 em 903.9 MHz. |
| **Concentrador RF** | HAT LR1302-SPI-US915 (`sx1302_hal`) | Demodulação LoRa multi-canal no Raspberry Pi e empacotamento no protocolo Semtech GWMP (`PUSH_DATA` UDP `127.0.0.1:1700`). |
| **ETL / Ingestão** | Node-RED (Docker `:1880` / `:1700/udp`) | Recepção UDP direta, remoção do cabeçalho de 12 bytes, decodificação Base64 → JSON, extração de `rssi_dbm`/`snr_db` e gravação no InfluxDB. |
| **Armazenamento Temporal** | InfluxDB v2.7 (Docker `:8086`) | Banco de séries temporais com inicialização automatizada (`DOCKER_INFLUXDB_INIT_*`) e armazenamento de nível, volume e qualidade de sinal RF. |
| **Visualização Analítica** | Grafana 10.4.2 (Docker `:3000`) | Dashboards provisionados automaticamente usando `v.defaultBucket` e consultas Flux. |

---

## 🔄 Comparativo com o `iot-reservatorio`

Este repositório evolui a arquitetura do projeto original [iot-reservatorio](https://github.com/Sergio-now/iot-reservatorio) para operação remota via rádio LoRa em hardware embarcado restrito:

| Aspecto | Projeto Original (`iot-reservatorio`) | Esta Versão (`iot-reservatorio-LoRa`) |
| :--- | :--- | :--- |
| **Enlace de Comunicação** | Wi-Fi + MQTT (`TCP :1883`) | LoRa US915 (`903.9 MHz`, `SF7`, `BW 125 kHz`, `CR 4/5`) |
| **Broker de Mensagens** | HiveMQ CE (Java) | **Sem broker** — recepção UDP direta no Node-RED (economia crítica no Pi de 1 GB RAM) |
| **Host da Stack** | Desktop / Servidor local | Raspberry Pi 3 Model B (ARM64, 1 GB RAM + Swap em disco/zram) |
| **Token do InfluxDB** | Gerado e colado manualmente na UI | Provisionado no primeiro start (`DOCKER_INFLUXDB_INIT_ADMIN_TOKEN`) e injetado via `scripts/deploy_flow.py` |
| **Firmware ESP32** | Arquivo avulso `main.cpp` | Projeto **PlatformIO** completo (`firmware_esp/platformio.ini` + `src/main.cpp`) |
| **Métricas de RF** | Não aplicável | `rssi_dbm` e `snr_db` extraídos do gateway e gravados junto com a telemetria |
| **LWT / Status MQTT** | Tópico `sensores/nivel_agua/status` | Não aplicável (rádio unidirecional uplink; falhas de sensor logadas na serial local) |

---

## 🧰 Tecnologias Utilizadas

* **Borda & RF:** ESP32 (Heltec WiFi LoRa 32 V2 / SX1276), biblioteca `sandeepmistry/LoRa@^0.8.0`, sensor ultrassônico à prova d'água **JSN-SR04T / SR04M-2**, PlatformIO.
* **Gateway Host:** Raspberry Pi OS Lite 64-bit (`Debian 13 trixie`), concentrador **LR1302-SPI-US915**, driver oficial `Lora-net/sx1302_hal` (`v2.1.0`), `pinctrl` para controle de reset via GPIO, `systemd`.
* **Stack Docker:** Docker & Docker Compose, **Node-RED**, **InfluxDB 2.7**, **Grafana 10.4.2**.
* **Automação:** Scripts Python 3 utilizando apenas a biblioteca padrão (`scripts/deploy_flow.py` e `scripts/test_semtech_udp.py`).

---

## ⚡ Engenharia de Hardware e Firmware

### Esquema de Pinagem (Heltec WiFi LoRa 32 V2 ⇄ SR04M-2)

O sensor opera no modo de saída serial automática (UART 9600 baud, 8N1), enviando quadros de 4 bytes: `0xFF`, `Data_H`, `Data_L` e `Checksum`.

| Pino no Sensor SR04M-2 | Pino na Heltec V2 | Função / Observação |
| :--- | :--- | :--- |
| **TX** | `GPIO 13` (UART1 RX) | Recepção de dados seriais pelo ESP32 |
| **RX** | `GPIO 17` (UART1 TX) | Linha de comando/trigger serial |
| **VCC** | `3V3` *(recomendado)* ou `5V` | O SR04M-2 opera de 3.0–5.5 V; `3V3` mantém o sinal TX seguro nos GPIOs do ESP32 |
| **GND** | `GND` | Referência comum de terra |

> ⚠️ **Pinos reservados na Heltec V2 (não conectar nada externo):** LoRa SX1276 (`GPIO 5, 14, 18, 19, 26, 27`) e display OLED (`GPIO 4, 15, 16`).  
> ⚠️ **Segurança de RF:** Sempre conecte a antena de **915 MHz** antes de energizar o Heltec V2 ou o HAT LR1302.

### Filtro de Zona Cega e Algoritmo de Média Aparada

1. **Filtro de faixa:** O firmware em `firmware_esp/src/main.cpp` descarta leituras fora da zona configurada ($< 20.0\text{ cm}$ ou $> 155.0\text{ cm}$). *(Ajuste os limites conforme a profundidade do seu reservatório real.)*
2. **Validação por Checksum:** Apenas quadros onde $\text{CS} = \text{Buffer}[0] + \text{Buffer}[1] + \text{Buffer}[2]$ são aceitos.
3. **Média Aparada (Trimmed Mean):** Sobre uma janela circular de $N = 15$ leituras, o vetor é ordenado e os **3 menores** e **3 maiores** valores são descartados:
   $$\text{Distância}_{\text{filtrada}} = \frac{1}{9} \sum_{i=3}^{11} \text{AmostrasOrdenadas}[i]$$

### Curva de Calibração Volumétrica

$$\text{VolumeReal (mL)} = \frac{\text{Distância (cm)} - 47.201}{-0.02074}$$

> ℹ️ Para distâncias maiores que $47.2\text{ cm}$, a equação produz valor negativo, sendo limitada a $0\text{ mL}$ pelo firmware.

### Parâmetros de Rádio LoRa e Payload

| Parâmetro | Valor Configurado | Motivo do Alinhamento |
| :--- | :--- | :--- |
| **Frequência** | `903.9 MHz` (`903900000 Hz`) | Canal 0 US915 (`radio_0.freq` + `chan_multiSF_0.if`) |
| **Spreading Factor / BW / CR** | `SF7` \| `125 kHz` \| `4/5` | Equilíbrio entre alcance, taxa de bits e baixo *airtime* |
| **Preâmbulo / Header** | `8` símbolos \| `Explicit Header` | Compatível com `chan_multiSF_0` do SX1302 |
| **Sync Word** | `0x34` | Obrigatório porque `lorawan_public: true` no gateway |
| **CRC** | Habilitado (`LoRa.enableCrc()`) | Obrigatório porque `forward_crc_valid: true` descarta pacotes sem CRC |
| **Potência / Intervalo** | `14 dBm` (bancada; até `20 dBm` em campo) \| `5 s` | Evita saturação do receptor em testes próximos |

**Payload transmitido pelo ar (JSON UTF-8 compacto):**
```json
{"distancia_cm":35.2,"volume_ml":580.0}
```

---

## 📶 Gateway LoRa (`LR1302-SPI-US915`)

- **Cálculo exato do Canal 0 (`gateway/global_conf.json`):** `radio_0.freq` (`904300000 Hz`) + `chan_multiSF_0.if` (`-400000 Hz`) = **`903900000 Hz` (`903.9 MHz`)**.
- **Barramentos obrigatórios:** SPI (`/dev/spidev0.0`) para comunicação com o concentrador e **I2C (`/dev/i2c-1`)** obrigatório porque o `sx1302_hal` abre o barramento na partida para inicializar o sensor de temperatura STTS751 no endereço `0x39`.
- **Reset via `pinctrl`:** Kernels recentes do Raspberry Pi OS 64-bit não expõem `/sys/class/gpio` de forma legada; `gateway/reset_lgw.sh` controla `SX1302_RESET_PIN=17`, `SX1302_POWER_EN_PIN=18` e `SX1261_RESET_PIN=5` via `/usr/bin/pinctrl`.
- **Protocolo Semtech GWMP (`UDP :1700`):** O `lora_pkt_fwd` envia pacotes `PUSH_DATA` compostos por **12 bytes de cabeçalho binário** (`[versão][token(2)][0x00][gateway EUI(8)]`) seguidos por um JSON contendo `rxpk[0].data` (em Base64), `rxpk[0].rssi` e `rxpk[0].lsnr`.
- **Gravação no InfluxDB (`Decodificar LoRa`):** O fluxo em `nodered/flows.json` ignora keep-alives (`<= 12` bytes ou `buf[3] != 0x00`), decodifica o JSON Base64 e grava no measurement `nivel_agua` (tag `dispositivo="node"`) os campos `distancia_cm`, `volume_ml`, `rssi_dbm` e `snr_db`.

---

## 📁 Estrutura de Diretórios

```text
iot-reservatorio-LoRa/
├── README.md                                  # Documentação principal do projeto
├── .gitignore                                 # Protege .env, .pio/, .vscode/ e temporários
├── .gitattributes                             # Garante finais de linha LF nos scripts do Pi
├── env.example                                # Modelo de variáveis de ambiente
├── docker-compose.yml                         # Stack enxuta (Node-RED, InfluxDB 2.7, Grafana 10.4.2)
├── nodered/
│   └── flows.json                             # Fluxo UDP :1700 -> Decodificar LoRa -> InfluxDB
├── grafana_config/
│   └── provisioning/
│       ├── datasources/
│       │   └── datasource.yaml                # Datasource InfluxDB v2 Flux (uid: P951FEA4DE68E13C5)
│       └── dashboards/
│           ├── dashboards.yaml                # Provedor automático de dashboards
│           └── Monitorament_de_nivel.json     # Painel Grafana usando v.defaultBucket
├── gateway/
│   ├── reset_lgw.sh                           # Script de reset do HAT LR1302 via pinctrl (GPIO 17/18/5)
│   ├── global_conf.json                       # Configuração US915 SPI (Canal 0 = 903.9 MHz -> 127.0.0.1:1700)
│   └── lora-gateway.service                   # Unit systemd do packet forwarder
├── firmware_esp/
│   ├── platformio.ini                         # Projeto PlatformIO para Heltec WiFi LoRa 32 V2
│   └── src/
│       └── main.cpp                           # Firmware LoRa SX1276 + SR04M-2 + Média Aparada
├── scripts/
│   ├── deploy_flow.py                         # Implanta nodered/flows.json injetando o token do .env
│   └── test_semtech_udp.py                    # Envia pacote UDP Semtech sintético para teste ponta a ponta
└── docs/
    ├── DEPLOY_RASPBERRY_PI.md                 # Guia completo das Fases 1 a 4 no Raspberry Pi 3B
    └── TROUBLESHOOTING.md                     # Diagnóstico rápido de erros de hardware e stack
```

---

## 🌐 Portas e Serviços da Infraestrutura

| Serviço | Porta / Protocolo | Função | URL na Rede Local |
| :--- | :---: | :--- | :--- |
| **lora_pkt_fwd → Node-RED** | `1700/udp` | Entrada de pacotes Semtech GWMP | `udp://127.0.0.1:1700` |
| **Node-RED** | `1880/tcp` | Editor de fluxos e Admin API | `http://Gateway-LoRa.local:1880` |
| **InfluxDB v2.7** | `8086/tcp` | Painel web e API Flux/Write | `http://Gateway-LoRa.local:8086` |
| **Grafana 10.4.2** | `3000/tcp` | Dashboards de monitoramento | `http://Gateway-LoRa.local:3000` |

---

## 🚀 Como Executar o Projeto Passo a Passo

### Pré-requisitos

* **Raspberry Pi 3 Model B** com Raspberry Pi OS Lite 64-bit, HAT **LR1302-SPI-US915** e antena 915 MHz rosqueada.
* **Heltec WiFi LoRa 32 V2** com antena 915 MHz conectada + sensor **SR04M-2**.
* **VS Code + PlatformIO** no PC de desenvolvimento para compilar e gravar o firmware.

### Passos de Implantação

1. **Preparar o Raspberry Pi e o serviço do concentrador LoRa (Fases 1 e 2):**
   Siga o guia detalhado em [docs/DEPLOY_RASPBERRY_PI.md](docs/DEPLOY_RASPBERRY_PI.md) para habilitar SPI/I2C, configurar Swap de 1 GB, instalar Docker, compilar `sx1302_hal` e ativar `gateway/lora-gateway.service`.
2. **Clonar este repositório no Raspberry Pi:**
   ```bash
   git clone https://github.com/Sergio-now/iot-reservatorio-LoRa.git
   cd iot-reservatorio-LoRa
   ```
3. **Configurar o `.env` com um token forte antes de subir os contêineres:**
   ```bash
   cp env.example .env
   python3 -c "import secrets; print(secrets.token_urlsafe(48))"
   nano .env
   chmod 600 .env
   ```
4. **Subir a stack Docker:**
   ```bash
   docker compose up -d
   ```
5. **Instalar o plugin InfluxDB no Node-RED e implantar o fluxo:**
   ```bash
   docker exec -w /data nodered npm install --no-audit --no-fund node-red-contrib-influxdb
   docker restart nodered
   # Aguarde ~15s o Node-RED subir e execute:
   python3 scripts/deploy_flow.py
   ```
6. **Validar a pipeline com um pacote UDP sintético (antes mesmo de ligar o Heltec):**
   ```bash
   python3 scripts/test_semtech_udp.py --distancia 35.2 --volume 580.0
   ```
7. **Conferir no Grafana:**
   Acesse `http://Gateway-LoRa.local:3000`, faça login com `GRAFANA_USER` / `GRAFANA_PASSWORD` e abra o dashboard **Monitoramento de Reservatório**.
8. **Gravar o firmware no Heltec V2 (no PC com VS Code + PlatformIO):**
   * Confirme a antena 915 MHz conectada antes de plugar o cabo USB.
   * Abra a pasta `firmware_esp/` no VS Code, clique em **Build** (`✓`), depois em **Upload** (`→`) e abra o **Serial Monitor** (`115200 baud`).
   * *Dicas:* Se travar em `Connecting...`, segure o botão **`PRG`** da placa até iniciar a gravação; se a porta COM não aparecer no Windows, verifique o cabo de dados e o driver USB-Serial **CP210x**.
9. **Validar a recepção RF real no Raspberry Pi:**
   ```bash
   journalctl -u lora-gateway -f
   ```

---

## 💻 Gerenciamento do Ambiente

```bash
# Status e logs dos contêineres
docker compose ps
docker compose logs -f nodered influxdb grafana

# Reiniciar ou derrubar a stack (preservando volumes)
docker compose restart grafana
docker compose down

# Serviço do concentrador LoRa no host
sudo systemctl status lora-gateway.service
journalctl -u lora-gateway -f

# Monitorar RAM e Swap no Raspberry Pi 3B
free -h
```

---

## 🩺 Solução de Problemas

| Sintoma | Causa provável | Ação rápida |
| :--- | :--- | :--- |
| `failed to open I2C for temperature sensor on port 0x39` | I2C desativado no Pi | Habilite com `sudo raspi-config nonint do_i2c 0` |
| `Failed to set SX1250_0 in STANDBY_RC mode` | Pino de reset errado | Use `SX1302_RESET_PIN=17` no `gateway/reset_lgw.sh` |
| Node-RED não grava no InfluxDB | Token ausente ou plugin não instalado | Instale `node-red-contrib-influxdb` e rode `python3 scripts/deploy_flow.py` |
| `docker stats` mostra `0B / 0B` | Kernel usa `cgroup_disable=memory` | Monitore memória com `free -h` e `cat /proc/swaps` |

Consulte a lista completa em [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md).

---

## 👨‍💻 Autoria e Agradecimentos

* **Autor:** Sergio Azevedo ([@Sergio-now](https://github.com/Sergio-now))
* **Orientador:** Ailton Luiz Dias Siqueira Junior ([@ailtonljr](https://github.com/ailtonljr))
* **Projeto de Pesquisa / PIBIC / CNPq**
