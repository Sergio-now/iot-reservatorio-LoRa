# Guia de Deploy no Raspberry Pi 3 Model B (`Gateway-LoRa`)

Este guia descreve as 4 fases validadas em campo no **Raspberry Pi 3 Model B Rev 1.2** rodando **Raspberry Pi OS Lite 64-bit (Debian 13 Trixie)** com o HAT concentrador **LR1302-SPI-US915**.

> ⚠️ **Restrição crítica de hardware (1 GB de RAM):** O Raspberry Pi 3B possui ~904 MiB de RAM útil. **Não** instale o broker HiveMQ CE (Java) nem serviços pesados. O kernel padrão traz `cgroup_disable=memory`, então `docker stats` exibe `0B / 0B` — monitore sempre com `free -h` e `cat /proc/swaps`.

---

## Fase 1 — Sistema Base, SPI, I2C, Swap e Docker

1. Atualize os pacotes e instale as ferramentas de compilação:
   ```bash
   sudo apt-get update && sudo apt-get upgrade -y
   sudo apt-get install -y git build-essential
   ```
2. Habilite os barramentos **SPI** e **I2C** (o I2C é obrigatório para o `sx1302_hal` abrir `/dev/i2c-1` e inicializar o sensor STTS751 em `0x39`):
   ```bash
   sudo raspi-config nonint do_spi 0
   sudo raspi-config nonint do_i2c 0
   ```
3. Configure um `/swapfile` persistente de **1 GB** (prioridade menor que o `/dev/zram0`) para evitar OOM ao rodar Node-RED + InfluxDB + Grafana:
   ```bash
   sudo fallocate -l 1G /swapfile
   sudo chmod 600 /swapfile
   sudo /usr/sbin/mkswap /swapfile
   sudo /usr/sbin/swapon -p 10 /swapfile
   echo '/swapfile none swap sw,pri=10 0 0' | sudo tee -a /etc/fstab
   ```
4. Instale o Docker e adicione o usuário ao grupo `docker`:
   ```bash
   curl -fsSL https://get.docker.com -o /tmp/get-docker.sh
   sudo sh /tmp/get-docker.sh
   sudo usermod -aG docker "$USER"
   sudo reboot
   ```
5. **Verificação pós-reboot:**
   ```bash
   ls -la /dev/spidev0.0 /dev/i2c-1
   free -h        # Esperado: ~904Mi RAM e ~1.9Gi Swap total
   docker ps      # Deve responder sem sudo
   ```

---

## Fase 2 — Driver `sx1302_hal` e Serviço `lora-gateway.service`

> ⚠️ Confirme que a antena LoRa de 915 MHz está conectada ao HAT LR1302 antes de iniciar o rádio.

1. Clone e compile o `sx1302_hal`:
   ```bash
   cd ~
   git clone https://github.com/Lora-net/sx1302_hal.git
   cd ~/sx1302_hal
   make all -j2
   ```
2. Copie os arquivos versionados em `gateway/` deste repositório (`reset_lgw.sh` com `pinctrl` nos pinos `17/18/5` e `global_conf.json` US915):
   ```bash
   cp ~/iot-reservatorio-LoRa/gateway/reset_lgw.sh ~/sx1302_hal/packet_forwarder/reset_lgw.sh
   cp ~/iot-reservatorio-LoRa/gateway/global_conf.json ~/sx1302_hal/packet_forwarder/global_conf.json
   chmod +x ~/sx1302_hal/packet_forwarder/reset_lgw.sh
   ```
3. Faça um teste rápido em terminal:
   ```bash
   cd ~/sx1302_hal/packet_forwarder
   timeout -s INT 25 ./lora_pkt_fwd -c global_conf.json
   ```
   **Saída esperada:**
   ```text
   Note: chip version is 0x10 (v1.0)
   INFO: found temperature sensor on port 0x39
   INFO: [main] concentrator started, packet can now be received
   ```
4. Instale e ative o serviço systemd *(o arquivo `gateway/lora-gateway.service` assume usuário `sergio` e caminhos em `/home/sergio`; edite o unit caso use outro usuário)*:
   ```bash
   sudo cp ~/iot-reservatorio-LoRa/gateway/lora-gateway.service /etc/systemd/system/lora-gateway.service
   sudo systemctl daemon-reload
   sudo systemctl enable --now lora-gateway.service
   systemctl status lora-gateway.service
   ```

---

## Fase 3 — Subir a Stack IoT e Implantar o Fluxo

1. Configure o `.env` na raiz do repositório:
   ```bash
   cd ~/iot-reservatorio-LoRa
   cp env.example .env
   python3 -c "import secrets; print('INFLUXDB_TOKEN=' + secrets.token_urlsafe(48))"
   nano .env
   chmod 600 .env
   ```
2. Suba os contêineres e aguarde o InfluxDB e o Node-RED ficarem prontos:
   ```bash
   docker compose up -d
   docker compose ps
   ```
3. Instale a paleta do InfluxDB dentro do volume `/data` do Node-RED e reinicie o contêiner:
   ```bash
   docker exec -w /data nodered npm install --no-audit --no-fund node-red-contrib-influxdb
   docker restart nodered
   ```
4. Aguarde ~15 segundos e implante `nodered/flows.json` injetando o token automaticamente via Admin API (o Node-RED salva o segredo em `/data/flows_cred.json`):
   ```bash
   python3 scripts/deploy_flow.py
   ```
   **Saída esperada:** `Fluxo implantado com sucesso (HTTP 204).`

---

## Fase 4 — Validação Ponta a Ponta

1. Verifique portas e consumo de memória:
   ```bash
   sudo ss -ulnp | grep 1700
   free -h
   ```
2. Envie um pacote UDP Semtech simulado para o Node-RED:
   ```bash
   python3 scripts/test_semtech_udp.py --distancia 35.2 --volume 580.0
   ```
3. Confirme que os dados foram gravados no InfluxDB:
   ```bash
   TOKEN=$(grep '^INFLUXDB_TOKEN=' .env | cut -d= -f2-)
   docker exec influxdb influx query --org iot-reservatorio --token "$TOKEN" \
     'from(bucket: "Reservatorio-IOT") |> range(start: -5m) |> filter(fn: (r) => r._measurement == "nivel_agua")'
   ```
   **Saída esperada:** 4 séries (`distancia_cm`, `volume_ml`, `rssi_dbm`, `snr_db`) com tag `dispositivo="node"`.
4. Verifique no Grafana (`http://Gateway-LoRa.local:3000`) que o dashboard **Monitoramento de Reservatório** plota os pontos recebidos.
