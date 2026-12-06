// ===================== CHAVEIRO PET ANIME v4 (DELE + LAB) =====================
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
#include <sys/time.h>

// ===================== PINAGEM SPOTPEAR ESP32-C3 1.44" =====================
#define TFT_SCLK  3
#define TFT_MOSI  4
#define TFT_CS    2
#define TFT_DC    0
#define TFT_RST   5

#define BTN_K1    8   // Clique: Carinho (3x=Combo) / Ant | Seg 3s: Portal Web
#define BTN_K2    10  // Clique: Comida / Prox            | Seg 0.8s: Menu Apps
#define BTN_BOOT  9   // Clique: Mandar Amor / OK / Sair  | Seg 1.2s: Brincar

// ===================== CONFIGURACOES DO CASAL =====================
const char* COUPLE_TOKEN = "CASAL_CHAVEIRO_9482";
const char* MQTT_BROKER  = "broker.emqx.io";
const int   MQTT_PORT    = 1883;
const char* TOPIC_RX     = "casal/CHAVEIRO_9482/para_ele";
const char* TOPIC_TX     = "casal/CHAVEIRO_9482/para_ela";
const char* MY_DEVICE_ID = "DELE";

const char* LOVE_MSGS[] = {
  "Saudade <3", "Te amo!", "Bebe agua!", "Vem ca <3", "Pensei em vc", "Me da um bjo"
};
const int NUM_LOVE_MSGS = 6;

const char* CHAT_QUICK_MSGS[] = {
  "Oi amor!", "Te amo <3", "Saudade!", "Bebe agua!",
  "Comeu ja?", "Pensei em vc", "Manda bjo", "Vem ca <3",
  "To chegando", "Bom dia!", "Boa noite", "Me liga?",
  "Haha <3", "Sim!", "Nao :P", "Bora Jokenpo!"
};
const int NUM_CHAT_QUICK = 16;

const char* DEFAULT_NOTES[] = {
  "Seu sorriso melhora qualquer dia meu.",
  "Amo cada segundo que passo com voce.",
  "Voce e minha pessoa favorita no mundo.",
  "Obrigado por ser tao incrivel comigo.",
  "Meu lugar favorito e do seu lado.",
  "Te escolheria mil vezes de novo.",
  "Voce deixa minha vida mais leve.",
  "Saudade do seu abraco apertado.",
  "Voce e linda demais, nunca esqueca.",
  "Mal posso esperar pra te ver de novo.",
  "Nosso jeitinho junto e unico.",
  "Pensei em voce agora mesmo <3",
  "Com voce ate o dia chato fica bom.",
  "Voce e meu porto seguro.",
  "Te amo hoje e sempre!"
};
const int NUM_DEFAULT_NOTES = 15;

const char* ORACLE_ANSWERS[] = {
  "Com certeza sim!", "Sem duvida nenhuma!", "Ela ta pensando em vc",
  "Vai dar super certo!", "Sinais dizem que SIM", "Confia no coracao <3",
  "Talvez mais tarde...", "Pergunta de novo!", "Manda um beijo antes",
  "Hoje e dia de sorte", "Melhor esperar pouco", "Aposta que sim!"
};
const int NUM_ORACLE = 12;

// ===================== CORES E PALETAS ANIME =====================
struct EyePalette { uint16_t mainCol, darkCol, glowCol; };
const EyePalette PALETTES[8] = {
  {0x06FF, 0x03B3, 0x87FF}, // 0 Ciano
  {0xF995, 0xA0AA, 0xFDFE}, // 1 Rosa Sakura
  {0xB39F, 0x6193, 0xE6BF}, // 2 Lilas
  {0xFD40, 0xB320, 0xFFE8}, // 3 Dourado
  {0x07EC, 0x04A6, 0x9FF5}, // 4 Esmeralda
  {0x3C9F, 0x1A73, 0xA6DF}, // 5 Azul Ceu
  {0xF846, 0x9002, 0xFC92}, // 6 Rubi Carmim
  {0x2FF6, 0x0C8E, 0xAFFC}  // 7 Menta Neon
};
const int NUM_PALETTES = 8;
const char* PALETTE_NAMES[8] = {
  "Ciano", "Sakura", "Lilas", "Dourado", "Esmeralda", "Azul Ceu", "Rubi", "Menta"
};

const int NUM_ACCESSORIES = 11;
const char* ACC_NAMES[11] = {
  "Auto (Niv)", "Nenhum", "Lacinho", "Gatinho", "Coroa",
  "Aureola", "Coelho", "Bone", "Florzinha", "Chifrinhos", "Oculos"
};

const int NUM_BG_STYLES = 4;
const char* BG_NAMES[4] = {"Auto Noite", "Estrelas", "Coracoes", "Preto Puro"};

const int NUM_MOUTH_STYLES = 4;
const char* MOUTH_NAMES[4] = {"Gatinho :3", "Sorriso", "Fofinha", "Tranquila"};

#define C_BG     0x0000
#define C_CARD   0x18E3
#define C_CARD2  0x2084
#define C_WHITE  0xFFFF
#define C_PUPIL  0x0841
#define C_TRACK  0x2104
#define C_GRAY   0x7BEF
#define C_DGRAY  0x39E7
#define C_HEART  0xF80A
#define C_PINK   0xFB56
#define C_BLUSH  0xFA34
#define C_FOOD   0xFD20
#define C_GOLD   0xFFE0
#define C_OK     0x07E0
#define C_LOCAL  0x05FF
#define C_TEAR   0x87FF
#define C_MINT   0x57EA

