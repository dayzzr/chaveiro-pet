/*
 * =========================================================================
 * CHAVEIRO PET (OLHINHOS) - PERFIL DELA (v1.0)
 * Placa: Spotpear ESP32-C3 com Display 1.44" ST7735 (128x128)
 *
 * Bibliotecas necessárias (Arduino IDE / PlatformIO):
 *   1. Adafruit GFX Library
 *   2. Adafruit ST7735 and ST7789 Library
 *   3. PubSubClient (por Nick O'Leary)
 * =========================================================================
 */

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_idf_version.h>

// ===================== PINAGEM DA PLACA =====================
#define TFT_SCLK  3
#define TFT_MOSI  4
#define TFT_CS    2
#define TFT_DC    0
#define TFT_RST   5
#define TFT_BL    1

#define BTN_K1    8   // Carinho (clique) | Modo Wi-Fi & OTA (segurar 3s)
#define BTN_K2    10  // Alimentar
#define BTN_SEND  9   // Botão BOOT: Mandar coração pro outro chaveiro

// ===================== CONFIGURAÇÕES DO CASAL =====================
// Troque por um código secreto só de vocês (o mesmo irá no seu chaveiro!)
const char* COUPLE_TOKEN   = "CASAL_CHAVEIRO_9482";
const char* MQTT_BROKER    = "broker.emqx.io";
const int   MQTT_PORT      = 1883;
const char* TOPIC_RX       = "casal/CHAVEIRO_9482/para_ela";  // O que ela recebe
const char* TOPIC_TX       = "casal/CHAVEIRO_9482/para_ele";  // O que ela envia
const char* MY_DEVICE_ID   = "DELA";

// ===================== CORES (RGB565) =====================
#define COL_BG      0x0000 // Preto
#define COL_EYE     0x07FF // Ciano neon (mude para 0xFFFF para branco ou 0xF81F rosa)
#define COL_PUPIL   0xFFFF // Brilho branco
#define COL_HEART   0xF800 // Vermelho coração
#define COL_BLUSH   0xFA13 // Rosinha bochecha
#define COL_FOOD    0xFD20 // Laranja comida
#define COL_HUD     0x7BEF // Cinza discreto
#define COL_OK      0x07E0 // Verde online
#define COL_LOCAL   0x04FF // Azul ESP-NOW

// ===================== OBJETOS GLOBAIS =====================
Adafruit_ST7735 tft(&SPI, TFT_CS, TFT_DC, TFT_RST);
Preferences prefs;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
WebServer server(80);

// ===================== ESTADOS DO PET =====================
enum Mood {
  MOOD_NORMAL,
  MOOD_HAPPY,
  MOOD_LOVE,
  MOOD_EAT,
  MOOD_HUNGRY,
  MOOD_SLEEP
};

struct PetState {
  int fome    = 85;  // 0 a 100
  int carinho = 85;  // 0 a 100
  int energia = 90;  // 0 a 100
};

PetState pet;
Mood currentMood = MOOD_NORMAL;

// Controle de animações e timers
unsigned long moodUntil      = 0;
unsigned long lastBlink      = 0;
unsigned long nextBlinkDelay = 3000;
unsigned long lastLook       = 0;
unsigned long lastDecay      = 0;
unsigned long lastMqttTry    = 0;
unsigned long lastInteract   = 0;
unsigned long lastFrame      = 0;

int  eyeOffsetX = 0;
int  eyeOffsetY = 0;
bool isBlinking = false;
bool otaMode    = false;
bool espNowReady = false;
String loveLabel = "Saudade!";

// Flags seguras para callbacks assíncronos
volatile bool pendingLoveRx = false;
char pendingLoveMsg[24] = "Saudade!";

// Pacote ESP-NOW (perto, sem internet)
typedef struct __attribute__((packed)) {
  char token[24];
  char sender[8];
  char action[16];
} EspNowPacket;

