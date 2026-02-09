#include <Arduino.h>
#include <driver/i2s.h>
#include <driver/uart.h>
#include <driver/gpio.h>
#include <math.h>

// Mic (I2S0)
#define MIC_BCLK  D1
#define MIC_WS    D2
#define MIC_SD    D3

// DAC (I2S1) - D6=GPIO43, D7=GPIO44 (UART pins, must release first)
#define SPK_DOUT  D4
#define SPK_WS    43   // D6 = GPIO43
#define SPK_BCLK  44   // D7 = GPIO44

#define SAMPLE_RATE 16000
#define BUFFER_LEN 512

int16_t rxBuffer[BUFFER_LEN];
int16_t txBuffer[BUFFER_LEN];
float phase = 0;

#define C4 262
#define D4N 294
#define E4 330
#define F4 349
#define FS4 370
#define G4 392
#define GS4 415
#define A4 440
#define AS4 466
#define B4 494
#define C5 523
#define CS5 554
#define D5N 587
#define DS5 622
#define E5 659
#define F5 698
#define FS5 740
#define G5 784
#define A5 880
#define R 0

int mario[] = {E5,E5,R,E5,R,C5,E5,R,G5,R,R,R,G4,R,R,R,
               C5,R,R,G4,R,R,E4,R,R,A4,R,B4,R,AS4,A4,R,
               G4,E5,G5,A5,R,F5,G5,R,E5,R,C5,D5N,B4,R,R};
int marioD[] = {150,150,150,150,150,150,150,150,150,150,150,150,150,150,150,150,
                150,150,150,150,150,150,150,150,150,150,150,150,150,150,150,150,
                150,150,150,150,150,150,150,150,150,150,150,150,150,150,150};
int marioLen = 47;

int bday[] = {G4,G4,A4,G4,C5,B4,R,G4,G4,A4,G4,D5N,C5,R,
              G4,G4,G5,E5,C5,B4,A4,R,F5,F5,E5,C5,D5N,C5};
int bdayD[] = {200,200,400,400,400,600,200,200,200,400,400,400,600,200,
               200,200,400,400,400,400,600,200,200,200,400,400,400,800};
int bdayLen = 28;

int twinkle[] = {C4,C4,G4,G4,A4,A4,G4,R,F4,F4,E4,E4,D4N,D4N,C4,R,
                 G4,G4,F4,F4,E4,E4,D4N,R,G4,G4,F4,F4,E4,E4,D4N,R,
                 C4,C4,G4,G4,A4,A4,G4,R,F4,F4,E4,E4,D4N,D4N,C4};
int twinkleD[] = {400,400,400,400,400,400,800,200,400,400,400,400,400,400,800,200,
                  400,400,400,400,400,400,800,200,400,400,400,400,400,400,800,200,
                  400,400,400,400,400,400,800,200,400,400,400,400,400,400,800};
int twinkleLen = 47;

int nokia[] = {E5,D5N,FS4,GS4,CS5,B4,D4N,E4,B4,A4,CS5,E4,A4};
int nokiaD[] = {150,150,300,300,150,150,300,300,150,150,300,300,600};
int nokiaLen = 13;

int tetris[] = {E5,B4,C5,D5N,C5,B4,A4,R,A4,C5,E5,D5N,C5,B4,R,C5,D5N,E5,C5,A4,A4};
int tetrisD[] = {400,200,200,400,200,200,400,100,200,200,400,200,200,600,100,200,400,400,400,400,800};
int tetrisLen = 21;

int imperial[] = {A4,A4,A4,F4,C5,A4,F4,C5,A4,R,E5,E5,E5,F5,C5,GS4,F4,C5,A4};
int imperialD[] = {500,500,500,350,150,500,350,150,1000,200,500,500,500,350,150,500,350,150,1000};
int imperialLen = 19;