// ===================== OBJETOS GLOBAIS =====================
Adafruit_ST7735 tft(&SPI, TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16* canvas = nullptr;
Preferences prefs;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
WebServer server(80);
File wpUploadFile;

// ===================== ESTADOS =====================
enum AppMode {
  APP_PET=0, APP_CHAT, APP_STYLE, APP_ALBUM,
  APP_CLOCK, APP_NOTES, APP_CATCH, APP_RPS,
  APP_ORACLE, APP_ZEN, APP_MENU
};
#define NUM_MENU_APPS 10

enum Mood {
  MOOD_NORMAL, MOOD_HAPPY, MOOD_SUPER_LOVE, MOOD_LOVE, MOOD_WINK,
  MOOD_SURPRISED, MOOD_SHY, MOOD_EAT, MOOD_HUNGRY, MOOD_ANGRY,
  MOOD_SLEEP, MOOD_PLAY_STAR, MOOD_PLAY_MUSIC, MOOD_YAWN, MOOD_SNEEZE, MOOD_CURIOUS,
  MOOD_SPARKLE, MOOD_DIZZY, MOOD_COOL, MOOD_GIGGLE, MOOD_BUTTERFLY, MOOD_KISS
};

struct PetData {
  int fome=85, carinho=85, xp=0, level=1, eyeColor=0, accessory=0;
  int bgStyle=0, mouthStyle=0;
  int highScore=0, sleepSec=60, sleepStyle=0;
  String name="Mochi", startDate="";
};

PetData pet;
AppMode currentApp = APP_PET;
Mood currentMood   = MOOD_NORMAL;
int menuCursor     = 0;
int styleCursor    = 0;

String wifiSsid[3] = {"","",""}, wifiPass[3] = {"","",""};
bool wifiScanning=false, ntpConfigured=false, espNowReady=false, otaMode=false;
unsigned long lastWifiCheck=0, wifiConnectUntil=0, lastMqttTry=0;

bool hasPhoto[3] = {false,false,false};
int curPhotoIdx = 0;
bool albumNeedsDraw = true;

String notesList[20];
int notesCount=0, curNoteIdx=0;

bool screenSleeping=false, ignoreUntilRelease=false;
unsigned long lastInteract=0, lastBattTick=0, lastBattSave=0, lastTimeSave=0, lastSleepClock=0;
float battPct = 100.0f;

float curLookX=0, curLookY=0, tgtLookX=0, tgtLookY=0, blinkOpen=1.0f, starAngle=0;
int blinkDir=0, petCombo=0, snackType=0, loveMsgIdx=0;
unsigned long lastBlink=0, nextBlinkDelay=2800, lastLook=0, lastAutoPlay=0;
unsigned long moodUntil=0, moodStart=0, lastDecay=0, lastFrame=0, lastPetClick=0;
String loveLabel = "Saudade <3";

// ---- Chat do Casal (ESP-NOW + MQTT + Teclado Livre) ----
String chatLog[8];
int chatLogN = 0;
int chatQuickSel = 0;
bool unreadChat = false;
bool chatCompose = false;
static const char CHAT_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 !?.<3:-";
#define CHAT_NCH   ((int)(sizeof(CHAT_CHARS) - 1))
#define CHAT_WHEEL (CHAT_NCH + 3)   // + APAGAR, ENVIAR, SAIR
int chatEditIdx = 0;
String chatEditBuf = "";
unsigned long chatRepAt = 0;

// ---- Mini-Jogo 1: Pega Coracoes ----
struct FallingItem { float x, y, speed; bool isGold; };
FallingItem catchItems[4];
float playerX=64.0f;
int catchScore=0, catchLives=3;
bool catchOver=false;

// ---- Mini-Jogo 2: Jokenpo (1P vs Pet e 2P Casal via ESP-NOW/MQTT) ----
int rpsPlayerPick=0, rpsBotPick=0, rpsState=0, rpsWins=0;
unsigned long rpsTimer=0;
bool rpsMulti = false;          // false=1P (Pet), true=2P (Casal)
bool rpsModeSelect = true;      // tela inicial escolhendo 1P ou 2P
int rpsModeCursor = 0;          // 0=1P, 1=2P
uint16_t rps2Round = 1;
bool rps2MyLocked = false;
int  rps2MyPick = 0;
bool rps2OppLocked = false;
int  rps2OppPick = 0;
uint16_t rps2OppRound = 0;
unsigned long rps2OppAt = 0;
unsigned long rps2ResendAt = 0;
int rps2MyWins = 0, rps2OppWins = 0;
bool rps2InvitePending = false;

// ---- Oraculo & Zen ----
int oracleState=0, oracleIdx=0, torchColorIdx=0, clockTheme=0;
unsigned long oracleTimer=0;
bool zenTorchMode=false;

// ---- Fila segura de pacotes recebidos (ESP-NOW callback roda na task Wi-Fi) ----
#define RX_Q_SZ 6
typedef struct __attribute__((packed)) { char token[24]; char sender[8]; char action[32]; } EspNowPacket;
uint8_t broadcastAddr[] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
static char rxQueue[RX_Q_SZ][33];
static volatile uint8_t rxQHead = 0, rxQTail = 0;
static portMUX_TYPE rxQMux = portMUX_INITIALIZER_UNLOCKED;
static String lastRxDedup = "";
static unsigned long lastRxDedupMs = 0;

void enqueuePartnerRaw(const char* raw, size_t len) {
  if (!raw || len == 0) return;
  if (len > 32) len = 32;
  portENTER_CRITICAL(&rxQMux);
  uint8_t h = rxQHead, nx = (h + 1) % RX_Q_SZ;
  if (nx != rxQTail) {
    memcpy(rxQueue[h], raw, len);
    rxQueue[h][len] = '\0';
    rxQHead = nx;
  }
  portEXIT_CRITICAL(&rxQMux);
}

// ===================== UTILITARIOS =====================
String stripAccents(const String& in) {
  String out; out.reserve(in.length());
  for (size_t i=0; i<in.length(); i++) {
    uint8_t c = (uint8_t)in[i];
    if (c == 0xC3 && i+1 < in.length()) {
      uint8_t n = (uint8_t)in[++i];
      if      (n>=0xA0 && n<=0xA5) out+='a'; else if (n>=0xA8 && n<=0xAB) out+='e';
      else if (n>=0xAC && n<=0xAF) out+='i'; else if (n>=0xB2 && n<=0xB6) out+='o';
      else if (n>=0xB9 && n<=0xBC) out+='u'; else if (n==0xA7) out+='c';
      else if (n>=0x80 && n<=0x85) out+='A'; else if (n>=0x88 && n<=0x8B) out+='E';
      else if (n>=0x8C && n<=0x8F) out+='I'; else if (n>=0x92 && n<=0x96) out+='O';
      else if (n>=0x99 && n<=0x9C) out+='U'; else if (n==0x87) out+='C';
    } else if (c>=32 && c<=126) out += (char)c;
  }
  return out;
}

String jsonEsc(const String& s) {
  String o; o.reserve(s.length()+8);
  for (size_t i=0; i<s.length(); i++) {
    char c = s[i];
    if (c=='\"') o+="\\\""; else if (c=='\\') o+="\\\\";
    else if (c=='\n') o+="\\n"; else if (c!='\r') o+=c;
  }
  return o;
}

// ---- Tempo real e easing (animacao independente da taxa de quadros) ----
#define FRAME_MS 33                 // alvo ~30 fps
float gDt = 0.033f;                 // segundos desde o quadro anterior (limitado a 1..100 ms)
static inline float easeOut(float t)   { t = fminf(1.0f, fmaxf(0.0f, t)); float u = 1.0f - t; return 1.0f - u*u*u; }
static inline float easeInOut(float t) { t = fminf(1.0f, fmaxf(0.0f, t)); return t*t*(3.0f - 2.0f*t); }
static inline float easeOutBack(float t) {          // sobe passando um pouco e assenta (efeito mola)
  t = fminf(1.0f, fmaxf(0.0f, t)); const float c1 = 1.70158f, c3 = c1 + 1.0f; float u = t - 1.0f;
  return 1.0f + c3*u*u*u + c1*u*u;
}
static inline float smoothK(float rate) { return 1.0f - expf(-rate * gDt); }   // suavizacao exponencial

// ---- Envio otimizado ao display ----
// So transmite por SPI as faixas de linhas que mudaram desde o quadro anterior.
// Tela parada = 0 bytes enviados. Refresh completo a cada 20 s para limpar qualquer ruido.
uint16_t* prevFrame = nullptr;
void pushCanvas() {
  uint16_t* cur = canvas->getBuffer();
  static uint32_t lastFull = 0;
  uint32_t t = millis();
  if (!prevFrame || t - lastFull > 20000UL) {
    lastFull = t;
    tft.drawRGBBitmap(0, 0, cur, 128, 128);
    if (prevFrame) memcpy(prevFrame, cur, 128 * 128 * 2);
    return;
  }
  int y = 0;
  tft.startWrite();
  while (y < 128) {
    while (y < 128 && memcmp(cur + y * 128, prevFrame + y * 128, 256) == 0) y++;
    if (y >= 128) break;
    int y0 = y, last = y;
    while (y < 128 && (y - last) < 4) {            // junta faixas separadas por menos de 4 linhas iguais
      if (memcmp(cur + y * 128, prevFrame + y * 128, 256) != 0) last = y;
      y++;
    }
    int h = last - y0 + 1;
    tft.setAddrWindow(0, y0, 128, h);
    tft.writePixels(cur + y0 * 128, 128 * h);
    memcpy(prevFrame + y0 * 128, cur + y0 * 128, 256 * h);
    y = last + 1;
  }
  tft.endWrite();
}

void drawCenter(const String& txt, int y, uint16_t col, int sz=1) {
  String cl = stripAccents(txt);
  int w = (int)cl.length() * 6 * sz;
  canvas->setTextSize(sz);
  canvas->setTextColor(col);
  canvas->setCursor(max(2, (128 - w) / 2), y);
  canvas->print(cl);
}

void drawWrapped(const String& raw, int y, int maxCols, uint16_t col, int lh=13) {
  String t = stripAccents(raw);
  int pos=0, len=t.length();
  while (pos < len && y < 112) {
    while (pos < len && t[pos]==' ') pos++;
    int end = min(len, pos + maxCols);
    if (end < len) { int sp = t.lastIndexOf(' ', end); if (sp > pos) end = sp; }
    String line = t.substring(pos, end); line.trim();
    drawCenter(line, y, col, 1);
    y += lh; pos = end;
  }
}

void drawHeart(int x, int y, int r, uint16_t col) {
  canvas->fillCircle(x-r, y-r/2, r, col);
  canvas->fillCircle(x+r, y-r/2, r, col);
  canvas->fillTriangle(x-2*r, y-r/3, x+2*r, y-r/3, x, y+2*r, col);
}

void drawMiniHeart(int x, int y, uint16_t col) {
  canvas->fillRect(x+1,y,2,1,col); canvas->fillRect(x+4,y,2,1,col);
  canvas->fillRect(x,y+1,7,2,col); canvas->fillRect(x+1,y+3,5,1,col);
  canvas->fillRect(x+2,y+4,3,1,col); canvas->drawPixel(x+3,y+5,col);
}

void drawMiniFood(int x, int y) {
  canvas->fillRect(x+2,y,3,1,C_OK); canvas->fillRect(x+1,y+1,5,2,C_FOOD);
  canvas->fillRect(x+2,y+3,3,2,C_FOOD); canvas->drawPixel(x+3,y+5,C_FOOD);
  canvas->drawPixel(x+2,y+2,C_GOLD);
}

void drawBattery(int x, int y, int pct) {
  pct = constrain(pct, 0, 100);
  uint16_t fc = (pct<=20) ? C_HEART : (pct<=50 ? C_GOLD : C_OK);
  canvas->drawRoundRect(x, y, 18, 8, 2, C_GRAY);
  canvas->fillRect(x+18, y+2, 2, 4, C_GRAY);
  int w = map(pct, 0, 100, 0, 14);
  if (w > 0) canvas->fillRect(x+2, y+2, w, 4, fc);
}

void drawBlush(int cx, int cy) {
  canvas->fillRoundRect(cx-8, cy-3, 16, 6, 3, C_BLUSH);
  canvas->drawLine(cx-5, cy+1, cx-3, cy-2, C_WHITE);
  canvas->drawLine(cx-1, cy+1, cx+1, cy-2, C_WHITE);
  canvas->drawLine(cx+3, cy+1, cx+5, cy-2, C_WHITE);
}

void drawSnack(int cx, int cy, int t) {
  if (t==0) { // Morango
    canvas->fillCircle(cx,cy,6,C_HEART); canvas->fillTriangle(cx-5,cy+2,cx+5,cy+2,cx,cy+8,C_HEART);
    canvas->fillRect(cx-4,cy-7,8,3,C_OK); canvas->drawPixel(cx-2,cy,C_GOLD); canvas->drawPixel(cx+2,cy+1,C_GOLD);
  } else if (t==1) { // Bolinho
    canvas->fillRoundRect(cx-7,cy,14,7,2,C_FOOD); canvas->fillRoundRect(cx-7,cy-4,14,5,2,C_PINK);
    canvas->fillCircle(cx,cy-6,3,C_HEART);
  } else if (t==2) { // Sushi
    canvas->fillRoundRect(cx-8,cy-2,16,9,3,C_WHITE); canvas->fillRect(cx-3,cy-2,6,9,C_PUPIL);
    canvas->fillRoundRect(cx-7,cy-5,14,4,2,C_FOOD);
  } else if (t==3) { // Sorvete
    canvas->fillTriangle(cx-5,cy+1,cx+5,cy+1,cx,cy+10,C_FOOD);
    canvas->fillCircle(cx,cy-2,6,C_PINK); canvas->fillCircle(cx-2,cy-4,2,C_WHITE);
  } else if (t==4) { // Fatia de Pizza
    canvas->fillTriangle(cx-7,cy-5,cx+7,cy-5,cx,cy+9,C_GOLD);
    canvas->fillRoundRect(cx-8,cy-7,16,3,1,C_FOOD);
    canvas->fillCircle(cx-2,cy-1,2,C_HEART); canvas->fillCircle(cx+2,cy+2,2,C_HEART);
  } else { // Boba Tea
    canvas->fillRoundRect(cx-5,cy-4,10,12,2,C_PINK);
    canvas->drawFastHLine(cx-6,cy-4,12,C_WHITE);
    canvas->drawLine(cx+1,cy-4,cx+3,cy-10,C_MINT); canvas->drawLine(cx+2,cy-4,cx+4,cy-10,C_MINT);
    canvas->fillCircle(cx-2,cy+5,1,C_PUPIL); canvas->fillCircle(cx+1,cy+6,1,C_PUPIL); canvas->fillCircle(cx+3,cy+4,1,C_PUPIL);
  }
}

void chatPush(const char* prefix, const String& raw) {
  String s = String(prefix) + stripAccents(raw);
  for (unsigned i = 0; i < s.length(); i++) if ((uint8_t)s[i] < 32) s[i] = ' ';
  for (int pos = 0; pos < 42 && (pos == 0 || pos < (int)s.length()); pos += 20) {
    if (chatLogN == 8) { for (int i = 1; i < 8; i++) chatLog[i - 1] = chatLog[i]; chatLogN = 7; }
    chatLog[chatLogN++] = s.substring(pos, min((int)s.length(), pos + 20));
  }
}

// ===================== ENERGIA, SLEEP & BATERIA =====================
void enterScreenSleep() {
  if (screenSleeping) return;
  screenSleeping = true;
  canvas->fillScreen(C_BG);
  pushCanvas();
  setCpuFrequencyMhz(80);
  esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
  lastSleepClock = 0;
}

void wakeScreen() {
  lastInteract = millis();
  if (screenSleeping) {
    screenSleeping = false;
    setCpuFrequencyMhz(160);
    esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
    if (currentApp == APP_ALBUM) albumNeedsDraw = true;
  }
}

void renderSleepOverlay() {
  if (pet.sleepStyle == 0) return;
  unsigned long now = millis();
  if (now - lastSleepClock < 5000 && lastSleepClock != 0) return;
  lastSleepClock = now;
  canvas->fillScreen(C_BG);
  struct tm ti;
  if (getLocalTime(&ti, 0) && ti.tm_year > 120) {
    char buf[6]; snprintf(buf, sizeof(buf), "%02d:%02d", ti.tm_hour, ti.tm_min);
    int dx = 20 + ((ti.tm_min * 7) % 36), dy = 40 + ((ti.tm_min * 11) % 44);
    canvas->setTextSize(2); canvas->setTextColor(C_DGRAY);
    canvas->setCursor(dx, dy); canvas->print(buf);
  }
  pushCanvas();
}

void saveBatteryEst() {
  prefs.begin("pet_v3", false); prefs.putFloat("batt", battPct); prefs.end();
}

void updateBatteryAndClockSave() {
  unsigned long now = millis();
  if (now - lastBattTick >= 5000UL) {
    float dtH = (now - lastBattTick) / 3600000.0f;
    lastBattTick = now;
    float mA = screenSleeping ? 42.0f : 78.0f;
    battPct = max(0.0f, battPct - (mA * dtH / 300.0f) * 100.0f);
    if (now - lastBattSave > 300000UL) { lastBattSave = now; saveBatteryEst(); }
  }
  if (now - lastTimeSave > 60000UL) {
    lastTimeSave = now;
    time_t curT = time(nullptr);
    if (curT > 1700000000L) {
      prefs.begin("pet_v3", false); prefs.putULong("lastEpoch", (unsigned long)curT); prefs.end();
    }
  }
}

void addPetXP(int amt) {
  pet.xp += amt;
  int need = pet.level * 100;
  if (pet.xp >= need && pet.level < 99) {
    pet.xp -= need; pet.level++;
    loveLabel = "Nivel " + String(pet.level) + "!";
    currentMood = MOOD_SUPER_LOVE;
    moodStart = millis(); moodUntil = millis() + 3500;
  }
}

// ===================== MEMORIA =====================
void loadNotes() {
  notesCount = 0;
  if (LittleFS.exists("/notes.txt")) {
    File f = LittleFS.open("/notes.txt", "r");
    if (f) {
      while (f.available() && notesCount < 20) {
        String ln = f.readStringUntil('\n'); ln.trim();
        if (ln.length() > 0) notesList[notesCount++] = ln;
      }
      f.close();
    }
  }
  if (notesCount == 0) {
    for (int i=0; i<NUM_DEFAULT_NOTES; i++) notesList[notesCount++] = DEFAULT_NOTES[i];
  }
}

void refreshPhotoFlags() {
  if (LittleFS.exists("/wallpaper.bin") && !LittleFS.exists("/wp0.bin"))
    LittleFS.rename("/wallpaper.bin", "/wp0.bin");
  for (int i=0; i<3; i++) hasPhoto[i] = LittleFS.exists("/wp" + String(i) + ".bin");
}

void loadSettings() {
  prefs.begin("pet_v3", true);
  bool hasV3 = prefs.isKey("init");
  if (hasV3) {
    pet.fome       = prefs.getInt("fome", 85);
    pet.carinho    = prefs.getInt("carinho", 85);
    pet.xp         = prefs.getInt("xp", 0);
    pet.level      = prefs.getInt("lvl", 1);
    pet.eyeColor   = constrain(prefs.getInt("color", 0), 0, NUM_PALETTES - 1);
    pet.accessory  = constrain(prefs.getInt("acc", 0), 0, NUM_ACCESSORIES - 1);
    pet.bgStyle    = constrain(prefs.getInt("bgst", 0), 0, NUM_BG_STYLES - 1);
    pet.mouthStyle = constrain(prefs.getInt("msty", 0), 0, NUM_MOUTH_STYLES - 1);
    pet.highScore  = prefs.getInt("hscore", 0);
    pet.sleepSec   = constrain(prefs.getInt("sleep", 60), 20, 600);
    pet.sleepStyle = constrain(prefs.getInt("sstyle", 0), 0, 1);
    pet.name       = prefs.getString("name", "Mochi");
    pet.startDate  = prefs.getString("sdate", "");
    battPct        = constrain(prefs.getFloat("batt", 100.0f), 0.0f, 100.0f);
    unsigned long ep = prefs.getULong("lastEpoch", 0);
    if (ep > 1700000000UL) { struct timeval tv = {(time_t)ep, 0}; settimeofday(&tv, nullptr); }
  }
  prefs.end();

  if (!hasV3) {
    prefs.begin("pet_v2", true);
    pet.fome      = prefs.getInt("fome", 85);
    pet.carinho   = prefs.getInt("carinho", 85);
    pet.eyeColor  = constrain(prefs.getInt("color", 0), 0, NUM_PALETTES - 1);
    pet.highScore = prefs.getInt("hscore", 0);
    pet.name      = prefs.getString("name", "Mochi");
    pet.startDate = prefs.getString("sdate", "");
    prefs.end();
  }

  prefs.begin("wifi_v2", true);
  for (int i=0; i<3; i++) {
    wifiSsid[i] = prefs.getString(("s" + String(i)).c_str(), "");
    wifiPass[i] = prefs.getString(("p" + String(i)).c_str(), "");
  }
  prefs.end();

  refreshPhotoFlags();
  loadNotes();
}

void savePetStats() {
  prefs.begin("pet_v3", false);
  prefs.putBool("init", true);
  prefs.putInt("fome", pet.fome);
  prefs.putInt("carinho", pet.carinho);
  prefs.putInt("xp", pet.xp);
  prefs.putInt("lvl", pet.level);
  prefs.putInt("hscore", pet.highScore);
  prefs.end();
}

void savePetStyle() {
  prefs.begin("pet_v3", false);
  prefs.putBool("init", true);
  prefs.putInt("color", pet.eyeColor);
  prefs.putInt("acc", pet.accessory);
  prefs.putInt("bgst", pet.bgStyle);
  prefs.putInt("msty", pet.mouthStyle);
  prefs.end();
}

// ===================== OLHOS ANIME & ACESSORIOS =====================
int getActiveAcc() {
  if (pet.accessory >= 1) return pet.accessory - 1;
  if (pet.level >= 8) return 9;   // Oculos
  if (pet.level == 7) return 7;   // Florzinha
  if (pet.level == 6) return 5;   // Coelho
  if (pet.level == 5) return 4;   // Aureola
  if (pet.level == 4) return 3;   // Coroa
  if (pet.level == 3) return 2;   // Gatinho
  if (pet.level == 2) return 1;   // Lacinho
  return 0;
}

void drawPixelShades(int yCenter) {
  int y = yCenter - 11;
  // Ponte e armação
  canvas->fillRoundRect(14, y, 42, 22, 5, 0x0841);
  canvas->fillRoundRect(72, y, 42, 22, 5, 0x0841);
  canvas->fillRect(54, y + 6, 20, 5, 0x0841);
  canvas->drawRoundRect(14, y, 42, 22, 5, C_WHITE);
  canvas->drawRoundRect(72, y, 42, 22, 5, C_WHITE);
  // Brilho diagonal animado nas lentes
  int gl = (int)((millis() / 45) % 60) - 10;
  if (gl >= 0 && gl < 28) {
    canvas->drawLine(18 + gl, y + 2, 14 + gl, y + 18, C_LOCAL);
    canvas->drawLine(19 + gl, y + 2, 15 + gl, y + 18, C_WHITE);
    canvas->drawLine(76 + gl, y + 2, 72 + gl, y + 18, C_LOCAL);
    canvas->drawLine(77 + gl, y + 2, 73 + gl, y + 18, C_WHITE);
  }
}

void drawAccessory(int acc, int by, int baseY = 21) {
  int y = baseY + by;
  EyePalette p = PALETTES[pet.eyeColor];
  if (acc == 1) {           // Lacinho Fofo
    int bx=98, iy=y+6;
    canvas->fillTriangle(bx,iy,bx-10,iy-5,bx-10,iy+5,C_HEART);
    canvas->fillTriangle(bx,iy,bx+10,iy-5,bx+10,iy+5,C_HEART);
    canvas->fillCircle(bx,iy,3,C_PINK);
  } else if (acc == 2) {    // Orelhinhas de Gato
    canvas->fillTriangle(18,y+14,28,y-2,42,y+14,p.darkCol);
    canvas->fillTriangle(23,y+13,29,y+3,37,y+13,C_PINK);
    canvas->fillTriangle(86,y+14,100,y-2,110,y+14,p.darkCol);
    canvas->fillTriangle(91,y+13,99,y+3,105,y+13,C_PINK);
  } else if (acc == 3) {    // Coroinha Dourada
    int cx=64;
    canvas->fillRect(cx-14,y+6,28,6,C_GOLD);
    canvas->fillTriangle(cx-14,y+6,cx-12,y-2,cx-5,y+6,C_GOLD);
    canvas->fillTriangle(cx-5,y+6,cx,y-4,cx+5,y+6,C_GOLD);
    canvas->fillTriangle(cx+5,y+6,cx+12,y-2,cx+14,y+6,C_GOLD);
    canvas->fillCircle(cx,y+8,2,C_HEART);
  } else if (acc == 4) {    // Aureola
    int hy = y + (int)(2.0f * sinf(millis()/300.0f));
    canvas->drawRoundRect(46,hy,36,7,3,C_GOLD);
    canvas->drawRoundRect(47,hy+1,34,5,2,C_WHITE);
  } else if (acc == 5) {    // Orelhas de Coelho
    int sway = (int)lroundf(1.5f * sinf(millis()/420.0f));
    canvas->fillRoundRect(30 + sway, y-6, 12, 24, 6, C_WHITE);
    canvas->fillRoundRect(33 + sway, y-2, 6, 16, 3, C_PINK);
    canvas->fillRoundRect(86 - sway, y-6, 12, 24, 6, C_WHITE);
    canvas->fillRoundRect(89 - sway, y-2, 6, 16, 3, C_PINK);
  } else if (acc == 6) {    // Bone Estiloso
    canvas->fillRoundRect(36, y-1, 56, 14, 7, p.mainCol);
    canvas->fillRoundRect(36, y+9, 70, 5, 2, p.darkCol);
    canvas->drawFastHLine(40, y+9, 52, C_WHITE);
    canvas->fillCircle(64, y-2, 2, C_WHITE);
  } else if (acc == 7) {    // Florzinha Sakura
    int fx = 96, fy = y + 5;
    canvas->fillTriangle(fx-9, fy+5, fx-15, fy+2, fx-11, fy+9, C_OK);
    canvas->fillCircle(fx, fy-5, 4, C_PINK);
    canvas->fillCircle(fx+5, fy-1, 4, C_PINK);
    canvas->fillCircle(fx+3, fy+4, 4, C_PINK);
    canvas->fillCircle(fx-3, fy+4, 4, C_PINK);
    canvas->fillCircle(fx-5, fy-1, 4, C_PINK);
    canvas->fillCircle(fx, fy, 3, C_GOLD);
  } else if (acc == 8) {    // Chifrinhos Fofos
    canvas->fillTriangle(24, y+13, 30, y-3, 38, y+11, C_HEART);
    canvas->drawLine(27, y+9, 30, y, C_PINK);
    canvas->fillTriangle(90, y+11, 98, y-3, 104, y+13, C_HEART);
    canvas->drawLine(101, y+9, 98, y, C_PINK);
  }
  // acc == 9 (Oculos) e desenhado DEPOIS dos olhos!
}

void drawPetBackground() {
  if (pet.bgStyle == 3) return;  // Preto Puro
  uint32_t n = millis();
  if (pet.bgStyle == 2) {        // Coracoes flutuantes suaves
    for (int i = 0; i < 4; i++) {
      float ph = fmodf(n / 4200.0f + i * 0.25f, 1.0f);
      int hx = (i % 2 == 0 ? 7 : 114) + (int)lroundf(2.0f * sinf(ph * 6.28f + i));
      int hy = 116 - (int)(ph * 92);
      if (hy > 18) drawMiniHeart(hx, hy, i % 2 ? 0x5013 : 0x380B);
    }
    return;
  }
  bool showStars = (pet.bgStyle == 1);
  if (pet.bgStyle == 0) {
    static uint32_t lastChk = 0; static bool night = false;
    if (lastChk == 0 || n - lastChk > 5000) {
      lastChk = n;
      struct tm ti;
      night = getLocalTime(&ti, 0) && ti.tm_year > 120 && (ti.tm_hour >= 20 || ti.tm_hour < 6);
    }
    showStars = night;
  }
  if (!showStars) return;
  bool tw = ((n/450)%2 == 0);
  canvas->drawPixel(10,26,tw?C_GOLD:C_DGRAY);
  canvas->drawPixel(118,30,tw?C_DGRAY:C_WHITE);
  canvas->drawPixel(64,21,tw?C_WHITE:C_GOLD);
  canvas->drawPixel(14,115,C_DGRAY);
  canvas->drawPixel(115,112,C_DGRAY);
}

void drawTopHUD() {
  drawMiniFood(3, 4);
  canvas->fillRoundRect(12, 5, 26, 5, 2, C_TRACK);
  int wF = map(constrain(pet.fome,0,100),0,100,0,26);
  if (wF>0) canvas->fillRoundRect(12, 5, wF, 5, 2, pet.fome<25 ? C_HEART : C_FOOD);

  drawMiniHeart(42, 4, C_PINK);
  canvas->fillRoundRect(51, 5, 26, 5, 2, C_TRACK);
  int wC = map(constrain(pet.carinho,0,100),0,100,0,26);
  if (wC>0) canvas->fillRoundRect(51, 5, wC, 5, 2, C_PINK);

  canvas->setTextSize(1); canvas->setTextColor(C_GOLD);
  canvas->setCursor(81, 4); canvas->print("L"); canvas->print(pet.level);

  if (unreadChat && ((millis() / 400) % 2 == 0)) {
    canvas->fillCircle(100, 7, 3, C_HEART);
  } else {
    uint16_t nc = mqtt.connected() ? C_OK : (espNowReady ? C_LOCAL : C_GRAY);
    canvas->fillCircle(100, 7, 2, nc);
  }
  drawBattery(106, 3, (int)battPct);
}

void drawAnimeEye(int cx, int cy, int w, int h, float openAmt, float gx, float gy,
                  bool isLeft, bool teary, bool heartPupil, bool angry, bool surprised, bool starPupil = false) {
  EyePalette pal = PALETTES[pet.eyeColor];
  int curH = max(4, (int)(h * openAmt));
  if (curH <= 7) {
    canvas->fillRoundRect(cx-w/2, cy-2, w, 5, 2, pal.mainCol);
    int wx = isLeft ? (cx-w/2) : (cx+w/2), d = isLeft ? -4 : 4;
    canvas->drawLine(wx, cy, wx+d, cy-3, C_WHITE);
    return;
  }

  int x0 = cx-w/2, y0 = cy-curH/2, rad = min(w/2-1, curH/2);
  canvas->fillRoundRect(x0, y0, w, curH, rad, pal.mainCol);

  int dH = (int)(curH * 0.48f);
  if (dH > 4) canvas->fillRoundRect(x0+1, y0+1, w-2, dH, min(rad, dH/2), pal.darkCol);

  int gH = max(4, (int)(curH * 0.25f));
  canvas->fillRoundRect(x0+4, y0+curH-gH-2, w-8, gH, gH/2, pal.glowCol);

  int px = cx + (int)(gx * 0.5f), py = cy + (int)(gy * 0.35f) + 1;
  if (heartPupil) {
    int hr = 5 + (int)lroundf(2.0f * (0.5f + 0.5f * sinf(millis() / 140.0f)));
    drawHeart(px, py-1, hr, C_HEART);
    canvas->fillCircle(px-3, py-4, 2, C_WHITE);
  } else if (starPupil) {
    int sr = 6 + (int)lroundf(2.5f * (0.5f + 0.5f * sinf(millis() / 120.0f)));
    canvas->fillTriangle(px, py-sr, px-3, py, px+3, py, C_GOLD);
    canvas->fillTriangle(px, py+sr, px-3, py, px+3, py, C_GOLD);
    canvas->fillTriangle(px-sr, py, px, py-3, px, py+3, C_GOLD);
    canvas->fillTriangle(px+sr, py, px, py-3, px, py+3, C_GOLD);
    canvas->fillCircle(px, py, 2, C_WHITE);
  } else {
    int pw = surprised ? 6 : 12, ph = surprised ? 8 : (int)(curH * 0.35f);
    if (ph >= 4) canvas->fillRoundRect(px-pw/2, py-ph/2, pw, ph, pw/2, C_PUPIL);
  }

  if (curH > 16) {
    int tw = ((millis()/320)%2==0) ? 0 : 1;
    canvas->fillCircle(x0+9, y0+10, surprised?5:4, C_WHITE);
    canvas->fillCircle(x0+w-8, y0+curH-10, 2+tw, C_WHITE);
    if (!surprised && !angry && !heartPupil && !starPupil) {
      int sx=x0+w-10, sy=y0+11;
      canvas->drawLine(sx-2,sy,sx+2,sy,C_WHITE); canvas->drawLine(sx,sy-2,sx,sy+2,C_WHITE);
    }
  }

  canvas->fillRoundRect(x0-2, y0-2, w+4, 5, 2, C_WHITE);
  int wx = isLeft ? (x0-1) : (x0+w), d = isLeft ? -5 : 5;
  canvas->drawLine(wx, y0+1, wx+d, y0-3, C_WHITE);
  canvas->drawLine(wx, y0+2, wx+d, y0-2, C_WHITE);

  if (angry) {
    if (isLeft) {
      canvas->fillTriangle(x0-3,y0-4,x0+w+3,y0-4,x0+w+3,y0+14,C_BG);
      canvas->drawLine(x0,y0,x0+w,y0+12,C_WHITE); canvas->drawLine(x0,y0+1,x0+w,y0+13,C_WHITE);
    } else {
      canvas->fillTriangle(x0-3,y0-4,x0+w+3,y0-4,x0-3,y0+14,C_BG);
      canvas->drawLine(x0,y0+12,x0+w,y0,C_WHITE); canvas->drawLine(x0,y0+13,x0+w,y0+1,C_WHITE);
    }
  }
  if (teary) {
    int sh = ((millis()/160)%2==0) ? 0 : 1;
    canvas->fillRoundRect(x0+3, y0+curH-6, w-6, 5, 2, C_TEAR);
    canvas->fillCircle(x0+8+sh, y0+curH-4, 2, C_WHITE);
    canvas->fillCircle(x0+w-9-sh, y0+curH-4, 2, C_WHITE);
    if (isLeft) canvas->fillTriangle(x0-3,y0-4,x0+w+3,y0-4,x0-3,y0+11,C_BG);
    else        canvas->fillTriangle(x0-3,y0-4,x0+w+3,y0-4,x0+w+3,y0+11,C_BG);
  }
}

void drawHappyArcEye(int cx, int cy, bool isLeft) {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillCircle(cx, cy+4, 17, pal.mainCol);
  canvas->fillCircle(cx, cy+12, 17, C_BG);
  canvas->drawCircle(cx, cy+3, 17, C_WHITE);
  canvas->fillRect(cx-19, cy+6, 38, 20, C_BG);
  int wx = isLeft ? (cx-17) : (cx+17), d = isLeft ? -4 : 4;
  canvas->drawLine(wx, cy+4, wx+d, cy, C_WHITE);
}

void drawNormalMouth(int by, int myBase = 103) {
  int mx = 64, my = myBase + by;
  if (pet.mouthStyle == 0) {       // Gatinho :3
    canvas->drawCircle(mx-4,my,4,C_WHITE); canvas->drawCircle(mx+4,my,4,C_WHITE);
    canvas->fillRect(mx-9,my-5,18,5,C_BG);
  } else if (pet.mouthStyle == 1) { // Sorriso aberto fofo
    canvas->fillCircle(mx,my-1,6,C_PINK); canvas->fillRect(mx-7,my-8,14,7,C_BG);
    canvas->drawLine(mx-6,my-1,mx+6,my-1,C_WHITE);
  } else if (pet.mouthStyle == 2) { // Fofinha pequena "u"
    canvas->drawCircle(mx,my-1,4,C_WHITE); canvas->fillRect(mx-5,my-6,10,5,C_BG);
  } else {                          // Tranquila (linha curva suave)
    canvas->drawLine(mx-6,my,mx+6,my,C_WHITE);
    canvas->drawPixel(mx-7,my-1,C_WHITE); canvas->drawPixel(mx+7,my-1,C_WHITE);
  }
}

void drawMouth(int style, int by) {
  int mx=64, my=103+by;
  if (style==0) {
    drawNormalMouth(by);
  } else if (style==1) {
    canvas->fillCircle(mx,my-1,7,C_PINK); canvas->fillRect(mx-8,my-9,16,8,C_BG);
    canvas->drawLine(mx-7,my-1,mx+7,my-1,C_WHITE);
  } else if (style==2) {
    canvas->fillCircle(mx,my+1,5,C_PINK); canvas->drawCircle(mx,my+1,6,C_WHITE);
  } else if (style==3) {
    canvas->drawLine(mx-6,my+3,mx,my-2,C_WHITE); canvas->drawLine(mx,my-2,mx+6,my+3,C_WHITE);
  } else if (style==4) {
    if ((millis()/160)%2==0) { canvas->fillCircle(mx,my,6,C_PINK); drawSnack(mx,my+10,snackType); }
    else canvas->fillRoundRect(mx-7,my,14,3,1,C_PINK);
  } else if (style==5) {
    canvas->fillCircle(mx,my,9,C_PINK); canvas->drawCircle(mx,my,10,C_WHITE);
  } else if (style==6) { // Ondulada (tontinho)
    for (int i=-8; i<=8; i++) canvas->drawPixel(mx+i, my + (int)lroundf(2.0f*sinf(i*0.65f)), C_WHITE);
  } else if (style==7) { // Sorrisinho de canto (cool)
    canvas->drawLine(mx-5,my+1,mx+4,my+1,C_WHITE);
    canvas->drawLine(mx+4,my+1,mx+8,my-3,C_WHITE);
  }
}

// Piscada em tempo real: fecha 90 ms, segura 40 ms, abre 140 ms. 18% das vezes pisca duas vezes.
static unsigned long blinkT0 = 0;
static int blinkRepeat = 0;
void updateBlink(unsigned long now) {
  if (blinkDir == 0) {
    blinkOpen = 1.0f;
    if (now - lastBlink > nextBlinkDelay) { blinkDir = 1; blinkT0 = now; blinkRepeat = (random(0, 100) < 18) ? 1 : 0; }
    return;
  }
  long t = (long)(now - blinkT0);
  if (t < 0)        blinkOpen = 1.0f;
  else if (t < 90)  blinkOpen = 1.0f - easeInOut(t / 90.0f);
  else if (t < 130) blinkOpen = 0.0f;
  else if (t < 270) blinkOpen = easeInOut((t - 130) / 140.0f);
  else {
    blinkOpen = 1.0f;
    if (blinkRepeat > 0) { blinkRepeat--; blinkT0 = now + 70; }
    else { blinkDir = 0; lastBlink = now; nextBlinkDelay = random(2200, 5200); }
  }
}

void renderPetScreen() {
  unsigned long now = millis();
  static Mood lastMood = MOOD_NORMAL;
  static unsigned long moodT0 = 0;
  if (currentMood != lastMood) { lastMood = currentMood; moodT0 = now; }
  float age   = (now - moodT0) / 1000.0f;
  float enter = easeOutBack(age / 0.22f);
  int   pop   = (int)lroundf((1.0f - enter) * 7.0f);
  float openIn = fminf(1.08f, 0.60f + 0.40f * enter);
  const float PI_F = 3.14159265f;

  canvas->fillScreen(C_BG);
  drawPetBackground();
  drawTopHUD();

  int by = (int)lroundf(2.0f * sinf(now / 650.0f));
  float k = smoothK(14.0f);
  curLookX += (tgtLookX - curLookX) * k;
  curLookY += (tgtLookY - curLookY) * k;
  int lookX = (int)lroundf(curLookX), lookY = (int)lroundf(curLookY);
  int lx = 35 + lookX, rx = 93 + lookX, cy = 69 + lookY + by;
  int activeAcc = getActiveAcc();

  if (currentMood != MOOD_CURIOUS && activeAcc != 9) drawAccessory(activeAcc, by);

  // ---------------- DORMINDO ----------------
  if (currentMood == MOOD_SLEEP) {
    EyePalette pal = PALETTES[pet.eyeColor];
    float br = sinf(now / 1100.0f);
    int sb = (int)lroundf(2.5f * br);
    canvas->fillRoundRect(19, 70 + sb, 30, 4, 2, pal.darkCol);
    canvas->fillRoundRect(79, 70 + sb, 30, 4, 2, pal.darkCol);
    for (int i = 0; i < 3; i++) {
      float ph = fmodf(now / 2600.0f + i / 3.0f, 1.0f);
      int zx = 88 + (int)(ph * 22) + (int)lroundf(2.0f * sinf(ph * 9.0f));
      int zy = 56 - (int)(ph * 32);
      bool big = ph > 0.45f;
      canvas->setTextSize(big ? 2 : 1);
      canvas->setTextColor(ph > 0.8f ? C_DGRAY : C_GRAY);
      canvas->setCursor(zx, zy);
      canvas->print(big ? "Z" : "z");
    }
    canvas->drawCircle(64, 100 + sb, br > 0.3f ? 5 : 3, C_GRAY);
    pushCanvas(); return;
  }

  // ---------------- NOVO: OLHOS ESTRELADOS (SPARKLE) ----------------
  if (currentMood == MOOD_SPARKLE) {
    int ey = 67 + by + (pop > 0 ? pop / 2 : 0);
    drawAnimeEye(35, ey, 35, 43, 1.0f, 0, 0, true,  false, false, false, false, true);
    drawAnimeEye(93, ey, 35, 43, 1.0f, 0, 0, false, false, false, false, false, true);
    drawBlush(17, 91 + by); drawBlush(111, 91 + by); drawMouth(1, by);
    for (int i = 0; i < 4; i++) {
      float ph = fmodf(now / 1400.0f + i * 0.25f, 1.0f);
      int sx = (i % 2 ? 112 : 14) + (int)lroundf(3.0f * sinf(ph * 8.0f));
      int sy = 96 - (int)(ph * 68);
      if (sy > 18) {
        canvas->drawLine(sx - 3, sy, sx + 3, sy, C_GOLD);
        canvas->drawLine(sx, sy - 3, sx, sy + 3, C_WHITE);
      }
    }
    pushCanvas(); return;
  }

  // ---------------- NOVO: TONTINHO (DIZZY) ----------------
  if (currentMood == MOOD_DIZZY) {
    EyePalette pal = PALETTES[pet.eyeColor];
    float a = now / 120.0f;
    for (int side = 0; side < 2; side++) {
      int ex = side == 0 ? 35 : 93, ey = 69 + by;
      canvas->drawCircle(ex, ey, 16, pal.mainCol);
      canvas->drawCircle(ex + (int)(2*cosf(a)), ey + (int)(2*sinf(a)), 11, C_WHITE);
      canvas->drawCircle(ex - (int)(2*cosf(a)), ey - (int)(2*sinf(a)), 6, pal.glowCol);
      canvas->fillCircle(ex + (int)(3*cosf(a*1.4f)), ey + (int)(3*sinf(a*1.4f)), 2, C_GOLD);
    }
    for (int i = 0; i < 3; i++) {
      float sa = a * 0.7f + i * 2.094f;
      int sx = 64 + (int)(34 * cosf(sa)), sy = 31 + (int)(6 * sinf(sa));
      canvas->fillCircle(sx, sy, 2, i == 0 ? C_GOLD : C_WHITE);
    }
    drawMouth(6, by);
    pushCanvas(); return;
  }

  // ---------------- NOVO: DESCOLADO (COOL) ----------------
  if (currentMood == MOOD_COOL) {
    drawAnimeEye(35, 69 + by, 34, 40, 1.0f, 0, 0, true,  false, false, false, false);
    drawAnimeEye(93, 69 + by, 34, 40, 1.0f, 0, 0, false, false, false, false, false);
    int drop = (int)lroundf((1.0f - easeOutBack(age / 0.35f)) * -42.0f);
    drawPixelShades(68 + by + drop);
    drawMouth(7, by);
    pushCanvas(); return;
  }

  // ---------------- NOVO: RISADINHA (GIGGLE) ----------------
  if (currentMood == MOOD_GIGGLE) {
    int sh = (int)lroundf(2.0f * sinf(now / 50.0f));
    drawHappyArcEye(35, 67 + sh, true); drawHappyArcEye(93, 67 - sh, false);
    drawBlush(17, 90); drawBlush(111, 90); drawMouth(1, sh);
    float ph = fmodf(now / 1500.0f, 1.0f);
    canvas->setTextSize(1); canvas->setTextColor(C_GOLD);
    canvas->setCursor(86, 44 - (int)(ph * 22)); canvas->print("hehe");
    pushCanvas(); return;
  }

  // ---------------- NOVO: BORBOLETA (BUTTERFLY) ----------------
  if (currentMood == MOOD_BUTTERFLY) {
    starAngle += 2.1f * gDt;
    int bx = 64 + (int)(44.0f * sinf(starAngle));
    int byf = 34 + (int)(14.0f * sinf(starAngle * 2.3f));
    tgtLookX = (bx - 64) * 0.16f; tgtLookY = (byf - 64) * 0.14f;
    drawAnimeEye(lx, cy, 34, 42, blinkOpen, curLookX, curLookY, true,  false, false, false, false);
    drawAnimeEye(rx, cy, 34, 42, blinkOpen, curLookX, curLookY, false, false, false, false, false);
    if (activeAcc == 9) drawPixelShades(cy);
    drawMouth(0, by);
    int fl = ((now / 90) % 2 == 0) ? 5 : 2;
    canvas->fillCircle(bx - fl, byf - 2, 3, C_PINK);
    canvas->fillCircle(bx + fl, byf - 2, 3, C_PINK);
    canvas->fillCircle(bx - fl + 1, byf + 2, 2, C_GOLD);
    canvas->fillCircle(bx + fl - 1, byf + 2, 2, C_GOLD);
    canvas->drawFastVLine(bx, byf - 3, 7, C_WHITE);
    pushCanvas(); return;
  }

  // ---------------- NOVO: MANDANDO BEIJO (KISS) ----------------
  if (currentMood == MOOD_KISS) {
    drawAnimeEye(35, 68 + by, 34, 42, 1.0f, 4, 0, true, false, false, false, false);
    drawHappyArcEye(93, 68 + by, false);
    drawBlush(18, 91 + by); drawBlush(110, 91 + by);
    // Biquinho fofo
    canvas->drawCircle(64, 102 + by, 3, C_PINK);
    canvas->drawCircle(64, 106 + by, 3, C_PINK);
    float ph = fmodf(age / 1.4f, 1.0f);
    int hx = 74 + (int)(ph * 42);
    int hy = 100 - (int)(ph * 48) + (int)lroundf(4.0f * sinf(ph * 6.28f));
    if (hx < 122 && hy > 18) drawHeart(hx, hy, 2 + (int)(ph * 3), C_HEART);
    pushCanvas(); return;
  }

  // ---------------- BOCEJO ----------------
  if (currentMood == MOOD_YAWN) {
    float t = fminf(1.0f, age / 3.0f), s = sinf(PI_F * t);
    float op = fmaxf(0.18f, 1.0f - 0.82f * s);
    bool tear = s > 0.4f;
    drawAnimeEye(35, 68, 34, 40, op, 0, 0, true,  tear, false, false, false);
    drawAnimeEye(93, 68, 34, 40, op, 0, 0, false, tear, false, false, false);
    drawBlush(18, 90); drawBlush(110, 90);
    int r = 2 + (int)lroundf(8.0f * s);
    if (r > 3) { canvas->fillCircle(64, 103, r, C_PINK); canvas->drawCircle(64, 103, r + 1, C_WHITE); }
    else drawMouth(0, 0);
    pushCanvas(); return;
  }

  // ---------------- ESPIRRO ----------------
  if (currentMood == MOOD_SNEEZE) {
    if (age < 1.1f) {
      float a = easeInOut(age / 1.1f);
      int sh = (int)lroundf(a * 2.5f * sinf(now / 45.0f));
      int up = (int)lroundf(a * 6.0f);
      float op = 1.0f - 0.72f * a;
      drawAnimeEye(35 + sh, 66 - up, 34, 38, op, 0, -4, true,  false, false, false, false);
      drawAnimeEye(93 + sh, 66 - up, 34, 38, op, 0, -4, false, false, false, false, false);
      drawMouth(2, -3);
    } else if (age < 1.9f) {
      float p = age - 1.1f;
      int j = (int)lroundf(3.0f * sinf(now / 28.0f) * (1.0f - p / 0.8f));
      canvas->drawLine(22 + j, 57, 46 + j, 65, C_WHITE); canvas->drawLine(22 + j, 73, 46 + j, 65, C_WHITE);
      canvas->drawLine(106 + j, 57, 82 + j, 65, C_WHITE); canvas->drawLine(106 + j, 73, 82 + j, 65, C_WHITE);
      for (int i = 0; i < 5; i++) {
        float ang = -0.9f + 0.45f * i, r = 8.0f + p * 70.0f;
        int sx = 64 + (int)(r * sinf(ang)), sy = 92 + (int)(r * cosf(ang) * 0.35f);
        if (sx > 2 && sx < 126 && sy < 124) canvas->fillCircle(sx, sy, 1, C_TEAR);
      }
      drawCenter("ATCHIM!", 106, C_GOLD, 1);
    } else {
      float op = fmaxf(0.25f, easeOut((age - 1.9f) / 0.3f));
      drawAnimeEye(35, 68, 34, 42, op, 5, 4, true,  false, false, false, false);
      drawAnimeEye(93, 68, 34, 42, op, 5, 4, false, false, false, false, false);
      drawBlush(18, 90); drawBlush(110, 90); drawMouth(0, 0);
    }
    pushCanvas(); return;
  }

  // ---------------- CURIOSO ----------------
  if (currentMood == MOOD_CURIOUS) {
    float z = easeOutBack(age / 0.35f);
    int w = (int)lroundf(34 + 10 * z), h = (int)lroundf(42 + 12 * z);
    drawAnimeEye(34, 66, w, h, blinkOpen, curLookX, curLookY, true,  false, false, false, false);
    drawAnimeEye(94, 66, w, h, blinkOpen, curLookX, curLookY, false, false, false, false, false);
    if (rps2InvitePending && millis() - rps2OppAt < 12000UL) {
      canvas->fillRoundRect(8, 102, 112, 20, 7, C_CARD2);
      canvas->drawRoundRect(8, 102, 112, 20, 7, C_GOLD);
      drawCenter("Jokenpo 2P! Abre", 108, C_GOLD, 1);
    } else {
      drawMouth(2, 6);
    }
    pushCanvas(); return;
  }

  // ---------------- SUPER AMOR ----------------
  if (currentMood == MOOD_SUPER_LOVE) {
    int hop = (int)lroundf(4.0f * fabsf(sinf(now / 150.0f))) + (pop > 0 ? pop : 0);
    drawHappyArcEye(35, 65 - hop, true); drawHappyArcEye(93, 65 - hop, false);
    drawBlush(17, 88 - hop); drawBlush(111, 88 - hop); drawMouth(1, -hop);
    for (int i = 0; i < 6; i++) {
      int hy = 120 - ((int)(now / 22 + i * 23) % 105);
      int hx = 12 + i * 20 + (int)lroundf(4.0f * sinf(now / 260.0f + i));
      drawMiniHeart(hx, hy, (i % 2 == 0) ? C_HEART : C_PINK);
    }
    if (loveLabel.startsWith("Nivel")) {
      canvas->fillRoundRect(20, 104, 88, 18, 6, C_CARD2); drawCenter(loveLabel, 109, C_GOLD, 1);
    }
    pushCanvas(); return;
  }

  // ---------------- FELIZ ----------------
  if (currentMood == MOOD_HAPPY) {
    int hop = (int)lroundf(3.0f * fabsf(sinf(now / 180.0f))) + (pop > 0 ? pop : 0);
    drawHappyArcEye(35, 66 - hop, true); drawHappyArcEye(93, 66 - hop, false);
    drawBlush(18, 88 - hop); drawBlush(110, 88 - hop); drawMouth(1, -hop);
    int dy = ((now / 200) % 2 == 0) ? 0 : -2;
    canvas->drawLine(64, 28 + dy, 64, 34 + dy, C_GOLD); canvas->drawLine(61, 31 + dy, 67, 31 + dy, C_GOLD);
    pushCanvas(); return;
  }

  // ---------------- PISCADINHA ----------------
  if (currentMood == MOOD_WINK) {
    float rem = ((long)moodUntil - (long)now) / 1000.0f;
    drawAnimeEye(35, 68 + by, 34, 42, 1.0f, 3, 0, true, false, false, false, false);
    if (age < 0.12f)
      drawAnimeEye(93, 68 + by, 34, 42, 1.0f - 0.85f * easeInOut(age / 0.12f), -3, 0, false, false, false, false, false);
    else if (rem < 0.18f)
      drawAnimeEye(93, 68 + by, 34, 42, 0.15f + 0.85f * easeInOut(1.0f - rem / 0.18f), -3, 0, false, false, false, false, false);
    else
      drawHappyArcEye(93, 68 + by, false);
    drawBlush(18, 91 + by); drawBlush(110, 91 + by); drawMouth(0, by);
    drawMiniHeart(108 + (int)lroundf(3.0f * sinf(now / 200.0f)), 44 - (int)((now / 45) % 16), C_PINK);
    pushCanvas(); return;
  }

  // ---------------- AMOR (MENSAGEM RECEBIDA/ENVIADA) ----------------
  if (currentMood == MOOD_LOVE) {
    int ey = 63 + (pop > 0 ? pop / 2 : 0);
    drawAnimeEye(35, ey, 34, 42, 1.0f, 0, 0, true,  false, true, false, false);
    drawAnimeEye(93, ey, 34, 42, 1.0f, 0, 0, false, false, true, false, false);
    drawBlush(17, 86); drawBlush(111, 86);
    for (int i = 0; i < 4; i++) {
      float ph = fmodf(now / 1800.0f + i * 0.25f, 1.0f);
      int hx = ((i % 2) ? 112 : 8) + (int)lroundf(4.0f * sinf(ph * 10.0f + i));
      int hy = 98 - (int)(ph * 70);
      if (hy > 14) drawMiniHeart(hx, hy, (i % 2) ? C_PINK : C_HEART);
    }
    canvas->fillRoundRect(4, 102, 120, 20, 8, C_CARD2);
    canvas->drawRoundRect(4, 102, 120, 20, 8, C_PINK);
    drawCenter(loveLabel.substring(0, 19), 108, C_WHITE, 1);
    pushCanvas(); return;
  }

  // ---------------- BRINCANDO COM ESTRELA ----------------
  if (currentMood == MOOD_PLAY_STAR) {
    starAngle += 3.0f * gDt;
    int sx = 64 + (int)(46.0f * sinf(starAngle));
    int sy = 44 + (int)(22.0f * sinf(starAngle * 2.0f));
    tgtLookX = (sx - 64) * 0.16f; tgtLookY = (sy - 64) * 0.14f;
    drawAnimeEye(lx, cy, 34, 42, blinkOpen, curLookX, curLookY, true,  false, false, false, false);
    drawAnimeEye(rx, cy, 34, 42, blinkOpen, curLookX, curLookY, false, false, false, false, false);
    if (activeAcc == 9) drawPixelShades(cy);
    drawMouth(0, by);
    for (int i = 4; i >= 1; i--) {
      float a = starAngle - 0.16f * i;
      int tx = 64 + (int)(46.0f * sinf(a)), ty = 44 + (int)(22.0f * sinf(a * 2.0f));
      canvas->fillCircle(tx, ty, i < 3 ? 2 : 1, i < 3 ? C_GOLD : C_DGRAY);
    }
    canvas->fillCircle(sx, sy, 3, C_GOLD);
    canvas->drawLine(sx - 6, sy, sx + 6, sy, C_WHITE); canvas->drawLine(sx, sy - 6, sx, sy + 6, C_WHITE);
    pushCanvas(); return;
  }

  // ---------------- MUSICA ----------------
  if (currentMood == MOOD_PLAY_MUSIC) {
    int b = (int)lroundf(4.0f * sinf(now / 150.0f));
    drawHappyArcEye(35, 68 + b, true); drawHappyArcEye(93, 68 - b, false);
    drawBlush(18, 90); drawBlush(110, 90); drawMouth(2, 0);
    static const uint16_t NC[3] = {C_GOLD, C_PINK, C_LOCAL};
    static const int NX[3] = {18, 106, 64};
    for (int i = 0; i < 3; i++) {
      float ph = fmodf(now / 1500.0f + i / 3.0f, 1.0f);
      int nx = NX[i] + (int)lroundf(4.0f * sinf(ph * 8.0f + i));
      int ny = 58 - (int)(ph * 36);
      if (ny < 15) continue;
      canvas->fillCircle(nx, ny, 2, NC[i]);
      canvas->drawLine(nx + 2, ny, nx + 2, ny - 8, NC[i]);
      if (i == 2) canvas->drawLine(nx + 2, ny - 8, nx + 6, ny - 6, NC[i]);
    }
    pushCanvas(); return;
  }

  // ---------------- COMENDO ----------------
  if (currentMood == MOOD_EAT) {
    int bob = ((now / 160) % 2 == 0) ? 0 : 1;
    drawHappyArcEye(35, 64 + bob, true); drawHappyArcEye(93, 64 + bob, false);
    drawBlush(18, 86 + bob); drawBlush(110, 86 + bob); drawMouth(4, 0);
    pushCanvas(); return;
  }

  // ---------------- NORMAL / FOME / BRAVO / SURPRESO / TIMIDO ----------------
  bool teary = (currentMood == MOOD_HUNGRY), angry = (currentMood == MOOD_ANGRY), surp = (currentMood == MOOD_SURPRISED);
  int tre = teary ? (int)lroundf(0.8f * sinf(now / 55.0f)) : 0;
  float op = blinkOpen * openIn;
  int gcy = cy + (pop > 0 ? pop / 2 : 0);
  drawAnimeEye(lx + tre, gcy, 34, 42, op, curLookX, curLookY, true,  teary, false, angry, surp);
  drawAnimeEye(rx + tre, gcy, 34, 42, op, curLookX, curLookY, false, teary, false, angry, surp);
  if (activeAcc == 9) drawPixelShades(gcy);

  if (currentMood == MOOD_SHY) { drawBlush(18, 92 + by); drawBlush(110, 92 + by); drawMouth(0, by); }
  else if (surp) { drawMouth(2, 0); canvas->setTextSize(2); canvas->setTextColor(C_GOLD); canvas->setCursor(60, 22 + (pop > 0 ? pop : 0)); canvas->print("!"); }
  else if (angry) {
    int g = ((now / 180) % 2 == 0) ? 0 : 1;
    drawMouth(3, 0);
    canvas->drawLine(108 - g, 24 - g, 113, 29, C_HEART); canvas->drawLine(118 + g, 24 - g, 113, 29, C_HEART);
    canvas->drawLine(108 - g, 34 + g, 113, 29, C_HEART); canvas->drawLine(118 + g, 34 + g, 113, 29, C_HEART);
    canvas->fillCircle(113, 29, 2, C_BG);
  } else if (teary) { drawMouth(3, by); drawCenter("Fominha...", 115, C_FOOD, 1); }
  else drawMouth(0, by);

  pushCanvas();
}

// ===================== MENU VISUAL (10 APPS EM 3 PAGINAS) =====================
const char* MENU_NAMES[NUM_MENU_APPS] = {
  "Bichinho","Chat","Estilo","Album",
  "Relogio","Cartas","Coracoes","Jokenpo",
  "Oraculo","Zen/Luz"
};

void drawAppIcon(int i, int cx, int cy, uint16_t col) {
  if (i==0) {          // Bichinho
    canvas->fillRoundRect(cx-10,cy-5,8,10,3,col); canvas->fillRoundRect(cx+2,cy-5,8,10,3,col);
    canvas->fillCircle(cx-7,cy-2,1,C_WHITE); canvas->fillCircle(cx+5,cy-2,1,C_WHITE);
  } else if (i==1) {   // Chat do Casal
    canvas->fillRoundRect(cx-10,cy-7,20,13,4,col);
    canvas->fillTriangle(cx-5,cy+6,cx-1,cy+6,cx-7,cy+10,col);
    canvas->fillCircle(cx-5,cy-1,1,C_BG); canvas->fillCircle(cx,cy-1,1,C_BG); canvas->fillCircle(cx+5,cy-1,1,C_BG);
    if (unreadChat) canvas->fillCircle(cx+9,cy-6,3,C_HEART);
  } else if (i==2) {   // Estilo (Estetica do Pet)
    canvas->drawCircle(cx,cy,8,col);
    canvas->fillCircle(cx-3,cy-3,2,C_PINK);
    canvas->fillCircle(cx+3,cy-2,2,C_GOLD);
    canvas->fillCircle(cx-2,cy+3,2,C_LOCAL);
    canvas->fillCircle(cx+3,cy+3,2,C_MINT);
  } else if (i==3) {   // Album
    canvas->drawRoundRect(cx-9,cy-7,18,14,2,col); canvas->fillCircle(cx-4,cy-2,2,C_GOLD);
    canvas->fillTriangle(cx-7,cy+5,cx,cy-1,cx+6,cy+5,col);
  } else if (i==4) {   // Relogio
    canvas->drawCircle(cx,cy,8,col); canvas->drawLine(cx,cy,cx,cy-5,C_WHITE); canvas->drawLine(cx,cy,cx+4,cy+2,col);
  } else if (i==5) {   // Cartas
    canvas->drawRoundRect(cx-9,cy-6,18,12,2,col);
    canvas->drawLine(cx-8,cy-5,cx,cy+1,col); canvas->drawLine(cx+8,cy-5,cx,cy+1,col);
    canvas->fillCircle(cx,cy+1,2,C_HEART);
  } else if (i==6) {   // Coracoes
    drawHeart(cx,cy-1,5,C_HEART);
  } else if (i==7) {   // Jokenpo
    canvas->fillCircle(cx-4,cy+2,4,col);
    canvas->drawLine(cx+2,cy-6,cx+7,cy+5,C_WHITE); canvas->drawLine(cx+8,cy-6,cx+3,cy+5,C_WHITE);
    if (rps2InvitePending && millis() - rps2OppAt < 45000UL) canvas->fillCircle(cx+10,cy-6,3,C_GOLD);
  } else if (i==8) {   // Oraculo
    canvas->fillCircle(cx,cy,8,col); canvas->fillCircle(cx,cy,4,C_BG);
    canvas->setTextSize(1); canvas->setTextColor(C_WHITE); canvas->setCursor(cx-2,cy-3); canvas->print("8");
  } else {             // Zen/Luz
    canvas->drawCircle(cx,cy,7,C_MINT); canvas->fillCircle(cx,cy,3,C_GOLD);
  }
}

void renderMenuScreen() {
  canvas->fillScreen(C_BG);
  EyePalette pal = PALETTES[pet.eyeColor];
  drawCenter("APPS DO CHAVEIRO", 4, pal.glowCol, 1);

  int page = menuCursor / 4, base = page * 4;
  for (int i=0; i<4; i++) {
    int idx = base + i;
    if (idx >= NUM_MENU_APPS) break;
    int x = 6+(i%2)*60, y = 18+(i/2)*48;
    bool sel = (idx == menuCursor);
    canvas->fillRoundRect(x, y, 56, 44, 8, sel ? C_CARD2 : C_CARD);
    if (sel) {
      canvas->drawRoundRect(x, y, 56, 44, 8, pal.mainCol);
      canvas->drawRoundRect(x+1, y+1, 54, 42, 7, C_WHITE);
    }
    drawAppIcon(idx, x+28, y+16, sel ? pal.glowCol : C_GRAY);
    String l = MENU_NAMES[idx];
    canvas->setTextSize(1); canvas->setTextColor(sel ? C_WHITE : C_GRAY);
    canvas->setCursor(x + max(2, (56 - (int)l.length()*6)/2), y+32);
    canvas->print(l);
  }
  canvas->setTextSize(1); canvas->setTextColor(C_GRAY);
  canvas->setCursor(4, 117); canvas->print("K1/K2:Nav BOOT:OK");
  for (int p = 0; p < 3; p++) {
    canvas->fillCircle(107 + p * 7, 120, 2, page == p ? pal.mainCol : C_DGRAY);
  }
  pushCanvas();
}

// ===================== APP CHAT DO CASAL =====================
String chatWheelLabel(int idx) {
  if (idx < CHAT_NCH) return (CHAT_CHARS[idx] == ' ') ? String("_") : String(CHAT_CHARS[idx]);
  if (idx == CHAT_NCH) return "<-";
  if (idx == CHAT_NCH + 1) return "OK";
  return "X";
}

void renderChatScreen() {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillScreen(C_BG);

  if (chatCompose) {
    canvas->fillRect(0, 0, 128, 15, C_CARD);
    canvas->drawFastHLine(0, 15, 128, pal.mainCol);
    canvas->setTextSize(1);
    canvas->setTextColor(pal.glowCol); canvas->setCursor(3, 4); canvas->print("ESCREVER MSG");
    canvas->setTextColor(C_GRAY); canvas->setCursor(96, 4); canvas->print((int)chatEditBuf.length()); canvas->print("/24");

    canvas->fillRoundRect(3, 19, 122, 16, 4, C_CARD);
    canvas->setTextColor(C_WHITE); canvas->setCursor(6, 23); canvas->print(chatEditBuf);
    if ((millis() / 400) % 2 == 0) canvas->print("_");

    canvas->fillRoundRect(40, 42, 48, 48, 8, C_CARD2);
    canvas->drawRoundRect(40, 42, 48, 48, 8, pal.mainCol);
    if (chatEditIdx < CHAT_NCH) drawCenter(chatWheelLabel(chatEditIdx), 52, C_WHITE, 4);
    else if (chatEditIdx == CHAT_NCH) drawCenter("APAGAR", 62, C_FOOD, 1);
    else if (chatEditIdx == CHAT_NCH + 1) drawCenter("ENVIAR", 62, C_OK, 1);
    else drawCenter("SAIR", 62, C_HEART, 1);

    canvas->setTextColor(C_GRAY); canvas->setTextSize(2);
    canvas->setCursor(10, 58); canvas->print(chatWheelLabel((chatEditIdx + CHAT_WHEEL - 1) % CHAT_WHEEL));
    canvas->setCursor(100, 58); canvas->print(chatWheelLabel((chatEditIdx + 1) % CHAT_WHEEL));
    canvas->setTextSize(1);
    drawCenter("Role ate ENVIAR", 98, C_GRAY, 1);
    canvas->fillRect(0, 115, 128, 13, C_CARD);
    drawCenter("K1:> K2:< BOOT:OK", 118, C_GRAY, 1);
    pushCanvas();
    return;
  }

  // Header do Chat
  canvas->fillRect(0, 0, 128, 14, C_CARD);
  canvas->drawFastHLine(0, 14, 128, pal.mainCol);
  canvas->setTextSize(1);
  canvas->setTextColor(pal.glowCol); canvas->setCursor(3, 3); canvas->print("CHAT CASAL");
  uint16_t nc = mqtt.connected() ? C_OK : (espNowReady ? C_LOCAL : C_GRAY);
  canvas->setTextColor(nc); canvas->setCursor(98, 3);
  canvas->print(mqtt.connected() ? "NET" : (espNowReady ? "LOC" : "OFF"));

  if (chatLogN == 0) {
    canvas->fillRoundRect(4, 22, 120, 68, 6, C_CARD);
    drawCenter("Mande recados pro", 30, C_WHITE, 1);
    drawCenter("chaveiro do seu amor!", 42, C_PINK, 1);
    drawCenter("Funciona perto (ESP)", 58, C_LOCAL, 1);
    drawCenter("e longe (Wi-Fi)!", 70, C_OK, 1);
  } else {
    int start = max(0, chatLogN - 7);
    for (int i = start; i < chatLogN; i++) {
      int y = 18 + (i - start) * 11;
      bool mine = chatLog[i].startsWith(">");
      canvas->setTextColor(mine ? pal.glowCol : C_PINK);
      canvas->setCursor(2, y);
      canvas->print(chatLog[i]);
    }
  }

  // Caixa de frase rapida
  canvas->fillRoundRect(2, 99, 124, 14, 4, C_CARD2);
  canvas->drawRoundRect(2, 99, 124, 14, 4, pal.mainCol);
  drawCenter(CHAT_QUICK_MSGS[chatQuickSel], 102, C_WHITE, 1);

  canvas->fillRect(0, 116, 128, 12, C_CARD);
  drawCenter("K1:msg K2:env(s:abc)", 118, C_GRAY, 1);
  pushCanvas();
}

// ===================== APP ESTILO (CUSTOMIZACAO AO VIVO) =====================
void renderStyleScreen() {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillScreen(C_BG);

  // Area de previa ao vivo do rostinho (y=0..50)
  canvas->fillRoundRect(4, 2, 120, 48, 8, C_BG);
  canvas->drawRoundRect(4, 2, 120, 48, 8, C_TRACK);
  if (pet.bgStyle == 1 || pet.bgStyle == 0) {
    canvas->drawPixel(12, 10, C_GOLD); canvas->drawPixel(115, 14, C_WHITE);
  } else if (pet.bgStyle == 2) {
    drawMiniHeart(9, 10, C_PINK); drawMiniHeart(111, 14, C_HEART);
  }
  int acc = getActiveAcc();
  int by = (int)lroundf(1.5f * sinf(millis() / 500.0f));
  if (acc != 9) drawAccessory(acc, by, 5);

  // Mini olhos anime ao vivo
  drawAnimeEye(44, 29 + by, 20, 22, 1.0f, 0, 0, true,  false, false, false, false);
  drawAnimeEye(84, 29 + by, 20, 22, 1.0f, 0, 0, false, false, false, false, false);
  if (acc == 9) {
    canvas->fillRoundRect(31, 21 + by, 26, 13, 3, 0x0841);
    canvas->fillRoundRect(71, 21 + by, 26, 13, 3, 0x0841);
    canvas->fillRect(56, 25 + by, 16, 3, 0x0841);
    canvas->drawRoundRect(31, 21 + by, 26, 13, 3, C_WHITE);
    canvas->drawRoundRect(71, 21 + by, 26, 13, 3, C_WHITE);
  }
  drawNormalMouth(by, 44);

  // 4 opcoes editaveis
  const char* labels[4] = {"Olho:", "Aces:", "Fundo:", "Boca:"};
  const char* vals[4] = {
    PALETTE_NAMES[pet.eyeColor],
    ACC_NAMES[pet.accessory],
    BG_NAMES[pet.bgStyle],
    MOUTH_NAMES[pet.mouthStyle]
  };
  for (int i = 0; i < 4; i++) {
    int y = 54 + i * 15;
    bool sel = (i == styleCursor);
    canvas->fillRoundRect(4, y, 120, 13, 4, sel ? C_CARD2 : C_CARD);
    if (sel) canvas->drawRoundRect(4, y, 120, 13, 4, pal.mainCol);
    canvas->setTextSize(1);
    canvas->setTextColor(sel ? pal.glowCol : C_GRAY);
    canvas->setCursor(8, y + 3); canvas->print(labels[i]);
    canvas->setTextColor(sel ? C_WHITE : C_GRAY);
    canvas->setCursor(46, y + 3); canvas->print(vals[i]);
    if (i == 0) canvas->fillCircle(116, y + 6, 3, pal.mainCol);
  }

  canvas->fillRect(0, 116, 128, 12, C_CARD);
  drawCenter("K1:item K2:muda B:OK", 118, C_GRAY, 1);
  pushCanvas();
}

// ===================== APPS CLASSICOS =====================
void renderAlbumScreen() {
  if (!albumNeedsDraw) return;
  albumNeedsDraw = false;
  String path = "/wp" + String(curPhotoIdx) + ".bin";
  if (hasPhoto[curPhotoIdx] && LittleFS.exists(path)) {
    File f = LittleFS.open(path, "r");
    if (f && f.size() == 32768) {
      f.read((uint8_t*)canvas->getBuffer(), 32768);
      f.close();
      for (int i=0; i<3; i++) canvas->fillCircle(56+i*8, 123, 2, (i==curPhotoIdx)?C_PINK:C_DGRAY);
      drawMiniHeart(117, 119, C_HEART);
      pushCanvas(); return;
    }
    if (f) f.close();
  }
  canvas->fillScreen(C_BG);
  drawHeart(64, 40, 11, C_HEART);
  drawCenter("Foto " + String(curPhotoIdx+1) + " vazia", 68, C_WHITE, 1);
  drawCenter("Suba no Portal Web", 84, C_GRAY, 1);
  drawCenter("K1/K2: Trocar slot", 104, C_PINK, 1);
  drawCenter("BOOT: Voltar", 116, C_GRAY, 1);
  pushCanvas();
}

int calcDaysTogether() {
  if (pet.startDate.length() != 10) return -1;
  struct tm ti;
  if (!getLocalTime(&ti, 0) || ti.tm_year <= 120) return -1;
  int y = pet.startDate.substring(0,4).toInt();
  int m = pet.startDate.substring(5,7).toInt();
  int d = pet.startDate.substring(8,10).toInt();
  if (y<2000 || m<1 || m>12 || d<1 || d>31) return -1;
  struct tm st = {}; st.tm_year=y-1900; st.tm_mon=m-1; st.tm_mday=d; st.tm_hour=12;
  struct tm nw = ti; nw.tm_hour=12; nw.tm_min=0; nw.tm_sec=0;
  time_t t1=mktime(&st), t2=mktime(&nw);
  return (t2<t1) ? 0 : (int)((t2-t1)/86400L);
}

void renderClockScreen() {
  canvas->fillScreen(C_BG);
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->setTextSize(1); canvas->setTextColor(pal.glowCol);
  canvas->setCursor(5, 4); canvas->print(stripAccents(pet.name).substring(0,8));
  canvas->print(" L"); canvas->print(pet.level);
  drawBattery(106, 3, (int)battPct);

  static const char* WD[7] = {"Dom","Seg","Ter","Qua","Qui","Sex","Sab"};
  struct tm ti;
  if (getLocalTime(&ti, 0) && ti.tm_year > 120) {
    char hB[8], dB[18];
    snprintf(hB, sizeof(hB), "%02d:%02d", ti.tm_hour, ti.tm_min);
    snprintf(dB, sizeof(dB), "%s %02d/%02d/%04d", WD[ti.tm_wday%7], ti.tm_mday, ti.tm_mon+1, ti.tm_year+1900);
    canvas->setTextSize(3); canvas->setTextColor(clockTheme==0 ? C_WHITE : pal.glowCol);
    canvas->setCursor(19, 30); canvas->print(hB);
    int sw = map(ti.tm_sec, 0, 59, 2, 92);
    canvas->fillRoundRect(18, 57, 92, 3, 1, C_TRACK);
    canvas->fillRoundRect(18, 57, sw, 3, 1, pal.mainCol);
    drawCenter(dB, 65, C_GRAY, 1);
  } else {
    drawCenter("--:--", 34, C_GRAY, 3);
    drawCenter("Abra o Portal p/", 62, C_PINK, 1);
    drawCenter("sincronizar hora", 72, C_PINK, 1);
  }

  canvas->fillRoundRect(8, 84, 112, 36, 10, C_CARD2);
  canvas->drawRoundRect(8, 84, 112, 36, 10, C_PINK);
  drawMiniHeart(15, 98, C_HEART); drawMiniHeart(106, 98, C_HEART);
  int days = calcDaysTogether();
  if (days >= 0) {
    drawCenter(String(days) + " dias", 91, C_WHITE, 1);
    drawCenter("juntos", 104, C_PINK, 1);
  } else {
    drawCenter("Defina a data", 91, C_PINK, 1);
    drawCenter("no Portal Web", 104, C_GRAY, 1);
  }
  pushCanvas();
}

void renderNotesScreen() {
  canvas->fillScreen(C_BG);
  canvas->fillRoundRect(6, 6, 116, 102, 12, C_CARD2);
  canvas->drawRoundRect(6, 6, 116, 102, 12, C_PINK);
  drawMiniHeart(14, 13, C_HEART);
  drawCenter("Carta " + String(curNoteIdx+1) + "/" + String(notesCount), 13, C_PINK, 1);
  drawMiniHeart(107, 13, C_HEART);
  canvas->drawLine(14, 24, 114, 24, 0x4108);
  if (notesCount > 0) drawWrapped(notesList[curNoteIdx % notesCount], 34, 17, C_WHITE, 13);
  drawCenter("K1/K2:Prox BOOT:Sair", 115, C_GRAY, 1);
  pushCanvas();
}

void resetCatchGame() {
  playerX=64.0f; catchScore=0; catchLives=3; catchOver=false;
  for (int i=0; i<4; i++) {
    catchItems[i] = {(float)random(14,114), -(float)random(10,95), 1.6f+i*0.35f, random(0,5)==0};
  }
}

void updateAndRenderCatch() {
  canvas->fillScreen(C_BG);
  if (catchOver) {
    drawCenter("FIM JOGO", 22, C_PINK, 2);
    drawCenter("Pontos: " + String(catchScore), 54, C_WHITE, 1);
    drawCenter("Recorde: " + String(pet.highScore), 68, C_GOLD, 1);
    drawCenter("K1/K2: Jogar de novo", 94, C_MINT, 1);
    drawCenter("BOOT: Voltar", 110, C_GRAY, 1);
    pushCanvas(); return;
  }
  float stepK = fminf(gDt, 0.05f) * 25.0f;
  if (digitalRead(BTN_K1)==LOW) playerX = max(16.0f, playerX-4.4f*stepK);
  if (digitalRead(BTN_K2)==LOW) playerX = min(112.0f, playerX+4.4f*stepK);

  canvas->setTextSize(1); canvas->setTextColor(C_WHITE);
  canvas->setCursor(4,3); canvas->print("Pts:"); canvas->print(catchScore);
  for (int i=0; i<catchLives; i++) drawMiniHeart(96+i*10, 3, C_HEART);

  for (int i=0; i<4; i++) {
    catchItems[i].y += catchItems[i].speed * stepK;
    if (catchItems[i].y>=108 && catchItems[i].y<=118 && fabsf(catchItems[i].x-playerX)<17) {
      catchScore += catchItems[i].isGold ? 3 : 1;
      catchItems[i] = {(float)random(14,114), -(float)random(10,45), min(4.2f, 1.8f+catchScore*0.05f), random(0,5)==0};
    } else if (catchItems[i].y > 126) {
      catchLives--;
      catchItems[i].y = -random(15,50); catchItems[i].x = random(14,114);
      if (catchLives <= 0) {
        catchOver = true;
        if (catchScore > pet.highScore) pet.highScore = catchScore;
        pet.carinho = min(100, pet.carinho+12);
        addPetXP(min(40, 10+catchScore));
        savePetStats();
      }
    }
    drawMiniHeart((int)catchItems[i].x-3, (int)catchItems[i].y, catchItems[i].isGold ? C_GOLD : C_PINK);
  }
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillRoundRect((int)playerX-15, 114, 30, 7, 3, pal.mainCol);
  canvas->drawRoundRect((int)playerX-15, 114, 30, 7, 3, C_WHITE);
  pushCanvas();
}

// ===================== JOKENPO (1P + 2P CASAL) =====================
void sendCouplePacket(const char* raw);   // forward decl

void drawRpsSym(int t, int cx, int cy, uint16_t col) {
  if (t==0) { canvas->fillRoundRect(cx-11,cy-9,22,18,6,col); canvas->drawRoundRect(cx-11,cy-9,22,18,6,C_WHITE); }
  else if (t==1) {
    canvas->fillRoundRect(cx-10,cy-12,20,24,3,col);
    canvas->drawLine(cx-6,cy-5,cx+6,cy-5,C_BG); canvas->drawLine(cx-6,cy,cx+6,cy,C_BG); canvas->drawLine(cx-6,cy+5,cx+6,cy+5,C_BG);
  } else {
    canvas->drawLine(cx-9,cy-10,cx+9,cy+8,col); canvas->drawLine(cx+9,cy-10,cx-9,cy+8,col);
    canvas->drawCircle(cx-7,cy+9,4,col); canvas->drawCircle(cx+7,cy+9,4,col);
  }
}

void rpsSendMyPickPacket() {
  char buf[24];
  snprintf(buf, sizeof(buf), "R:P:%u:%d", (unsigned)rps2Round, rps2MyPick);
  sendCouplePacket(buf);
  rps2ResendAt = millis() + 1400UL;
}

void rpsStart2PRound() {
  rpsState = 0;
  rps2MyLocked = false;
  // Se o parceiro ja mandou jogada recente pra uma nova rodada, sincroniza nela
  if (rps2OppLocked && (millis() - rps2OppAt < 45000UL) && rps2OppRound >= rps2Round) {
    rps2Round = rps2OppRound;
  } else {
    rps2OppLocked = false;
    rps2InvitePending = false;
  }
}

void renderRpsScreen() {
  static const char* RN[3] = {"PEDRA","PAPEL","TESOURA"};
  canvas->fillScreen(C_BG);
  EyePalette pal = PALETTES[pet.eyeColor];

  // Tela de escolha de modo (1P vs Pet / 2P Casal)
  if (rpsModeSelect) {
    drawCenter("JOKENPO", 8, pal.glowCol, 2);
    const char* mTitles[2] = {"1P vs Bichinho", "2P Casal (ESP)"};
    const char* mSubs[2]   = {"Treino solo", rps2InvitePending ? "AMOR TE CHAMOU!" : "Perto ou Wi-Fi"};
    for (int i = 0; i < 2; i++) {
      int y = 34 + i * 36;
      bool sel = (rpsModeCursor == i);
      canvas->fillRoundRect(8, y, 112, 30, 7, sel ? C_CARD2 : C_CARD);
      if (sel) canvas->drawRoundRect(8, y, 112, 30, 7, i == 1 ? C_PINK : pal.mainCol);
      drawCenter(mTitles[i], y + 5, sel ? C_WHITE : C_GRAY, 1);
      drawCenter(mSubs[i], y + 17, (i == 1 && rps2InvitePending) ? C_GOLD : C_GRAY, 1);
    }
    drawCenter("K1:troca K2:entrar", 107, C_MINT, 1);
    drawCenter("BOOT: sair", 118, C_GRAY, 1);
    pushCanvas();
    return;
  }

  // Se estiver no 2P e esperando o parceiro, reenvia periodicamente e verifica se ambos travaram
  if (rpsMulti) {
    unsigned long now = millis();
    if (rps2OppLocked && !rps2MyLocked && (now - rps2OppAt > 45000UL)) {
      rps2OppLocked = false; rps2InvitePending = false;
    }
    if (rpsState == 0 && rps2MyLocked && !rps2OppLocked && now >= rps2ResendAt) {
      rpsSendMyPickPacket();
    }
    if (rpsState == 0 && rps2MyLocked && rps2OppLocked) {
      rpsState = 1; rpsTimer = now; rpsBotPick = rps2OppPick;
      rps2ResendAt = now + 400UL;
      rps2InvitePending = false;
    }
  }

  if (rpsMulti) {
    drawCenter("2P Vc:" + String(rps2MyWins) + " Am:" + String(rps2OppWins), 5, C_PINK, 1);
  } else {
    drawCenter("JOKENPO  Vit:" + String(rpsWins), 5, pal.glowCol, 1);
  }

  if (rpsState == 0) {
    if (rpsMulti && rps2MyLocked) {
      drawCenter("Jogada travada!", 24, C_OK, 1);
      canvas->fillRoundRect(26, 38, 76, 46, 10, C_CARD2);
      canvas->drawRoundRect(26, 38, 76, 46, 10, C_PINK);
      drawRpsSym(rps2MyPick, 64, 58, C_PINK);
      drawCenter("Aguardando amor" + String(((millis()/400)%3==0)?".":(((millis()/400)%3==1)?"..":"...")), 92, C_GOLD, 1);
      drawCenter("BOOT: cancelar", 112, C_GRAY, 1);
    } else {
      if (rpsMulti && rps2OppLocked) drawCenter("Amor ja escolheu!", 20, C_OK, 1);
      else drawCenter("Escolha sua jogada:", 20, C_GRAY, 1);
      canvas->fillRoundRect(26,34,76,56,12,C_CARD); canvas->drawRoundRect(26,34,76,56,12,rpsMulti ? C_PINK : pal.mainCol);
      drawRpsSym(rpsPlayerPick, 64, 56, rpsMulti ? C_PINK : pal.glowCol);
      drawCenter(RN[rpsPlayerPick], 76, C_WHITE, 1);
      drawCenter("K1:Trocar  K2:Jogar", 100, C_MINT, 1);
      drawCenter("BOOT: Sair", 114, C_GRAY, 1);
    }
  } else if (rpsState == 1) {
    unsigned long dt = millis() - rpsTimer;
    if (rpsMulti && rps2MyLocked && dt >= 400 && millis() >= rps2ResendAt) {
      rpsSendMyPickPacket();
    }
    int b = (int)(6.0f * fabsf(sinf(dt/120.0f)));
    drawCenter(dt<450 ? "JO..." : (dt<900 ? "KEN..." : "PO!"), 24, C_GOLD, 2);
    drawRpsSym(0, 36, 74-b, C_PINK); drawRpsSym(0, 92, 74-b, pal.mainCol);
    if (dt >= 1200) {
      if (!rpsMulti) rpsBotPick = random(0,3);
      else           rpsBotPick = rps2OppPick;
      rpsState = 2;
      bool win = (rpsPlayerPick==0&&rpsBotPick==2)||(rpsPlayerPick==1&&rpsBotPick==0)||(rpsPlayerPick==2&&rpsBotPick==1);
      bool lose = (rpsPlayerPick != rpsBotPick) && !win;
      if (rpsMulti) {
        if (win)       { rps2MyWins++; pet.carinho=min(100,pet.carinho+10); addPetXP(18); savePetStats(); }
        else if (lose) { rps2OppWins++; pet.carinho=min(100,pet.carinho+5); addPetXP(8); savePetStats(); }
      } else if (win) {
        rpsWins++; pet.carinho=min(100,pet.carinho+8); addPetXP(15); savePetStats();
      }
    }
  } else {
    canvas->setTextSize(1);
    canvas->setTextColor(C_PINK); canvas->setCursor(20,20); canvas->print("VOCE");
    canvas->setTextColor(pal.glowCol); canvas->setCursor(82,20); canvas->print(rpsMulti ? "AMOR" : "PET");
    canvas->fillRoundRect(8,30,50,44,8,C_CARD); drawRpsSym(rpsPlayerPick, 33, 52, C_PINK);
    canvas->fillRoundRect(70,30,50,44,8,C_CARD); drawRpsSym(rpsBotPick, 95, 52, pal.glowCol);
    bool win = (rpsPlayerPick==0&&rpsBotPick==2)||(rpsPlayerPick==1&&rpsBotPick==0)||(rpsPlayerPick==2&&rpsBotPick==1);
    if (rpsPlayerPick == rpsBotPick) drawCenter("EMPATE!", 84, C_GOLD, 2);
    else if (win) {
      drawCenter("VOCE GANHOU!", 84, C_OK, 1); drawCenter(rpsMulti ? "+18 XP Casal!" : "+15 XP pro Pet!", 96, C_GOLD, 1);
    } else {
      drawCenter(rpsMulti ? "AMOR GANHOU <3" : "PET GANHOU :P", 84, C_HEART, 1);
    }
    drawCenter("K1/K2:Prox BOOT:Sair", 114, C_GRAY, 1);
  }
  pushCanvas();
}

void renderOracleScreen() {
  canvas->fillScreen(C_BG);
  EyePalette pal = PALETTES[pet.eyeColor];
  drawCenter("ORACULO MAGICO", 6, pal.glowCol, 1);
  if (oracleState == 0) {
    canvas->fillCircle(64,62,30,0x2088); canvas->drawCircle(64,62,30,pal.mainCol);
    canvas->fillCircle(64,62,13,C_BG); drawCenter("8", 55, C_WHITE, 2);
    drawCenter("Pense na pergunta", 98, C_GRAY, 1);
    drawCenter("K1/K2: Sortear", 112, C_PINK, 1);
  } else if (oracleState == 1) {
    unsigned long dt = millis() - oracleTimer;
    int sx=random(-4,5), sy=random(-4,5);
    canvas->fillCircle(64+sx,62+sy,28,0x2088); canvas->drawCircle(64+sx,62+sy,28,C_GOLD);
    for (int i=0; i<6; i++) {
      float a = dt/110.0f + i*1.04f;
      canvas->fillCircle(64+(int)(38*cosf(a)), 62+(int)(38*sinf(a)), 2, C_GOLD);
    }
    drawCenter("Consultando...", 108, C_GOLD, 1);
    if (dt > 1300) { oracleIdx = random(0, NUM_ORACLE); oracleState = 2; }
  } else {
    canvas->fillRoundRect(8,28,112,64,12,C_CARD2); canvas->drawRoundRect(8,28,112,64,12,pal.mainCol);
    drawWrapped(ORACLE_ANSWERS[oracleIdx], 44, 17, C_WHITE, 14);
    drawCenter("K1/K2:Outra BOOT:Sair", 112, C_GRAY, 1);
  }
  pushCanvas();
}

void renderZenScreen() {
  if (zenTorchMode) {
    uint16_t cols[3] = {C_WHITE, C_PINK, C_LOCAL};
    canvas->fillScreen(cols[torchColorIdx % 3]);
    canvas->setTextSize(1); canvas->setTextColor(C_BG);
    canvas->setCursor(6,117); canvas->print("K1:Zen K2:Cor BOOT:Sair");
    pushCanvas(); return;
  }
  canvas->fillScreen(C_BG);
  unsigned long cyc = millis() % 12000UL;
  float r = 14.0f; const char* ph = "Inspire fundo..."; uint16_t col = C_LOCAL;
  if (cyc < 4000UL) { r = 14.0f + 26.0f*(cyc/4000.0f); }
  else if (cyc < 8000UL) { r = 40.0f; ph = "Segure suave..."; col = C_PINK; }
  else { r = 40.0f - 26.0f*((cyc-8000UL)/4000.0f); ph = "Solte devagar..."; col = C_MINT; }
  canvas->drawCircle(64,58,42,C_TRACK);
  canvas->fillCircle(64,58,(int)r,col);
  canvas->fillCircle(64,58,max(4,(int)r-6),C_BG);
  drawMiniHeart(61,55,C_PINK);
  drawCenter(ph, 104, C_WHITE, 1);
  drawCenter("K1:Lanterna BOOT:Sair", 117, C_GRAY, 1);
  pushCanvas();
}

// ===================== ESP-NOW & MQTT (COMUNICACAO DO CASAL) =====================
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
void onEspNowRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  (void)info;
#else
void onEspNowRecv(const uint8_t *mac, const uint8_t *data, int len) {
  (void)mac;
#endif
  if (len != (int)sizeof(EspNowPacket)) return;
  EspNowPacket pkt; memcpy(&pkt, data, sizeof(pkt));
  pkt.token[sizeof(pkt.token)-1] = '\0';
  pkt.sender[sizeof(pkt.sender)-1] = '\0';
  pkt.action[sizeof(pkt.action)-1] = '\0';
  if (strcmp(pkt.token, COUPLE_TOKEN)==0 && strcmp(pkt.sender, MY_DEVICE_ID)!=0) {
    enqueuePartnerRaw(pkt.action, strlen(pkt.action));
  }
}

void setupEspNow() {
  if (esp_now_init() != ESP_OK) return;
  esp_now_register_recv_cb(onEspNowRecv);
  esp_now_peer_info_t pi = {}; memcpy(pi.peer_addr, broadcastAddr, 6);
  if (esp_now_add_peer(&pi) == ESP_OK) espNowReady = true;
}

void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  (void)topic;
  char buf[33];
  unsigned int n = min(length, (unsigned int)32);
  memcpy(buf, payload, n); buf[n] = '\0';
  if (n == 0) strcpy(buf, "Te amo!");
  enqueuePartnerRaw(buf, strlen(buf));
}

