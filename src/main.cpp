/*
 * =========================================================================
 * CHAVEIRO PET ANIME v2.0 - PERFIL DELA
 * Placa: Spotpear ESP32-C3 1.44" ST7735 (128x128)
 * Recursos:
 *   - Olhos estilo Anime com buffer sem flicker (GFXcanvas16) + 12 humores
 *   - Brincadeiras autônomas (perseguir estrelinha + cantarolando)
 *   - Tela Papel de Parede do Casal (upload direto da galeria via celular!)
 *   - Tela Relógio NTP + Contador de Dias Juntos
 *   - Mini-jogo "Pega Corações" com recorde salvo
 *   - Multi-Wi-Fi (3 slots) + ESP-NOW (perto) + MQTT (longe) + Web OTA
 *   - Controle de brilho PWM + desligamento automático da tela p/ bateria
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
#include <LittleFS.h>
#include <PubSubClient.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_idf_version.h>
#include <time.h>

// ===================== PINAGEM SPOTPEAR ESP32-C3 1.44" =====================
#define TFT_SCLK  3
#define TFT_MOSI  4
#define TFT_CS    2
#define TFT_DC    0
#define TFT_RST   5
#define TFT_BL    1

#define BTN_K1    8   // Clique: Carinho / Esq | Segurar 3s: Portal Config/OTA
#define BTN_K2    10  // Clique: Comida / Dir  | Segurar 1.2s: Trocar Tela
#define BTN_BOOT  9   // Clique: Mandar Amor / Sair Jogo | Segurar 1.5s: Brincar

// ===================== CONFIGURAÇÕES DO CASAL =====================
// Use exatamente o mesmo TOKEN e tópicos invertidos no seu chaveiro depois!
const char* COUPLE_TOKEN = "CASAL_CHAVEIRO_9482";
const char* MQTT_BROKER  = "broker.emqx.io";
const int   MQTT_PORT    = 1883;
const char* TOPIC_RX     = "casal/CHAVEIRO_9482/para_ela";
const char* TOPIC_TX     = "casal/CHAVEIRO_9482/para_ele";
const char* MY_DEVICE_ID = "DELA";

const char* LOVE_MSGS[] = {
  "Saudade <3",
  "Te amo!",
  "Bebe agua!",
  "Vem ca <3",
  "Pensei em vc"
};
const int NUM_LOVE_MSGS = 5;

// ===================== PALETAS DE OLHOS ANIME (RGB565) =====================
struct EyePalette {
  uint16_t mainCol;
  uint16_t darkCol;
  uint16_t glowCol;
  const char* name;
};

const EyePalette PALETTES[6] = {
  { 0x06FF, 0x03B3, 0x87FF, "Ciano Neon"  },
  { 0xF995, 0xA0AA, 0xFDFE, "Rosa Sakura" },
  { 0xB39F, 0x6193, 0xE6BF, "Lilas Anime" },
  { 0xFD40, 0xB320, 0xFFE8, "Dourado"     },
  { 0x07EC, 0x04A6, 0x9FF5, "Esmeralda"   },
  { 0x3C9F, 0x1A73, 0xA6DF, "Azul Ceu"    }
};

// Cores base UI
#define C_BG      0x0000
#define C_WHITE   0xFFFF
#define C_PUPIL   0x0841
#define C_TRACK   0x2104
#define C_GRAY    0x7BEF
#define C_HEART   0xF80A
#define C_PINK    0xFB56
#define C_BLUSH   0xFA34
#define C_FOOD    0xFD20
#define C_GOLD    0xFFE0
#define C_OK      0x07E0
#define C_LOCAL   0x05FF
#define C_TEAR    0x87FF

// ===================== OBJETOS GLOBAIS =====================
Adafruit_ST7735 tft(&SPI, TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16* canvas = nullptr;
Preferences prefs;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
WebServer server(80);
File wpUploadFile;

// ===================== ESTADOS DO SISTEMA =====================
enum ScreenMode {
  SCR_PET,
  SCR_WALLPAPER,
  SCR_CLOCK,
  SCR_GAME
};

enum Mood {
  MOOD_NORMAL,
  MOOD_HAPPY,
  MOOD_LOVE,
  MOOD_WINK,
  MOOD_SURPRISED,
  MOOD_SHY,
  MOOD_EAT,
  MOOD_HUNGRY,
  MOOD_ANGRY,
  MOOD_SLEEP,
  MOOD_PLAY_STAR,
  MOOD_PLAY_MUSIC
};

struct PetData {
  int fome      = 85;
  int carinho   = 85;
  int energia   = 90;
  int eyeColor  = 1;     // Padrão: Rosa Sakura (pode mudar no portal)
  int highScore = 0;
  String name   = "Mochi";
  String startDate = ""; // Formato YYYY-MM-DD
};

PetData pet;
ScreenMode currentScreen = SCR_PET;
Mood currentMood         = MOOD_NORMAL;

// Multi-Wi-Fi (3 slots)
String wifiSsid[3] = {"", "", ""};
String wifiPass[3] = {"", "", ""};
bool wifiScanning        = false;
unsigned long lastWifiCheck = 0;
unsigned long wifiConnectUntil = 0;
unsigned long lastMqttTry   = 0;
bool ntpConfigured       = false;
bool espNowReady         = false;
bool otaMode             = false;
bool hasWallpaper        = false;
bool wpNeedsDraw         = true;

// Energia e Brilho
bool screenSleeping      = false;
int  currentBrightness   = 220;
unsigned long lastInteract = 0;

// Animação suave dos olhinhos
float curLookX = 0.0f, curLookY = 0.0f;
float tgtLookX = 0.0f, tgtLookY = 0.0f;
float blinkOpen = 1.0f;
int   blinkDir  = 0; // 0=aberto, -1=fechando, 1=abrindo
unsigned long lastBlink      = 0;
unsigned long nextBlinkDelay = 3000;
unsigned long lastLook       = 0;
unsigned long lastAutoPlay   = 0;
unsigned long moodUntil      = 0;
unsigned long lastDecay      = 0;
unsigned long lastFrame      = 0;
int loveMsgIdx               = 0;
String loveLabel             = "Saudade <3";

// Dados da brincadeira autônoma (estrelinha)
float starAngle = 0.0f;

// Mini-Jogo Pega Corações
struct FallingItem {
  float x, y, speed;
  bool isGold;
  bool active;
};
FallingItem gameItems[4];
float playerX = 64.0f;
int gameScore = 0;
int gameLives = 3;
bool gameOver = false;

// Recepção assíncrona ESP-NOW / MQTT
volatile bool pendingLoveRx = false;
char pendingLoveMsg[28] = "Saudade <3";

typedef struct __attribute__((packed)) {
  char token[24];
  char sender[8];
  char action[24];
} EspNowPacket;

uint8_t broadcastAddr[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// ===================== UTILITÁRIOS =====================
void setBacklight(int level) {
  level = constrain(level, 0, 255);
  if (level != currentBrightness) {
    currentBrightness = level;
    analogWrite(TFT_BL, level);
  }
}

void wakeScreen() {
  lastInteract = millis();
  if (screenSleeping) {
    screenSleeping = false;
    setBacklight(220);
    if (currentScreen == SCR_WALLPAPER) wpNeedsDraw = true;
  } else if (currentBrightness < 220) {
    setBacklight(220);
  }
}

void pushCanvas() {
  tft.drawRGBBitmap(0, 0, canvas->getBuffer(), 128, 128);
}

void drawHeart(int x, int y, int r, uint16_t color) {
  canvas->fillCircle(x - r, y - r / 2, r, color);
  canvas->fillCircle(x + r, y - r / 2, r, color);
  canvas->fillTriangle(
    x - 2 * r, y - r / 3,
    x + 2 * r, y - r / 3,
    x, y + 2 * r,
    color
  );
}

void drawMiniHeart(int x, int y, uint16_t color) {
  canvas->fillRect(x + 1, y, 2, 1, color);
  canvas->fillRect(x + 4, y, 2, 1, color);
  canvas->fillRect(x, y + 1, 7, 2, color);
  canvas->fillRect(x + 1, y + 3, 5, 1, color);
  canvas->fillRect(x + 2, y + 4, 3, 1, color);
  canvas->drawPixel(x + 3, y + 5, color);
}

void drawMiniFood(int x, int y) {
  // Frutinha / moranguinho pixel art 7x7
  canvas->fillRect(x + 2, y, 3, 1, C_OK);
  canvas->fillRect(x + 1, y + 1, 5, 2, C_FOOD);
  canvas->fillRect(x + 2, y + 3, 3, 2, C_FOOD);
  canvas->drawPixel(x + 3, y + 5, C_FOOD);
  canvas->drawPixel(x + 2, y + 2, C_GOLD);
}

void drawBlush(int cx, int cy) {
  // Bochecha anime rosada com risquinhos ///
  canvas->fillRoundRect(cx - 8, cy - 3, 16, 6, 3, C_BLUSH);
  canvas->drawLine(cx - 5, cy + 1, cx - 3, cy - 2, C_WHITE);
  canvas->drawLine(cx - 1, cy + 1, cx + 1, cy - 2, C_WHITE);
  canvas->drawLine(cx + 3, cy + 1, cx + 5, cy - 2, C_WHITE);
}

// ===================== MEMÓRIA (NVS + LITTLEFS) =====================
void loadSettings() {
  prefs.begin("pet_v2", true);
  pet.fome      = prefs.getInt("fome", 85);
  pet.carinho   = prefs.getInt("carinho", 85);
  pet.energia   = prefs.getInt("energia", 90);
  pet.eyeColor  = constrain(prefs.getInt("color", 1), 0, 5);
  pet.highScore = prefs.getInt("hscore", 0);
  pet.name      = prefs.getString("name", "Mochi");
  pet.startDate = prefs.getString("sdate", "");
  prefs.end();

  prefs.begin("wifi_v2", true);
  for (int i = 0; i < 3; i++) {
    wifiSsid[i] = prefs.getString(("s" + String(i)).c_str(), "");
    wifiPass[i] = prefs.getString(("p" + String(i)).c_str(), "");
  }
  prefs.end();

  // Migra Wi-Fi salvo na v1.0 se existir e o slot 0 estiver vazio
  if (wifiSsid[0].length() == 0) {
    prefs.begin("wifi_cfg", true);
    String oldS = prefs.getString("ssid", "");
    String oldP = prefs.getString("pass", "");
    prefs.end();
    if (oldS.length() > 0) {
      wifiSsid[0] = oldS;
      wifiPass[0] = oldP;
    }
  }

  hasWallpaper = LittleFS.exists("/wallpaper.bin");
}

void savePetStats() {
  prefs.begin("pet_v2", false);
  prefs.putInt("fome", pet.fome);
  prefs.putInt("carinho", pet.carinho);
  prefs.putInt("energia", pet.energia);
  prefs.putInt("hscore", pet.highScore);
  prefs.end();
}

// ===================== MOTOR DE OLHOS ANIME =====================
void drawTopHUD() {
  // Barra superior minimalista (15px de altura)
  drawMiniFood(4, 4);
  canvas->fillRoundRect(13, 5, 34, 5, 2, C_TRACK);
  int wF = map(constrain(pet.fome, 0, 100), 0, 100, 0, 34);
  if (wF > 0) canvas->fillRoundRect(13, 5, wF, 5, 2, pet.fome < 25 ? C_HEART : C_FOOD);

  drawMiniHeart(52, 4, C_PINK);
  canvas->fillRoundRect(61, 5, 34, 5, 2, C_TRACK);
  int wC = map(constrain(pet.carinho, 0, 100), 0, 100, 0, 34);
  if (wC > 0) canvas->fillRoundRect(61, 5, wC, 5, 2, C_PINK);

  // Horário mini se NTP sincronizado, ou só indicador de rede
  struct tm ti;
  if (ntpConfigured && getLocalTime(&ti, 0) && ti.tm_year > 120) {
    char buf[6];
    snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
    canvas->setTextSize(1);
    canvas->setTextColor(C_GRAY);
    canvas->setCursor(98, 4);
    canvas->print(buf);
    uint16_t dotCol = mqtt.connected() ? C_OK : (espNowReady ? C_LOCAL : C_GRAY);
    canvas->fillCircle(125, 2, 1, dotCol);
  } else {
    uint16_t netCol = mqtt.connected() ? C_OK : (espNowReady ? C_LOCAL : C_GRAY);
    canvas->fillCircle(120, 7, 3, netCol);
  }
}

void drawAnimeEye(int cx, int cy, int w, int h, float openAmt, float gx, float gy,
                  bool isLeft, bool teary, bool heartPupil, bool angry, bool surprised) {
  EyePalette pal = PALETTES[pet.eyeColor];
  int curH = max(4, (int)(h * openAmt));

  // Olho quase fechado (piscando)
  if (curH <= 7) {
    canvas->fillRoundRect(cx - w / 2, cy - 2, w, 5, 2, pal.mainCol);
    // Cílio lateral delicado
    int wingX = isLeft ? (cx - w / 2) : (cx + w / 2);
    int dir   = isLeft ? -4 : 4;
    canvas->drawLine(wingX, cy, wingX + dir, cy - 3, C_WHITE);
    return;
  }

  int x0 = cx - w / 2;
  int y0 = cy - curH / 2;
  int rad = min(w / 2 - 1, curH / 2);

  // 1. Base vibrante da íris
  canvas->fillRoundRect(x0, y0, w, curH, rad, pal.mainCol);

  // 2. Sombra superior estilo anime (profundidade)
  int darkH = (int)(curH * 0.48f);
  if (darkH > 4) {
    canvas->fillRoundRect(x0 + 1, y0 + 1, w - 2, darkH, min(rad, darkH / 2), pal.darkCol);
  }

  // 3. Brilho crescente inferior (luz refletida na íris)
  int glowH = max(4, (int)(curH * 0.24f));
  canvas->fillRoundRect(x0 + 4, y0 + curH - glowH - 2, w - 8, glowH, glowH / 2, pal.glowCol);

  // 4. Pupila central (ou coração apaixonado)
  int px = cx + (int)(gx * 0.45f);
  int py = cy + (int)(gy * 0.35f) + 1;
  if (heartPupil) {
    int hr = ((millis() / 220) % 2 == 0) ? 5 : 6;
    drawHeart(px, py - 1, hr, C_HEART);
    canvas->fillCircle(px - 3, py - 4, 2, C_WHITE);
  } else {
    int pw = surprised ? 6 : 11;
    int ph = surprised ? 8 : (int)(curH * 0.34f);
    if (ph >= 4) {
      canvas->fillRoundRect(px - pw / 2, py - ph / 2, pw, ph, pw / 2, C_PUPIL);
    }
  }

  // 5. Brilhos especulares kawaii (estilo anime)
  if (curH > 16) {
    canvas->fillCircle(x0 + 9, y0 + 10, surprised ? 5 : 4, C_WHITE);
    canvas->fillCircle(x0 + w - 8, y0 + curH - 10, 2, C_WHITE);
    canvas->drawPixel(x0 + 14, y0 + 7, C_WHITE);
  }

  // 6. Cílios superiores curvados + pontinha externa
  canvas->fillRoundRect(x0 - 2, y0 - 2, w + 4, 5, 2, C_WHITE);
  int wingX = isLeft ? (x0 - 1) : (x0 + w);
  int dir   = isLeft ? -5 : 5;
  canvas->drawLine(wingX, y0 + 1, wingX + dir, y0 - 3, C_WHITE);
  canvas->drawLine(wingX, y0 + 2, wingX + dir, y0 - 2, C_WHITE);

  // 7. Modificadores de expressão
  if (angry) {
    // Pálpebra inclinada pra dentro (bravo/tsundere)
    if (isLeft) {
      canvas->fillTriangle(x0 - 3, y0 - 4, x0 + w + 3, y0 - 4, x0 + w + 3, y0 + 14, C_BG);
      canvas->drawLine(x0, y0, x0 + w, y0 + 12, C_WHITE);
      canvas->drawLine(x0, y0 + 1, x0 + w, y0 + 13, C_WHITE);
    } else {
      canvas->fillTriangle(x0 - 3, y0 - 4, x0 + w + 3, y0 - 4, x0 - 3, y0 + 14, C_BG);
      canvas->drawLine(x0, y0 + 12, x0 + w, y0, C_WHITE);
      canvas->drawLine(x0, y0 + 13, x0 + w, y0 + 1, C_WHITE);
    }
  }

  if (teary) {
    // Olhos marejados brilhando
    int shimmer = ((millis() / 180) % 2 == 0) ? 0 : 1;
    canvas->fillRoundRect(x0 + 3, y0 + curH - 6, w - 6, 5, 2, C_TEAR);
    canvas->fillCircle(x0 + 8 + shimmer, y0 + curH - 4, 2, C_WHITE);
    canvas->fillCircle(x0 + w - 9 - shimmer, y0 + curH - 4, 2, C_WHITE);
    // Pálpebra tristinha caída nos cantos externos
    if (isLeft) {
      canvas->fillTriangle(x0 - 3, y0 - 4, x0 + w + 3, y0 - 4, x0 - 3, y0 + 11, C_BG);
    } else {
      canvas->fillTriangle(x0 - 3, y0 - 4, x0 + w + 3, y0 - 4, x0 + w + 3, y0 + 11, C_BG);
    }
  }
}

void drawHappyArcEye(int cx, int cy, bool isLeft) {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillCircle(cx, cy + 4, 17, pal.mainCol);
  canvas->fillCircle(cx, cy + 12, 17, C_BG);
  // Realce branco no arco
  canvas->drawCircle(cx, cy + 3, 17, C_WHITE);
  canvas->fillRect(cx - 19, cy + 6, 38, 20, C_BG);
  // Cílio lateral
  int wingX = isLeft ? (cx - 17) : (cx + 17);
  int dir   = isLeft ? -4 : 4;
  canvas->drawLine(wingX, cy + 4, wingX + dir, cy, C_WHITE);
}

void drawMouth(int style) {
  int mx = 64, my = 101;
  switch (style) {
    case 0: // Sorriso suave (:3 / u)
      canvas->drawCircle(mx - 4, my, 4, C_WHITE);
      canvas->drawCircle(mx + 4, my, 4, C_WHITE);
      canvas->fillRect(mx - 9, my - 5, 18, 5, C_BG);
      break;
    case 1: // Sorriso aberto feliz
      canvas->fillCircle(mx, my - 1, 7, C_PINK);
      canvas->fillRect(mx - 8, my - 9, 16, 8, C_BG);
      canvas->drawLine(mx - 7, my - 1, mx + 7, my - 1, C_WHITE);
      break;
    case 2: // Surpreso (o)
      canvas->fillCircle(mx, my + 1, 4, C_PINK);
      canvas->drawCircle(mx, my + 1, 5, C_WHITE);
      break;
    case 3: // Triste / embirrado (^)
      canvas->drawLine(mx - 6, my + 3, mx, my - 2, C_WHITE);
      canvas->drawLine(mx, my - 2, mx + 6, my + 3, C_WHITE);
      break;
    case 4: // Mastigando
      if ((millis() / 160) % 2 == 0) {
        canvas->fillCircle(mx, my, 6, C_PINK);
        drawMiniFood(mx - 3, my + 8);
      } else {
        canvas->fillRoundRect(mx - 7, my, 14, 3, 1, C_PINK);
      }
      break;
  }
}

void renderPetScreen() {
  canvas->fillScreen(C_BG);
  drawTopHUD();

  // Interpolação suave do olhar
  curLookX += (tgtLookX - curLookX) * 0.25f;
  curLookY += (tgtLookY - curLookY) * 0.25f;

  int lx = 35 + (int)curLookX;
  int rx = 93 + (int)curLookX;
  int cy = 66 + (int)curLookY;

  if (currentMood == MOOD_SLEEP) {
    EyePalette pal = PALETTES[pet.eyeColor];
    canvas->fillRoundRect(19, 68, 30, 4, 2, pal.darkCol);
    canvas->fillRoundRect(79, 68, 30, 4, 2, pal.darkCol);
    canvas->drawLine(17, 68, 20, 71, C_WHITE);
    canvas->drawLine(111, 68, 108, 71, C_WHITE);

    int step = (millis() / 550) % 3;
    canvas->setTextColor(C_GRAY);
    canvas->setTextSize(1);
    if (step >= 0) { canvas->setCursor(92, 46); canvas->print("z"); }
    if (step >= 1) { canvas->setCursor(100, 35); canvas->print("Z"); }
    if (step >= 2) { canvas->setCursor(110, 24); canvas->print("Z"); }

    // Boquinha serena dormindo
    canvas->drawCircle(64, 98, 3, C_GRAY);
    pushCanvas();
    return;
  }

  if (currentMood == MOOD_HAPPY) {
    drawHappyArcEye(35, 64, true);
    drawHappyArcEye(93, 64, false);
    drawBlush(18, 86);
    drawBlush(110, 86);
    drawMouth(1);
    // Brilhinhos flutuando
    int dy = ((millis() / 200) % 2 == 0) ? 0 : -2;
    canvas->drawLine(64, 26 + dy, 64, 32 + dy, C_GOLD);
    canvas->drawLine(61, 29 + dy, 67, 29 + dy, C_GOLD);
    pushCanvas();
    return;
  }

  if (currentMood == MOOD_WINK) {
    drawAnimeEye(35, 65, 34, 42, 1.0f, 3, 0, true, false, false, false, false);
    drawHappyArcEye(93, 65, false);
    drawBlush(18, 89);
    drawBlush(110, 89);
    drawMouth(0);
    pushCanvas();
    return;
  }

  if (currentMood == MOOD_LOVE) {
    drawAnimeEye(35, 62, 34, 42, 1.0f, 0, 0, true, false, true, false, false);
    drawAnimeEye(93, 62, 34, 42, 1.0f, 0, 0, false, false, true, false, false);
    drawBlush(17, 86);
    drawBlush(111, 86);

    // Coraçõezinhos flutuando nos cantos
    int fy = (millis() / 60) % 18;
    drawMiniHeart(6, 40 - fy / 2, C_HEART);
    drawMiniHeart(114, 34 + fy / 2, C_PINK);

    // Faixa elegante com o recadinho
    canvas->fillRoundRect(8, 102, 112, 20, 8, 0x2084);
    canvas->drawRoundRect(8, 102, 112, 20, 8, C_PINK);
    canvas->setTextSize(1);
    canvas->setTextColor(C_WHITE);
    int tw = loveLabel.length() * 6;
    canvas->setCursor(max(12, (128 - tw) / 2), 109);
    canvas->print(loveLabel);
    pushCanvas();
    return;
  }

  if (currentMood == MOOD_PLAY_STAR) {
    // Estrelinha flutuando em trajetória suave e olhos seguindo ela!
    starAngle += 0.11f;
    int sx = 64 + (int)(46.0f * sinf(starAngle));
    int sy = 44 + (int)(22.0f * sinf(starAngle * 2.0f));
    tgtLookX = (sx - 64) * 0.16f;
    tgtLookY = (sy - 64) * 0.14f;

    drawAnimeEye(lx, cy, 34, 42, blinkOpen, curLookX, curLookY, true, false, false, false, false);
    drawAnimeEye(rx, cy, 34, 42, blinkOpen, curLookX, curLookY, false, false, false, false, false);
    drawMouth(0);

    // Desenha estrelinha brilhante + rastro
    canvas->fillCircle(sx, sy, 3, C_GOLD);
    canvas->drawLine(sx - 6, sy, sx + 6, sy, C_WHITE);
    canvas->drawLine(sx, sy - 6, sx, sy + 6, C_WHITE);
    int tx = 64 + (int)(46.0f * sinf(starAngle - 0.35f));
    int ty = 44 + (int)(22.0f * sinf((starAngle - 0.35f) * 2.0f));
    canvas->fillCircle(tx, ty, 1, C_GOLD);
    pushCanvas();
    return;
  }

  if (currentMood == MOOD_PLAY_MUSIC) {
    int bounce = (int)(4.0f * sinf(millis() / 160.0f));
    drawHappyArcEye(35, 66 + bounce, true);
    drawHappyArcEye(93, 66 - bounce, false);
    drawBlush(18, 88);
    drawBlush(110, 88);
    drawMouth(2);

    // Notinhas musicais subindo
    int ny = (millis() / 55) % 24;
    canvas->setTextSize(1);
    canvas->setTextColor(C_GOLD);
    canvas->setCursor(16, 44 - ny); canvas->print("d");
    canvas->setTextColor(C_PINK);
    canvas->setCursor(105, 48 - ((ny + 12) % 24)); canvas->print("d");
    // Desenho simples de nota musical
    canvas->fillCircle(64, 32 - ny / 2, 3, C_LOCAL);
    canvas->drawLine(67, 32 - ny / 2, 67, 22 - ny / 2, C_LOCAL);
    canvas->drawLine(67, 22 - ny / 2, 72, 24 - ny / 2, C_LOCAL);
    pushCanvas();
    return;
  }

  if (currentMood == MOOD_EAT) {
    drawHappyArcEye(35, 62, true);
    drawHappyArcEye(93, 62, false);
    drawBlush(18, 84);
    drawBlush(110, 84);
    drawMouth(4);
    pushCanvas();
    return;
  }

  // Estados com olhos abertos completos: NORMAL, SHY, SURPRISED, HUNGRY, ANGRY
  bool isTeary     = (currentMood == MOOD_HUNGRY);
  bool isAngry     = (currentMood == MOOD_ANGRY);
  bool isSurprised = (currentMood == MOOD_SURPRISED);

  drawAnimeEye(lx, cy, 34, 42, blinkOpen, curLookX, curLookY, true,  isTeary, false, isAngry, isSurprised);
  drawAnimeEye(rx, cy, 34, 42, blinkOpen, curLookX, curLookY, false, isTeary, false, isAngry, isSurprised);

  if (currentMood == MOOD_SHY) {
    drawBlush(18, 90);
    drawBlush(110, 90);
    drawMouth(0);
  } else if (isSurprised) {
    drawMouth(2);
    canvas->setTextSize(2);
    canvas->setTextColor(C_GOLD);
    canvas->setCursor(60, 22);
    canvas->print("!");
  } else if (isAngry) {
    drawMouth(3);
    // Símbolo anime de raivinha no canto
    canvas->drawLine(108, 24, 113, 29, C_HEART);
    canvas->drawLine(118, 24, 113, 29, C_HEART);
    canvas->drawLine(108, 34, 113, 29, C_HEART);
    canvas->drawLine(118, 34, 113, 29, C_HEART);
    canvas->fillCircle(113, 29, 2, C_BG);
  } else if (isTeary) {
    drawMouth(3);
    canvas->setTextSize(1);
    canvas->setTextColor(C_FOOD);
    canvas->setCursor(32, 114);
    canvas->print("Fominha...");
  } else {
    drawMouth(0);
  }

  pushCanvas();
}

// ===================== TELA 2: PAPEL DE PAREDE (CASAL) =====================
void renderWallpaperScreen() {
  if (!wpNeedsDraw) return;
  wpNeedsDraw = false;

  if (hasWallpaper && LittleFS.exists("/wallpaper.bin")) {
    File f = LittleFS.open("/wallpaper.bin", "r");
    if (f && f.size() == 32768) {
      f.read((uint8_t*)canvas->getBuffer(), 32768);
      f.close();
      // Coração discreto no cantinho pra não tampar o rosto de vocês
      drawMiniHeart(117, 118, C_HEART);
      pushCanvas();
      return;
    }
    if (f) f.close();
  }

  // Tela padrão fofa enquanto ainda não subiu a foto
  canvas->fillScreen(C_BG);
  drawHeart(64, 46, 13, C_HEART);
  canvas->setTextSize(1);
  canvas->setTextColor(C_WHITE);
  canvas->setCursor(16, 78); canvas->print("Foto de Voces 2");
  canvas->setTextColor(C_GRAY);
  canvas->setCursor(10, 94); canvas->print("Segure K1 (3s) p/");
  canvas->setCursor(16, 106); canvas->print("subir no celular");
  pushCanvas();
}

// ===================== TELA 3: RELÓGIO & DIAS JUNTOS =====================
int calcDaysTogether() {
  if (pet.startDate.length() != 10) return -1;
  struct tm ti;
  if (!getLocalTime(&ti, 0) || ti.tm_year <= 120) return -1;

  int y = pet.startDate.substring(0, 4).toInt();
  int m = pet.startDate.substring(5, 7).toInt();
  int d = pet.startDate.substring(8, 10).toInt();
  if (y < 2000 || m < 1 || m > 12 || d < 1 || d > 31) return -1;

  struct tm startTm = {};
  startTm.tm_year = y - 1900;
  startTm.tm_mon  = m - 1;
  startTm.tm_mday = d;
  startTm.tm_hour = 12;

  struct tm nowTm = ti;
  nowTm.tm_hour = 12;
  nowTm.tm_min  = 0;
  nowTm.tm_sec  = 0;

  time_t tStart = mktime(&startTm);
  time_t tNow   = mktime(&nowTm);
  if (tNow < tStart) return 0;
  return (int)((tNow - tStart) / 86400L);
}

void renderClockScreen() {
  canvas->fillScreen(C_BG);
  EyePalette pal = PALETTES[pet.eyeColor];

  // Borda superior decorativa
  canvas->fillRoundRect(10, 8, 108, 22, 8, 0x18E3);
  canvas->setTextSize(1);
  canvas->setTextColor(pal.glowCol);
  int nw = pet.name.length() * 6;
  canvas->setCursor(max(14, (128 - nw) / 2), 15);
  canvas->print(pet.name);

  struct tm ti;
  if (ntpConfigured && getLocalTime(&ti, 0) && ti.tm_year > 120) {
    char hBuf[8], dBuf[14];
    snprintf(hBuf, sizeof(hBuf), "%02d:%02d", ti.tm_hour, ti.tm_min);
    snprintf(dBuf, sizeof(dBuf), "%02d/%02d/%04d", ti.tm_mday, ti.tm_mon + 1, ti.tm_year + 1900);

    canvas->setTextSize(3);
    canvas->setTextColor(C_WHITE);
    canvas->setCursor(19, 40);
    canvas->print(hBuf);

    canvas->setTextSize(1);
    canvas->setTextColor(C_GRAY);
    canvas->setCursor(34, 68);
    canvas->print(dBuf);
  } else {
    canvas->setTextSize(2);
    canvas->setTextColor(C_GRAY);
    canvas->setCursor(22, 44);
    canvas->print("--:--");
    canvas->setTextSize(1);
    canvas->setCursor(16, 68);
    canvas->print("Conecte no Wi-Fi");
  }

  // Cartão de Dias Juntos
  canvas->fillRoundRect(8, 86, 112, 34, 10, 0x2084);
  canvas->drawRoundRect(8, 86, 112, 34, 10, C_PINK);

  int days = calcDaysTogether();
  drawMiniHeart(16, 99, C_HEART);
  drawMiniHeart(105, 99, C_HEART);

  canvas->setTextSize(1);
  if (days >= 0) {
    String txt = String(days) + " dias";
    canvas->setTextColor(C_WHITE);
    canvas->setCursor((128 - txt.length() * 6) / 2, 93);
    canvas->print(txt);
    canvas->setTextColor(C_PINK);
    canvas->setCursor(46, 106);
    canvas->print("juntos");
  } else {
    canvas->setTextColor(C_PINK);
    canvas->setCursor(26, 94); canvas->print("Defina a data");
    canvas->setCursor(34, 106); canvas->print("no portal!");
  }

  pushCanvas();
}

// ===================== TELA 4: MINI-JOGO PEGA CORAÇÕES =====================
void resetGame() {
  playerX   = 64.0f;
  gameScore = 0;
  gameLives = 3;
  gameOver  = false;
  for (int i = 0; i < 4; i++) {
    gameItems[i].active = true;
    gameItems[i].x      = random(14, 114);
    gameItems[i].y      = -random(10, 95);
    gameItems[i].speed  = 1.6f + (i * 0.35f);
    gameItems[i].isGold = (random(0, 5) == 0);
  }
}

void updateAndRenderGame() {
  canvas->fillScreen(C_BG);

  if (gameOver) {
    canvas->setTextSize(2);
    canvas->setTextColor(C_PINK);
    canvas->setCursor(16, 26); canvas->print("FIM JOGO");

    canvas->setTextSize(1);
    canvas->setTextColor(C_WHITE);
    canvas->setCursor(26, 56); canvas->print("Pontos: "); canvas->print(gameScore);
    canvas->setTextColor(C_GOLD);
    canvas->setCursor(26, 70); canvas->print("Recorde: "); canvas->print(pet.highScore);

    canvas->setTextColor(C_GRAY);
    canvas->setCursor(12, 94); canvas->print("K1/K2: Jogar de novo");
    canvas->setCursor(26, 108); canvas->print("BOOT: Voltar");
    pushCanvas();
    return;
  }

  // Movimento suave segurando K1 (esq) ou K2 (dir)
  if (digitalRead(BTN_K1) == LOW) playerX = max(16.0f, playerX - 4.2f);
  if (digitalRead(BTN_K2) == LOW) playerX = min(112.0f, playerX + 4.2f);

  // HUD do jogo
  canvas->setTextSize(1);
  canvas->setTextColor(C_WHITE);
  canvas->setCursor(4, 3);
  canvas->print("Pts:"); canvas->print(gameScore);
  for (int i = 0; i < gameLives; i++) {
    drawMiniHeart(96 + i * 10, 3, C_HEART);
  }

  // Atualiza corações caindo
  for (int i = 0; i < 4; i++) {
    gameItems[i].y += gameItems[i].speed;

    // Checa colisão com o pegador
    if (gameItems[i].y >= 108 && gameItems[i].y <= 118 &&
        fabs(gameItems[i].x - playerX) < 16) {
      gameScore += gameItems[i].isGold ? 3 : 1;
      gameItems[i].y      = -random(10, 45);
      gameItems[i].x      = random(14, 114);
      gameItems[i].speed  = min(4.2f, 1.8f + gameScore * 0.05f);
      gameItems[i].isGold = (random(0, 5) == 0);
    } else if (gameItems[i].y > 126) {
      gameLives--;
      gameItems[i].y = -random(15, 50);
      gameItems[i].x = random(14, 114);
      if (gameLives <= 0) {
        gameOver = true;
        if (gameScore > pet.highScore) pet.highScore = gameScore;
        pet.carinho = min(100, pet.carinho + 15);
        savePetStats();
      }
    }

    drawMiniHeart((int)gameItems[i].x - 3, (int)gameItems[i].y, gameItems[i].isGold ? C_GOLD : C_PINK);
  }

  // Pegador do jogador
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillRoundRect((int)playerX - 14, 114, 28, 7, 3, pal.mainCol);
  canvas->drawRoundRect((int)playerX - 14, 114, 28, 7, 3, C_WHITE);

  pushCanvas();
}

// ===================== ESP-NOW (PERTO) + MQTT (LONGE) =====================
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
  peerInfo.channel = 0;
  peerInfo.encrypt = false;
  if (esp_now_add_peer(&peerInfo) == ESP_OK) espNowReady = true;
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length && i < 20; i++) msg += (char)payload[i];
  if (msg.length() == 0) msg = "Te amo!";
  strncpy(pendingLoveMsg, msg.c_str(), sizeof(pendingLoveMsg) - 1);
  pendingLoveMsg[sizeof(pendingLoveMsg) - 1] = '\0';
  pendingLoveRx = true;
}

void sendLoveToPartner() {
  const char* msg = LOVE_MSGS[loveMsgIdx];
  loveMsgIdx = (loveMsgIdx + 1) % NUM_LOVE_MSGS;

  if (espNowReady) {
    EspNowPacket pkt = {};
    strncpy(pkt.token, COUPLE_TOKEN, sizeof(pkt.token) - 1);
    strncpy(pkt.sender, MY_DEVICE_ID, sizeof(pkt.sender) - 1);
    strncpy(pkt.action, msg, sizeof(pkt.action) - 1);
    esp_now_send(broadcastAddr, (uint8_t*)&pkt, sizeof(pkt));
  }
  if (mqtt.connected()) {
    mqtt.publish(TOPIC_TX, msg);
  }

  currentScreen = SCR_PET;
  loveLabel     = String(msg);
  currentMood   = MOOD_LOVE;
  moodUntil     = millis() + 3000;
  wakeScreen();
}

void handleWifiAndMqtt() {
  unsigned long now = millis();

  if (WiFi.status() == WL_CONNECTED) {
    if (!ntpConfigured) {
      ntpConfigured = true;
      configTime(-3 * 3600, 0, "a.st1.ntp.br", "pool.ntp.org");
    }
    if (!mqtt.connected() && now - lastMqttTry > 12000) {
      lastMqttTry = now;
      String cid = "PetDela-" + String((uint32_t)ESP.getEfuseMac(), HEX);
      if (mqtt.connect(cid.c_str())) {
        mqtt.subscribe(TOPIC_RX);
      }
    }
    if (mqtt.connected()) mqtt.loop();
    return;
  }

  // Sem Wi-Fi: verifica se terminou escaneamento assíncrono
  if (wifiScanning) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      wifiScanning = false;
      int matchedSlot = -1;
      for (int i = 0; i < n && matchedSlot == -1; i++) {
        String found = WiFi.SSID(i);
        for (int s = 0; s < 3; s++) {
          if (wifiSsid[s].length() > 0 && found == wifiSsid[s]) {
            matchedSlot = s;
            break;
          }
        }
      }
      WiFi.scanDelete();

      if (matchedSlot >= 0) {
        WiFi.begin(wifiSsid[matchedSlot].c_str(), wifiPass[matchedSlot].c_str());
        wifiConnectUntil = now + 12000;
      } else {
        // Nenhuma casa salva por perto: fixa canal 1 pro ESP-NOW
        esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
      }
    }
    return;
  }

  // A cada 45s tenta encontrar uma das 3 redes salvas
  bool hasAnyWifi = (wifiSsid[0].length() > 0 || wifiSsid[1].length() > 0 || wifiSsid[2].length() > 0);
  if (hasAnyWifi && now > wifiConnectUntil && (now - lastWifiCheck > 45000 || lastWifiCheck == 0)) {
    lastWifiCheck = now;
    wifiScanning = true;
    WiFi.scanNetworks(true); // Assíncrono (não trava a tela!)
  }
}

// ===================== PORTAL WEB (MULTI-WIFI + FOTO + COR + OTA) =====================
const char HTML_PORTAL[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Chaveiro Anime</title>
<style>
  body{font-family:-apple-system,sans-serif;background:#0e0e14;color:#f4f4f8;padding:16px;max-width:440px;margin:auto}
  h2{text-align:center;color:#ff85c0;margin-bottom:14px}
  .card{background:#181824;padding:15px;border-radius:14px;margin-bottom:14px;border:1px solid #2a2a3d}
  h3{margin:0 0 10px 0;font-size:16px;color:#7de2ff}
  label{font-size:12px;color:#aaa;display:block;margin-top:8px}
  input,select,button{width:100%;padding:10px;margin:4px 0;border-radius:9px;border:none;box-sizing:border-box;font-size:14px}
  input,select{background:#252536;color:#fff}
  button{background:#ff66b2;color:#fff;font-weight:bold;cursor:pointer;margin-top:8px}
  .btn2{background:#00c2ff;color:#000}
  .btnOk{background:#22c55e;color:#000}
  .row{display:flex;gap:8px}
  canvas{display:block;margin:10px auto;border-radius:10px;border:2px solid #ff66b2;background:#000}
  .msg{font-size:13px;color:#4ade80;margin-top:6px;text-align:center}
</style></head><body>
  <h2>Chaveiro Pet Anime</h2>

  <div class="card">
    <h3>1. Redes Wi-Fi (ate 3 casas)</h3>
    <form id="fWifi">
      <label>Casa 1 (ex: Minha Casa - 2.4 GHz)</label>
      <div class="row"><input id="s0" placeholder="Nome Wi-Fi 1"><input id="p0" type="password" placeholder="Senha (vazio mantem)"></div>
      <label>Casa 2 (ex: Casa Dela - 2.4 GHz)</label>
      <div class="row"><input id="s1" placeholder="Nome Wi-Fi 2"><input id="p1" type="password" placeholder="Senha (vazio mantem)"></div>
      <label>Rede 3 (ex: Roteador Celular)</label>
      <div class="row"><input id="s2" placeholder="Nome Wi-Fi 3"><input id="p2" type="password" placeholder="Senha (vazio mantem)"></div>
      <button type="submit" class="btn2">Salvar Redes Wi-Fi</button>
      <div class="msg" id="mWifi"></div>
    </form>
  </div>

  <div class="card">
    <h3>2. Papel de Parede (Foto do Casal)</h3>
    <input type="file" id="wpFile" accept="image/*">
    <canvas id="pv" width="128" height="128"></canvas>
    <button type="button" id="btnWp">Enviar Foto pro Chaveiro</button>
    <div class="msg" id="mWp"></div>
  </div>

  <div class="card">
    <h3>3. Personalizar Bichinho e Casal</h3>
    <form id="fCust">
      <label>Nome do Bichinho</label>
      <input id="pname" maxlength="14" placeholder="Mochi">
      <label>Cor dos Olhinhos Anime</label>
      <select id="ecol">
        <option value="0">Ciano Neon</option>
        <option value="1">Rosa Sakura</option>
        <option value="2">Lilas Anime</option>
        <option value="3">Dourado</option>
        <option value="4">Esmeralda</option>
        <option value="5">Azul Ceu</option>
      </select>
      <label>Inicio do Namoro (Contador de Dias)</label>
      <input id="sdate" type="date">
      <button type="submit">Salvar Personalizacao</button>
      <div class="msg" id="mCust"></div>
    </form>
  </div>

  <div class="card">
    <h3>4. Atualizar Firmware (OTA .bin)</h3>
    <form method="POST" action="/update" enctype="multipart/form-data">
      <input type="file" name="firmware" accept=".bin" required>
      <button type="submit" class="btn2">Enviar Novo .bin</button>
    </form>
  </div>

  <button class="btnOk" onclick="fetch('/reboot').then(()=>alert('Reiniciando chaveiro!'))">Concluir e Voltar pro Bichinho</button>

<script>
let wpBuf = null;
fetch('/api/info').then(r=>r.json()).then(d=>{
  s0.value=d.s0||''; s1.value=d.s1||''; s2.value=d.s2||'';
  pname.value=d.name||'Mochi'; ecol.value=d.color||1; sdate.value=d.sdate||'';
});

fWifi.onsubmit = async (e) => {
  e.preventDefault();
  const fd = new URLSearchParams({s0:s0.value,p0:p0.value,s1:s1.value,p1:p1.value,s2:s2.value,p2:p2.value});
  const r = await fetch('/savewifi',{method:'POST',body:fd});
  mWifi.textContent = await r.text();
};

fCust.onsubmit = async (e) => {
  e.preventDefault();
  const fd = new URLSearchParams({name:pname.value,color:ecol.value,sdate:sdate.value});
  const r = await fetch('/savecustom',{method:'POST',body:fd});
  mCust.textContent = await r.text();
};

wpFile.onchange = (e) => {
  const file = e.target.files[0]; if(!file) return;
  const img = new Image();
  img.onload = () => {
    const ctx = pv.getContext('2d');
    const side = Math.min(img.width, img.height);
    const sx = (img.width - side) / 2, sy = (img.height - side) / 2;
    ctx.drawImage(img, sx, sy, side, side, 0, 0, 128, 128);
    const data = ctx.getImageData(0, 0, 128, 128).data;
    const out = new Uint8Array(128 * 128 * 2);
    let p = 0;
    for (let i = 0; i < data.length; i += 4) {
      const c = ((data[i] & 0xF8) << 8) | ((data[i+1] & 0xFC) << 3) | (data[i+2] >> 3);
      out[p++] = c & 0xFF;
      out[p++] = (c >> 8) & 0xFF;
    }
    wpBuf = out;
    mWp.textContent = 'Preview pronto! Clique em Enviar Foto.';
  };
  img.src = URL.createObjectURL(file);
};

btnWp.onclick = async () => {
  if (!wpBuf) { mWp.textContent = 'Escolha uma foto primeiro!'; return; }
  mWp.textContent = 'Enviando foto...';
  const fd = new FormData();
  fd.append('file', new Blob([wpBuf], {type:'application/octet-stream'}), 'wallpaper.bin');
  const r = await fetch('/upload_wp', {method:'POST', body:fd});
  mWp.textContent = await r.text();
};
</script></body></html>
)rawliteral";

void startOtaPortal() {
  otaMode = true;
  setBacklight(220);
  mqtt.disconnect();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Chaveiro-Pet-Setup", "12345678");

  canvas->fillScreen(C_BG);
  canvas->fillRoundRect(4, 4, 120, 20, 6, 0x2084);
  canvas->setTextColor(C_PINK);
  canvas->setTextSize(1);
  canvas->setCursor(16, 10); canvas->print("PORTAL DO PET");
  canvas->setTextColor(C_WHITE);
  canvas->setCursor(8, 34); canvas->print("Wi-Fi do chaveiro:");
  canvas->setTextColor(C_LOCAL);
  canvas->setCursor(8, 46); canvas->print("Chaveiro-Pet-Setup");
  canvas->setTextColor(C_WHITE);
  canvas->setCursor(8, 64); canvas->print("Senha: 12345678");
  canvas->setTextColor(C_OK);
  canvas->setCursor(8, 86); canvas->print("Abra no navegador:");
  canvas->setCursor(8, 98); canvas->print("http://192.168.4.1");
  pushCanvas();

  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html", HTML_PORTAL);
  });

  server.on("/api/info", HTTP_GET, []() {
    String j = "{";
    j += "\"s0\":\"" + wifiSsid[0] + "\",";
    j += "\"s1\":\"" + wifiSsid[1] + "\",";
    j += "\"s2\":\"" + wifiSsid[2] + "\",";
    j += "\"name\":\"" + pet.name + "\",";
    j += "\"color\":" + String(pet.eyeColor) + ",";
    j += "\"sdate\":\"" + pet.startDate + "\"";
    j += "}";
    server.send(200, "application/json", j);
  });

  server.on("/savewifi", HTTP_POST, []() {
    prefs.begin("wifi_v2", false);
    for (int i = 0; i < 3; i++) {
      String ns = server.arg("s" + String(i));
      String np = server.arg("p" + String(i));
      ns.trim();
      if (ns.length() == 0) {
        wifiSsid[i] = "";
        wifiPass[i] = "";
      } else {
        bool changedSsid = (ns != wifiSsid[i]);
        wifiSsid[i] = ns;
        if (np.length() > 0 || changedSsid) wifiPass[i] = np;
      }
      prefs.putString(("s" + String(i)).c_str(), wifiSsid[i]);
      prefs.putString(("p" + String(i)).c_str(), wifiPass[i]);
    }
    prefs.end();
    server.send(200, "text/plain", "Redes salvas! Clique em Concluir abaixo.");
  });

  server.on("/savecustom", HTTP_POST, []() {
    pet.name      = server.arg("name");
    if (pet.name.length() == 0) pet.name = "Mochi";
    pet.eyeColor  = constrain(server.arg("color").toInt(), 0, 5);
    pet.startDate = server.arg("sdate");

    prefs.begin("pet_v2", false);
    prefs.putString("name", pet.name);
    prefs.putInt("color", pet.eyeColor);
    prefs.putString("sdate", pet.startDate);
    prefs.end();
    server.send(200, "text/plain", "Personalizacao salva!");
  });

  server.on("/upload_wp", HTTP_POST, []() {
    hasWallpaper = LittleFS.exists("/wallpaper.bin");
    server.send(200, "text/plain", hasWallpaper ? "Foto salva no chaveiro! <3" : "Erro ao salvar foto.");
  }, []() {
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) {
      wpUploadFile = LittleFS.open("/wallpaper.bin", "w");
    } else if (u.status == UPLOAD_FILE_WRITE) {
      if (wpUploadFile) wpUploadFile.write(u.buf, u.currentSize);
    } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
      if (wpUploadFile) wpUploadFile.close();
    }
  });

  server.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError();
    server.send(200, "text/plain", ok ? "Atualizado! Reiniciando..." : "Erro na atualizacao.");
    delay(800);
    ESP.restart();
  }, []() {
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) {
      canvas->fillScreen(C_BG);
      canvas->setTextColor(C_GOLD);
      canvas->setCursor(16, 58); canvas->print("Atualizando...");
      pushCanvas();
      Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (u.status == UPLOAD_FILE_WRITE) {
      Update.write(u.buf, u.currentSize);
    } else if (u.status == UPLOAD_FILE_END) {
      Update.end(true);
    }
  });

  server.on("/reboot", HTTP_GET, []() {
    server.send(200, "text/plain", "OK");
    delay(400);
    ESP.restart();
  });

  server.begin();
}

// ===================== LEITURA DOS BOTÕES =====================
void handleButtons() {
  static bool k1DownPrev = false, k2DownPrev = false, btDownPrev = false;
  static unsigned long k1Start = 0, k2Start = 0, btStart = 0;
  static bool k2LongFired = false, btLongFired = false;

  bool k1 = (digitalRead(BTN_K1) == LOW);
  bool k2 = (digitalRead(BTN_K2) == LOW);
  bool bt = (digitalRead(BTN_BOOT) == LOW);

  // Se a tela estava apagada, o primeiro toque só acorda
  if (screenSleeping && (k1 || k2 || bt)) {
    wakeScreen();
    delay(250);
    return;
  }

  // ---- K1 ----
  if (k1 && !k1DownPrev) {
    k1DownPrev = true;
    k1Start = millis();
  } else if (k1 && k1DownPrev && (millis() - k1Start > 3000)) {
    startOtaPortal();
    return;
  } else if (!k1 && k1DownPrev) {
    k1DownPrev = false;
    unsigned long dur = millis() - k1Start;
    if (dur > 40 && dur < 2500) {
      wakeScreen();
      if (currentScreen == SCR_GAME && gameOver) {
        resetGame();
      } else if (currentScreen == SCR_PET) {
        pet.carinho = min(100, pet.carinho + 15);
        pet.energia = min(100, pet.energia + 5);
        int r = random(0, 3);
        currentMood = (r == 0) ? MOOD_HAPPY : (r == 1 ? MOOD_SHY : MOOD_WINK);
        moodUntil   = millis() + 2600;
        savePetStats();
      }
    }
  }

  // ---- K2 ----
  if (k2 && !k2DownPrev) {
    k2DownPrev  = true;
    k2LongFired = false;
    k2Start     = millis();
  } else if (k2 && k2DownPrev && !k2LongFired && currentScreen != SCR_GAME && (millis() - k2Start > 1100)) {
    // Segurar K2 troca de tela
    k2LongFired = true;
    wakeScreen();
    currentScreen = (ScreenMode)((currentScreen + 1) % 4);
    if (currentScreen == SCR_WALLPAPER) wpNeedsDraw = true;
    if (currentScreen == SCR_GAME) resetGame();
  } else if (!k2 && k2DownPrev) {
    k2DownPrev = false;
    unsigned long dur = millis() - k2Start;
    if (!k2LongFired && dur > 40) {
      wakeScreen();
      if (currentScreen == SCR_GAME && gameOver) {
        resetGame();
      } else if (currentScreen == SCR_PET) {
        pet.fome    = min(100, pet.fome + 20);
        pet.energia = min(100, pet.energia + 10);
        currentMood = MOOD_EAT;
        moodUntil   = millis() + 2400;
        savePetStats();
      }
    }
  }

  // ---- BOOT ----
  if (bt && !btDownPrev) {
    btDownPrev  = true;
    btLongFired = false;
    btStart     = millis();
  } else if (bt && btDownPrev && !btLongFired && currentScreen == SCR_PET && (millis() - btStart > 1300)) {
    // Segurar BOOT faz brincadeira / graça na hora
    btLongFired = true;
    wakeScreen();
    int r = random(0, 3);
    currentMood = (r == 0) ? MOOD_PLAY_STAR : (r == 1 ? MOOD_PLAY_MUSIC : MOOD_SURPRISED);
    moodUntil   = millis() + (r == 2 ? 2200 : 7500);
  } else if (!bt && btDownPrev) {
    btDownPrev = false;
    unsigned long dur = millis() - btStart;
    if (!btLongFired && dur > 40) {
      wakeScreen();
      if (currentScreen == SCR_GAME) {
        currentScreen = SCR_PET;
      } else {
        sendLoveToPartner();
      }
    }
  }
}

// ===================== SETUP & LOOP =====================
void setup() {
  Serial.begin(115200);

  pinMode(BTN_K1, INPUT_PULLUP);
  pinMode(BTN_K2, INPUT_PULLUP);
  pinMode(BTN_BOOT, INPUT_PULLUP);
  pinMode(TFT_BL, OUTPUT);
  analogWrite(TFT_BL, 220);

  LittleFS.begin(true);

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  // Limpa memória inteira do controlador ST7735 p/ remover borda clara
  tft.initR(INITR_BLACKTAB);
  tft.setSPISpeed(27000000);
  tft.fillScreen(C_BG);
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0);
  tft.fillScreen(C_BG);

  canvas = new GFXcanvas16(128, 128);
  loadSettings();

  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
  setupEspNow();
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);

  lastInteract = millis();
  lastAutoPlay = millis();
}

void loop() {
  if (otaMode) {
    server.handleClient();
    return;
  }

  unsigned long now = millis();

  // 1. Mantém Multi-Wi-Fi + MQTT sem travar a tela
  handleWifiAndMqtt();

  // 2. Checa se chegou coração/recado (ESP-NOW ou MQTT)
  if (pendingLoveRx) {
    pendingLoveRx = false;
    wakeScreen();
    currentScreen = SCR_PET;
    loveLabel     = String(pendingLoveMsg);
    pet.carinho   = min(100, pet.carinho + 10);
    currentMood   = MOOD_LOVE;
    moodUntil     = now + 5000;
    savePetStats();
  }

  // 3. Botões
  handleButtons();

  // 4. Decaimento lento do Tamagotchi (a cada 15 min)
  if (now - lastDecay > 900000UL) {
    lastDecay   = now;
    pet.fome    = max(0, pet.fome - 2);
    pet.carinho = max(0, pet.carinho - 1);
    pet.energia = max(0, pet.energia - 1);
    savePetStats();
  }

  // 5. Economia de bateria (apaga tela após 3 min sem mexer)
  if (currentScreen != SCR_GAME) {
    if (now - lastInteract > 180000UL) {
      if (!screenSleeping) {
        screenSleeping = true;
        setBacklight(0);
      }
      delay(40);
      return;
    } else if (currentScreen == SCR_PET && now - lastInteract > 45000UL) {
      setBacklight(55); // Brilho suave dormindo
    }
  }

  // 6. Atualização de quadros (~25 FPS suaves)
  if (now - lastFrame < 40) return;
  lastFrame = now;

  if (currentScreen == SCR_WALLPAPER) {
    renderWallpaperScreen();
    return;
  }

  if (currentScreen == SCR_CLOCK) {
    renderClockScreen();
    return;
  }

  if (currentScreen == SCR_GAME) {
    updateAndRenderGame();
    return;
  }

  // ---- Lógica de humor e vida própria do Pet ----
  if (now > moodUntil) {
    if (now - lastInteract > 45000UL) {
      currentMood = MOOD_SLEEP;
    } else if (pet.fome < 15) {
      currentMood = MOOD_ANGRY;
    } else if (pet.fome < 30) {
      currentMood = MOOD_HUNGRY;
    } else {
      currentMood = MOOD_NORMAL;
      // Brincadeira autônoma a cada ~35 segundos quando bem cuidado
      if (now - lastAutoPlay > 35000UL) {
        lastAutoPlay = now;
        int act = random(0, 3);
        if (act == 0) { currentMood = MOOD_PLAY_STAR;  moodUntil = now + 8000; }
        else if (act == 1) { currentMood = MOOD_PLAY_MUSIC; moodUntil = now + 6000; }
        else { currentMood = MOOD_WINK; moodUntil = now + 1800; }
      }
    }
  }

  // Piscada suave (animação frame a frame)
  if (blinkDir == 0 && now - lastBlink > nextBlinkDelay) {
    blinkDir = -1;
  } else if (blinkDir == -1) {
    blinkOpen -= 0.34f;
    if (blinkOpen <= 0.0f) { blinkOpen = 0.0f; blinkDir = 1; }
  } else if (blinkDir == 1) {
    blinkOpen += 0.34f;
    if (blinkOpen >= 1.0f) {
      blinkOpen = 1.0f;
      blinkDir = 0;
      lastBlink = now;
      nextBlinkDelay = random(2400, 5800);
    }
  }

  // Olhar aleatório suave quando normal/fome
  if ((currentMood == MOOD_NORMAL || currentMood == MOOD_HUNGRY) && now - lastLook > 3200) {
    lastLook = now;
    tgtLookX = (float)random(-9, 10);
    tgtLookY = (float)random(-5, 6);
  } else if (currentMood == MOOD_SHY) {
    tgtLookX = 6.0f;
    tgtLookY = 5.0f;
  } else if (currentMood != MOOD_PLAY_STAR && currentMood != MOOD_NORMAL && currentMood != MOOD_HUNGRY) {
    tgtLookX = 0.0f;
    tgtLookY = 0.0f;
  }

  renderPetScreen();
}