void playTone(int freq, int durationMs) {
  int total = (SAMPLE_RATE * durationMs) / 1000;
  int done = 0;
  float inc = (freq > 0) ? (2.0f * PI * freq / SAMPLE_RATE) : 0;
  int16_t amp = (freq > 0) ? 12000 : 0;
  while (done < total) {
    int chunk = min((int)(BUFFER_LEN / 2), total - done);
    for (int i = 0; i < chunk; i++) {
      int16_t s = (int16_t)(amp * sinf(phase));
      txBuffer[i * 2] = s;
      txBuffer[i * 2 + 1] = s;
      phase += inc;
      if (phase >= 2.0f * PI) phase -= 2.0f * PI;
    }
    size_t bw;
    i2s_write(I2S_NUM_1, txBuffer, chunk * 4, &bw, portMAX_DELAY);
    done += chunk;
  }
}

void playSong(int* m, int* d, int len, const char* name) {
  Serial.printf("\r\n>> Playing: %s\r\n", name);
  for (int i = 0; i < len; i++) {
    playTone(m[i], d[i]);
    playTone(0, 20);
  }
}

void passthrough(int ms) {
  Serial.printf(">> Mic passthrough %ds...\r\n", ms / 1000);
  uint32_t start = millis();
  while (millis() - start < (uint32_t)ms) {
    size_t br, bw;
    i2s_read(I2S_NUM_0, rxBuffer, sizeof(rxBuffer), &br, portMAX_DELAY);
    i2s_write(I2S_NUM_1, rxBuffer, br, &bw, portMAX_DELAY);
  }
}

void setup() {
  Serial.begin(115200);
  delay(3000);
  Serial.println("\r\n=== XIAO ESP32S3: Song + Mic Test ===");

  // *** CRITICAL: Release GPIO43/44 from UART0 before I2S use ***
  if (uart_is_driver_installed(UART_NUM_0)) {
    uart_driver_delete(UART_NUM_0);
    Serial.println("UART0 released");
  }
  gpio_reset_pin((gpio_num_t)43);
  gpio_reset_pin((gpio_num_t)44);
  Serial.println("GPIO43/44 reset for I2S use");

  // ---- I2S0: Mic ----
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
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };
  i2s_pin_config_t mic_pins = {
    .mck_io_num = I2S_PIN_NO_CHANGE,
    .bck_io_num = MIC_BCLK,
    .ws_io_num = MIC_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = MIC_SD
  };
  esp_err_t err = i2s_driver_install(I2S_NUM_0, &mic_cfg, 0, NULL);
  Serial.printf("I2S0 Mic: %s (%d)\r\n", err == ESP_OK ? "OK" : "FAIL", err);
  i2s_set_pin(I2S_NUM_0, &mic_pins);

  // ---- I2S1: DAC on GPIO43/44 ----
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
    .mck_io_num = I2S_PIN_NO_CHANGE,
    .bck_io_num = SPK_BCLK,    // GPIO44
    .ws_io_num = SPK_WS,       // GPIO43
    .data_out_num = SPK_DOUT,   // D4
    .data_in_num = I2S_PIN_NO_CHANGE
  };

  Serial.println("Installing I2S1 DAC on GPIO43(WS) + GPIO44(BCK)...");
  err = i2s_driver_install(I2S_NUM_1, &dac_cfg, 0, NULL);
  Serial.printf("I2S1 DAC: %s (%d)\r\n", err == ESP_OK ? "OK" : "FAIL", err);
  if (err == ESP_OK) {
    i2s_set_pin(I2S_NUM_1, &dac_pins);
    i2s_zero_dma_buffer(I2S_NUM_1);
  }

  playTone(1000, 200); playTone(0, 50);
  playTone(1500, 200); playTone(0, 50);
  playTone(2000, 200);
  Serial.println("\r\nReady!\r\n");
}

int song = 0;

void loop() {
  switch (song) {
    case 0: playSong(mario, marioD, marioLen, "Super Mario"); break;
    case 1: playSong(bday, bdayD, bdayLen, "Happy Birthday"); break;
    case 2: playSong(twinkle, twinkleD, twinkleLen, "Twinkle Twinkle"); break;
    case 3: playSong(nokia, nokiaD, nokiaLen, "Nokia Tune"); break;
    case 4: playSong(tetris, tetrisD, tetrisLen, "Tetris Theme"); break;
    case 5: playSong(imperial, imperialD, imperialLen, "Imperial March"); break;
  }
  song = (song + 1) % 6;
  passthrough(5000);
}