void sendCouplePacket(const char* raw) {
  if (espNowReady) {
    EspNowPacket pkt = {};
    strncpy(pkt.token, COUPLE_TOKEN, sizeof(pkt.token)-1);
    strncpy(pkt.sender, MY_DEVICE_ID, sizeof(pkt.sender)-1);
    strncpy(pkt.action, raw, sizeof(pkt.action)-1);
    esp_now_send(broadcastAddr, (uint8_t*)&pkt, sizeof(pkt));
  }
  if (mqtt.connected()) mqtt.publish(TOPIC_TX, raw);
}

void sendLoveToPartner() {
  const char* msg = LOVE_MSGS[loveMsgIdx];
  loveMsgIdx = (loveMsgIdx + 1) % NUM_LOVE_MSGS;
  sendCouplePacket(msg);
  chatPush("> ", msg);
  currentApp = APP_PET; loveLabel = String(msg);
  currentMood = MOOD_LOVE; moodStart = millis(); moodUntil = millis() + 3000;
  addPetXP(8); savePetStats(); wakeScreen();
}

void sendChatMessage(const String& msg) {
  String clean = stripAccents(msg); clean.trim();
  if (clean.length() == 0) return;
  if (clean.length() > 26) clean = clean.substring(0, 26);
  String pkt = "C:" + clean;
  sendCouplePacket(pkt.c_str());
  chatPush("> ", clean);
  addPetXP(5); savePetStats(); wakeScreen();
}

