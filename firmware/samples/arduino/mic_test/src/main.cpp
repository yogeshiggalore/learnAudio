#include <Arduino.h>
#include <driver/i2s.h>
#include <math.h>

// --- Mic (INMP441) on I2S_NUM_0 ---
#define MIC_BCLK  2   // D1 (GPIO2)
#define MIC_WS    3   // D2 (GPIO3)
#define MIC_DIN   4   // D3 (GPIO4)

// --- DAC (PCM5102A) on I2S_NUM_1 ---
#define DAC_BCLK  8   // D7 (GPIO8)
#define DAC_WS    7   // D6 (GPIO7)
#define DAC_DOUT  5   // D4 (GPIO5)
#define DAC_MCK   6   // D5 (GPIO6)

#define SAMPLE_RATE 16000
#define BUFFER_LEN 512

int16_t rxBuffer[BUFFER_LEN];
int16_t toneBuffer[BUFFER_LEN];

// Generate 440Hz sine wave test tone
void fillToneBuffer(int16_t* buf, int len, float freq, int sampleRate, int& phase) {
  for (int i = 0; i < len; i += 2) {
    int16_t sample = (int16_t)(8000.0 * sin(2.0 * M_PI * freq * phase / sampleRate));
    buf[i] = sample;      // Left
    buf[i + 1] = sample;  // Right
    phase++;
  }
}

void setup() {
  Serial.begin(115200);
  delay(3000);

  Serial.println("\r\n=== PCM5102A + INMP441 Diagnostic ===");
  Serial.println("Wiring:");
  Serial.println("  Mic  (I2S0): BCLK=D1(2), WS=D2(3), SD=D3(4)");
  Serial.println("  DAC  (I2S1): BCLK=D7(8), WS=D6(7), DIN=D4(5), MCK=D5(6)");
  Serial.println();
  Serial.println("PCM5102A checklist:");
  Serial.println("  XSMT -> 3.3V  (LOW = muted!)");
  Serial.println("  FMT  -> GND   (I2S format)");
  Serial.println("  SCK  -> GND   (internal clock)");
  Serial.println();

  // ---- I2S_NUM_0: Mic RX ----
  i2s_config_t mic_cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = BUFFER_LEN,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };

  i2s_pin_config_t mic_pins = {
    .mck_io_num = I2S_PIN_NO_CHANGE,
    .bck_io_num = MIC_BCLK,
    .ws_io_num = MIC_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = MIC_DIN
  };

  esp_err_t err = i2s_driver_install(I2S_NUM_0, &mic_cfg, 0, NULL);
  Serial.printf("Mic install: %s\r\n", err == ESP_OK ? "OK" : "FAIL");
  i2s_set_pin(I2S_NUM_0, &mic_pins);
  i2s_zero_dma_buffer(I2S_NUM_0);

  // ---- I2S_NUM_1: DAC TX ----
  // Try WITHOUT APLL and MCK first
  i2s_config_t dac_cfg = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
    .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = BUFFER_LEN,
    .use_apll = false,
    .tx_desc_auto_clear = true,
    .fixed_mclk = 0
  };

  i2s_pin_config_t dac_pins = {
    .mck_io_num = I2S_PIN_NO_CHANGE,  // Try without MCK first
    .bck_io_num = DAC_BCLK,
    .ws_io_num = DAC_WS,
    .data_out_num = DAC_DOUT,
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  err = i2s_driver_install(I2S_NUM_1, &dac_cfg, 0, NULL);
  Serial.printf("DAC install: %s\r\n", err == ESP_OK ? "OK" : "FAIL");
  if (err != ESP_OK) {
    Serial.println("!! I2S_NUM_1 failed - your board may only have 1 I2S port.");
    Serial.println("!! If ESP32-C3, try sharing one I2S bus for both.");
    return;
  }
  i2s_set_pin(I2S_NUM_1, &dac_pins);
  i2s_zero_dma_buffer(I2S_NUM_1);

  // === PHASE 1: Play test tone for 5 seconds ===
  Serial.println("\r\n>>> PHASE 1: Playing 440Hz test tone for 5s...");
  Serial.println(">>> If you hear a tone, DAC is working!");
  Serial.println(">>> If SILENT, check: XSMT pin, wiring, speaker/headphones\r\n");

  int phase = 0;
  uint32_t start = millis();
  while (millis() - start < 5000) {
    size_t written = 0;
    fillToneBuffer(toneBuffer, BUFFER_LEN, 440.0, SAMPLE_RATE, phase);
    i2s_write(I2S_NUM_1, toneBuffer, sizeof(toneBuffer), &written, portMAX_DELAY);
  }

  Serial.println(">>> PHASE 2: Mic passthrough - speak to hear yourself\r\n");
  Serial.println("CH  |   AVG   |   MIN   |   MAX   |  RMS    | LEVEL");
  Serial.println("----|---------|---------|---------|---------|--------------------");
}

void printBar(int value, int maxValue) {
  int bars = map(constrain(value, 0, maxValue), 0, maxValue, 0, 20);
  Serial.print("[");
  for (int i = 0; i < 20; i++) {
    if (i < bars) {
      if (i < 10) Serial.print("=");
      else if (i < 15) Serial.print("+");
      else Serial.print("!");
    } else {
      Serial.print(" ");
    }
  }
  Serial.println("]");
}

void loop() {
  size_t bytesRead = 0, bytesWritten = 0;

  esp_err_t err = i2s_read(I2S_NUM_0, rxBuffer, sizeof(rxBuffer), &bytesRead, portMAX_DELAY);
  if (err != ESP_OK) {
    Serial.printf("Read error: %d\r\n", err);
    delay(100);
    return;
  }

  // Passthrough to DAC
  i2s_write(I2S_NUM_1, rxBuffer, bytesRead, &bytesWritten, portMAX_DELAY);

  int numSamples = bytesRead / sizeof(int16_t);
  int numPerChannel = numSamples / 2;

  int32_t sumL = 0, sumR = 0;
  int64_t sumSqL = 0, sumSqR = 0;
  int16_t minL = 32767, maxL = -32768;
  int16_t minR = 32767, maxR = -32768;

  for (int i = 0; i < numSamples; i += 2) {
    int16_t left = rxBuffer[i];
    int16_t right = rxBuffer[i + 1];
    sumL += left;
    sumSqL += (int32_t)left * left;
    if (left < minL) minL = left;
    if (left > maxL) maxL = left;
    sumR += right;
    sumSqR += (int32_t)right * right;
    if (right < minR) minR = right;
    if (right > maxR) maxR = right;
  }

  int avgL = sumL / numPerChannel;
  int avgR = sumR / numPerChannel;
  int rmsL = sqrt(sumSqL / numPerChannel);
  int rmsR = sqrt(sumSqR / numPerChannel);

  static uint32_t lastPrint = 0;
  if (millis() - lastPrint > 200) {
    lastPrint = millis();
    Serial.printf("L   | %7d | %7d | %7d | %7d |", avgL, minL, maxL, rmsL);
    printBar(rmsL, 5000);
    Serial.printf("R   | %7d | %7d | %7d | %7d |", avgR, minR, maxR, rmsR);
    printBar(rmsR, 5000);
    Serial.println("----|---------|---------|---------|---------|--------------------");
  }
}