uint8_t broadcastAddr[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ===================== AUXILIARES DE DESENHO =====================
void drawHeart(int x, int y, int r, uint16_t color) {
  tft.fillCircle(x - r, y - r / 2, r, color);
  tft.fillCircle(x + r, y - r / 2, r, color);
  tft.fillTriangle(
    x - 2 * r, y - r / 3,
    x + 2 * r, y - r / 3,
    x, y + 2 * r,
    color
  );
}

void drawTopHUD() {
  tft.fillRect(0, 0, 128, 16, COL_BG);

  // Indicador de conexão (canto superior direito)
  uint16_t netCol = COL_HUD;
  if (mqtt.connected()) netCol = COL_OK;
  else if (espNowReady) netCol = COL_LOCAL;
  tft.fillCircle(120, 7, 3, netCol);

  // Barrinha de Fome (esquerda)
  tft.setTextSize(1);
  tft.setTextColor(COL_FOOD);
  tft.setCursor(4, 4);
  tft.print("F");
  tft.drawRect(13, 4, 34, 7, COL_HUD);
  int wF = map(constrain(pet.fome, 0, 100), 0, 100, 0, 32);
  tft.fillRect(14, 5, wF, 5, pet.fome < 25 ? COL_HEART : COL_FOOD);

  // Barrinha de Carinho (meio)
  tft.setTextColor(COL_BLUSH);
  tft.setCursor(54, 4);
  tft.print("C");
  tft.drawRect(63, 4, 34, 7, COL_HUD);
  int wC = map(constrain(pet.carinho, 0, 100), 0, 100, 0, 32);
  tft.fillRect(64, 5, wC, 5, COL_BLUSH);
}

void renderEyes(bool forceClear = false) {
  // Limpa área do rosto mantendo HUD intacto
  tft.fillRect(0, 18, 128, 110, COL_BG);

  int leftX  = 36 + eyeOffsetX;
  int rightX = 92 + eyeOffsetX;
  int centerY = 68 + eyeOffsetY;

  if (currentMood == MOOD_LOVE) {
    int pulse = ((millis() / 220) % 2 == 0) ? 9 : 11;
    drawHeart(38, 62, pulse, COL_HEART);
    drawHeart(90, 62, pulse, COL_HEART);

    tft.setTextSize(1);
    tft.setTextColor(COL_BLUSH);
    int txtW = loveLabel.length() * 6;
    tft.setCursor((128 - txtW) / 2, 104);
    tft.print(loveLabel);
    return;
  }

  if (currentMood == MOOD_SLEEP) {
    // Olhos fechados em linha curva suave
    tft.fillRoundRect(20, 70, 32, 5, 2, COL_EYE);
    tft.fillRoundRect(76, 70, 32, 5, 2, COL_EYE);

    // Animação Zzz
    int step = (millis() / 500) % 3;
    tft.setTextColor(COL_HUD);
    tft.setTextSize(1);
    if (step >= 0) { tft.setCursor(92, 46); tft.print("z"); }
    if (step >= 1) { tft.setCursor(100, 36); tft.print("Z"); }
    if (step >= 2) { tft.setCursor(109, 26); tft.print("Z"); }
    return;
  }

  if (currentMood == MOOD_HAPPY) {
    // Olhos felizes em arco (^ ^)
    tft.fillCircle(36, 70, 16, COL_EYE);
    tft.fillCircle(36, 78, 16, COL_BG);
    tft.fillCircle(92, 70, 16, COL_EYE);
    tft.fillCircle(92, 78, 16, COL_BG);

    // Bochechas rosadas
    tft.fillRoundRect(14, 80, 14, 6, 3, COL_BLUSH);
    tft.fillRoundRect(100, 80, 14, 6, 3, COL_BLUSH);
    return;
  }

  if (currentMood == MOOD_EAT) {
    bool openMouth = ((millis() / 180) % 2 == 0);
    // Olhos contentes
    tft.fillRoundRect(22, 48, 28, 28, 9, COL_EYE);
    tft.fillRoundRect(78, 48, 28, 28, 9, COL_EYE);
    tft.fillCircle(32, 56, 4, COL_PUPIL);
    tft.fillCircle(88, 56, 4, COL_PUPIL);

    // Boquinha mastigando + petisco
    if (openMouth) {
      tft.fillCircle(64, 96, 8, COL_BLUSH);
      tft.fillCircle(64, 108, 4, COL_FOOD);
    } else {
      tft.fillRoundRect(54, 94, 20, 4, 2, COL_BLUSH);
    }
    return;
  }

  // MOOD_NORMAL ou MOOD_HUNGRY
  if (isBlinking) {
    tft.fillRoundRect(leftX - 16, centerY - 2, 32, 5, 2, COL_EYE);
    tft.fillRoundRect(rightX - 16, centerY - 2, 32, 5, 2, COL_EYE);
    return;
  }

  int eyeH = (currentMood == MOOD_HUNGRY) ? 26 : 36;
  int eyeW = 32;

  tft.fillRoundRect(leftX - eyeW / 2, centerY - eyeH / 2, eyeW, eyeH, 10, COL_EYE);
  tft.fillRoundRect(rightX - eyeW / 2, centerY - eyeH / 2, eyeW, eyeH, 10, COL_EYE);

  // Reflexo fofo nos olhos
  tft.fillCircle(leftX - 5, centerY - 7, 4, COL_PUPIL);
  tft.fillCircle(rightX - 5, centerY - 7, 4, COL_PUPIL);

  if (currentMood == MOOD_HUNGRY) {
    // Pálpebras caídas indicando fome
    tft.fillTriangle(leftX - 18, centerY - 16, leftX + 18, centerY - 16, leftX - 18, centerY - 4, COL_BG);
    tft.fillTriangle(rightX - 18, centerY - 16, rightX + 18, centerY - 16, rightX + 18, centerY - 4, COL_BG);
    tft.setTextSize(1);
    tft.setTextColor(COL_FOOD);
    tft.setCursor(34, 106);
    tft.print("Com fome...");
  }
}

// ===================== MEMÓRIA (NVS) =====================
void loadPet() {
  prefs.begin("pet_data", true);
  pet.fome    = prefs.getInt("fome", 85);
  pet.carinho = prefs.getInt("carinho", 85);
  pet.energia = prefs.getInt("energia", 90);
  prefs.end();
}

void savePet() {
  prefs.begin("pet_data", false);
  prefs.putInt("fome", pet.fome);
  prefs.putInt("carinho", pet.carinho);
  prefs.putInt("energia", pet.energia);
  prefs.end();
}

// ===================== ESP-NOW (PERTO) =====================
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
void onEspNowRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
#else
void onEspNowRecv(const uint8_t *mac, const uint8_t *data, int len) {
#endif
  if (len != sizeof(EspNowPacket)) return;
  EspNowPacket pkt;
  memcpy(&pkt, data, sizeof(pkt));
  if (strcmp(pkt.token, COUPLE_TOKEN) == 0 && strcmp(pkt.sender, MY_DEVICE_ID) != 0) {
    strncpy(pendingLoveMsg, pkt.action, sizeof(pendingLoveMsg) - 1);
    pendingLoveMsg[sizeof(pendingLoveMsg) - 1] = '\0';
    pendingLoveRx = true;
  }
}

void setupEspNow() {
  if (esp_now_init() != ESP_OK) return;
  esp_now_register_recv_cb(onEspNowRecv);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, broadcastAddr, 6);
  peerInfo.channel = 0; // Usa o canal atual do Wi-Fi
  peerInfo.encrypt = false;
  if (esp_now_add_peer(&peerInfo) == ESP_OK) {
    espNowReady = true;
  }
}