void processIncomingPartnerPackets() {
  while (true) {
    char raw[33];
    bool has = false;
    portENTER_CRITICAL(&rxQMux);
    if (rxQTail != rxQHead) {
      strncpy(raw, rxQueue[rxQTail], 32); raw[32] = '\0';
      rxQTail = (rxQTail + 1) % RX_Q_SZ;
      has = true;
    }
    portEXIT_CRITICAL(&rxQMux);
    if (!has) break;

    unsigned long now = millis();
    String s = String(raw);

    // Deduplica pacotes identicos vindos ao mesmo tempo por ESP-NOW + MQTT
    if (s == lastRxDedup && (now - lastRxDedupMs) < 900UL && !s.startsWith("R:")) continue;
    lastRxDedup = s; lastRxDedupMs = now;

    // 1) Jokenpo 2P: R:P:<round>:<pick>
    if (s.startsWith("R:P:")) {
      int c1 = s.indexOf(':', 4);
      if (c1 > 4) {
        uint16_t rd = (uint16_t)s.substring(4, c1).toInt();
        int pk = constrain(s.substring(c1 + 1).toInt(), 0, 2);
        // Ignora pacotes da rodada atual ja em andamento/finalizada
        if (rpsMulti && rpsState >= 1 && rd == rps2Round) continue;
        if (rd < rps2Round && (rps2Round - rd) < 50) continue;
        rps2OppRound = rd;
        rps2OppPick = pk;
        rps2OppLocked = true;
        rps2OppAt = now;
        rps2InvitePending = true;
        if (currentApp == APP_PET) {
          wakeScreen();
          currentMood = MOOD_CURIOUS; moodStart = now; moodUntil = now + 5000;
        }
      }
      continue;
    }
    // Convite rapido de Jokenpo 2P: R:I
    if (s == "R:I") {
      rps2InvitePending = true;
      rps2OppAt = now;
      if (currentApp == APP_PET) {
        wakeScreen();
        currentMood = MOOD_CURIOUS; moodStart = now; moodUntil = now + 4500;
      }
      continue;
    }

    // 2) Mensagem de Chat: C:<texto>
    if (s.startsWith("C:")) {
      String txt = s.substring(2);
      if (txt.length() == 0) txt = "Oi <3";
      chatPush("< ", txt);
      wakeScreen();
      pet.carinho = min(100, pet.carinho + 10);
      addPetXP(10); savePetStats();
      if (currentApp != APP_CHAT) {
        unreadChat = true;
        if (currentApp == APP_PET) {
          loveLabel = txt;
          currentMood = MOOD_LOVE; moodStart = now; moodUntil = now + 5500;
        }
      }
      continue;
    }

    // 3) Amor classico (sem prefixo)
    chatPush("< ", s);
    wakeScreen();
    currentApp  = APP_PET;
    loveLabel   = s;
    pet.carinho = min(100, pet.carinho+10);
    currentMood = MOOD_LOVE; moodStart = now; moodUntil = now+5000;
    addPetXP(10); savePetStats();
  }
}

