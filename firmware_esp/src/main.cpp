#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>
#include <HardwareSerial.h>

// --- Pinagem LoRa SX1276 (Heltec WiFi LoRa 32 V2) ---
constexpr int LORA_SCK  = 5;
constexpr int LORA_MISO = 19;
constexpr int LORA_MOSI = 27;
constexpr int LORA_SS   = 18;
constexpr int LORA_RST  = 14;
constexpr int LORA_DIO0 = 26;

// --- Parâmetros de Rádio LoRa (Alinhados ao Canal 0 do global_conf.json US915) ---
constexpr long LORA_FREQ_HZ       = 903900000L; // 903.9 MHz (radio_0 904.3 MHz + IF -400 kHz)
constexpr int  LORA_SF            = 7;          // Spreading Factor 7
constexpr long LORA_BW_HZ         = 125000L;    // Bandwidth 125 kHz
constexpr int  LORA_CR_DENOM      = 5;          // Coding Rate 4/5
constexpr int  LORA_PREAMBLE_LEN  = 8;          // 8 símbolos
constexpr int  LORA_SYNC_WORD     = 0x34;       // Obrigatório: lorawan_public = true no gateway
constexpr int  LORA_TX_POWER_DBM  = 14;         // 14 dBm para bancada (até 20 dBm em campo)

// --- Intervalo de transmissão LoRa ---
constexpr unsigned long TX_INTERVAL_MS = 5000;

// --- Pinagem UART para o Sensor Ultrassônico (JSN-SR04T / SR04M-2) ---
HardwareSerial SensorSerial(1);
constexpr int RX_PIN = 13; // Conectar ao pino TX do sensor
constexpr int TX_PIN = 17; // Conectar ao pino RX do sensor

// --- Parâmetros de Filtro e Buffer Circular ---
constexpr int numReadings = 15;
float readings[numReadings];
int readIndex = 0;
bool primed = false;

unsigned char buffer_RTT[4] = {0};
unsigned char CS = 0;

unsigned long lastTx = 0;
unsigned long lastValidFrame = 0;
unsigned long lastSensorWarn = 0;
unsigned long txCounter = 0;

void initLoRa() {
  SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_SS);
  LoRa.setSPI(SPI);
  LoRa.setPins(LORA_SS, LORA_RST, LORA_DIO0);

  Serial.printf("Inicializando rádio LoRa SX1276 em %.1f MHz...\n", LORA_FREQ_HZ / 1e6);
  while (!LoRa.begin(LORA_FREQ_HZ)) {
    Serial.println("ERRO: Falha ao inicializar SX1276. Tentando novamente em 2s...");
    delay(2000);
  }

  LoRa.setSpreadingFactor(LORA_SF);
  LoRa.setSignalBandwidth(LORA_BW_HZ);
  LoRa.setCodingRate4(LORA_CR_DENOM);
  LoRa.setPreambleLength(LORA_PREAMBLE_LEN);
  LoRa.setSyncWord(LORA_SYNC_WORD);
  LoRa.enableCrc();        // Obrigatório: lora_pkt_fwd só encaminha pacotes com CRC válido
  LoRa.disableInvertIQ();  // Uplink padrão (não invertido)
  LoRa.setTxPower(LORA_TX_POWER_DBM, PA_OUTPUT_PA_BOOST_PIN);

  Serial.println("LoRa pronto! (903.9 MHz | SF7 | BW 125 kHz | CR 4/5 | SW 0x34 | CRC ON)");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Monitoramento Remoto de Reservatório — Nó LoRa (Heltec V2) ===");

  SensorSerial.begin(9600, SERIAL_8N1, RX_PIN, TX_PIN);
  initLoRa();
  lastValidFrame = millis();
}

void loop() {
  // Alerta local em caso de falha silenciosa do sensor (cabo solto ou erro no SR04M-2)
  if (millis() - lastValidFrame > 10000 && millis() - lastSensorWarn >= 5000) {
    lastSensorWarn = millis();
    Serial.println("AVISO: Sem leitura válida do SR04M-2 há >10s (verifique RX=13/TX=17 ou faixa 20-155 cm).");
  }

  if (SensorSerial.available() >= 4) {
    if (SensorSerial.read() == 0xFF) {
      buffer_RTT[0] = 0xFF;
      for (int i = 1; i < 4; i++) buffer_RTT[i] = SensorSerial.read();

      CS = buffer_RTT[0] + buffer_RTT[1] + buffer_RTT[2];
      if (buffer_RTT[3] == CS) {
        float rawDistance = ((buffer_RTT[1] << 8) + buffer_RTT[2]) / 10.0f;

        // Depuração local
        Serial.printf("Raw: %.1f cm\n", rawDistance);

        // Filtro de segurança (Zona Cega e Ruído fora da faixa linear)
        if (rawDistance < 20.0f || rawDistance > 155.0f) return;

        lastValidFrame = millis();

        if (!primed) {
          for (int i = 0; i < numReadings; i++) readings[i] = rawDistance;
          primed = true;
        }

        readings[readIndex] = rawDistance;
        readIndex = (readIndex + 1) % numReadings;

        float tempReadings[numReadings];
        for (int i = 0; i < numReadings; i++) tempReadings[i] = readings[i];

        // Ordenação das leituras para aplicação da Média Aparada
        for (int i = 0; i < numReadings - 1; i++) {
          for (int j = i + 1; j < numReadings; j++) {
            if (tempReadings[i] > tempReadings[j]) {
              float swap = tempReadings[i];
              tempReadings[i] = tempReadings[j];
              tempReadings[j] = swap;
            }
          }
        }

        // Descarte dos 3 menores e 3 maiores valores (corte de caudas)
        float soma = 0.0f;
        for (int i = 3; i < numReadings - 3; i++) soma += tempReadings[i];
        float mediaAparada_cm = soma / (numReadings - 6);

        // Conversão com a curva de calibração volumétrica
        float volumeReal_mL = (mediaAparada_cm - 47.201f) / -0.02074f;
        if (volumeReal_mL < 0.0f) volumeReal_mL = 0.0f;

        if (millis() - lastTx >= TX_INTERVAL_MS) {
          lastTx = millis();
          txCounter++;

          char payload[96];
          snprintf(payload, sizeof(payload),
                   "{\"distancia_cm\":%.1f,\"volume_ml\":%.1f}",
                   mediaAparada_cm, volumeReal_mL);

          LoRa.beginPacket(false); // Explicit header (compatível com canal multi-SF do SX1302)
          LoRa.print(payload);
          LoRa.endPacket(false);   // Transmissão síncrona

          Serial.printf("[LoRa TX #%lu] Distância: %.1f cm | Volume: %.1f mL | Payload: %s\n",
                        txCounter, mediaAparada_cm, volumeReal_mL, payload);
        }
      }
    }
  }
}