// ===================== MQTT (À DISTÂNCIA) =====================
void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length && i < 20; i++) {
    msg += (char)payload[i];
  }
  if (msg.length() == 0) msg = "Te amo!";
  strncpy(pendingLoveMsg, msg.c_str(), sizeof(pendingLoveMsg) - 1);
  pendingLoveMsg[sizeof(pendingLoveMsg) - 1] = '\0';
  pendingLoveRx = true;
}

void tryConnectMqtt() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connected()) return;
  if (millis() - lastMqttTry < 15000) return;

  lastMqttTry = millis();
  String clientId = "PetDela-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (mqtt.connect(clientId.c_str())) {
    mqtt.subscribe(TOPIC_RX);
    drawTopHUD();
  }
}

void sendLoveToPartner() {
  // 1. Envia localmente por ESP-NOW (funciona sem internet)
  if (espNowReady) {
    EspNowPacket pkt = {};
    strncpy(pkt.token, COUPLE_TOKEN, sizeof(pkt.token) - 1);
    strncpy(pkt.sender, MY_DEVICE_ID, sizeof(pkt.sender) - 1);
    strncpy(pkt.action, "Saudade <3", sizeof(pkt.action) - 1);
    esp_now_send(broadcastAddr, (uint8_t*)&pkt, sizeof(pkt));
  }

  // 2. Envia pela internet via MQTT (se conectado ao Wi-Fi)
  if (mqtt.connected()) {
    mqtt.publish(TOPIC_TX, "Saudade <3");
  }

  // Feedback visual imediato na tela dela
  loveLabel = "Enviado! <3";
  currentMood = MOOD_LOVE;
  moodUntil = millis() + 2500;
  lastInteract = millis();
  renderEyes(true);
}