void handleWifiAndMqtt() {
  unsigned long now = millis();
  if (WiFi.status() == WL_CONNECTED) {
    if (!ntpConfigured) { ntpConfigured = true; configTime(-3*3600, 0, "a.st1.ntp.br", "pool.ntp.org"); }
    bool calm = screenSleeping || currentApp == APP_CLOCK || currentApp == APP_CHAT || currentApp == APP_RPS ||
                (currentApp == APP_PET && now >= moodUntil);
    if (!mqtt.connected() && calm && now - lastMqttTry > 12000) {
      lastMqttTry = now;
      String cid = "PetDele-" + String((uint32_t)ESP.getEfuseMac(), HEX);
      if (mqtt.connect(cid.c_str())) mqtt.subscribe(TOPIC_RX);
    }
    if (mqtt.connected()) mqtt.loop();
    return;
  }
  if (wifiScanning) {
    int n = WiFi.scanComplete();
    if (n >= 0) {
      wifiScanning = false; int slot = -1;
      for (int i=0; i<n && slot==-1; i++) {
        String f = WiFi.SSID(i);
        for (int s=0; s<3; s++) if (wifiSsid[s].length()>0 && f==wifiSsid[s]) { slot=s; break; }
      }
      WiFi.scanDelete();
      if (slot >= 0) { WiFi.begin(wifiSsid[slot].c_str(), wifiPass[slot].c_str()); wifiConnectUntil = now+12000; }
      else esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    }
    return;
  }
  bool anyW = (wifiSsid[0].length()>0 || wifiSsid[1].length()>0 || wifiSsid[2].length()>0);
  if (anyW && now>wifiConnectUntil && (now-lastWifiCheck>45000 || lastWifiCheck==0)) {
    lastWifiCheck = now; wifiScanning = true; WiFi.scanNetworks(true);
  }
}

#include "lab.h"   // menu secreto LAB 2.4G / BLE (3 botoes 1,5s + PIN)

// ===================== PORTAL WEB PREMIUM =====================
const char HTML_PORTAL[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Chaveiro Anime</title>
<style>
:root{--bg:#0b0b12;--c:rgba(255,255,255,.06);--b:rgba(255,255,255,.12);--p:#ff5ca8;--s:#38bdf8;--g:#4ade80;--m:#94a3b8}
*{box-sizing:border-box;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif}
body{margin:0;background:radial-gradient(circle at top,#28113a 0%,#0b0b12 60%);color:#f8fafc;min-height:100vh;padding:14px 14px 34px}
.w{max-width:440px;margin:auto}
.hdr{text-align:center;padding:6px 0 12px}
.hdr h1{margin:0;font-size:22px;background:linear-gradient(90deg,#ff77b7,#7dd3fc);-webkit-background-clip:text;-webkit-text-fill-color:transparent}
.pill{display:inline-block;background:var(--c);border:1px solid var(--b);padding:5px 14px;border-radius:99px;font-size:12px;margin-top:8px;color:#e2e8f0}
.tabs{display:grid;grid-template-columns:repeat(5,1fr);gap:6px;margin-bottom:14px}
.tb{background:var(--c);border:1px solid var(--b);color:var(--m);padding:9px 2px;border-radius:12px;font-size:11px;font-weight:700;cursor:pointer;text-align:center}
.tb.on{background:linear-gradient(135deg,#ff5ca8,#a855f7);color:#fff;border-color:transparent;box-shadow:0 4px 14px rgba(255,92,168,.35)}
.pn{display:none}.pn.on{display:block}
.cd{background:var(--c);border:1px solid var(--b);border-radius:18px;padding:15px;margin-bottom:12px}
.cd h3{margin:0 0 10px;font-size:15px}
label{display:block;font-size:12px;color:var(--m);margin:10px 0 4px}
input,select,textarea{width:100%;padding:10px 12px;border-radius:12px;border:1px solid var(--b);background:#12121d;color:#fff;font-size:14px;outline:none}
textarea{min-height:145px;line-height:1.4}
.bt{width:100%;padding:12px;border:none;border-radius:12px;font-size:14px;font-weight:700;cursor:pointer;margin-top:10px}
.bP{background:linear-gradient(135deg,#ff5ca8,#ec4899);color:#fff}
.bC{background:linear-gradient(135deg,#38bdf8,#6366f1);color:#fff}
.bG{background:linear-gradient(135deg,#22c55e,#10b981);color:#042013}
.row{display:flex;gap:8px}.row>*{flex:1}
.sws{display:grid;grid-template-columns:repeat(4,1fr);gap:10px;margin-top:6px;justify-items:center}
.sw{width:40px;height:40px;border-radius:50%;border:3px solid transparent;cursor:pointer}
.sw.on{border-color:#fff;transform:scale(1.1);box-shadow:0 0 10px rgba(255,255,255,.6)}
.sls{display:flex;gap:8px;margin-bottom:10px}
.sl{flex:1;padding:8px;border-radius:10px;border:1px solid var(--b);background:rgba(255,255,255,.04);color:var(--m);font-size:12px;font-weight:700;cursor:pointer}
.sl.on{border-color:var(--p);color:#fff;background:rgba(255,92,168,.22)}
.pvw{display:flex;flex-direction:column;align-items:center;margin:10px 0}
canvas{width:210px;height:210px;border-radius:18px;border:2px solid var(--p);background:#000;touch-action:none;cursor:grab;image-rendering:pixelated}
.ht{font-size:11px;color:var(--m);margin-top:6px;text-align:center}
.mg{font-size:12px;color:var(--g);text-align:center;margin-top:8px;min-height:16px}
.pg{height:8px;background:#1e293b;border-radius:99px;overflow:hidden;margin-top:10px;display:none}
.pg>div{height:100%;width:0%;background:linear-gradient(90deg,#38bdf8,#ff5ca8)}
</style></head><body><div class="w">
  <div class="hdr">
    <h1>Chaveiro Pet Anime</h1>
    <div class="pill" id="stP">Carregando...</div>
  </div>
  <div class="tabs">
    <div class="tb on" onclick="gt(0,this)">Pet</div>
    <div class="tb" onclick="gt(1,this)">Fotos</div>
    <div class="tb" onclick="gt(2,this)">Cartas</div>
    <div class="tb" onclick="gt(3,this)">Wi-Fi</div>
    <div class="tb" onclick="gt(4,this)">Sistema</div>
  </div>

  <div class="pn on" id="t0"><div class="cd">
    <h3>Visual do Bichinho</h3>
    <label>Nome</label><input id="pname" maxlength="14">
    <label>Cor dos Olhos Anime</label>
    <div class="sws">
      <div class="sw" style="background:#00d8ff" onclick="pc(0)"></div>
      <div class="sw" style="background:#ff66b2" onclick="pc(1)"></div>
      <div class="sw" style="background:#b77cff" onclick="pc(2)"></div>
      <div class="sw" style="background:#ffaa00" onclick="pc(3)"></div>
      <div class="sw" style="background:#10f58c" onclick="pc(4)"></div>
      <div class="sw" style="background:#3898ff" onclick="pc(5)"></div>
      <div class="sw" style="background:#ff1e4d" onclick="pc(6)"></div>
      <div class="sw" style="background:#2dffb4" onclick="pc(7)"></div>
    </div>
    <label>Acessorio</label>
    <select id="pacc">
      <option value="0">Automatico (por Nivel)</option>
      <option value="1">Nenhum</option>
      <option value="2">Lacinho Fofo</option>
      <option value="3">Orelhinhas de Gato</option>
      <option value="4">Coroinha Dourada</option>
      <option value="5">Aureola</option>
      <option value="6">Orelhas de Coelho</option>
      <option value="7">Bone Estiloso</option>
      <option value="8">Florzinha Sakura</option>
      <option value="9">Chifrinhos Fofos</option>
      <option value="10">Oculos Escuros</option>
    </select>
    <label>Fundo do Bichinho</label>
    <select id="pbg">
      <option value="0">Automatico (Estrelas a noite)</option>
      <option value="1">Ceu Estrelado (sempre)</option>
      <option value="2">Coracoes Flutuando</option>
      <option value="3">Preto Puro</option>
    </select>
    <label>Estilo da Boca</label>
    <select id="pmst">
      <option value="0">Gatinho :3</option>
      <option value="1">Sorriso Aberto</option>
      <option value="2">Fofinha</option>
      <option value="3">Tranquila</option>
    </select>
    <label>Inicio do Namoro</label><input id="sdate" type="date">
    <button class="bt bP" onclick="svPet()">Salvar Visual</button>
    <div class="mg" id="mPet"></div>
  </div></div>

  <div class="pn" id="t1"><div class="cd">
    <h3>Album do Casal (3 Fotos HD)</h3>
    <div class="sls">
      <button class="sl on" id="sl0" onclick="ss(0)">Foto 1</button>
      <button class="sl" id="sl1" onclick="ss(1)">Foto 2</button>
      <button class="sl" id="sl2" onclick="ss(2)">Foto 3</button>
    </div>
    <input type="file" id="wpF" accept="image/*">
    <div class="pvw">
      <canvas id="pv" width="128" height="128"></canvas>
      <div class="ht">Arraste com o dedo para enquadrar os rostos</div>
    </div>
    <label>Zoom (<span id="zV">1.2</span>x)</label><input type="range" id="zR" min="1" max="3" step="0.05" value="1.2">
    <label>Contraste (<span id="cV">115</span>%)</label><input type="range" id="cR" min="85" max="150" step="5" value="115">
    <label><input type="checkbox" id="dt" checked style="width:auto;margin-right:6px">Suavizacao HD (Floyd-Steinberg)</label>
    <button class="bt bP" onclick="upWp()">Enviar para Foto <span id="slN">1</span></button>
    <div class="mg" id="mWp"></div>
  </div></div>

  <div class="pn" id="t2"><div class="cd">
    <h3>Motivos pra Te Amar (1 por linha)</h3>
    <textarea id="nBox"></textarea>
    <button class="bt bP" onclick="svNt()">Salvar Cartinhas</button>
    <div class="mg" id="mNt"></div>
  </div></div>

  <div class="pn" id="t3"><div class="cd">
    <h3>Redes Wi-Fi 2.4 GHz (ate 3 lugares)</h3>
    <label>Casa 1</label><div class="row"><input id="s0" placeholder="Wi-Fi 1"><input id="p0" type="password" placeholder="Senha"></div>
    <label>Casa 2</label><div class="row"><input id="s1" placeholder="Wi-Fi 2"><input id="p1" type="password" placeholder="Senha"></div>
    <label>Rede 3</label><div class="row"><input id="s2" placeholder="Wi-Fi 3"><input id="p2" type="password" placeholder="Senha"></div>
    <button class="bt bC" onclick="svWf()">Salvar Redes Wi-Fi</button>
    <div class="mg" id="mWf"></div>
  </div></div>

  <div class="pn" id="t4">
    <div class="cd">
      <h3>Relogio Offline (sem Wi-Fi)</h3>
      <div class="ht" id="ckI">Sincronizando hora do celular...</div>
      <button class="bt bC" onclick="syncCk()">Sincronizar Hora Agora</button>
    </div>
    <div class="cd">
      <h3>Descanso de Tela e Bateria</h3>
      <label>Descansar apos</label>
      <select id="slS">
        <option value="30">30 segundos</option>
        <option value="60">1 minuto</option>
        <option value="120">2 minutos</option>
        <option value="300">5 minutos</option>
      </select>
      <label>Estilo do Descanso</label>
      <select id="slT">
        <option value="0">Tela Preta Total</option>
        <option value="1">Relogio Noturno Discreto</option>
      </select>
      <button class="bt bC" onclick="svSys()">Salvar Configuracoes</button>
      <button class="bt bG" onclick="bFull()">Carreguei a Bateria (100%)</button>
      <div class="mg" id="mSy"></div>
    </div>
    <div class="cd">
      <h3>Atualizar Firmware (OTA .bin)</h3>
      <input type="file" id="otaF" accept=".bin">
      <div class="pg" id="oB"><div id="oF"></div></div>
      <button class="bt bP" onclick="upOta()">Enviar .bin</button>
      <div class="mg" id="mOta"></div>
    </div>
  </div>

  <button class="bt bG" onclick="fetch('/reboot').then(()=>alert('Reiniciando chaveiro!'))">Concluir e Voltar pro Bichinho</button>
</div>
<script>
let col=1,slot=0,imgL=null,wpB=null,px=0,py=0,dr=false,lx=0,ly=0;
const $=id=>document.getElementById(id);
function gt(i,el){document.querySelectorAll('.tb').forEach(x=>x.classList.remove('on'));document.querySelectorAll('.pn').forEach(x=>x.classList.remove('on'));el.classList.add('on');$('t'+i).classList.add('on');}
function pc(c){col=c;document.querySelectorAll('.sw').forEach((s,i)=>s.classList.toggle('on',i===c));}
function ss(s){slot=s;[0,1,2].forEach(i=>$('sl'+i).classList.toggle('on',i===s));$('slN').textContent=s+1;}
async function syncCk(){const r=await fetch('/synctime',{method:'POST',body:new URLSearchParams({epoch:Math.floor(Date.now()/1000)})});$('ckI').textContent=(await r.text())+' ('+new Date().toLocaleTimeString()+')';}
fetch('/api/info').then(r=>r.json()).then(d=>{
  $('pname').value=d.name||'Mochi';pc(d.color||0);$('pacc').value=d.acc||0;$('pbg').value=d.bg||0;$('pmst').value=d.mst||0;$('sdate').value=d.sdate||'';
  $('s0').value=d.s0||'';$('s1').value=d.s1||'';$('s2').value=d.s2||'';
  $('slS').value=d.sleep||60;$('slT').value=d.sstyle||0;$('nBox').value=d.notes||'';
  $('stP').textContent='Nivel '+d.lvl+'  |  Bateria '+d.batt+'%';syncCk();
});
async function svPet(){const r=await fetch('/savecustom',{method:'POST',body:new URLSearchParams({name:$('pname').value,color:col,acc:$('pacc').value,bg:$('pbg').value,mst:$('pmst').value,sdate:$('sdate').value})});$('mPet').textContent=await r.text();}
async function svNt(){const r=await fetch('/savenotes',{method:'POST',body:new URLSearchParams({notes:$('nBox').value})});$('mNt').textContent=await r.text();}
async function svWf(){const r=await fetch('/savewifi',{method:'POST',body:new URLSearchParams({s0:$('s0').value,p0:$('p0').value,s1:$('s1').value,p1:$('p1').value,s2:$('s2').value,p2:$('p2').value})});$('mWf').textContent=await r.text();}
async function svSys(){const r=await fetch('/savepwr',{method:'POST',body:new URLSearchParams({sleep:$('slS').value,sstyle:$('slT').value})});$('mSy').textContent=await r.text();}
async function bFull(){const r=await fetch('/battfull',{method:'POST'});$('mSy').textContent=await r.text();}

function drawPv(){
  if(!imgL)return;
  const z=parseFloat($('zR').value),ct=parseInt($('cR').value);
  $('zV').textContent=z.toFixed(2);$('cV').textContent=ct;
  const iw=imgL.width,ih=imgL.height,cs=Math.min(iw,ih)/z;
  const mx=(iw-cs)/2,my=(ih-cs)/2;
  px=Math.max(-mx,Math.min(mx,px));py=Math.max(-my,Math.min(my,py));
  const sx=(iw-cs)/2+px,sy=(ih-cs)/2+py;
  const c1=document.createElement('canvas');c1.width=512;c1.height=512;
  const x1=c1.getContext('2d');x1.imageSmoothingQuality='high';x1.filter=`contrast(${ct}%) saturate(112%)`;
  x1.drawImage(imgL,sx,sy,cs,cs,0,0,512,512);
  const c2=document.createElement('canvas');c2.width=256;c2.height=256;
  const x2=c2.getContext('2d');x2.imageSmoothingQuality='high';x2.drawImage(c1,0,0,256,256);
  const ctx=$('pv').getContext('2d');ctx.imageSmoothingQuality='high';ctx.drawImage(c2,0,0,128,128);
  const id=ctx.getImageData(0,0,128,128),d=id.data,f=new Float32Array(49152);
  for(let i=0,j=0;i<d.length;i+=4,j+=3){f[j]=d[i];f[j+1]=d[i+1];f[j+2]=d[i+2];}
  const s=new Float32Array(f);
  for(let y=1;y<127;y++)for(let x=1;x<127;x++){const k=(y*128+x)*3;for(let c=0;c<3;c++){const bl=(f[k-3+c]+f[k+3+c]+f[k-384+c]+f[k+384+c])*0.25;s[k+c]=Math.max(0,Math.min(255,f[k+c]+(f[k+c]-bl)*0.28));}}
  const out=new Uint8Array(32768),ud=$('dt').checked;let p=0;
  for(let y=0;y<128;y++)for(let x=0;x<128;x++){
    const k=(y*128+x)*3,r0=Math.max(0,Math.min(255,s[k])),g0=Math.max(0,Math.min(255,s[k+1])),b0=Math.max(0,Math.min(255,s[k+2]));
    const r5=Math.round(r0*31/255),g6=Math.round(g0*63/255),b5=Math.round(b0*31/255);
    const rq=r5*255/31,gq=g6*255/63,bq=b5*255/31,rgb=(r5<<11)|(g6<<5)|b5;
    out[p++]=rgb&255;out[p++]=(rgb>>8)&255;
    const di=(y*128+x)*4;d[di]=rq;d[di+1]=gq;d[di+2]=bq;d[di+3]=255;
    if(ud){const er=r0-rq,eg=g0-gq,eb=b0-bq,sp=(nx,ny,w)=>{if(nx>=0&&nx<128&&ny<128){const nk=(ny*128+nx)*3;s[nk]+=er*w;s[nk+1]+=eg*w;s[nk+2]+=eb*w;}};sp(x+1,y,7/16);sp(x-1,y+1,3/16);sp(x,y+1,5/16);sp(x+1,y+1,1/16);}
  }
  ctx.putImageData(id,0,0);wpB=out;
}
$('wpF').onchange=e=>{const f=e.target.files[0];if(!f)return;const im=new Image();im.onload=()=>{imgL=im;px=0;py=0;$('zR').value=1.2;drawPv();$('mWp').textContent='Enquadre e clique em Enviar!';};im.src=URL.createObjectURL(f);};
$('zR').oninput=drawPv;$('cR').oninput=drawPv;$('dt').onchange=drawPv;
const sd=(x,y)=>{if(!imgL)return;dr=true;lx=x;ly=y;};
const md=(x,y)=>{if(!dr||!imgL)return;const sc=(Math.min(imgL.width,imgL.height)/parseFloat($('zR').value))/210;px-=(x-lx)*sc;py-=(y-ly)*sc;lx=x;ly=y;drawPv();};
$('pv').onmousedown=e=>sd(e.clientX,e.clientY);window.onmousemove=e=>md(e.clientX,e.clientY);window.onmouseup=()=>dr=false;
$('pv').ontouchstart=e=>{e.preventDefault();sd(e.touches[0].clientX,e.touches[0].clientY);};
$('pv').ontouchmove=e=>{e.preventDefault();md(e.touches[0].clientX,e.touches[0].clientY);};
$('pv').ontouchend=()=>dr=false;
async function upWp(){if(!wpB){$('mWp').textContent='Escolha uma foto!';return;}$('mWp').textContent='Enviando foto HD...';const fd=new FormData();fd.append('file',new Blob([wpB],{type:'application/octet-stream'}),'wp.bin');const r=await fetch('/upload_wp?slot='+slot,{method:'POST',body:fd});$('mWp').textContent=await r.text();}
function upOta(){
  const f=$('otaF').files[0];if(!f){$('mOta').textContent='Selecione um .bin!';return;}
  $('oB').style.display='block';$('mOta').textContent='Enviando firmware...';
  const x=new XMLHttpRequest();x.open('POST','/update',true);
  x.upload.onprogress=e=>{if(e.lengthComputable){const p=Math.round(e.loaded*100/e.total);$('oF').style.width=p+'%';$('mOta').textContent='Enviando: '+p+'%';}};
  x.onload=()=>{$('mOta').textContent=x.responseText;};
  x.onerror=()=>{$('mOta').textContent='Erro no envio.';};
  const fd=new FormData();fd.append('firmware',f);x.send(fd);
}
</script></body></html>
)rawliteral";

void startOtaPortal() {
  otaMode = true;
  wakeScreen();
  mqtt.disconnect();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Chaveiro-Dele-Setup", "12345678");

  canvas->fillScreen(C_BG);
  canvas->fillRoundRect(4,4,120,20,6,C_CARD2);
  drawCenter("PORTAL DO PET v4", 10, C_PINK, 1);
  canvas->setTextSize(1);
  canvas->setTextColor(C_WHITE); canvas->setCursor(8,34); canvas->print("Wi-Fi do chaveiro:");
  canvas->setTextColor(C_LOCAL); canvas->setCursor(8,46); canvas->print("Chaveiro-Dele-Setup");
  canvas->setTextColor(C_WHITE); canvas->setCursor(8,64); canvas->print("Senha: 12345678");
  canvas->setTextColor(C_OK);    canvas->setCursor(8,86); canvas->print("Abra no navegador:");
  canvas->setCursor(8,98); canvas->print("http://192.168.4.1");
  pushCanvas();

  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", HTML_PORTAL); });

  server.on("/api/info", HTTP_GET, []() {
    String nt;
    for (int i=0; i<notesCount; i++) { if (i>0) nt+="\n"; nt+=notesList[i]; }
    String j = "{";
    j += "\"name\":\"" + jsonEsc(pet.name) + "\",";
    j += "\"color\":" + String(pet.eyeColor) + ",";
    j += "\"acc\":" + String(pet.accessory) + ",";
    j += "\"bg\":" + String(pet.bgStyle) + ",";
    j += "\"mst\":" + String(pet.mouthStyle) + ",";
    j += "\"lvl\":" + String(pet.level) + ",";
    j += "\"batt\":" + String((int)battPct) + ",";
    j += "\"sdate\":\"" + jsonEsc(pet.startDate) + "\",";
    j += "\"sleep\":" + String(pet.sleepSec) + ",";
    j += "\"sstyle\":" + String(pet.sleepStyle) + ",";
    j += "\"s0\":\"" + jsonEsc(wifiSsid[0]) + "\",";
    j += "\"s1\":\"" + jsonEsc(wifiSsid[1]) + "\",";
    j += "\"s2\":\"" + jsonEsc(wifiSsid[2]) + "\",";
    j += "\"notes\":\"" + jsonEsc(nt) + "\"}";
    server.send(200, "application/json", j);
  });

  server.on("/synctime", HTTP_POST, []() {
    unsigned long ep = strtoul(server.arg("epoch").c_str(), nullptr, 10);
    if (ep > 1700000000UL) {
      struct timeval tv = {(time_t)ep, 0};
      settimeofday(&tv, nullptr);
      prefs.begin("pet_v3", false); prefs.putULong("lastEpoch", ep); prefs.end();
      server.send(200, "text/plain", "Hora sincronizada!");
    } else server.send(400, "text/plain", "Hora invalida.");
  });

  server.on("/savecustom", HTTP_POST, []() {
    pet.name = server.arg("name"); if (pet.name.length()==0) pet.name = "Mochi";
    pet.eyeColor   = constrain(server.arg("color").toInt(), 0, NUM_PALETTES - 1);
    pet.accessory  = constrain(server.arg("acc").toInt(), 0, NUM_ACCESSORIES - 1);
    pet.bgStyle    = constrain(server.arg("bg").toInt(), 0, NUM_BG_STYLES - 1);
    pet.mouthStyle = constrain(server.arg("mst").toInt(), 0, NUM_MOUTH_STYLES - 1);
    pet.startDate  = server.arg("sdate");
    prefs.begin("pet_v3", false);
    prefs.putBool("init", true);
    prefs.putString("name", pet.name);
    prefs.putInt("color", pet.eyeColor);
    prefs.putInt("acc", pet.accessory);
    prefs.putInt("bgst", pet.bgStyle);
    prefs.putInt("msty", pet.mouthStyle);
    prefs.putString("sdate", pet.startDate);
    prefs.end();
    server.send(200, "text/plain", "Visual salvo!");
  });

  server.on("/savenotes", HTTP_POST, []() {
    String txt = server.arg("notes");
    File f = LittleFS.open("/notes.txt", "w");
    if (f) { f.print(txt); f.close(); }
    loadNotes();
    server.send(200, "text/plain", String(notesCount) + " cartinhas salvas!");
  });

  server.on("/savewifi", HTTP_POST, []() {
    prefs.begin("wifi_v2", false);
    for (int i=0; i<3; i++) {
      String ns = server.arg("s"+String(i)), np = server.arg("p"+String(i));
      ns.trim();
      if (ns.length()==0) { wifiSsid[i]=""; wifiPass[i]=""; }
      else {
        bool chg = (ns != wifiSsid[i]);
        wifiSsid[i] = ns;
        if (np.length()>0 || chg) wifiPass[i] = np;
      }
      prefs.putString(("s"+String(i)).c_str(), wifiSsid[i]);
      prefs.putString(("p"+String(i)).c_str(), wifiPass[i]);
    }
    prefs.end();
    server.send(200, "text/plain", "Redes salvas!");
  });

  server.on("/savepwr", HTTP_POST, []() {
    pet.sleepSec   = constrain(server.arg("sleep").toInt(), 20, 600);
    pet.sleepStyle = constrain(server.arg("sstyle").toInt(), 0, 1);
    prefs.begin("pet_v3", false);
    prefs.putBool("init", true);
    prefs.putInt("sleep", pet.sleepSec);
    prefs.putInt("sstyle", pet.sleepStyle);
    prefs.end();
    server.send(200, "text/plain", "Configuracoes salvas!");
  });

  server.on("/battfull", HTTP_POST, []() {
    battPct = 100.0f; saveBatteryEst();
    server.send(200, "text/plain", "Bateria marcada em 100%!");
  });

  server.on("/upload_wp", HTTP_POST, []() {
    refreshPhotoFlags();
    int sl = constrain(server.arg("slot").toInt(), 0, 2);
    server.send(200, "text/plain", hasPhoto[sl] ? ("Foto " + String(sl+1) + " salva em HD! <3") : "Erro ao salvar.");
  }, []() {
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) {
      int sl = constrain(server.arg("slot").toInt(), 0, 2);
      wpUploadFile = LittleFS.open("/wp" + String(sl) + ".bin", "w");
    } else if (u.status == UPLOAD_FILE_WRITE) {
      if (wpUploadFile) wpUploadFile.write(u.buf, u.currentSize);
    } else if (u.status == UPLOAD_FILE_END || u.status == UPLOAD_FILE_ABORTED) {
      if (wpUploadFile) wpUploadFile.close();
    }
  });

  server.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError();
    server.send(200, "text/plain", ok ? "Atualizado! Reiniciando..." : "Erro na atualizacao.");
    delay(800); ESP.restart();
  }, []() {
    HTTPUpload& u = server.upload();
    if (u.status == UPLOAD_FILE_START) {
      canvas->fillScreen(C_BG); drawCenter("Atualizando...", 58, C_GOLD, 1); pushCanvas();
      Update.begin(UPDATE_SIZE_UNKNOWN);
    } else if (u.status == UPLOAD_FILE_WRITE) Update.write(u.buf, u.currentSize);
    else if (u.status == UPLOAD_FILE_END) Update.end(true);
  });

  server.on("/reboot", HTTP_GET, []() {
    server.send(200, "text/plain", "OK"); delay(400); ESP.restart();
  });

  server.begin();
}

// ===================== BOTOES =====================
void openSelectedApp(int idx) {
  currentApp = (AppMode)idx;
  if (currentApp == APP_CHAT)   { unreadChat = false; chatCompose = false; }
  if (currentApp == APP_STYLE)  { styleCursor = 0; }
  if (currentApp == APP_ALBUM)  albumNeedsDraw = true;
  if (currentApp == APP_CATCH)  resetCatchGame();
  if (currentApp == APP_RPS)    {
    rpsState = 0; rpsModeSelect = true;
    rpsModeCursor = (rps2InvitePending && millis() - rps2OppAt < 45000UL) ? 1 : 0;
  }
  if (currentApp == APP_ORACLE) oracleState = 0;
  if (currentApp == APP_ZEN)    zenTorchMode = false;
}

void chatComposeStep(int dir) {
  chatEditIdx = (chatEditIdx + dir + CHAT_WHEEL) % CHAT_WHEEL;
}

void chatComposePress() {
  if (chatEditIdx < CHAT_NCH) {
    if ((int)chatEditBuf.length() < 24) chatEditBuf += CHAT_CHARS[chatEditIdx];
  } else if (chatEditIdx == CHAT_NCH) {
    if (chatEditBuf.length() > 0) chatEditBuf.remove(chatEditBuf.length() - 1);
  } else if (chatEditIdx == CHAT_NCH + 1) {
    chatEditBuf.trim();
    if (chatEditBuf.length() > 0) sendChatMessage(chatEditBuf);
    chatCompose = false;
  } else {
    chatCompose = false;
  }
}

void handleButtons() {
  static bool k1P=false, k2P=false, btP=false, k2L=false, btL=false;
  static unsigned long k1S=0, k2S=0, btS=0;

  bool k1 = (digitalRead(BTN_K1)==LOW);
  bool k2 = (digitalRead(BTN_K2)==LOW);
  bool bt = (digitalRead(BTN_BOOT)==LOW);
  unsigned long now = millis();

  if (ignoreUntilRelease) { if (!k1 && !k2 && !bt) ignoreUntilRelease = false; return; }
  if (screenSleeping && (k1 || k2 || bt)) { wakeScreen(); ignoreUntilRelease = true; return; }

  // Modo teclado do Chat tem navegacao propria com repeticao ao segurar
  if (currentApp == APP_CHAT && chatCompose) {
    static bool pk1=false, pk2=false, pbt=false;
    if (k1 && !pk1) { wakeScreen(); chatComposeStep(1); chatRepAt = now + 380; }
    else if (k1 && now > chatRepAt) { chatComposeStep(1); chatRepAt = now + 90; }
    if (k2 && !pk2) { wakeScreen(); chatComposeStep(-1); chatRepAt = now + 380; }
    else if (k2 && now > chatRepAt) { chatComposeStep(-1); chatRepAt = now + 90; }
    if (bt && !pbt) { wakeScreen(); chatComposePress(); ignoreUntilRelease = !chatCompose; }
    pk1 = k1; pk2 = k2; pbt = bt;
    return;
  }

  // ---- K1 ----
  if (k1 && !k1P) { k1P = true; k1S = now; }
  else if (k1 && k1P && currentApp == APP_PET && (now - k1S > 3000)) { startOtaPortal(); return; }
  else if (!k1 && k1P) {
    k1P = false; unsigned long d = now - k1S;
    if (d > 40 && d < 2500) {
      wakeScreen();
      if (currentApp == APP_MENU)        menuCursor = (menuCursor + NUM_MENU_APPS - 1) % NUM_MENU_APPS;
      else if (currentApp == APP_CHAT)   chatQuickSel = (chatQuickSel + 1) % NUM_CHAT_QUICK;
      else if (currentApp == APP_STYLE)  styleCursor = (styleCursor + 1) % 4;
      else if (currentApp == APP_ALBUM)  { curPhotoIdx = (curPhotoIdx+2)%3; albumNeedsDraw = true; }
      else if (currentApp == APP_CLOCK)  clockTheme = (clockTheme+1)%2;
      else if (currentApp == APP_NOTES)  curNoteIdx = (curNoteIdx + notesCount - 1) % max(1, notesCount);
      else if (currentApp == APP_CATCH && catchOver) resetCatchGame();
      else if (currentApp == APP_RPS) {
        if (rpsModeSelect) rpsModeCursor = (rpsModeCursor + 1) % 2;
        else if (rpsState == 0 && !(rpsMulti && rps2MyLocked)) rpsPlayerPick = (rpsPlayerPick + 1) % 3;
        else if (rpsState == 2) {
          if (rpsMulti) { rps2Round++; if (rps2OppRound < rps2Round) rps2OppLocked = false; rpsStart2PRound(); }
          else rpsState = 0;
        }
      }
      else if (currentApp == APP_ORACLE) { if (oracleState!=1) { oracleState=1; oracleTimer=now; } }
      else if (currentApp == APP_ZEN)    zenTorchMode = !zenTorchMode;
      else if (currentApp == APP_PET) {
        pet.carinho = min(100, pet.carinho+12);
        if (now - lastPetClick < 1500) petCombo++; else petCombo = 1;
        lastPetClick = now;
        if (petCombo >= 3) {
          petCombo = 0; loveLabel = "";
          currentMood = MOOD_SUPER_LOVE; moodStart = now; moodUntil = now+3400;
          addPetXP(20);
        } else {
          Mood likes[5] = {MOOD_HAPPY, MOOD_SHY, MOOD_WINK, MOOD_SPARKLE, MOOD_GIGGLE};
          currentMood = likes[random(0, 5)];
          moodStart = now; moodUntil = now+2700;
          addPetXP(6);
        }
        savePetStats();
      }
    }
  }

  // ---- K2 ----
  if (k2 && !k2P) { k2P = true; k2L = false; k2S = now; }
  else if (k2 && k2P && !k2L && currentApp == APP_CHAT && (now - k2S > 750)) {
    k2L = true; wakeScreen();
    chatCompose = true; chatEditBuf = ""; chatEditIdx = 0; ignoreUntilRelease = true;
  }
  else if (k2 && k2P && !k2L && currentApp != APP_CATCH && currentApp != APP_CHAT && (now - k2S > 800)) {
    k2L = true; wakeScreen();
    if (currentApp == APP_STYLE) savePetStyle();
    if (currentApp == APP_MENU) currentApp = APP_PET;
    else { menuCursor = (int)currentApp; currentApp = APP_MENU; }
  } else if (!k2 && k2P) {
    k2P = false; unsigned long d = now - k2S;
    if (!k2L && d > 40) {
      wakeScreen();
      if (currentApp == APP_MENU)        menuCursor = (menuCursor + 1) % NUM_MENU_APPS;
      else if (currentApp == APP_CHAT)   sendChatMessage(CHAT_QUICK_MSGS[chatQuickSel]);
      else if (currentApp == APP_STYLE) {
        if (styleCursor == 0)      pet.eyeColor   = (pet.eyeColor + 1) % NUM_PALETTES;
        else if (styleCursor == 1) pet.accessory  = (pet.accessory + 1) % NUM_ACCESSORIES;
        else if (styleCursor == 2) pet.bgStyle    = (pet.bgStyle + 1) % NUM_BG_STYLES;
        else                       pet.mouthStyle = (pet.mouthStyle + 1) % NUM_MOUTH_STYLES;
      }
      else if (currentApp == APP_ALBUM)  { curPhotoIdx = (curPhotoIdx+1)%3; albumNeedsDraw = true; }
      else if (currentApp == APP_CLOCK)  clockTheme = (clockTheme+1)%2;
      else if (currentApp == APP_NOTES)  curNoteIdx = (curNoteIdx + 1) % max(1, notesCount);
      else if (currentApp == APP_CATCH && catchOver) resetCatchGame();
      else if (currentApp == APP_RPS) {
        if (rpsModeSelect) {
          rpsModeSelect = false;
          rpsMulti = (rpsModeCursor == 1);
          if (rpsMulti) { rpsStart2PRound(); if (!rps2OppLocked) sendCouplePacket("R:I"); }
          else rpsState = 0;
        } else if (rpsState == 0) {
          if (rpsMulti) {
            if (!rps2MyLocked) {
              rps2MyLocked = true;
              rps2MyPick = rpsPlayerPick;
              rpsSendMyPickPacket();
            }
          } else {
            rpsState = 1; rpsTimer = now;
          }
        } else if (rpsState == 2) {
          if (rpsMulti) { rps2Round++; if (rps2OppRound < rps2Round) rps2OppLocked = false; rpsStart2PRound(); }
          else rpsState = 0;
        }
      }
      else if (currentApp == APP_ORACLE) { if (oracleState!=1) { oracleState=1; oracleTimer=now; } }
      else if (currentApp == APP_ZEN)    { if (zenTorchMode) torchColorIdx=(torchColorIdx+1)%3; else zenTorchMode=true; }
      else if (currentApp == APP_PET) {
        pet.fome = min(100, pet.fome+20);
        snackType = (snackType+1)%6;
        currentMood = MOOD_EAT; moodStart = now; moodUntil = now+2500;
        addPetXP(8); savePetStats();
      }
    }
  }

  // ---- BOOT ----
  if (bt && !btP) { btP = true; btL = false; btS = now; }
  else if (bt && btP && !btL && currentApp == APP_PET && (now - btS > 1200)) {
    btL = true; wakeScreen();
    Mood acts[10] = {
      MOOD_PLAY_STAR, MOOD_PLAY_MUSIC, MOOD_SNEEZE, MOOD_CURIOUS, MOOD_YAWN,
      MOOD_SPARKLE, MOOD_DIZZY, MOOD_COOL, MOOD_BUTTERFLY, MOOD_KISS
    };
    int r = random(0, 10);
    currentMood = acts[r]; moodStart = now;
    moodUntil = now + ((r==0||r==1||r==8) ? 7000 : 3500);
  } else if (!bt && btP) {
    btP = false; unsigned long d = now - btS;
    if (!btL && d > 40) {
      wakeScreen();
      if (currentApp == APP_MENU) openSelectedApp(menuCursor);
      else if (currentApp == APP_STYLE) { savePetStyle(); currentApp = APP_PET; }
      else if (currentApp == APP_RPS && !rpsModeSelect) {
        rps2MyLocked = false; rpsModeSelect = true; rpsState = 0;
      }
      else if (currentApp != APP_PET) currentApp = APP_PET;
      else sendLoveToPartner();
    }
  }
}

// ===================== SETUP & LOOP =====================
void setup() {
  Serial.begin(115200);
  setenv("TZ", "BRT3", 1);
  tzset();

  pinMode(BTN_K1, INPUT_PULLUP);
  pinMode(BTN_K2, INPUT_PULLUP);
  pinMode(BTN_BOOT, INPUT_PULLUP);

  LittleFS.begin(true);
  loadSettings();

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);
  tft.initR(INITR_BLACKTAB);
  tft.setSPISpeed(27000000);
  tft.fillScreen(C_BG);
  tft.initR(INITR_144GREENTAB);
  tft.setRotation(0);
  tft.fillScreen(C_BG);

  canvas = new GFXcanvas16(128, 128);
  prevFrame = (uint16_t*)calloc(128 * 128, sizeof(uint16_t));

  labBootCheck();   // modo BLE separado (se pedido pelo menu LAB) - nao retorna nesse caso
  WiFi.mode(WIFI_STA);
  esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
  setupEspNow();
  mqtt.setServer(MQTT_BROKER, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setSocketTimeout(2);

  lastInteract = millis();
  lastAutoPlay = millis();
  lastBattTick = millis();
  lastBattSave = millis();
  lastTimeSave = millis();
}

void loop() {
  if (otaMode) { server.handleClient(); return; }
  if (labPoll()) return;

  unsigned long now = millis();
  handleWifiAndMqtt();
  updateBatteryAndClockSave();
  processIncomingPartnerPackets();
  handleButtons();

  if (now - lastDecay > 900000UL) {
    lastDecay = now;
    pet.fome = max(0, pet.fome-2);
    pet.carinho = max(0, pet.carinho-1);
    savePetStats();
  }

  unsigned long sleepMs = (unsigned long)pet.sleepSec * 1000UL;
  if (currentApp != APP_CATCH && currentApp != APP_ZEN && currentApp != APP_RPS) {
    if (now - lastInteract > sleepMs) {
      enterScreenSleep();
      renderSleepOverlay();
      delay(40);
      return;
    }
  }

  unsigned long el = now - lastFrame;
  if (el < FRAME_MS) { delay(el + 8 < FRAME_MS ? 4 : 1); return; }
  gDt = fminf(0.1f, fmaxf(0.001f, el / 1000.0f));
  lastFrame = now;

  if (currentApp == APP_MENU)   { renderMenuScreen();     return; }
  if (currentApp == APP_CHAT)   { renderChatScreen();     return; }
  if (currentApp == APP_STYLE)  { renderStyleScreen();    return; }
  if (currentApp == APP_ALBUM)  { renderAlbumScreen();    return; }
  if (currentApp == APP_CLOCK)  { renderClockScreen();    return; }
  if (currentApp == APP_NOTES)  { renderNotesScreen();    return; }
  if (currentApp == APP_CATCH)  { updateAndRenderCatch(); return; }
  if (currentApp == APP_RPS)    { renderRpsScreen();      return; }
  if (currentApp == APP_ORACLE) { renderOracleScreen();   return; }
  if (currentApp == APP_ZEN)    { renderZenScreen();      return; }

  if (now > moodUntil) {
    if (now - lastInteract > (sleepMs * 2) / 3) {
      currentMood = MOOD_SLEEP;
    } else if (pet.fome < 15) {
      currentMood = MOOD_ANGRY;
    } else if (pet.fome < 30) {
      currentMood = MOOD_HUNGRY;
    } else {
      currentMood = MOOD_NORMAL;
      if (now - lastAutoPlay > 20000UL) {
        lastAutoPlay = now;
        Mood pool[11] = {
          MOOD_PLAY_STAR, MOOD_PLAY_MUSIC, MOOD_YAWN, MOOD_SNEEZE, MOOD_CURIOUS,
          MOOD_WINK, MOOD_SPARKLE, MOOD_DIZZY, MOOD_COOL, MOOD_BUTTERFLY, MOOD_KISS
        };
        int act = random(0, 11);
        currentMood = pool[act]; moodStart = now;
        moodUntil = now + ((act<=1 || act==9) ? 7000 : (act==5 ? 2200 : 3400));
      }
    }
  }

  updateBlink(now);

  bool roaming = (currentMood == MOOD_NORMAL || currentMood == MOOD_HUNGRY || currentMood == MOOD_CURIOUS);
  static float baseX = 0, baseY = 0, jitX = 0, jitY = 0;
  static unsigned long nextJit = 0, nextLook = 0;
  if (roaming) {
    if (now > nextLook) {
      nextLook = now + random(1800, 3800);
      float nx = (float)random(-9, 10), ny = (float)random(-5, 6);
      if (random(0, 4) == 0) { nx = 0; ny = 0; }
      if (fabsf(nx - baseX) > 8 && blinkDir == 0 && random(0, 3) == 0) { blinkDir = 1; blinkT0 = now; blinkRepeat = 0; }
      baseX = nx; baseY = ny;
    }
    if (now > nextJit) {
      nextJit = now + random(280, 800);
      jitX = (float)random(-1, 2); jitY = (float)random(-1, 2) * 0.5f;
    }
    tgtLookX = baseX + jitX; tgtLookY = baseY + jitY;
  } else if (currentMood == MOOD_SHY) {
    tgtLookX = 6.0f; tgtLookY = 5.0f;
  } else if (currentMood != MOOD_PLAY_STAR && currentMood != MOOD_BUTTERFLY) {
    tgtLookX = 0.0f; tgtLookY = 0.0f; baseX = 0; baseY = 0;
  }

  renderPetScreen();
}