// ===================== MODO WI-FI SETUP + WEB OTA =====================
const char* HTML_PORTAL = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Chaveiro Pet</title>
<style>
  body{font-family:sans-serif;background:#111;color:#eee;padding:20px;max-width:400px;margin:auto}
  .card{background:#1e1e1e;padding:16px;border-radius:12px;margin-bottom:16px}
  input,button{width:100%;padding:10px;margin:6px 0;border-radius:8px;border:none;box-sizing:border-box}
  input{background:#2d2d2d;color:#fff}
  button{background:#00d4ff;color:#000;font-weight:bold;cursor:pointer}
</style></head><body>
  <h2>Chaveiro Pet</h2>
  <div class="card">
    <h3>1. Configurar Wi-Fi</h3>
    <form method="POST" action="/savewifi">
      <input name="ssid" placeholder="Nome do Wi-Fi (2.4 GHz)" required>
      <input name="pass" type="password" placeholder="Senha do Wi-Fi">
      <button type="submit">Salvar e Reiniciar</button>
    </form>
  </div>
  <div class="card">
    <h3>2. Atualizar Firmware (OTA)</h3>
    <form method="POST" action="/update" enctype="multipart/form-data">
      <input type="file" name="firmware" accept=".bin" required>
      <button type="submit">Enviar .bin</button>
    </form>
  </div>
</body></html>
)rawliteral";

void startOtaPortal() {
  otaMode = true;
  mqtt.disconnect();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Chaveiro-Pet-Setup", "12345678");

  tft.fillScreen(COL_BG);
  tft.setTextColor(COL_EYE);
  tft.setTextSize(1);
  tft.setCursor(8, 14); tft.println("MODO CONFIG / OTA");
  tft.setTextColor(COL_PUPIL);
  tft.setCursor(8, 36); tft.println("Wi-Fi:");
  tft.setCursor(8, 48); tft.println("Chaveiro-Pet-Setup");
  tft.setCursor(8, 66); tft.println("Senha: 12345678");
  tft.setTextColor(COL_OK);
  tft.setCursor(8, 88); tft.println("Abra no celular:");
  tft.setCursor(8, 100); tft.println("http://192.168.4.1");

  server.on("/", HTTP_GET, []() {
    server.send(200, "text/html", HTML_PORTAL);
  });

  server.on("/savewifi", HTTP_POST, []() {
    String s = server.arg("ssid");
    String p = server.arg("pass");
    prefs.begin("wifi_cfg", false);
    prefs.putString("ssid", s);
    prefs.putString("pass", p);
    prefs.end();
    server.send(200, "text/html", "<h3>Wi-Fi salvo! Reiniciando...</h3>");
    delay(1000);
    ESP.restart();
  });

  server.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError();
    server.send(200, "text/plain", ok ? "Atualizado! Reiniciando..." : "Erro na atualizacao.");
    delay(1000);
    ESP.restart();
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      tft.fillScreen(COL_BG);
      tft.setCursor(14, 58);
      tft.setTextColor(COL_FOOD);
      tft.print("Atualizando...");
      Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      Update.write(upload.buf, upload.currentSize);
    } else if (upload.status == UPLOAD_FILE_END) {
      Update.end(true);
    }
  });

  server.begin();
}

// ===================== LEITURA DOS BOTÕES =====================
void handleButtons() {
  static bool k1WasPressed = false;
  static unsigned long k1PressStart = 0;
  static unsigned long lastBtnTime = 0;

  // Botão K1: clique = carinho | segurar 3s = modo OTA/Wi-Fi
  bool k1Down = (digitalRead(BTN_K1) == LOW);
  if (k1Down && !k1WasPressed) {
    k1WasPressed = true;
    k1PressStart = millis();
  } else if (k1Down && k1WasPressed && (millis() - k1PressStart > 3000)) {
    startOtaPortal();
    return;
  } else if (!k1Down && k1WasPressed) {
    k1WasPressed = false;
    if (millis() - k1PressStart > 50 && millis() - k1PressStart < 2500) {
      pet.carinho = min(100, pet.carinho + 15);
      pet.energia = min(100, pet.energia + 5);
      currentMood = MOOD_HAPPY;
      moodUntil = millis() + 2800;
      lastInteract = millis();
      savePet();
      drawTopHUD();
      renderEyes(true);
    }
  }

  if (millis() - lastBtnTime < 250) return;

  // Botão K2: alimentar
  if (digitalRead(BTN_K2) == LOW) {
    lastBtnTime = millis();
    pet.fome    = min(100, pet.fome + 20);
    pet.energia = min(100, pet.energia + 10);
    currentMood = MOOD_EAT;
    moodUntil = millis() + 2500;
    lastInteract = millis();
    savePet();
    drawTopHUD();
    renderEyes(true);
  }

  // Botão BOOT: enviar coração pro outro chaveiro
  if (digitalRead(BTN_SEND) == LOW) {
    lastBtnTime = millis();
    sendLoveToPartner();
  }
}

// ===================== SETUP & LOOP =====================
void setup() {
  Serial.begin(115200);

  pinMode(BTN_K1, INPUT_PULLUP);
  pinMode(BTN_K2, INPUT_PULLUP);
  pinMode(BTN_SEND, INPUT_PULLUP);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0); // Ajuste entre 0, 1, 2 ou 3 conforme a posição do chaveiro
  tft.fillScreen(COL_BG);

  loadPet();

  // Configura Wi-Fi (se já salvo) + ESP-NOW
  WiFi.mode(WIFI_STA);
  prefs.begin("wifi_cfg", true);
  String savedSsid = prefs.getString("ssid", "");
  String savedPass = prefs.getString("pass", "");
  prefs.end();

  if (savedSsid.length() > 0) {
    WiFi.begin(savedSsid.c_str(), savedPass.c_str());
  } else {
    // Sem Wi-Fi salvo: fixa canal 1 para ESP-NOW achar o outro chaveiro fácil
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
  }

  setupEspNow();
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);

  lastInteract = millis();
  drawTopHUD();
  renderEyes(true);
}

void loop() {
  if (otaMode) {
    server.handleClient();
    return;
  }

  // 1. Mantém comunicação viva sem travar os olhos
  tryConnectMqtt();
  if (mqtt.connected()) mqtt.loop();

  // 2. Checa se chegou coração/recado (por perto ou por longe)
  if (pendingLoveRx) {
    pendingLoveRx = false;
    loveLabel = String(pendingLoveMsg);
    pet.carinho = min(100, pet.carinho + 10);
    currentMood = MOOD_LOVE;
    moodUntil = millis() + 4500;
    lastInteract = millis();
    savePet();
    drawTopHUD();
    renderEyes(true);
  }

  // 3. Lê botões
  handleButtons();

  unsigned long now = millis();

  // 4. Decaimento lento do Tamagotchi (a cada 15 min)
  if (now - lastDecay > 900000UL) {
    lastDecay = now;
    pet.fome    = max(0, pet.fome - 2);
    pet.carinho = max(0, pet.carinho - 1);
    pet.energia = max(0, pet.energia - 1);
    savePet();
    drawTopHUD();
  }

  // 5. Decide humor base quando termina uma animação temporária
  if (now > moodUntil) {
    if (now - lastInteract > 60000UL) {
      currentMood = MOOD_SLEEP; // Dorme após 1 min sem mexer
    } else if (pet.fome < 25) {
      currentMood = MOOD_HUNGRY;
    } else {
      currentMood = MOOD_NORMAL;
    }
  }

  // 6. Piscar e olhar pros lados (modo normal/fome)
  if (currentMood == MOOD_NORMAL || currentMood == MOOD_HUNGRY) {
    if (!isBlinking && now - lastBlink > nextBlinkDelay) {
      isBlinking = true;
      lastBlink = now;
      renderEyes();
    } else if (isBlinking && now - lastBlink > 140) {
      isBlinking = false;
      lastBlink = now;
      nextBlinkDelay = random(2500, 6000);
      renderEyes();
    }

    if (!isBlinking && now - lastLook > 3500) {
      lastLook = now;
      eyeOffsetX = random(-8, 9);
      eyeOffsetY = random(-4, 5);
      renderEyes();
    }
  } else if (now - lastFrame > 250) {
    // Atualiza quadros das animações (coração pulsando, comendo, Zzz)
    lastFrame = now;
    renderEyes();
  }
}
