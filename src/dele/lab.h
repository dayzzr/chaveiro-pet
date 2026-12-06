#pragma once
// ============================================================================
// LAB 2.4G / BLE v4  -  menu secreto do chaveiro DELE
//
// Entrada secreta (2 etapas, evita acesso acidental):
//   1) Na tela do bichinho (acordado), segure K1 + K2 + BOOT juntos por 1,5 s.
//   2) Solte os botoes (4 pontinhos discretos aparecem embaixo) e digite em
//      ate 5 s a sequencia:  K1 -> K2 -> K1 -> BOOT.
//      (Se errar ou demorar, cancela silenciosamente e volta ao bichinho.)
//
// Menu: K1 = descer | K2 = selecionar | BOOT = voltar/sair.
//
// Wi-Fi (modo normal):
//   - Scan Wi-Fi completo (2 paginas: OUI/fabricante, MAC local/fabrica,
//     canal, largura 20/40MHz, freq MHz, dBm/%, distancia, seguranca,
//     cifras pairwise/group, PHY b/g/n/LR, WPS, FTM 802.11mc, pais)
//   - Wi-Fi: Seguindo (detector de redes que acompanham o veiculo)
//   - Canais 2.4G (grafico + sugestao do melhor canal livre)
//   - AP de teste (nome editavel, aberta/senha, lista de clientes IP+MAC)
//
// BLE (cada opcao roda em MODO SEPARADO sem Wi-Fi/ESP-NOW/MQTT):
//   - BLE: Anti-Tag (AirTag/FindMy, SmartTag, Google FMDN, DULT, Tile,
//     Chipolo, Pebblebee, OBD/GPS + modo Quente/Frio com grafico ao vivo)
//   - BLE: Radar, Chat, Anunciar, Correio, Amigos, Duelo
//
// Incluir com  #include "lab.h"  DEPOIS de handleWifiAndMqtt() no main.cpp.
// No setup(), logo depois de criar canvas/prevFrame:  labBootCheck();
// Na 1a linha do loop():                              if (labPoll()) return;
// ============================================================================
#include <esp_system.h>
#include <esp_wifi.h>
#include <NimBLEDevice.h>
#include <ctype.h>

// Sequencia secreta de 4 cliques apos segurar os 3 botoes (1=K1, 2=K2, 3=BOOT)
static const uint8_t LAB_SECRET_PIN[4] = {1, 2, 1, 3};

// Cores extras da interface LAB
#define LAB_C_FOOT   0x1082
#define LAB_C_WARN   0xFCA0
#define LAB_C_DANGER 0xA004
#define LAB_C_GOODBG 0x0260
#define LAB_C_WARNBG 0x41E0

// ------------------------------------------------------------ preferencias
static String labApName = "Chaveiro-Lab", labBleName = "Chaveiro-Lab", labFailMsg = "";
static String labMailMsg = "Pensei em vc!";
static bool labApOpen = false, labApOn = false;

static void labLoadPrefs() {
  Preferences lp; lp.begin("lab", false);
  labApName  = lp.getString("apn", "Chaveiro-Lab");
  labBleName = lp.getString("blen", "Chaveiro-Lab");
  labApOpen  = lp.getBool("apopen", false);
  lp.end();
}
static void labSavePrefs() {
  Preferences lp; lp.begin("lab", false);
  lp.putString("apn", labApName);
  lp.putString("blen", labBleName);
  lp.putBool("apopen", labApOpen);
  lp.end();
}
static void labMailLoad() { Preferences lp; lp.begin("lab", true);  labMailMsg = lp.getString("mailmsg", "Pensei em vc!"); lp.end(); }
static void labMailSave() { Preferences lp; lp.begin("lab", false); lp.putString("mailmsg", labMailMsg); lp.end(); }
static void labBleMark(uint8_t v) {          // 0 ok/saiu, 1 pedido, 2 iniciando, 3 rodando
  Preferences lp; lp.begin("lab", false); lp.putUChar("bleSt", v); lp.end();
}

// ------------------------------------------------------------ utilitarios & UI
static const char* labResetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "Energia";
    case ESP_RST_SW:       return "Software";
    case ESP_RST_PANIC:    return "CRASH(panic)";
    case ESP_RST_INT_WDT:  return "Watchdog int";
    case ESP_RST_TASK_WDT: return "Watchdog task";
    case ESP_RST_WDT:      return "Watchdog";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    case ESP_RST_EXT:      return "Reset externo";
    default:               return "Outro";
  }
}

static void labMsg(const char* m, const char* sub = nullptr) {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillScreen(C_BG);
  canvas->fillRoundRect(6, 40, 116, sub ? 50 : 38, 8, C_CARD);
  canvas->drawRoundRect(6, 40, 116, sub ? 50 : 38, 8, pal.mainCol);
  drawCenter(m, sub ? 50 : 55, C_WHITE, 1);
  if (sub) drawCenter(sub, 68, pal.glowCol, 1);
  pushCanvas();
}

static void labHeaderEx(const String& left, const String& right = "", uint16_t rightCol = C_GRAY, uint16_t accent = 0) {
  EyePalette pal = PALETTES[pet.eyeColor];
  uint16_t ac = accent ? accent : pal.mainCol;
  canvas->fillRect(0, 0, 128, 15, C_CARD);
  canvas->drawFastHLine(0, 15, 128, ac);
  canvas->setTextSize(1);
  canvas->setTextColor(accent ? accent : pal.glowCol);
  canvas->setCursor(3, 4);
  canvas->print(stripAccents(left));
  if (right.length() > 0) {
    String r = stripAccents(right);
    int rx = max(68, 125 - (int)r.length() * 6);
    canvas->setTextColor(rightCol);
    canvas->setCursor(rx, 4);
    canvas->print(r);
  }
}

static void labHeader(const String& t) {
  labHeaderEx(t, "", C_GRAY, 0);
}

static void labFooter(const char* txt) {
  canvas->fillRect(0, 116, 128, 12, LAB_C_FOOT);
  canvas->drawFastHLine(0, 115, 128, C_TRACK);
  drawCenter(txt, 118, C_GRAY, 1);
}

static void labDrawScrollbar(int first, int visible, int total, int yTop, int h) {
  if (total <= visible || total <= 0) return;
  canvas->drawFastVLine(126, yTop, h, C_TRACK);
  int bh = max(8, (h * visible) / total);
  int maxFirst = max(1, total - visible);
  int by = yTop + ((h - bh) * first) / maxFirst;
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillRect(125, by, 2, bh, pal.mainCol);
}

static void labFormatAge(uint32_t ms, char* out, size_t len) {
  uint32_t s = ms / 1000UL;
  if (s < 60) snprintf(out, len, "%us", (unsigned)s);
  else if (s < 3600) snprintf(out, len, "%um%02u", (unsigned)(s / 60), (unsigned)(s % 60));
  else snprintf(out, len, "%uh%02u", (unsigned)(s / 3600), (unsigned)((s % 3600) / 60));
}

static int labRssiPct(int rssi) {
  int p = (rssi + 100) * 100 / 60;
  if (p < 0) p = 0;
  if (p > 100) p = 100;
  return p;
}

static uint16_t labRssiCol(int rssi) {
  if (rssi >= -58) return C_OK;
  if (rssi >= -72) return C_GOLD;
  if (rssi >= -84) return C_FOOD;
  return C_HEART;
}

static bool labContainsCI(const char* hay, const char* needle) {
  if (!hay || !needle || !needle[0]) return false;
  size_t nl = strlen(needle);
  for (size_t i = 0; hay[i]; i++) {
    size_t j = 0;
    while (j < nl && hay[i + j] && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j])) j++;
    if (j == nl) return true;
  }
  return false;
}

// Lookup compacto de fabricantes (OUI) comuns no Brasil e em IoT
static const char* labOuiVendor(const uint8_t* mac) {
  if (mac[0] & 0x02) return "Local/Random";
  uint32_t oui = ((uint32_t)mac[0] << 16) | ((uint32_t)mac[1] << 8) | mac[2];
  struct OuiEntry { uint32_t oui; const char* name; };
  static const OuiEntry TBL[] = {
    // Espressif
    {0x240AC4, "Espressif"}, {0x30AEA4, "Espressif"}, {0xA4CF12, "Espressif"},
    {0xB4E62D, "Espressif"}, {0xCC50E3, "Espressif"}, {0xDC5475, "Espressif"},
    {0xEC6260, "Espressif"}, {0x7C9EBD, "Espressif"}, {0x48E729, "Espressif"},
    // Intelbras
    {0x001A3F, "Intelbras"}, {0x2008ED, "Intelbras"}, {0x38A28C, "Intelbras"},
    {0x4CE9E4, "Intelbras"}, {0x8C5973, "Intelbras"}, {0xC83A35, "Tenda/Intb"},
    // TP-Link / Mercusys
    {0x14CC20, "TP-Link"},   {0x1C3BF3, "TP-Link"},   {0x50C7BF, "TP-Link"},
    {0x60E327, "TP-Link"},   {0x74DA88, "TP-Link"},   {0x98DAC4, "TP-Link"},
    {0xB0BE76, "TP-Link"},   {0xC025E9, "TP-Link"},   {0xD80D17, "TP-Link"},
    {0xE894F6, "TP-Link"},   {0xF4F26D, "TP-Link"},   {0x386B1C, "Mercusys"},
    // Huawei / ZTE / FiberHome (provedores fibra BR)
    {0x00E0FC, "Huawei"},    {0x286ED4, "Huawei"},    {0x4846FB, "Huawei"},
    {0x708BCD, "Huawei"},    {0xAC853D, "Huawei"},    {0xE468A3, "Huawei"},
    {0x0019C6, "ZTE"},       {0x5422F8, "ZTE"},       {0x74A78E, "ZTE"},
    {0xB49842, "ZTE"},       {0xCC7B35, "ZTE"},       {0x000AC2, "FiberHome"},
    {0x705425, "FiberHome"}, {0x9C50D1, "FiberHome"}, {0xE84E06, "FiberHome"},
    // Vivo / Claro / TIM modems (Sagemcom, Technicolor, Nokia, Humax, Arris, Askey)
    {0x001970, "Sagemcom"},  {0x348AA7, "Sagemcom"},  {0x7C03D8, "Sagemcom"},
    {0xE8F1B0, "Sagemcom"},  {0x101331, "Technicolor"},{0x88F7C7, "Technicolor"},
    {0xA491B1, "Technicolor"},{0x3C8CF8, "Nokia"},    {0x5C648E, "Nokia"},
    {0x001D6A, "Humax"},     {0x0015A2, "Arris"},     {0x3438B7, "Arris"},
    {0x001E2A, "Netgear"},   {0x0026F2, "Netgear"},   {0x503EAA, "Askey"},
    // Ubiquiti / MikroTik / Cisco / Asus / D-Link / Xiaomi
    {0x002722, "Ubiquiti"},  {0x24A43C, "Ubiquiti"},  {0x788A20, "Ubiquiti"},
    {0xF09FC2, "Ubiquiti"},  {0x4C5E0C, "MikroTik"},  {0x6C3B6B, "MikroTik"},
    {0xD4CA6D, "MikroTik"},  {0x001B54, "Cisco"},     {0x04D9F5, "Asus"},
    {0x1C872C, "Asus"},      {0x00179A, "D-Link"},    {0x1C7EE5, "D-Link"},
    {0x286C07, "Xiaomi"},    {0x640980, "Xiaomi"},    {0x7C1DD9, "Xiaomi"},
    // Celulares / Satelite / IoT
    {0x0017F2, "Apple"},     {0x28CFE9, "Apple"},     {0x3C15C2, "Apple"},
    {0xA45E60, "Apple"},     {0xF0DCE2, "Apple"},     {0x001632, "Samsung"},
    {0x3423BA, "Samsung"},   {0x50CCF8, "Samsung"},   {0x88329B, "Samsung"},
    {0x001A11, "Google"},    {0x3C5AB4, "Google"},    {0x74249F, "Starlink"},
    {0xB827EB, "Raspberry"}, {0xDC4A3E, "Raspberry"}, {0xD8F15B, "Tuya/IoT"}
  };
  for (size_t i = 0; i < sizeof(TBL) / sizeof(TBL[0]); i++) {
    if (TBL[i].oui == oui) return TBL[i].name;
  }
  return "Desconhecido";
}

struct LabBtn { bool k1, k2, kb, e1, e2, eb; };
static LabBtn labB = {false, false, false, false, false, false};
static void labReadBtns() {
  static bool p1 = false, p2 = false, pb = false;
  static uint32_t last = 0;
  bool k1 = !digitalRead(BTN_K1), k2 = !digitalRead(BTN_K2), kb = !digitalRead(BTN_BOOT);
  uint32_t t = millis();
  bool ok = (t - last >= 60);
  labB.e1 = ok && k1 && !p1; labB.e2 = ok && k2 && !p2; labB.eb = ok && kb && !pb;
  if (labB.e1 || labB.e2 || labB.eb) last = t;
  labB.k1 = k1; labB.k2 = k2; labB.kb = kb;
  p1 = k1; p2 = k2; pb = kb;
}
static void labWaitRelease() {               // evita "clique fantasma" logo apos o reinicio
  uint32_t t0 = millis();
  while ((!digitalRead(BTN_K1) || !digitalRead(BTN_K2) || !digitalRead(BTN_BOOT)) && millis() - t0 < 3000) delay(10);
}

// ---- toque curto x segurar, para dar duas funcoes ao mesmo botao ----
struct LabHold { uint32_t downAt = 0; bool fired = false, tapped = false; };
static void labHoldUpdate(LabHold& h, bool pressed) {
  if (pressed) { if (!h.downAt) h.downAt = millis(); }
  else { if (h.downAt && !h.fired) h.tapped = true; h.downAt = 0; h.fired = false; }
}
static bool labHoldLong(LabHold& h, uint32_t ms) {
  if (h.downAt && !h.fired && millis() - h.downAt >= ms) { h.fired = true; return true; }
  return false;
}
static bool labHoldTap(LabHold& h) { if (h.tapped) { h.tapped = false; return true; } return false; }

// ============================================================================
//  AMIGOS SALVOS (apelido <-> endereco BLE), usado pelo Chat e pelo app Amigos
// ============================================================================
#define LAB_MAXFRIENDS 8
struct LabFriend { char mac[18]; char nick[13]; };
static LabFriend labFriends[LAB_MAXFRIENDS];
static int labFriendCount = 0;
static char labFriendPendingMac[18] = "";

static void labFriendLoad() {
  Preferences lp; lp.begin("lab", true);
  labFriendCount = 0;
  for (int i = 0; i < LAB_MAXFRIENDS; i++) {
    String v = lp.getString((String("fr") + i).c_str(), "");
    int sep = v.indexOf('|');
    if (sep > 0) {
      LabFriend& f = labFriends[labFriendCount++];
      strncpy(f.mac, v.substring(0, sep).c_str(), 17); f.mac[17] = 0;
      strncpy(f.nick, v.substring(sep + 1).c_str(), 12); f.nick[12] = 0;
    }
  }
  lp.end();
}
static void labFriendPersist() {
  Preferences lp; lp.begin("lab", false);
  for (int i = 0; i < LAB_MAXFRIENDS; i++) {
    String key = String("fr") + i;
    if (i < labFriendCount) lp.putString(key.c_str(), String(labFriends[i].mac) + "|" + String(labFriends[i].nick));
    else lp.putString(key.c_str(), "");
  }
  lp.end();
}
static int labFriendFindIdx(const char* mac) {
  for (int i = 0; i < labFriendCount; i++) if (strcmp(labFriends[i].mac, mac) == 0) return i;
  return -1;
}
static void labFriendAdd(const char* mac, const char* nick) {
  int idx = labFriendFindIdx(mac);
  if (idx < 0) idx = (labFriendCount < LAB_MAXFRIENDS) ? labFriendCount++ : 0;   // cheio: substitui o mais antigo
  strncpy(labFriends[idx].mac, mac, 17); labFriends[idx].mac[17] = 0;
  strncpy(labFriends[idx].nick, nick, 12); labFriends[idx].nick[12] = 0;
  labFriendPersist();
}
static void labFriendRemove(int idx) {
  if (idx < 0 || idx >= labFriendCount) return;
  for (int i = idx; i < labFriendCount - 1; i++) labFriends[i] = labFriends[i + 1];
  labFriendCount--;
  labFriendPersist();
}

// ============================================================================
//  MODO BLE (boot separado)
// ============================================================================
static void labBleExit() {
  labBleMark(0);
  labMsg("Voltando...", "Modo Bichinho");
  delay(250);
  ESP.restart();
}

// ---- 3) Anunciar: mostra o nome do chaveiro; K1 muda o alcance ----
static void labBleBeacon() {
  static const esp_power_level_t LV[3] = {ESP_PWR_LVL_N12, ESP_PWR_LVL_N0, ESP_PWR_LVL_P9};
  static const char* LVN[3] = {"Curto", "Medio", "Longo"};
  int lv = 2;
  NimBLEDevice::init(labBleName.c_str());
  NimBLEDevice::setPower(LV[lv]);
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName(labBleName.c_str());
  adv->start();
  labBleMark(3);
  labWaitRelease();

  EyePalette pal = PALETTES[pet.eyeColor];
  uint32_t lastDraw = 0;
  while (true) {
    labReadBtns();
    if (labB.eb) labBleExit();
    if (labB.e1) { lv = (lv + 1) % 3; NimBLEDevice::setPower(LV[lv]); }
    uint32_t t = millis();
    if (t - lastDraw >= 40) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      labHeaderEx("ANUNCIAR BLE", LVN[lv], C_GOLD);
      for (int i = 0; i < 3; i++) {
        float ph = fmodf(t / 1800.0f + i / 3.0f, 1.0f);
        int r = 7 + (int)(ph * (lv == 0 ? 18 : (lv == 1 ? 30 : 40)));
        canvas->drawCircle(64, 58, r, ph > 0.72f ? C_DGRAY : pal.mainCol);
      }
      drawHeart(64, 57, 5, C_HEART);
      canvas->fillRoundRect(10, 96, 108, 15, 5, C_CARD);
      drawCenter(labBleName, 100, C_WHITE, 1);
      labFooter("K1:alcance  B:sair");
      pushCanvas();
    }
    delay(8);
  }
}

// ---- 4) Correio sem fio: anuncia uma mensagem curta no nome BLE ----
static void labBleMail() {
  labMailLoad();
  String full = String("Msg: ") + labMailMsg;
  if (full.length() > 26) full = full.substring(0, 26);
  NimBLEDevice::init(labBleName.c_str());
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName(full.c_str());
  adv->start();
  labBleMark(3);
  labWaitRelease();

  EyePalette pal = PALETTES[pet.eyeColor];
  uint32_t lastDraw = 0;
  while (true) {
    labReadBtns();
    if (labB.eb) labBleExit();
    uint32_t t = millis();
    if (t - lastDraw >= 60) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      labHeaderEx("CORREIO BLE", "NO AR", C_OK);
      for (int i = 0; i < 3; i++) {
        float ph = fmodf(t / 1600.0f + i / 3.0f, 1.0f);
        int r = 8 + (int)(ph * 32);
        canvas->drawCircle(64, 50, r, ph > 0.72f ? C_DGRAY : pal.mainCol);
      }
      drawHeart(64, 49, 7, C_HEART);
      canvas->fillRoundRect(4, 82, 120, 29, 6, C_CARD);
      canvas->drawRoundRect(4, 82, 120, 29, 6, C_TRACK);
      drawWrapped(labMailMsg, 88, 18, C_WHITE, 10);
      labFooter("BOOT: sair");
      pushCanvas();
    }
    delay(8);
  }
}

// ---- 1) Chat: servico UART Nordic (NUS). Amigos conectam pelo celular ----
#define LAB_NUS_SVC "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define LAB_NUS_RX  "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"   // celular -> chaveiro
#define LAB_NUS_TX  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"   // chaveiro -> celular

static NimBLECharacteristic* labChatTx = nullptr;
static volatile int labChatConn = 0;
static NimBLEAddress labConns[3]; static volatile bool labConnUsed[3] = {false, false, false};
static NimBLEAddress labLastConnAddr;
static char labChatIn[6][41];
static volatile uint8_t labChatHead = 0, labChatTail = 0;
static String labChatLog[8];
static int labChatLogN = 0;
static const char* LAB_CHAT_MSGS[] = {"Oi!", "Quem e voce?", "Haha", "Boa!", "Beijo", "Manda foto",
                                      "Sim", "Nao", "Valeu!", "Vem ca!", "Bora?", "Tchau!"};
#define LAB_CHAT_N 12

class LabChatSrvCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s) override { (void)s; }
  void onConnect(NimBLEServer* s, ble_gap_conn_desc* desc) override {
    labChatConn = labChatConn + 1;
    NimBLEAddress a(desc->peer_ota_addr);
    for (int i = 0; i < 3; i++) if (!labConnUsed[i]) { labConns[i] = a; labConnUsed[i] = true; break; }
    labLastConnAddr = a;
    s->startAdvertising();
  }
  void onDisconnect(NimBLEServer* s) override { (void)s; }
  void onDisconnect(NimBLEServer* s, ble_gap_conn_desc* desc) override {
    (void)s;
    if (labChatConn > 0) labChatConn = labChatConn - 1;
    NimBLEAddress a(desc->peer_ota_addr);
    for (int i = 0; i < 3; i++) if (labConnUsed[i] && labConns[i] == a) labConnUsed[i] = false;
  }
};

class LabChatRxCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {     // roda na task do BLE: so guarda no buffer
    NimBLEAttValue v = c->getValue();
    uint8_t h = labChatHead, n = (h + 1) % 6;
    if (n == labChatTail) return;
    size_t L = v.length(); if (L > 40) L = 40;
    memcpy(labChatIn[h], v.data(), L); labChatIn[h][L] = 0;
    labChatHead = n;
  }
};

static void labChatPush(const char* prefix, const char* raw) {
  String s = String(prefix) + stripAccents(String(raw));
  for (unsigned i = 0; i < s.length(); i++) if ((uint8_t)s[i] < 32) s[i] = ' ';
  for (int pos = 0; pos < 42 && (pos == 0 || pos < (int)s.length()); pos += 21) {
    if (labChatLogN == 8) { for (int i = 1; i < 8; i++) labChatLog[i - 1] = labChatLog[i]; labChatLogN = 7; }
    labChatLog[labChatLogN++] = s.substring(pos, min((int)s.length(), pos + 21));
  }
}

static void labChatDraw(int sel) {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillScreen(C_BG);
  labHeaderEx("CHAT BLE", String((int)labChatConn) + " con", labChatConn > 0 ? C_OK : C_GRAY);
  canvas->setTextSize(1);
  if (labChatLogN == 0) {
    canvas->fillRoundRect(3, 20, 122, 68, 6, C_CARD);
    canvas->setTextColor(C_GRAY);
    canvas->setCursor(7, 25); canvas->print("Use nRF Connect ou");
    canvas->setCursor(7, 35); canvas->print("Serial BT Terminal:");
    canvas->setTextColor(C_GOLD); canvas->setCursor(7, 49); canvas->print(labBleName);
    canvas->setTextColor(C_GRAY); canvas->setCursor(7, 64); canvas->print("Ate 3 amigos juntos");
    canvas->setCursor(7, 74); canvas->print("Seg. BOOT: salvar");
  } else {
    for (int i = 0; i < labChatLogN; i++) {
      bool mine = labChatLog[i].startsWith(">");
      canvas->setTextColor(mine ? pal.glowCol : C_WHITE);
      canvas->setCursor(2, 18 + i * 10);
      canvas->print(labChatLog[i]);
    }
  }
  canvas->fillRoundRect(2, 102, 124, 12, 4, C_CARD2);
  canvas->drawRoundRect(2, 102, 124, 12, 4, pal.mainCol);
  drawCenter(LAB_CHAT_MSGS[sel], 104, C_WHITE, 1);
  labFooter("K1:msg K2:env B:sai");
  pushCanvas();
}

// ---- editor de texto (3 botoes), usado para nomes, mensagem e apelidos ----
enum { LV_MENU, LV_WLIST, LV_WDET, LV_WTRACK, LV_CHAN, LV_AP, LV_EDIT, LV_INFO };
static int labView = LV_MENU;
static const char LAB_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -_.!?<3";
#define LAB_NCH ((int)(sizeof(LAB_CHARS) - 1))
#define LAB_WHEEL (LAB_NCH + 3)                       // + APAGAR, SALVAR, CANCELAR
static int labEditTarget = 0, labEditIdx = 0, labEditMax = 20;
static String labEditBuf;
static uint32_t labRepAt = 0;

static void labApApply();                             // forward decl (definida mais abaixo)
static void labLaunchBle(uint8_t tool);               // forward decl (definida mais abaixo)
static void labEditStart(int target) {
  labEditTarget = target; labEditIdx = 0;
  if (target == 0) { labEditBuf = labApName; labEditMax = 20; }
  else if (target == 1) { labEditBuf = labBleName; labEditMax = 20; }
  else if (target == 2) { labMailLoad(); labEditBuf = labMailMsg; labEditMax = 20; }
  else { labEditBuf = ""; labEditMax = 12; }                         // 3 = apelido de amigo
  labView = LV_EDIT;
}
static void labEditStep(int dir) { labEditIdx = (labEditIdx + dir + LAB_WHEEL) % LAB_WHEEL; }
static void labEditPress() {
  if (labEditIdx < LAB_NCH) {
    if ((int)labEditBuf.length() < labEditMax) labEditBuf += LAB_CHARS[labEditIdx];
  } else if (labEditIdx == LAB_NCH) {                 // APAGAR
    if (labEditBuf.length() > 0) labEditBuf.remove(labEditBuf.length() - 1);
  } else if (labEditIdx == LAB_NCH + 1) {             // SALVAR
    labEditBuf.trim();
    if (labEditTarget == 0) {
      if (labEditBuf.length() == 0) labEditBuf = "Chaveiro-Lab";
      labApName = labEditBuf; if (labApOn) labApApply(); labView = LV_AP; labSavePrefs();
    } else if (labEditTarget == 1) {
      if (labEditBuf.length() == 0) labEditBuf = "Chaveiro-Lab";
      labBleName = labEditBuf; labView = LV_MENU; labSavePrefs();
    } else if (labEditTarget == 2) {
      if (labEditBuf.length() == 0) labEditBuf = "Pensei em vc!";
      labMailMsg = labEditBuf; labMailSave(); labLaunchBle(4);   // compoe e ja entra no Correio
    } else {
      if (labEditBuf.length() == 0) labEditBuf = "Amigo";
      labFriendAdd(labFriendPendingMac, labEditBuf.c_str()); labView = LV_MENU;
    }
  } else {                                            // CANCELAR
    labView = (labEditTarget == 0) ? LV_AP : LV_MENU;
  }
}
static void labHandle(uint32_t t);                    // forward decl (definida mais abaixo)
static void labDraw();                                // forward decl

static void labChatFriendFlow() {
  int connected = 0;
  for (int i = 0; i < 3; i++) if (labConnUsed[i]) connected++;
  if (connected == 0) { labMsg("Ninguem conectado", "Conecte p/ salvar"); delay(1100); return; }
  strncpy(labFriendPendingMac, labLastConnAddr.toString().c_str(), 17); labFriendPendingMac[17] = 0;
  labEditStart(3);
  uint32_t guard = millis();
  while (labView == LV_EDIT && millis() - guard < 120000) {
    labReadBtns();
    uint32_t t = millis();
    if (labB.e1 || labB.e2) { labRepAt = t + 400; labEditStep(labB.e1 ? 1 : -1); }
    else if ((labB.k1 || labB.k2) && t > labRepAt) { labRepAt = t + 90; labEditStep(labB.k1 ? 1 : -1); }
    if (labB.eb) labEditPress();
    labDraw();
    delay(8);
  }
  labView = LV_MENU;   // volta pro chat (nao reaproveita o menu normal aqui)
}

static void labBleChat() {
  NimBLEDevice::init(labBleName.c_str());
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEServer* srv = NimBLEDevice::createServer();
  srv->setCallbacks(new LabChatSrvCB());
  NimBLEService* svc = srv->createService(LAB_NUS_SVC);
  labChatTx = svc->createCharacteristic(LAB_NUS_TX, NIMBLE_PROPERTY::NOTIFY);
  NimBLECharacteristic* rx = svc->createCharacteristic(LAB_NUS_RX, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  rx->setCallbacks(new LabChatRxCB());
  svc->start();
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->setName(labBleName.c_str());
  adv->addServiceUUID(LAB_NUS_SVC);
  adv->start();
  labBleMark(3);
  labWaitRelease();

  int sel = 0; uint32_t lastDraw = 0; LabHold holdBoot;
  while (true) {
    labReadBtns();
    labHoldUpdate(holdBoot, labB.kb);
    if (labHoldLong(holdBoot, 900)) labChatFriendFlow();
    else if (labHoldTap(holdBoot)) labBleExit();
    if (labB.e1) sel = (sel + 1) % LAB_CHAT_N;
    if (labB.e2) {
      const char* m = LAB_CHAT_MSGS[sel];
      if (labChatTx && labChatConn > 0) { labChatTx->notify((const uint8_t*)m, strlen(m)); labChatPush("> ", m); }
      else labChatPush("! ", "ninguem conectado");
    }
    while (labChatTail != labChatHead) {
      labChatPush("< ", labChatIn[labChatTail]);
      labChatTail = (labChatTail + 1) % 6;
    }
    uint32_t t = millis();
    if (t - lastDraw >= 80) { lastDraw = t; labChatDraw(sel); }
    delay(8);
  }
}

// ---- 2) Radar & Historico Sparkline para Quente/Frio ----
struct LabDev { char name[17]; char addr[18]; int rssi; uint32_t seen; bool used; };
static LabDev labDev[14];
static portMUX_TYPE labDevMux = portMUX_INITIALIZER_UNLOCKED;

static int8_t labRssiHist[28];
static uint8_t labRssiHistN = 0;
static uint32_t labRssiHistAt = 0;
static void labRssiHistReset() { labRssiHistN = 0; labRssiHistAt = 0; }
static void labRssiHistPush(int rssi) {
  uint32_t t = millis();
  if (t - labRssiHistAt < 250 && labRssiHistN > 0) return;
  labRssiHistAt = t;
  int8_t v = (int8_t)constrain(rssi, -100, -30);
  if (labRssiHistN < 28) labRssiHist[labRssiHistN++] = v;
  else { memmove(labRssiHist, labRssiHist + 1, 27); labRssiHist[27] = v; }
}

class LabScanCB : public NimBLEAdvertisedDeviceCallbacks {
 public:
  void onResult(NimBLEAdvertisedDevice* d) override {   // task do BLE: so atualiza a tabela
    std::string a = d->getAddress().toString();
    std::string n = d->haveName() ? d->getName() : std::string();
    int rssi = d->getRSSI();
    uint32_t now = millis();
    portENTER_CRITICAL(&labDevMux);
    int slot = -1, freeS = -1, oldS = 0; uint32_t oldest = 0xFFFFFFFFUL;
    for (int i = 0; i < 14; i++) {
      if (!labDev[i].used) { if (freeS < 0) freeS = i; continue; }
      if (strncmp(labDev[i].addr, a.c_str(), 17) == 0) { slot = i; break; }
      if (labDev[i].seen < oldest) { oldest = labDev[i].seen; oldS = i; }
    }
    if (slot < 0) {
      slot = (freeS >= 0) ? freeS : oldS;
      memset(&labDev[slot], 0, sizeof(LabDev));
      strncpy(labDev[slot].addr, a.c_str(), 17);
      labDev[slot].rssi = rssi; labDev[slot].used = true;
    } else {
      labDev[slot].rssi = (labDev[slot].rssi * 3 + rssi * 2) / 5;   // suaviza
    }
    if (n.length() > 0) { strncpy(labDev[slot].name, n.c_str(), 16); labDev[slot].name[16] = 0; }
    labDev[slot].seen = now;
    portEXIT_CRITICAL(&labDevMux);
  }
};

static int labRadarSnap(LabDev* out) {          // so quem apareceu nos ultimos 8 s, do mais forte pro mais fraco
  LabDev tmp[14];
  portENTER_CRITICAL(&labDevMux);
  memcpy(tmp, labDev, sizeof(tmp));
  portEXIT_CRITICAL(&labDevMux);
  uint32_t now = millis(); int n = 0;
  for (int i = 0; i < 14; i++) if (tmp[i].used && now - tmp[i].seen < 8000) out[n++] = tmp[i];
  for (int i = 1; i < n; i++) {
    LabDev k = out[i]; int j = i - 1;
    while (j >= 0 && out[j].rssi < k.rssi) { out[j + 1] = out[j]; j--; }
    out[j + 1] = k;
  }
  return n;
}

static void labDevLabel(const LabDev& d, char* buf, size_t len) {
  if (d.name[0]) snprintf(buf, len, "%.11s", d.name);
  else snprintf(buf, len, "%s", d.addr + 9);   // ultimos 8 chars do MAC
}

static void labStartScan(NimBLEAdvertisedDeviceCallbacks* cb, bool active = false) {
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setAdvertisedDeviceCallbacks(cb, true);
  sc->setActiveScan(active);
  sc->setInterval(100); sc->setWindow(active ? 80 : 99);
  sc->setMaxResults(0);                // nao acumula memoria; so usa o callback
  sc->start(0, nullptr, false);        // 0 = continuo
}

static void labDrawHotCold(const char* title, const char* nm, bool found, int rssi,
                           int& trendRef, int& trend, uint32_t& trendAt, uint16_t accent = 0) {
  EyePalette pal = PALETTES[pet.eyeColor];
  labHeaderEx(String(title) + nm, found ? "LIVE" : "OFF", found ? C_OK : C_HEART, accent);
  if (!found) {
    canvas->fillRoundRect(8, 36, 112, 48, 8, C_CARD);
    canvas->drawRoundRect(8, 36, 112, 48, 8, C_HEART);
    drawCenter("SINAL PERDIDO", 48, C_HEART, 1);
    drawCenter("Movimente o chaveiro", 66, C_GRAY, 1);
    return;
  }
  labRssiHistPush(rssi);
  uint32_t t = millis();
  if (t - trendAt > 1400) { trend = (trendAt == 0) ? 0 : rssi - trendRef; trendRef = rssi; trendAt = t; }

  // Bloco numerico + status
  canvas->setTextSize(2); canvas->setTextColor(C_WHITE);
  canvas->setCursor(6, 21); canvas->print(rssi);
  canvas->setTextSize(1); canvas->setTextColor(C_GRAY);
  canvas->setCursor(58, 28); canvas->print("dBm");

  const char* msg; uint16_t mc;
  if (rssi >= -45)      { msg = "AQUI!";    mc = C_HEART; }
  else if (rssi >= -58) { msg = "FERVENDO"; mc = C_HEART; }
  else if (rssi >= -70) { msg = "QUENTE";   mc = C_FOOD; }
  else if (rssi >= -82) { msg = "MORNO";    mc = C_GOLD; }
  else if (rssi >= -92) { msg = "FRIO";     mc = C_LOCAL; }
  else                  { msg = "GELADO";   mc = C_TEAR; }
  canvas->fillRoundRect(76, 19, 48, 17, 4, C_CARD2);
  canvas->drawRoundRect(76, 19, 48, 17, 4, mc);
  canvas->setTextColor(mc);
  canvas->setCursor(76 + max(2, (48 - (int)strlen(msg) * 6) / 2), 24);
  canvas->print(msg);

  // Barra de proximidade
  int pct = labRssiPct(rssi);
  canvas->fillRoundRect(6, 41, 116, 10, 4, C_CARD);
  canvas->drawRoundRect(6, 41, 116, 10, 4, C_DGRAY);
  uint16_t bc = labRssiCol(rssi);
  if (pct > 0) canvas->fillRoundRect(8, 43, max(4, pct * 112 / 100), 6, 2, bc);

  // Distancia + tendencia
  float dist = powf(10.0f, (-59.0f - rssi) / 25.0f);
  char db[32];
  snprintf(db, sizeof(db), "~%.1fm  %s", dist, trend >= 3 ? "^ chegando" : (trend <= -3 ? "v afastando" : "= estavel"));
  drawCenter(db, 55, trend >= 3 ? C_OK : (trend <= -3 ? C_LOCAL : C_WHITE), 1);

  // Mini grafico ao vivo (Sparkline) dos ultimos 28 pontos
  canvas->fillRoundRect(6, 68, 116, 42, 5, C_CARD);
  canvas->drawRoundRect(6, 68, 116, 42, 5, C_TRACK);
  canvas->drawFastHLine(8, 89, 112, 0x2104); // linha media (-70 dBm)
  for (uint8_t i = 0; i < labRssiHistN; i++) {
    int p = labRssiPct(labRssiHist[i]);
    int bh = max(2, (p * 34) / 100);
    int bx = 10 + i * 4;
    canvas->fillRect(bx, 106 - bh, 3, bh, i + 1 == labRssiHistN ? pal.glowCol : labRssiCol(labRssiHist[i]));
  }
}

static void labBleRadar() {
  static LabScanCB cb;
  NimBLEDevice::init("ChaveiroRadar");
  labStartScan(&cb, false);
  labBleMark(3);
  labWaitRelease();

  EyePalette pal = PALETTES[pet.eyeColor];
  char track[18] = ""; bool tracking = false;
  int sel = 0; uint32_t lastDraw = 0, trendAt = 0; int trendRef = -100, trend = 0;
  LabDev list[14];

  while (true) {
    labReadBtns();
    int n = labRadarSnap(list);
    if (sel >= n) sel = n > 0 ? n - 1 : 0;
    if (!tracking) {
      if (labB.eb) labBleExit();
      if (labB.e1 && n > 0) sel = (sel + 1) % n;
      if (labB.e2 && n > 0) {
        strncpy(track, list[sel].addr, 17); track[17] = 0;
        tracking = true; trendAt = 0; labRssiHistReset();
      }
    } else if (labB.e2 || labB.eb) tracking = false;

    uint32_t t = millis();
    if (t - lastDraw >= 100) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      canvas->setTextSize(1);
      if (!tracking) {
        labHeaderEx(String("RADAR BLE"), String(n) + " disp", pal.glowCol);
        int first = sel - 3; if (first > n - 8) first = n - 8; if (first < 0) first = 0;
        for (int i = first; i < n && i < first + 8; i++) {
          int y = 18 + (i - first) * 12;
          int pct = labRssiPct(list[i].rssi);
          uint16_t bc = list[i].rssi >= -58 ? LAB_C_GOODBG : (list[i].rssi >= -72 ? LAB_C_WARNBG : C_CARD);
          canvas->fillRect(2, y, max(4, pct * 120 / 100), 11, bc);
          if (i == sel) {
            canvas->drawRect(1, y, 122, 11, pal.mainCol);
            canvas->fillRect(1, y, 2, 11, pal.glowCol);
          }
          char nm[24], row[32]; labDevLabel(list[i], nm, sizeof(nm));
          snprintf(row, sizeof(row), "%-11s %4d", nm, list[i].rssi);
          canvas->setTextColor(i == sel ? C_WHITE : C_GRAY); canvas->setCursor(5, y + 2); canvas->print(row);
        }
        labDrawScrollbar(first, 8, n, 18, 95);
        if (n == 0) {
          drawCenter("Escaneando 2.4G...", 52, C_GRAY, 1);
          drawCenter("Aguardando anuncios", 66, C_DGRAY, 1);
        }
        labFooter("K1:desce K2:cacar");
      } else {
        LabDev cur; memset(&cur, 0, sizeof(cur)); bool found = false;
        for (int i = 0; i < n; i++) if (strcmp(list[i].addr, track) == 0) { cur = list[i]; found = true; break; }
        char nm[24]; if (found) labDevLabel(cur, nm, sizeof(nm)); else snprintf(nm, sizeof(nm), "%s", track + 9);
        labDrawHotCold("BLE: ", nm, found, cur.rssi, trendRef, trend, trendAt);
        labFooter("K2/BOOT: voltar");
      }
      pushCanvas();
    }
    delay(8);
  }
}

// ---- 7) BLE: Anti-Tag (Detector de rastreadores BLE + Quente/Frio) ----
enum LabTagKind : uint8_t {
  TAG_NONE = 0,
  TAG_AIRTAG_SEP,   // Apple FindMy offline finding (separada do dono!)
  TAG_FINDMY_NEAR,  // Apple FindMy proxima ao dono
  TAG_SMARTTAG,     // Samsung Galaxy SmartTag
  TAG_GOOGLE_FMDN,  // Google Find My Device (Moto Tag, Pebblebee, Chipolo FMDN)
  TAG_DULT,         // Padrao universal anti-stalking (0xFCB2)
  TAG_TILE,         // Tile
  TAG_CHIPOLO,      // Chipolo
  TAG_PEBBLEBEE,    // Pebblebee
  TAG_OBD_GPS       // OBD-II / iTag / rastreador BLE generico por nome
};

static const char* labTagLabel(uint8_t k, bool sep) {
  switch (k) {
    case TAG_AIRTAG_SEP:  return "AirTag!";
    case TAG_FINDMY_NEAR: return "FindMy";
    case TAG_SMARTTAG:    return sep ? "SmartTg!" : "SmartTag";
    case TAG_GOOGLE_FMDN: return sep ? "G-Tag!" : "G-Tag";
    case TAG_DULT:        return "DULT!";
    case TAG_TILE:        return "Tile";
    case TAG_CHIPOLO:     return "Chipolo";
    case TAG_PEBBLEBEE:   return "Pebble";
    case TAG_OBD_GPS:     return "OBD/Tag";
    default:              return "Tag";
  }
}

struct LabTag {
  char addr[18];
  char extra[13];
  int rssi;
  uint32_t firstSeen;
  uint32_t lastSeen;
  uint16_t hits;
  uint8_t kind;
  bool separated;
  bool used;
};
static LabTag labTags[14];
static portMUX_TYPE labTagMux = portMUX_INITIALIZER_UNLOCKED;

static uint8_t labClassifyBleTag(NimBLEAdvertisedDevice* d, bool& separated, char* extra, size_t extraLen) {
  separated = false;
  extra[0] = 0;
  const uint8_t* p = d->getPayload();
  size_t len = d->getPayloadLength();
  uint8_t best = TAG_NONE;

  // Analisa estruturas AD brutas [adLen, adType, adData...] sem alocar memoria
  size_t idx = 0;
  while (p && idx + 1 < len) {
    uint8_t flen = p[idx];
    if (flen == 0 || idx + flen >= len) break;
    uint8_t ftype = p[idx + 1];
    const uint8_t* fd = p + idx + 2;
    size_t dlen = flen - 1;

    // 0x02 / 0x03: Lista de UUIDs 16-bit
    if ((ftype == 0x02 || ftype == 0x03) && dlen >= 2) {
      for (size_t j = 0; j + 1 < dlen; j += 2) {
        uint16_t u16 = (uint16_t)fd[j] | ((uint16_t)fd[j + 1] << 8);
        if (u16 == 0xFCB2) { best = TAG_DULT; separated = true; }
        else if (u16 == 0xFD5A && best == TAG_NONE) best = TAG_SMARTTAG;
        else if (u16 == 0xFD44 && best == TAG_NONE) best = TAG_FINDMY_NEAR;
        else if ((u16 == 0xFEED || u16 == 0xFEEC) && best == TAG_NONE) best = TAG_TILE;
        else if (u16 == 0xFE33 && best == TAG_NONE) best = TAG_CHIPOLO;
        else if (u16 == 0xFA25 && best == TAG_NONE) best = TAG_PEBBLEBEE;
      }
    }
    // 0x16: Service Data 16-bit UUID
    else if (ftype == 0x16 && dlen >= 2) {
      uint16_t u16 = (uint16_t)fd[0] | ((uint16_t)fd[1] << 8);
      if (u16 == 0xFCB2) {
        best = TAG_DULT; separated = true;
      } else if (u16 == 0xFD5A) {
        best = TAG_SMARTTAG;
        // Byte de estado do SmartTag: bits baixos != 0 geralmente indicam modo perdido/overmature
        if (dlen >= 3 && ((fd[2] & 0x0F) == 0x05 || (fd[2] & 0x0F) == 0x03)) separated = true;
      } else if (u16 == 0xFEAA && dlen >= 3) {
        // Google Find My Device Network usa Eddystone 0xFEAA com frame 0x40 (normal) ou 0x41 (unwanted/separado)
        if (fd[2] == 0x41) { best = TAG_GOOGLE_FMDN; separated = true; }
        else if (fd[2] == 0x40 && best == TAG_NONE) { best = TAG_GOOGLE_FMDN; }
      } else if (u16 == 0xFD44 && best == TAG_NONE) {
        best = TAG_FINDMY_NEAR;
      } else if ((u16 == 0xFEED || u16 == 0xFEEC) && best == TAG_NONE) {
        best = TAG_TILE;
      } else if (u16 == 0xFE33 && best == TAG_NONE) {
        best = TAG_CHIPOLO;
      }
    }
    // 0xFF: Manufacturer Specific Data
    else if (ftype == 0xFF && dlen >= 4) {
      uint16_t cid = (uint16_t)fd[0] | ((uint16_t)fd[1] << 8);
      if (cid == 0x004C && fd[2] == 0x12) {
        // Apple Continuity tipo 0x12 = Find My
        // sublen >= 0x19 (25 bytes): Offline Finding (AirTag/acessorio separado do dono!)
        if (fd[3] >= 0x19) { best = TAG_AIRTAG_SEP; separated = true; }
        else if (fd[3] == 0x02 && best == TAG_NONE) { best = TAG_FINDMY_NEAR; }
      }
    }
    idx += flen + 1;
  }

  // Fallback por nome (OBD-II, rastreadores iTag/GPS/Tile/etc.)
  if (d->haveName()) {
    std::string nm = d->getName();
    if (!nm.empty()) {
      strncpy(extra, nm.c_str(), extraLen - 1);
      extra[extraLen - 1] = 0;
      if (best == TAG_NONE) {
        const char* s = nm.c_str();
        if (labContainsCI(s, "airtag"))            { best = TAG_AIRTAG_SEP; separated = true; }
        else if (labContainsCI(s, "smarttag"))     best = TAG_SMARTTAG;
        else if (labContainsCI(s, "tile"))         best = TAG_TILE;
        else if (labContainsCI(s, "chipolo"))      best = TAG_CHIPOLO;
        else if (labContainsCI(s, "pebblebee"))    best = TAG_PEBBLEBEE;
        else if (labContainsCI(s, "obd") || labContainsCI(s, "elm327") ||
                 labContainsCI(s, "itag") || labContainsCI(s, "track") ||
                 labContainsCI(s, "gps") || labContainsCI(s, "v-link")) {
          best = TAG_OBD_GPS;
        }
      }
    }
  }
  return best;
}

class LabAntiTagCB : public NimBLEAdvertisedDeviceCallbacks {
 public:
  void onResult(NimBLEAdvertisedDevice* d) override {
    bool sep = false;
    char extra[13];
    uint8_t kind = labClassifyBleTag(d, sep, extra, sizeof(extra));
    if (kind == TAG_NONE) return;

    std::string a = d->getAddress().toString();
    int rssi = d->getRSSI();
    uint32_t now = millis();

    portENTER_CRITICAL(&labTagMux);
    int slot = -1, freeS = -1, oldS = 0; uint32_t oldest = 0xFFFFFFFFUL;
    for (int i = 0; i < 14; i++) {
      if (!labTags[i].used) { if (freeS < 0) freeS = i; continue; }
      if (strncmp(labTags[i].addr, a.c_str(), 17) == 0) { slot = i; break; }
      if (labTags[i].lastSeen < oldest) { oldest = labTags[i].lastSeen; oldS = i; }
    }
    if (slot < 0) {
      slot = (freeS >= 0) ? freeS : oldS;
      memset(&labTags[slot], 0, sizeof(LabTag));
      strncpy(labTags[slot].addr, a.c_str(), 17);
      labTags[slot].rssi = rssi;
      labTags[slot].firstSeen = now;
      labTags[slot].hits = 1;
      labTags[slot].kind = kind;
      labTags[slot].separated = sep;
      labTags[slot].used = true;
    } else {
      labTags[slot].rssi = (labTags[slot].rssi * 3 + rssi * 2) / 5;
      if (labTags[slot].hits < 9999) labTags[slot].hits++;
      if (sep) labTags[slot].separated = true;
      if (kind == TAG_AIRTAG_SEP || kind == TAG_DULT) labTags[slot].kind = kind;
    }
    if (extra[0]) { strncpy(labTags[slot].extra, extra, 12); labTags[slot].extra[12] = 0; }
    labTags[slot].lastSeen = now;
    portEXIT_CRITICAL(&labTagMux);
  }
};

static int labTagSnap(LabTag* out) {
  LabTag tmp[14];
  portENTER_CRITICAL(&labTagMux);
  memcpy(tmp, labTags, sizeof(tmp));
  portEXIT_CRITICAL(&labTagMux);
  uint32_t now = millis(); int n = 0;
  for (int i = 0; i < 14; i++) if (tmp[i].used && now - tmp[i].lastSeen < 25000) out[n++] = tmp[i];
  // Ordena: alertas/separadas primeiro, depois persistentes (>45s), depois mais fortes
  auto score = [&](const LabTag& x) -> int {
    int s = x.rssi + 120;
    if (x.separated) s += 400;
    if (now - x.firstSeen >= 45000UL && x.rssi >= -82) s += 200;
    return s;
  };
  for (int i = 1; i < n; i++) {
    LabTag k = out[i]; int ks = score(k), j = i - 1;
    while (j >= 0 && score(out[j]) < ks) { out[j + 1] = out[j]; j--; }
    out[j + 1] = k;
  }
  return n;
}

static void labBleAntiTag() {
  static LabAntiTagCB cb;
  portENTER_CRITICAL(&labTagMux);
  memset(labTags, 0, sizeof(labTags));
  portEXIT_CRITICAL(&labTagMux);

  NimBLEDevice::init("ChaveiroGuard");
  labStartScan(&cb, true);
  labBleMark(3);
  labWaitRelease();

  EyePalette pal = PALETTES[pet.eyeColor];
  char track[18] = ""; uint8_t trackKind = TAG_NONE; bool tracking = false;
  int sel = 0; uint32_t lastDraw = 0, trendAt = 0; int trendRef = -100, trend = 0;
  LabHold holdK1;
  LabTag list[14];

  while (true) {
    labReadBtns();
    int n = labTagSnap(list);
    if (sel >= n) sel = n > 0 ? n - 1 : 0;

    labHoldUpdate(holdK1, labB.k1);
    if (!tracking) {
      if (labB.eb) labBleExit();
      if (labHoldLong(holdK1, 900)) {
        portENTER_CRITICAL(&labTagMux);
        memset(labTags, 0, sizeof(labTags));
        portEXIT_CRITICAL(&labTagMux);
        sel = 0; labMsg("Lista limpa!", "Nova varredura..."); delay(550);
      } else if (labHoldTap(holdK1) && n > 0) {
        sel = (sel + 1) % n;
      }
      if (labB.e2 && n > 0) {
        strncpy(track, list[sel].addr, 17); track[17] = 0;
        trackKind = list[sel].kind;
        tracking = true; trendAt = 0; labRssiHistReset();
      }
    } else if (labB.e2 || labB.eb) {
      tracking = false;
    }

    uint32_t t = millis();
    if (t - lastDraw >= 100) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      canvas->setTextSize(1);
      if (!tracking) {
        int alerts = 0;
        for (int i = 0; i < n; i++) {
          if (list[i].separated || (t - list[i].firstSeen >= 45000UL && list[i].rssi >= -82)) alerts++;
        }
        String rgt = alerts > 0 ? (String("!") + alerts + " ALERTA") : (String(n) + " tags");
        labHeaderEx("ANTI-TAG BLE", rgt, alerts > 0 ? C_HEART : C_OK, alerts > 0 ? C_HEART : 0);

        if (n == 0) {
          canvas->fillRoundRect(6, 26, 116, 78, 8, C_CARD);
          canvas->drawRoundRect(6, 26, 116, 78, 8, C_OK);
          drawCenter("Nenhuma tag BLE", 36, C_OK, 1);
          drawCenter("detectada agora.", 48, C_WHITE, 1);
          drawCenter("AirTag / SmartTag", 66, C_GRAY, 1);
          drawCenter("G-Tag / DULT / Tile", 78, C_GRAY, 1);
          drawCenter("OBD-II / Chipolo", 90, C_GRAY, 1);
        } else {
          int first = sel - 2; if (first > n - 6) first = n - 6; if (first < 0) first = 0;
          for (int i = first; i < n && i < first + 6; i++) {
            int y = 18 + (i - first) * 16;
            bool isSel = (i == sel);
            bool warn = list[i].separated || (t - list[i].firstSeen >= 45000UL && list[i].rssi >= -82);
            bool fresh = (t - list[i].lastSeen < 6000UL);
            int pct = labRssiPct(list[i].rssi);

            canvas->fillRoundRect(2, y, 121, 15, 3, warn ? LAB_C_DANGER : C_CARD);
            canvas->fillRect(3, y + 12, max(2, pct * 119 / 100), 2, warn ? C_HEART : labRssiCol(list[i].rssi));
            if (isSel) canvas->drawRoundRect(1, y, 123, 15, 3, warn ? C_GOLD : pal.mainCol);

            char age[10]; labFormatAge(t - list[i].firstSeen, age, sizeof(age));
            char row[26];
            snprintf(row, sizeof(row), "%-8s %4s %4d", labTagLabel(list[i].kind, list[i].separated), age, list[i].rssi);
            canvas->setTextColor(fresh ? (warn ? C_GOLD : C_WHITE) : C_GRAY);
            canvas->setCursor(5, y + 3); canvas->print(row);
          }
          labDrawScrollbar(first, 6, n, 18, 95);
        }
        labFooter("K1:nav(0) K2:cacar");
      } else {
        LabTag cur; memset(&cur, 0, sizeof(cur)); bool found = false;
        for (int i = 0; i < n; i++) {
          if (strcmp(list[i].addr, track) == 0 && (t - list[i].lastSeen < 8000UL)) { cur = list[i]; found = true; break; }
        }
        const char* nm = labTagLabel(found ? cur.kind : trackKind, found ? cur.separated : false);
        labDrawHotCold("CACAR: ", nm, found, cur.rssi, trendRef, trend, trendAt, C_HEART);
        labFooter("K2/BOOT: voltar lista");
      }
      pushCanvas();
    }
    delay(8);
  }
}

// ---- 5) Amigos por perto: como o Radar, mas destaca quem esta na agenda ----
static bool labFrNear[LAB_MAXFRIENDS];

static void labBleFriends() {
  static LabScanCB cb;
  labFriendLoad();
  for (int i = 0; i < LAB_MAXFRIENDS; i++) labFrNear[i] = false;
  NimBLEDevice::init("ChaveiroAmigos");
  labStartScan(&cb, false);
  labBleMark(3);
  labWaitRelease();

  EyePalette pal = PALETTES[pet.eyeColor];
  char track[18] = ""; bool tracking = false;
  int sel = 0; uint32_t lastDraw = 0, celebUntil = 0, trendAt = 0; int trendRef = -100, trend = 0;
  char celebNick[13] = "";
  LabHold holdK2;
  LabDev raw[14], list[14];

  while (true) {
    labReadBtns();
    int n = labRadarSnap(raw);
    int no = 0;
    for (int i = 0; i < n; i++) if (labFriendFindIdx(raw[i].addr) >= 0) list[no++] = raw[i];   // amigos primeiro
    for (int i = 0; i < n; i++) if (labFriendFindIdx(raw[i].addr) < 0) list[no++] = raw[i];
    if (sel >= n) sel = n > 0 ? n - 1 : 0;

    if (!tracking && millis() >= celebUntil) {
      for (int i = 0; i < n; i++) {
        int fi = labFriendFindIdx(list[i].addr);
        if (fi < 0) continue;
        bool near = list[i].rssi >= -60;
        if (near && !labFrNear[fi]) { strncpy(celebNick, labFriends[fi].nick, 12); celebNick[12] = 0; celebUntil = millis() + 2200; }
        labFrNear[fi] = near;
      }
    }

    labHoldUpdate(holdK2, labB.k2);
    if (!tracking) {
      if (labB.eb) labBleExit();
      if (labB.e1 && n > 0) sel = (sel + 1) % n;
      int fi = (n > 0) ? labFriendFindIdx(list[sel].addr) : -1;
      if (fi >= 0 && labHoldLong(holdK2, 900)) { labFriendRemove(fi); labFriendLoad(); labMsg("Amigo removido"); delay(700); }
      else if (labHoldTap(holdK2) && n > 0) {
        strncpy(track, list[sel].addr, 17); track[17] = 0;
        tracking = true; trendAt = 0; labRssiHistReset();
      }
    } else if (labB.e2 || labB.eb) tracking = false;

    uint32_t t = millis();
    if (t - lastDraw >= 100) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      canvas->setTextSize(1);
      if (millis() < celebUntil) {
        drawCenter(String(celebNick) + " chegou perto!", 46, C_PINK, 1);
        for (int i = 0; i < 5; i++) { float ph = fmodf(t / 300.0f + i / 5.0f, 1.0f); drawMiniHeart(14 + i * 24, 100 - (int)(ph * 70), C_HEART); }
        drawHeart(64, 66, 14, C_HEART);
      } else if (!tracking) {
        labHeaderEx("AMIGOS BLE", String(n) + " prox", C_PINK);
        int first = sel - 3; if (first > n - 8) first = n - 8; if (first < 0) first = 0;
        for (int i = first; i < n && i < first + 8; i++) {
          int y = 18 + (i - first) * 12;
          int fi = labFriendFindIdx(list[i].addr);
          int pct = labRssiPct(list[i].rssi);
          uint16_t bc = fi >= 0 ? (list[i].rssi >= -60 ? C_PINK : 0x4010) : (list[i].rssi >= -58 ? LAB_C_GOODBG : (list[i].rssi >= -72 ? LAB_C_WARNBG : C_CARD));
          canvas->fillRect(2, y, max(4, pct * 120 / 100), 11, bc);
          if (i == sel) canvas->drawRect(1, y, 122, 11, pal.mainCol);
          char row[32];
          if (fi >= 0) snprintf(row, sizeof(row), "<3 %-9s %4d", labFriends[fi].nick, list[i].rssi);
          else { char nm[24]; labDevLabel(list[i], nm, sizeof(nm)); snprintf(row, sizeof(row), "%-11s %4d", nm, list[i].rssi); }
          canvas->setTextColor(C_WHITE); canvas->setCursor(4, y + 2); canvas->print(row);
        }
        labDrawScrollbar(first, 8, n, 18, 95);
        if (n == 0) drawCenter("Ninguem por perto", 54, C_GRAY, 1);
        labFooter("K1:desce K2:cacar");
      } else {
        LabDev cur; memset(&cur, 0, sizeof(cur)); bool found = false;
        for (int i = 0; i < n; i++) if (strcmp(list[i].addr, track) == 0) { cur = list[i]; found = true; break; }
        int fi = labFriendFindIdx(track);
        char nm[16]; if (fi >= 0) snprintf(nm, sizeof(nm), "%s", labFriends[fi].nick);
        else if (found) labDevLabel(cur, nm, sizeof(nm)); else snprintf(nm, sizeof(nm), "%s", track + 9);
        labDrawHotCold("Amigo: ", nm, found, cur.rssi, trendRef, trend, trendAt, C_PINK);
        labFooter("K2/BOOT: voltar");
      }
      pushCanvas();
    }
    delay(8);
  }
}

// ---- 6) Duelo de sinal: dois chaveiros no mesmo app enchem um medidor juntos ----
#define LAB_DUEL_M0 'D'
#define LAB_DUEL_M1 'L'
static portMUX_TYPE labDuelMux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint16_t labDuelOppId = 0, labDuelOppScore = 0;
static volatile int labDuelOppRssi = -100;
static volatile uint32_t labDuelOppSeen = 0;

class LabDuelCB : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    if (!d->haveManufacturerData()) return;
    std::string md = d->getManufacturerData();
    if (md.length() < 6) return;
    const uint8_t* b = (const uint8_t*)md.data();
    if (b[0] != LAB_DUEL_M0 || b[1] != LAB_DUEL_M1) return;
    uint16_t sid = (uint16_t)b[2] | ((uint16_t)b[3] << 8);
    uint16_t sc  = (uint16_t)b[4] | ((uint16_t)b[5] << 8);
    int rssi = d->getRSSI();
    portENTER_CRITICAL(&labDuelMux);
    if (labDuelOppId == 0) labDuelOppId = sid;           // trava no primeiro parceiro visto
    if (sid == labDuelOppId) { labDuelOppScore = sc; labDuelOppRssi = rssi; labDuelOppSeen = millis(); }
    portEXIT_CRITICAL(&labDuelMux);
  }
};

static void labBleDuel() {
  static LabDuelCB cb;
  uint16_t myId = (uint16_t)(esp_random() & 0xFFFE) + 1;        // nunca 0 (0 = "sem parceiro ainda")
  uint16_t myScore = 0;
  labDuelOppId = 0; labDuelOppScore = 0; labDuelOppRssi = -100; labDuelOppSeen = 0;

  NimBLEDevice::init(labBleName.c_str());
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setAdvertisedDeviceCallbacks(&cb, true);
  sc->setActiveScan(false); sc->setInterval(60); sc->setWindow(45); sc->setMaxResults(0);

  auto sendMyData = [&]() {
    uint8_t buf[6] = {LAB_DUEL_M0, LAB_DUEL_M1, (uint8_t)(myId & 0xFF), (uint8_t)(myId >> 8),
                       (uint8_t)(myScore & 0xFF), (uint8_t)(myScore >> 8)};
    adv->stop();
    adv->setManufacturerData(std::string((char*)buf, 6));
    adv->start();
  };
  sendMyData();
  sc->start(0, nullptr, false);
  labBleMark(3);
  labWaitRelease();

  uint32_t lastTick = 0, lastDraw = 0, winAt = 0;
  while (true) {
    labReadBtns();
    if (labB.eb) labBleExit();
    uint32_t t = millis();
    if (t - lastTick >= 300) {
      lastTick = t;
      bool oppNear = false;
      portENTER_CRITICAL(&labDuelMux);
      if (labDuelOppId != 0 && t - labDuelOppSeen < 4000 && labDuelOppRssi >= -60) oppNear = true;
      portEXIT_CRITICAL(&labDuelMux);
      int ns = myScore;
      if (oppNear) ns = min(100, ns + 2); else if (ns > 0) ns = max(0, ns - 1);
      if (ns != (int)myScore) { myScore = (uint16_t)ns; sendMyData(); }
      if (myScore < 100) winAt = 0;
      else if (winAt == 0) winAt = t;
    }
    if (t - lastDraw >= 120) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      canvas->setTextSize(1);
      labHeaderEx("DUELO SINAL", "BLE", C_PINK);

      bool haveOpp; uint16_t oScore; int oRssi;
      portENTER_CRITICAL(&labDuelMux);
      haveOpp = (labDuelOppId != 0 && t - labDuelOppSeen < 4000);
      oScore = labDuelOppScore; oRssi = labDuelOppRssi;
      portEXIT_CRITICAL(&labDuelMux);

      canvas->setTextColor(C_WHITE); canvas->setCursor(4, 22); canvas->print("Voce");
      canvas->drawRoundRect(4, 32, 56, 10, 4, C_GRAY);
      canvas->fillRoundRect(5, 33, (int)(54 * myScore / 100), 8, 3, C_PINK);
      canvas->setCursor(4, 46); canvas->print((int)myScore); canvas->print("%");

      canvas->setTextColor(haveOpp ? C_WHITE : C_GRAY); canvas->setCursor(68, 22); canvas->print(haveOpp ? "Parceiro" : "Parceiro?");
      canvas->drawRoundRect(68, 32, 56, 10, 4, C_GRAY);
      if (haveOpp) canvas->fillRoundRect(69, 33, (int)(54 * oScore / 100), 8, 3, 0x4A5F);
      canvas->setCursor(68, 46); if (haveOpp) canvas->print((int)oScore); else canvas->print("--"); canvas->print(haveOpp ? "%" : "");

      if (!haveOpp) { drawCenter("Procurando par...", 64, C_GRAY, 1); drawCenter("(outro no Duelo)", 76, C_GRAY, 1); }
      else {
        const char* msg; uint16_t mc;
        if (oRssi >= -55) { msg = "PERTINHO!"; mc = C_HEART; }
        else if (oRssi >= -70) { msg = "Quase la"; mc = C_FOOD; }
        else { msg = "Aproximem-se"; mc = C_GOLD; }
        drawCenter(msg, 64, mc, 1);
      }
      if (winAt != 0) {
        int hop = (int)(4 * fabsf(sinf(t / 150.0f)));
        drawCenter("ENCHERAM JUNTOS!", 86 - hop, C_GOLD, 1);
        for (int i = 0; i < 5; i++) drawMiniHeart(10 + i * 24, 104 - ((int)(t / 40 + i * 13) % 36), i % 2 ? C_HEART : C_PINK);
      } else {
        drawCenter("Fiquem perto p/ encher", 94, C_GRAY, 1);
      }
      labFooter("BOOT: sair");
      pushCanvas();
    }
    delay(8);
  }
}

// ---- falha anterior do BLE: mostra o motivo ----
static void labShowFail() {
  canvas->fillScreen(C_BG);
  labHeaderEx("BLE FALHOU", "DIAG", C_HEART, C_HEART);
  canvas->setTextSize(1); canvas->setTextColor(C_GRAY);
  canvas->setCursor(4, 24); canvas->print("Fase / motivo:");
  canvas->setTextColor(C_GOLD); canvas->setCursor(4, 36); canvas->print(labFailMsg);
  canvas->setTextColor(C_WHITE); canvas->setCursor(4, 54);
  canvas->print("Heap: "); canvas->print((int)(ESP.getFreeHeap() / 1024)); canvas->print(" KB");
  drawCenter("Seguindo p/ bichinho", 92, C_GRAY, 1);
  labFooter("BOOT: continuar");
  pushCanvas();
  uint32_t t0 = millis();
  while (millis() - t0 < 7000 && digitalRead(BTN_BOOT) == HIGH) delay(20);
}

// Chamar no setup(), depois de criar canvas/prevFrame e ANTES de ligar Wi-Fi.
static void labBootCheck() {
  esp_reset_reason_t rr = esp_reset_reason();
  Preferences lp; lp.begin("lab", false);
  uint8_t st = lp.getUChar("bleSt", 0), tool = lp.getUChar("bleTool", 0);
  bool crashed = (rr == ESP_RST_PANIC || rr == ESP_RST_INT_WDT || rr == ESP_RST_TASK_WDT ||
                  rr == ESP_RST_WDT || rr == ESP_RST_BROWNOUT);
  if (st == 2 || (st == 3 && crashed)) {
    lp.putUChar("bleSt", 0); lp.end();
    labFailMsg = String(st == 2 ? "init: " : "uso: ") + labResetName();
    labShowFail();
    return;
  }
  if (st == 3) lp.putUChar("bleSt", 0);        // desligou da tomada no BLE: nao e falha
  if (st == 1 && tool >= 1 && tool <= 7) {
    lp.putUChar("bleSt", 2); lp.end();         // se travar daqui pra frente, o proximo boot avisa
    labLoadPrefs();
    switch (tool) {
      case 1: labBleChat(); break;
      case 2: labBleRadar(); break;
      case 3: labBleBeacon(); break;
      case 4: labBleMail(); break;
      case 5: labBleFriends(); break;
      case 6: labBleDuel(); break;
      default: labBleAntiTag(); break;
    }
  }
  lp.end();
}

static void labLaunchBle(uint8_t tool) {
  labMsg("Modo BLE exclusivo", "Reiniciando radio...");
  if (labApOn) WiFi.softAPdisconnect(true);
  savePetStats();
  Preferences lp; lp.begin("lab", false);
  lp.putUChar("bleTool", tool); lp.putUChar("bleSt", 1);
  lp.end();
  delay(300);
  ESP.restart();
}

// ============================================================================
//  MODO NORMAL DO LAB (Wi-Fi completo + Seguindo + AP + nomes + info)
// ============================================================================
struct LabMenuItem { const char* name; char tag; uint16_t col; };
static const LabMenuItem LAB_ITEMS[] = {
  {"Scan Wi-Fi",      'W', C_LOCAL},
  {"Wi-Fi: Seguindo", '!', C_HEART},
  {"Canais 2.4G",     'W', C_LOCAL},
  {"AP de teste",     'W', C_LOCAL},
  {"BLE: Anti-Tag",   '!', C_HEART},
  {"BLE: Radar",      'B', C_PINK},
  {"BLE: Chat",       'B', C_PINK},
  {"BLE: Anunciar",   'B', C_PINK},
  {"BLE: Correio",    'B', C_PINK},
  {"BLE: Amigos",     'B', C_PINK},
  {"BLE: Duelo",      'B', C_PINK},
  {"Nome do BLE",     'S', C_GOLD},
  {"Info do sistema", 'S', C_MINT},
  {"Sair p/ Bichinho",'S', C_GRAY}
};
#define LAB_N ((int)(sizeof(LAB_ITEMS) / sizeof(LAB_ITEMS[0])))

static bool labActive = false, labWait = false;
static uint32_t labComboAt = 0, labLastDraw = 0;
static int labSel = 0;
static String labPrevSsid, labPrevIp; static bool labPrevMqtt = false;

// ---- Wi-Fi completo (todos os metadados do wifi_ap_record_t) ----
struct LabNet {
  char ssid[33];
  uint8_t bssid[6];
  int8_t rssi;
  uint8_t ch;
  uint8_t second;        // wifi_second_chan_t
  uint8_t enc;           // wifi_authmode_t
  uint8_t pairwise;      // wifi_cipher_type_t
  uint8_t group;         // wifi_cipher_type_t
  uint8_t phyMask;       // bit0:11b, bit1:11g, bit2:11n, bit3:LR
  bool wps;
  bool ftmResp;
  bool ftmInit;
  char country[3];
};
static LabNet labNets[20];
static wifi_ap_record_t labScanBuf[20];
static int labNetN = 0, labNetSel = 0, labDetPage = 0, labDetBack = LV_WLIST;
static LabNet labDetNet;
static uint8_t labCh[14];

static const char* labEncName(int e) {
  switch (e) {
    case WIFI_AUTH_OPEN:            return "Aberta";
    case WIFI_AUTH_WEP:             return "WEP";
    case WIFI_AUTH_WPA_PSK:         return "WPA";
    case WIFI_AUTH_WPA2_PSK:        return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/WPA2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-Ent";
    case WIFI_AUTH_WPA3_PSK:        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/WPA3";
    default:                        return "Outra";
  }
}

static const char* labCipherName(int c) {
  switch (c) {
    case WIFI_CIPHER_TYPE_NONE:        return "Nenhuma";
    case WIFI_CIPHER_TYPE_WEP40:       return "WEP40";
    case WIFI_CIPHER_TYPE_WEP104:      return "WEP104";
    case WIFI_CIPHER_TYPE_TKIP:        return "TKIP";
    case WIFI_CIPHER_TYPE_CCMP:        return "AES(CCMP)";
    case WIFI_CIPHER_TYPE_TKIP_CCMP:   return "TKIP+AES";
    case WIFI_CIPHER_TYPE_AES_CMAC128: return "AES-CMAC";
    default:                           return "Outro";
  }
}

static void labFillNetFromRec(LabNet& x, const wifi_ap_record_t& r) {
  memset(&x, 0, sizeof(x));
  memcpy(x.ssid, r.ssid, 32); x.ssid[32] = 0;
  memcpy(x.bssid, r.bssid, 6);
  x.rssi = r.rssi;
  x.ch = r.primary;
  x.second = (uint8_t)r.second;
  x.enc = (uint8_t)r.authmode;
  x.pairwise = (uint8_t)r.pairwise_cipher;
  x.group = (uint8_t)r.group_cipher;
  x.phyMask = (r.phy_11b ? 1 : 0) | (r.phy_11g ? 2 : 0) | (r.phy_11n ? 4 : 0) | (r.phy_lr ? 8 : 0);
  x.wps = r.wps ? true : false;
  x.ftmResp = r.ftm_responder ? true : false;
  x.ftmInit = r.ftm_initiator ? true : false;
  if (isalpha((unsigned char)r.country.cc[0]) && isalpha((unsigned char)r.country.cc[1])) {
    x.country[0] = r.country.cc[0]; x.country[1] = r.country.cc[1]; x.country[2] = 0;
  } else {
    strcpy(x.country, "--");
  }
}

static int labRunRawWifiScan() {
  esp_wifi_scan_stop();
  WiFi.scanDelete();
  int n = WiFi.scanNetworks(false, true);
  if (n < 0) {
    delay(200);
    esp_wifi_scan_stop();
    WiFi.scanDelete();
    n = WiFi.scanNetworks(false, true);
  }
  if (n <= 0) {
    WiFi.scanDelete();
    return 0;
  }
  int cnt = 0;
  for (int i = 0; i < n && cnt < 20; i++) {
    const wifi_ap_record_t* rec = reinterpret_cast<const wifi_ap_record_t*>(WiFi.getScanInfoByIndex(i));
    if (rec) labScanBuf[cnt++] = *rec;
  }
  WiFi.scanDelete();
  return cnt;
}

static void labScanWifi() {
  labMsg("Escaneando Wi-Fi", "Coletando beacons...");
  int n = labRunRawWifiScan();
  labNetN = 0;
  for (int i = 0; i < n && labNetN < 20; i++) {
    labFillNetFromRec(labNets[labNetN++], labScanBuf[i]);
  }
  labNetSel = 0; labView = LV_WLIST;
}

static void labScanChannels() {
  labMsg("Medindo canais", "Faixa 2.4 GHz...");
  int n = labRunRawWifiScan();
  memset(labCh, 0, sizeof(labCh));
  for (int i = 0; i < n; i++) {
    int c = labScanBuf[i].primary;
    if (c >= 1 && c <= 13) labCh[c]++;
  }
  labView = LV_CHAN;
}

// ---- Wi-Fi: Seguindo (detector de persistencia em movimento) ----
#define LAB_WTRACK_MAX 24
#define LAB_WTRACK_MS  12000UL
struct LabTrackW {
  LabNet net;
  uint16_t hits;
  uint16_t lastScanNum;
  uint32_t firstMs;
  uint32_t lastMs;
  bool mobileHint;
  bool used;
};
static LabTrackW labTrackW[LAB_WTRACK_MAX];
static int labTrackSel = 0, labTrackCount = 0;
static uint16_t labTrackScans = 0;
static uint32_t labTrackNextAt = 0, labTrackStartMs = 0;
static LabHold labTrackHoldK1, labTrackHoldK2;

static bool labIsMobileWifiHint(const LabNet& n) {
  if (n.bssid[0] & 0x02) return true; // LAA / MAC randomizado (hotspots/ESP/virtual AP)
  const char* s = n.ssid;
  return labContainsCI(s, "obd") || labContainsCI(s, "elm") || labContainsCI(s, "v-link") ||
         labContainsCI(s, "dash") || labContainsCI(s, "cam") || labContainsCI(s, "gps") ||
         labContainsCI(s, "track") || labContainsCI(s, "car") || labContainsCI(s, "iphone") ||
         labContainsCI(s, "galaxy") || labContainsCI(s, "android") || labContainsCI(s, "mifi") ||
         labContainsCI(s, "4g") || labContainsCI(s, "esp");
}

static void labTrackReset() {
  memset(labTrackW, 0, sizeof(labTrackW));
  labTrackSel = 0; labTrackCount = 0; labTrackScans = 0;
  labTrackStartMs = millis();
  labTrackNextAt = 0;
}

static void labTrackStep() {
  labMsg("Wi-Fi Seguindo", String("Varredura #" + String(labTrackScans + 1)).c_str());
  int n = labRunRawWifiScan();
  uint32_t now = millis();
  labTrackScans++;
  for (int i = 0; i < n; i++) {
    LabNet cur;
    labFillNetFromRec(cur, labScanBuf[i]);
    int slot = -1, freeS = -1, dropS = 0;
    uint32_t dropScore = 0xFFFFFFFFUL;
    for (int j = 0; j < LAB_WTRACK_MAX; j++) {
      if (!labTrackW[j].used) { if (freeS < 0) freeS = j; continue; }
      if (memcmp(labTrackW[j].net.bssid, cur.bssid, 6) == 0) { slot = j; break; }
      uint32_t sc = ((uint32_t)labTrackW[j].hits << 16) + (labTrackW[j].lastMs / 1000UL);
      if (sc < dropScore) { dropScore = sc; dropS = j; }
    }
    if (slot < 0) {
      slot = (freeS >= 0) ? freeS : dropS;
      memset(&labTrackW[slot], 0, sizeof(LabTrackW));
      labTrackW[slot].net = cur;
      labTrackW[slot].hits = 1;
      labTrackW[slot].lastScanNum = labTrackScans;
      labTrackW[slot].firstMs = now;
      labTrackW[slot].lastMs = now;
      labTrackW[slot].mobileHint = labIsMobileWifiHint(cur);
      labTrackW[slot].used = true;
    } else {
      labTrackW[slot].net = cur;
      if (labTrackW[slot].lastScanNum != labTrackScans) {
        labTrackW[slot].hits++;
        labTrackW[slot].lastScanNum = labTrackScans;
      }
      labTrackW[slot].lastMs = now;
      if (labIsMobileWifiHint(cur)) labTrackW[slot].mobileHint = true;
    }
  }
  // Compacta e ordena: mais aparicoes primeiro, depois vistos no scan atual, depois RSSI
  LabTrackW sorted[LAB_WTRACK_MAX];
  int cnt = 0;
  for (int i = 0; i < LAB_WTRACK_MAX; i++) if (labTrackW[i].used) sorted[cnt++] = labTrackW[i];
  auto rankOf = [&](const LabTrackW& x) -> int {
    int r = (int)x.hits * 300;
    if (x.lastScanNum == labTrackScans) r += 120;
    if (x.mobileHint && x.hits >= 2) r += 80;
    r += (x.net.rssi + 100);
    return r;
  };
  for (int i = 1; i < cnt; i++) {
    LabTrackW k = sorted[i]; int kr = rankOf(k), j = i - 1;
    while (j >= 0 && rankOf(sorted[j]) < kr) { sorted[j + 1] = sorted[j]; j--; }
    sorted[j + 1] = k;
  }
  memset(labTrackW, 0, sizeof(labTrackW));
  for (int i = 0; i < cnt; i++) labTrackW[i] = sorted[i];
  labTrackCount = cnt;
  if (labTrackSel >= labTrackCount) labTrackSel = max(0, labTrackCount - 1);
  labTrackNextAt = millis() + LAB_WTRACK_MS;
}

// ---- AP de teste ----
struct LabCli { uint8_t mac[6]; uint32_t ip; int rssi; };
static LabCli labCli[6]; static int labCliN = 0; static uint32_t labCliAt = 0; static int labApSel = 0;

// Espelho da lista IP+MAC do tcpip_adapter (weak: se nao existir no build, so mostra o MAC).
struct LabIpInfo { uint8_t mac[6]; uint32_t ip; };
struct LabIpList { LabIpInfo sta[ESP_WIFI_MAX_CONN_NUM]; int num; };
extern "C" esp_err_t labTcpipStaList(const wifi_sta_list_t*, void*) __asm__("tcpip_adapter_get_sta_list") __attribute__((weak));

static void labRefreshClients() {
  labCliN = 0;
  if (!labApOn) return;
  wifi_sta_list_t wl; memset(&wl, 0, sizeof(wl));
  if (esp_wifi_ap_get_sta_list(&wl) != ESP_OK) return;
  static uint8_t ipbuf[1024] __attribute__((aligned(4)));   // folga contra diferenca de layout
  memset(ipbuf, 0, sizeof(ipbuf));
  LabIpList* il = (LabIpList*)ipbuf;
  bool haveIp = (labTcpipStaList != nullptr) && labTcpipStaList(&wl, ipbuf) == ESP_OK && il->num == wl.num;
  for (int i = 0; i < wl.num && i < ESP_WIFI_MAX_CONN_NUM && labCliN < 6; i++) {
    LabCli& c = labCli[labCliN++];
    memcpy(c.mac, wl.sta[i].mac, 6); c.rssi = wl.sta[i].rssi; c.ip = 0;
    if (haveIp && memcmp(il->sta[i].mac, wl.sta[i].mac, 6) == 0) c.ip = il->sta[i].ip;   // so aceita se o MAC bate
  }
}

static void labApApply() {
  if (labApName.length() == 0) labApName = "Chaveiro-Lab";
  if (labApOn) WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_AP_STA);
  labApOn = labApOpen ? WiFi.softAP(labApName.c_str(), nullptr, 6)
                      : WiFi.softAP(labApName.c_str(), "12345678", 6);
}
static void labApToggle() {
  if (labApOn) { WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); labApOn = false; }
  else labApApply();
}

static String labWheelLabel(int idx) {
  if (idx < LAB_NCH) return (LAB_CHARS[idx] == ' ') ? String("_") : String(LAB_CHARS[idx]);
  if (idx == LAB_NCH) return "<-";
  if (idx == LAB_NCH + 1) return "OK";
  return "X";
}

// ---- entrada / saida / acoes do menu ----
static void labEnter() {
  labActive = true; labWait = true; labView = LV_MENU; labSel = 0;
  labLoadPrefs();
  labFriendLoad();
  labPrevMqtt = mqtt.connected();
  if (WiFi.status() == WL_CONNECTED) { labPrevSsid = WiFi.SSID(); labPrevIp = WiFi.localIP().toString(); }
  else { labPrevSsid = ""; labPrevIp = ""; }
  wifiScanning = false; esp_wifi_scan_stop(); WiFi.scanDelete();
  if (mqtt.connected()) mqtt.disconnect();
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
}

static void labExit() {
  if (labApOn) WiFi.softAPdisconnect(true);
  labMsg("Saindo do LAB", "Voltando ao Pet...");
  savePetStats();
  delay(300);
  ESP.restart();
}

static void labRun() {
  switch (labSel) {
    case 0:  labScanWifi(); break;
    case 1:  labTrackReset(); labView = LV_WTRACK; labTrackStep(); break;
    case 2:  labScanChannels(); break;
    case 3:  labApSel = 0; labView = LV_AP; break;
    case 4:  labLaunchBle(7); break;           // BLE: Anti-Tag
    case 5:  labLaunchBle(2); break;           // BLE: Radar
    case 6:  labLaunchBle(1); break;           // BLE: Chat
    case 7:  labLaunchBle(3); break;           // BLE: Anunciar
    case 8:  labEditStart(2); break;           // BLE: Correio
    case 9:  labLaunchBle(5); break;           // BLE: Amigos
    case 10: labLaunchBle(6); break;           // BLE: Duelo
    case 11: labEditStart(1); break;           // Nome do BLE
    case 12: labView = LV_INFO; break;         // Info do sistema
    case 13: labExit(); break;                 // Sair
  }
}

// ---- desenho das telas ----
static void labDrawMenu() {
  EyePalette pal = PALETTES[pet.eyeColor];
  labHeaderEx("LAB v4", String((int)battPct) + "%", battPct <= 20 ? C_HEART : C_OK);
  int visible = 6;
  int first = labSel - 2; if (first > LAB_N - visible) first = LAB_N - visible; if (first < 0) first = 0;
  for (int i = first; i < LAB_N && i < first + visible; i++) {
    int y = 18 + (i - first) * 16;
    bool sel = (i == labSel);
    canvas->fillRoundRect(3, y, 120, 14, 4, sel ? C_CARD2 : C_CARD);
    if (sel) {
      canvas->drawRoundRect(3, y, 120, 14, 4, pal.mainCol);
      canvas->fillRect(3, y + 2, 3, 10, pal.glowCol);
    }
    // Badge de categoria [W] [B] [!] [S]
    canvas->fillRoundRect(8, y + 2, 11, 10, 2, LAB_ITEMS[i].col);
    canvas->setTextColor(C_BG);
    canvas->setCursor(11, y + 3);
    canvas->print(LAB_ITEMS[i].tag);

    canvas->setTextColor(sel ? C_WHITE : C_GRAY);
    canvas->setCursor(23, y + 3);
    canvas->print(LAB_ITEMS[i].name);
    if (i == 3 && labApOn) {
      canvas->setTextColor(C_OK); canvas->setCursor(106, y + 3); canvas->print("ON");
    }
  }
  labDrawScrollbar(first, visible, LAB_N, 18, 95);
  labFooter("K1:desce K2:ok B:sai");
}

static void labDrawWlist() {
  EyePalette pal = PALETTES[pet.eyeColor];
  labHeaderEx("SCAN WI-FI", String(labNetN) + " APs", C_LOCAL);
  if (labNetN == 0) {
    drawCenter("Nenhuma rede 2.4G", 56, C_GRAY, 1);
  } else {
    int visible = 8;
    int first = labNetSel - 3; if (first > labNetN - visible) first = labNetN - visible; if (first < 0) first = 0;
    for (int i = first; i < labNetN && i < first + visible; i++) {
      int y = 18 + (i - first) * 12;
      bool sel = (i == labNetSel);
      bool open = (labNets[i].enc == WIFI_AUTH_OPEN || labNets[i].enc == WIFI_AUTH_WEP);
      int pct = labRssiPct(labNets[i].rssi);
      uint16_t barCol = open ? LAB_C_DANGER : (labNets[i].rssi >= -60 ? LAB_C_GOODBG : C_CARD);
      canvas->fillRect(2, y, max(4, pct * 120 / 100), 11, barCol);
      if (sel) {
        canvas->drawRect(1, y, 122, 11, pal.mainCol);
        canvas->fillRect(1, y, 2, 11, pal.glowCol);
      }
      char row[28];
      const char* nm = labNets[i].ssid[0] ? labNets[i].ssid : "(oculta)";
      char flag = open ? '!' : (labNets[i].wps ? 'W' : '*');
      snprintf(row, sizeof(row), "%-10.10s %4d %2d%c", nm, (int)labNets[i].rssi, (int)labNets[i].ch, flag);
      canvas->setTextColor(sel ? C_WHITE : (open ? C_GOLD : C_GRAY));
      canvas->setCursor(4, y + 2); canvas->print(row);
    }
    labDrawScrollbar(first, visible, labNetN, 18, 95);
  }
  labFooter("K1:nav K2:specs B:sai");
}

static void labDrawWdet() {
  LabNet& x = labDetNet;
  uint16_t freq = (x.ch == 14) ? 2484 : (2407 + x.ch * 5);
  bool isLAA = (x.bssid[0] & 0x02) != 0;
  bool isOpen = (x.enc == WIFI_AUTH_OPEN);
  bool isWep  = (x.enc == WIFI_AUTH_WEP);

  labHeaderEx("REDE WI-FI", labDetPage == 0 ? "1/2" : "2/2", C_GOLD);
  canvas->setTextSize(1);

  if (labDetPage == 0) {
    // Pagina 1: Identidade, Fabricante, MAC, Canal/Freq e Sinal
    canvas->fillRoundRect(3, 18, 122, 22, 4, C_CARD);
    String nm = x.ssid[0] ? stripAccents(String(x.ssid)) : String("(rede oculta)");
    canvas->setTextColor(C_WHITE);
    canvas->setCursor(6, 20); canvas->print(nm.substring(0, 19));
    if (nm.length() > 19) { canvas->setCursor(6, 30); canvas->print(nm.substring(19, 38)); }
    else {
      // Badges de perfil na 2a linha do card
      int bx = 6;
      auto badge = [&](const char* txt, uint16_t bg, uint16_t fg) {
        int w = (int)strlen(txt) * 6 + 4;
        if (bx + w > 123) return;
        canvas->fillRoundRect(bx, 30, w, 9, 2, bg);
        canvas->setTextColor(fg); canvas->setCursor(bx + 2, 31); canvas->print(txt);
        bx += w + 3;
      };
      if (isOpen) badge("ABERTA", C_HEART, C_WHITE);
      else if (isWep) badge("WEP!", C_HEART, C_WHITE);
      if (x.wps) badge("WPS", C_FOOD, C_BG);
      if (isLAA) badge("LAA", C_GOLD, C_BG);
      if (!x.ssid[0]) badge("OCULTA", C_PINK, C_BG);
      if (bx == 6) badge(labEncName(x.enc), LAB_C_GOODBG, C_OK);
    }

    char mac[20];
    snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
             x.bssid[0], x.bssid[1], x.bssid[2], x.bssid[3], x.bssid[4], x.bssid[5]);
    canvas->setTextColor(C_GRAY);  canvas->setCursor(3, 44); canvas->print("MAC ");
    canvas->setTextColor(C_WHITE); canvas->print(mac);

    canvas->setTextColor(C_GRAY);  canvas->setCursor(3, 55); canvas->print("Fab: ");
    canvas->setTextColor(isLAA ? C_GOLD : C_LOCAL); canvas->print(labOuiVendor(x.bssid));

    const char* bw = (x.second == WIFI_SECOND_CHAN_ABOVE) ? "40MHz+" :
                     (x.second == WIFI_SECOND_CHAN_BELOW ? "40MHz-" : "20MHz");
    char chBuf[28];
    snprintf(chBuf, sizeof(chBuf), "Ch%d %s %uMHz", (int)x.ch, bw, (unsigned)freq);
    canvas->setTextColor(C_WHITE); canvas->setCursor(3, 67); canvas->print(chBuf);

    // Card de sinal + distancia
    int pct = labRssiPct(x.rssi);
    float dist = powf(10.0f, (-45.0f - x.rssi) / 25.0f);
    canvas->fillRoundRect(3, 80, 122, 31, 5, C_CARD);
    char sigBuf[28];
    snprintf(sigBuf, sizeof(sigBuf), "%d dBm  %d%%  ~%.1fm", (int)x.rssi, pct, dist);
    canvas->setTextColor(labRssiCol(x.rssi)); canvas->setCursor(6, 85); canvas->print(sigBuf);
    canvas->drawRoundRect(6, 98, 116, 8, 3, C_DGRAY);
    if (pct > 0) canvas->fillRoundRect(8, 100, max(3, pct * 112 / 100), 4, 2, labRssiCol(x.rssi));
  } else {
    // Pagina 2: Seguranca, Cifras, PHY, WPS, FTM, Pais e Diagnostico
    int y = 19;
    auto row = [&](const char* k, const String& v, uint16_t vc) {
      canvas->setTextColor(C_GRAY); canvas->setCursor(3, y); canvas->print(k);
      canvas->setTextColor(vc);     canvas->print(v);
      y += 11;
    };
    row("Auth:   ", labEncName(x.enc), (isOpen || isWep) ? C_HEART : C_OK);
    row("Unicst: ", labCipherName(x.pairwise), x.pairwise == WIFI_CIPHER_TYPE_CCMP ? C_OK : C_GOLD);
    row("Grupo:  ", labCipherName(x.group), x.group == WIFI_CIPHER_TYPE_CCMP ? C_OK : C_GOLD);

    String phy = "802.11 ";
    if (x.phyMask & 1) phy += "b/";
    if (x.phyMask & 2) phy += "g/";
    if (x.phyMask & 4) phy += "n/";
    if (phy.endsWith("/")) phy.remove(phy.length() - 1);
    if (x.phyMask & 8) phy += "+LR";
    if (phy == "802.11 ") phy = "Desconhecido";
    row("Radio:  ", phy, C_LOCAL);

    row("WPS:    ", x.wps ? "ATIVO (atencao)" : "Desligado", x.wps ? C_FOOD : C_OK);

    String ftm = (x.ftmResp && x.ftmInit) ? "Resp+Init" : (x.ftmResp ? "Responder" : (x.ftmInit ? "Initiator" : "Nao"));
    row("FTM mc: ", ftm, (x.ftmResp || x.ftmInit) ? C_GOLD : C_GRAY);

    String mc = String(x.country) + " | MAC " + (isLAA ? "Local" : "Fabr");
    row("Pais:   ", mc, C_WHITE);

    // Barra de diagnostico
    const char* diag; uint16_t dc; uint16_t dbg;
    if (isOpen)                                    { diag = "PERIGO: Rede aberta"; dc = C_WHITE; dbg = C_HEART; }
    else if (isWep)                                { diag = "FRACA: WEP obsoleto"; dc = C_WHITE; dbg = C_HEART; }
    else if (x.wps)                                { diag = "AVISO: WPS ligado";   dc = C_BG;    dbg = C_FOOD; }
    else if (x.pairwise == WIFI_CIPHER_TYPE_TKIP)  { diag = "AVISO: TKIP antigo";  dc = C_BG;    dbg = C_GOLD; }
    else if (x.enc == WIFI_AUTH_WPA3_PSK || x.enc == WIFI_AUTH_WPA2_WPA3_PSK)
                                                   { diag = "OTIMO: WPA3 moderno"; dc = C_BG;    dbg = C_OK; }
    else                                           { diag = "OK: WPA2 com AES";    dc = C_BG;    dbg = C_OK; }
    canvas->fillRoundRect(3, 98, 122, 14, 4, dbg);
    drawCenter(diag, 101, dc, 1);
  }
  labFooter("K1/K2:pag  BOOT:volta");
}

static void labDrawWtrack() {
  EyePalette pal = PALETTES[pet.eyeColor];
  int sus = 0;
  for (int i = 0; i < labTrackCount; i++) if (labTrackW[i].hits >= 3) sus++;
  String rgt = sus > 0 ? (String("!") + sus + " SUSP") : (String("#") + labTrackScans);
  labHeaderEx("WIFI SEGUINDO", rgt, sus > 0 ? C_HEART : C_LOCAL, sus > 0 ? C_HEART : 0);

  uint32_t now = millis();
  int rem = (labTrackNextAt > now) ? (int)((labTrackNextAt - now) / 1000UL) : 0;
  char sub[28];
  char totAge[10]; labFormatAge(now - labTrackStartMs, totAge, sizeof(totAge));
  snprintf(sub, sizeof(sub), "Sc:%u %s Prox:%ds", (unsigned)labTrackScans, totAge, rem);
  canvas->setTextColor(C_GRAY); canvas->setCursor(3, 18); canvas->print(sub);

  if (labTrackCount == 0) {
    drawCenter("Nenhuma rede ainda", 58, C_GRAY, 1);
  } else {
    int visible = 6;
    int first = labTrackSel - 2; if (first > labTrackCount - visible) first = labTrackCount - visible; if (first < 0) first = 0;
    for (int i = first; i < labTrackCount && i < first + visible; i++) {
      int y = 28 + (i - first) * 14;
      LabTrackW& tw = labTrackW[i];
      bool isSel = (i == labTrackSel);
      bool isSus = (tw.hits >= 3);
      bool isAtt = (tw.hits == 2);
      bool activeNow = (tw.lastScanNum == labTrackScans);

      uint16_t bg = isSus ? LAB_C_DANGER : (isAtt ? LAB_C_WARNBG : C_CARD);
      canvas->fillRoundRect(2, y, 121, 13, 3, bg);
      if (isSel) canvas->drawRoundRect(1, y, 123, 13, 3, isSus ? C_GOLD : pal.mainCol);

      char nm[12];
      if (tw.net.ssid[0]) snprintf(nm, sizeof(nm), "%.9s", tw.net.ssid);
      else snprintf(nm, sizeof(nm), "%02X%02X%02X", tw.net.bssid[3], tw.net.bssid[4], tw.net.bssid[5]);
      char row[26];
      snprintf(row, sizeof(row), "%c%-8.8s %u/%u %3d",
               tw.mobileHint ? 'M' : (isSus ? '!' : ' '),
               nm, (unsigned)tw.hits, (unsigned)labTrackScans, (int)tw.net.rssi);
      canvas->setTextColor(activeNow ? (isSus ? C_GOLD : C_WHITE) : C_GRAY);
      canvas->setCursor(3, y + 3); canvas->print(row);
    }
    labDrawScrollbar(first, visible, labTrackCount, 28, 84);
  }
  labFooter("K1:nav K2:ver B:sai");
}

static void labDrawChan() {
  int total = 0, bestCh = 1, bestVal = 255;
  for (int c = 1; c <= 13; c++) total += labCh[c];
  const int pref[3] = {1, 6, 11};
  for (int i = 0; i < 3; i++) {
    int c = pref[i];
    if (labCh[c] < bestVal) { bestVal = labCh[c]; bestCh = c; }
  }
  labHeaderEx("CANAIS 2.4G", String("Melhor:") + bestCh, C_OK);
  for (int c = 1; c <= 13; c++) {
    int h = min((int)labCh[c] * 10, 74), x = 5 + (c - 1) * 9;
    uint16_t col = (c == bestCh) ? C_OK : ((c == 1 || c == 6 || c == 11) ? C_GOLD : C_LOCAL);
    canvas->drawRect(x, 22, 7, 76, C_TRACK);
    if (h > 0) canvas->fillRect(x + 1, 98 - h, 5, h, col);
    canvas->setTextColor(c == bestCh ? C_OK : C_GRAY);
    canvas->setCursor(x + 1, 101); canvas->print(c % 10);
  }
  labFooter(String("Total:" + String(total) + " | Tecla:sair").c_str());
}

static void labDrawAp() {
  EyePalette pal = PALETTES[pet.eyeColor];
  labHeaderEx("AP DE TESTE", labApOn ? "ON" : "OFF", labApOn ? C_OK : C_GRAY);
  canvas->setTextSize(1);
  canvas->fillRoundRect(3, 18, 122, 26, 4, C_CARD);
  canvas->setTextColor(C_WHITE); canvas->setCursor(6, 21); canvas->print(labApName.substring(0, 19));
  canvas->setTextColor(C_GRAY);  canvas->setCursor(6, 32);
  canvas->print(labApOpen ? "Aberta  192.168.4.1" : "12345678  .4.1  c6");

  if (labApOn) {
    canvas->setTextColor(C_GOLD); canvas->setCursor(4, 47);
    canvas->print("Clientes: "); canvas->print(labCliN);
    if (labCliN == 0) { canvas->setTextColor(C_GRAY); canvas->setCursor(4, 58); canvas->print("(aguardando conexoes)"); }
    for (int i = 0; i < labCliN && i < 3; i++) {
      char ip[20], row[32];
      if (labCli[i].ip) snprintf(ip, sizeof(ip), "%u.%u.%u.%u", (unsigned)(labCli[i].ip & 255), (unsigned)((labCli[i].ip >> 8) & 255),
                                 (unsigned)((labCli[i].ip >> 16) & 255), (unsigned)((labCli[i].ip >> 24) & 255));
      else snprintf(ip, sizeof(ip), "sem IP");
      snprintf(row, sizeof(row), "%-11s %02X:%02X:%02X", ip, labCli[i].mac[3], labCli[i].mac[4], labCli[i].mac[5]);
      canvas->setTextColor(C_WHITE); canvas->setCursor(4, 58 + i * 10); canvas->print(row);
    }
  } else {
    canvas->setTextColor(C_GRAY); canvas->setCursor(4, 52); canvas->print("Ligue para ver IP e");
    canvas->setCursor(4, 63); canvas->print("MAC de quem conectar.");
  }
  const char* opt[3] = {labApOn ? "Desligar AP" : "Ligar AP", "Editar nome", labApOpen ? "Modo: ABERTA" : "Modo: SENHA 12345678"};
  for (int i = 0; i < 3; i++) {
    int y = 90 + i * 12;
    bool sel = (i == labApSel);
    canvas->fillRoundRect(3, y, 122, 11, 3, sel ? C_CARD2 : C_CARD);
    if (sel) canvas->drawRoundRect(3, y, 122, 11, 3, pal.mainCol);
    canvas->setTextColor(sel ? C_WHITE : C_GRAY); canvas->setCursor(7, y + 2); canvas->print(opt[i]);
  }
}

static void labDrawEdit() {
  EyePalette pal = PALETTES[pet.eyeColor];
  const char* titles[4] = {"NOME AP", "NOME BLE", "CORREIO", "APELIDO"};
  labHeaderEx(titles[labEditTarget], String((int)labEditBuf.length()) + "/" + labEditMax, C_GRAY);
  canvas->setTextSize(1);
  canvas->fillRoundRect(3, 19, 122, 16, 4, C_CARD);
  canvas->setTextColor(C_WHITE); canvas->setCursor(6, 23); canvas->print(labEditBuf);
  if ((millis() / 400) % 2 == 0) canvas->print("_");

  canvas->fillRoundRect(40, 42, 48, 48, 8, C_CARD2);
  canvas->drawRoundRect(40, 42, 48, 48, 8, pal.mainCol);
  if (labEditIdx < LAB_NCH) drawCenter(labWheelLabel(labEditIdx), 52, C_WHITE, 4);
  else if (labEditIdx == LAB_NCH) drawCenter("APAGAR", 62, C_FOOD, 1);
  else if (labEditIdx == LAB_NCH + 1) drawCenter("SALVAR", 62, C_OK, 1);
  else drawCenter("CANCELAR", 62, C_HEART, 1);
  canvas->setTextColor(C_GRAY); canvas->setTextSize(2);
  canvas->setCursor(10, 58); canvas->print(labWheelLabel((labEditIdx + LAB_WHEEL - 1) % LAB_WHEEL));
  canvas->setCursor(100, 58); canvas->print(labWheelLabel((labEditIdx + 1) % LAB_WHEEL));
  canvas->setTextSize(1);
  drawCenter("Role ate SALVAR", 98, C_GRAY, 1);
  labFooter("K1:>  K2:<  B:ok");
}

static void labDrawInfo() {
  labHeaderEx("SISTEMA", "ESP32-C3", C_MINT);
  canvas->setTextSize(1);
  int y = 19;
  auto line = [&](const String& s, uint16_t col) { canvas->setTextColor(col); canvas->setCursor(3, y); canvas->print(s); y += 10; };
  line(String("Reset: ") + labResetName(), C_WHITE);
  line(String("Heap: ") + (int)(ESP.getFreeHeap() / 1024) + "K / max " + (int)(ESP.getMaxAllocHeap() / 1024) + "K", C_WHITE);
  line(String("MAC ") + WiFi.macAddress(), C_LOCAL);
  line("Wi-Fi anterior:", C_GRAY);
  line(labPrevSsid.length() ? stripAccents(labPrevSsid).substring(0, 20) : String("nenhum"), C_GOLD);
  line(labPrevIp.length() ? String("IP ") + labPrevIp : String("sem IP"), C_GOLD);
  line(String("MQTT: ") + (labPrevMqtt ? "OK" : "off") + " | Amg: " + labFriendCount, C_WHITE);
  line(String("BLE err: ") + (labFailMsg.length() ? labFailMsg : String("nenhum")), labFailMsg.length() ? C_HEART : C_OK);
  labFooter("Tecla: voltar");
}

static void labDraw() {
  canvas->fillScreen(C_BG);
  canvas->setTextSize(1);
  switch (labView) {
    case LV_MENU:   labDrawMenu(); break;
    case LV_WLIST:  labDrawWlist(); break;
    case LV_WDET:   labDrawWdet(); break;
    case LV_WTRACK: labDrawWtrack(); break;
    case LV_CHAN:   labDrawChan(); break;
    case LV_AP:     labDrawAp(); break;
    case LV_EDIT:   labDrawEdit(); break;
    case LV_INFO:   labDrawInfo(); break;
  }
  pushCanvas();
}

// ---- logica por tela ----
static void labHandle(uint32_t t) {
  bool any = labB.e1 || labB.e2 || labB.eb;
  switch (labView) {
    case LV_MENU:
      if (labB.e1) labSel = (labSel + 1) % LAB_N;
      if (labB.e2) labRun();
      if (labB.eb) labExit();
      break;
    case LV_WLIST:
      if (labB.e1 && labNetN > 0) labNetSel = (labNetSel + 1) % labNetN;
      if (labB.e2 && labNetN > 0) {
        labDetNet = labNets[labNetSel];
        labDetPage = 0; labDetBack = LV_WLIST; labView = LV_WDET;
      }
      if (labB.eb) labView = LV_MENU;
      break;
    case LV_WDET:
      if (labB.e1 || labB.e2) labDetPage = (labDetPage + 1) % 2;
      if (labB.eb) labView = labDetBack;
      break;
    case LV_WTRACK:
      labHoldUpdate(labTrackHoldK1, labB.k1);
      labHoldUpdate(labTrackHoldK2, labB.k2);
      if (labB.eb) { labView = LV_MENU; break; }
      if (labHoldLong(labTrackHoldK1, 900)) { labTrackReset(); labTrackStep(); break; }
      if (labHoldTap(labTrackHoldK1) && labTrackCount > 0) labTrackSel = (labTrackSel + 1) % labTrackCount;
      if (labHoldLong(labTrackHoldK2, 900)) { labTrackStep(); break; }
      if (labHoldTap(labTrackHoldK2) && labTrackCount > 0) {
        labDetNet = labTrackW[labTrackSel].net;
        labDetPage = 0; labDetBack = LV_WTRACK; labView = LV_WDET;
      }
      break;
    case LV_AP:
      if (labB.e1) labApSel = (labApSel + 1) % 3;
      if (labB.e2) {
        if (labApSel == 0) labApToggle();
        else if (labApSel == 1) labEditStart(0);
        else { labApOpen = !labApOpen; labSavePrefs(); if (labApOn) labApApply(); }
      }
      if (labB.eb) labView = LV_MENU;
      break;
    case LV_EDIT:
      if (labB.e1 || labB.e2) { labRepAt = t + 400; labEditStep(labB.e1 ? 1 : -1); }
      else if ((labB.k1 || labB.k2) && t > labRepAt) { labRepAt = t + 90; labEditStep(labB.k1 ? 1 : -1); }
      if (labB.eb) labEditPress();
      break;
    case LV_CHAN:
    case LV_INFO:  if (any) labView = LV_MENU; break;
  }
}

static void labTick() {
  labReadBtns();
  uint32_t t = millis();
  if (labWait) { if (!labB.k1 && !labB.k2 && !labB.kb) labWait = false; }
  else labHandle(t);
  if (labView == LV_AP && t - labCliAt > 1000) { labCliAt = t; labRefreshClients(); }
  if (labView == LV_WTRACK && labTrackNextAt != 0 && t >= labTrackNextAt) { labTrackStep(); }
  if (t - labLastDraw > 100) { labLastDraw = t; labDraw(); }
}

// ============================================================================
//  DESBLOQUEIO SECRETO EM 2 ETAPAS (anti-acesso acidental)
//  1) Segure K1 + K2 + BOOT juntos por 1,5 s na tela do bichinho (acordado).
//  2) Solte tudo e digite K1 -> K2 -> K1 -> BOOT em ate 5 s.
// ============================================================================
static uint8_t  labUnlockStage = 0;   // 0=inativo, 1=aguarda soltar, 2=digitando PIN
static uint8_t  labUnlockPos   = 0;
static uint32_t labUnlockUntil = 0;

static void labDrawStealthDots(uint8_t filled) {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillRoundRect(42, 118, 44, 9, 4, C_CARD);
  for (uint8_t i = 0; i < 4; i++) {
    int cx = 50 + i * 9;
    if (i < filled) canvas->fillCircle(cx, 122, 2, pal.glowCol);
    else            canvas->drawCircle(cx, 122, 2, C_DGRAY);
  }
  pushCanvas();
}

// Chame na PRIMEIRA linha do loop():   if (labPoll()) return;
static bool labPoll() {
  if (labActive) { labTick(); delay(5); return true; }

  bool k1 = (digitalRead(BTN_K1) == LOW);
  bool k2 = (digitalRead(BTN_K2) == LOW);
  bool kb = (digitalRead(BTN_BOOT) == LOW);
  uint32_t now = millis();

  // Etapa 2: aguardando soltar ou recebendo a sequencia de 4 toques
  if (labUnlockStage == 1) {
    if (!k1 && !k2 && !kb) {
      labUnlockStage = 2;
      labUnlockPos = 0;
      labUnlockUntil = now + 5000UL;
      labReadBtns();           // sincroniza bordas dos botoes
      labDrawStealthDots(0);
    }
    delay(8);
    return true;
  }
  if (labUnlockStage == 2) {
    if (now > labUnlockUntil) {
      labUnlockStage = 0;
      ignoreUntilRelease = true;
      return false;
    }
    labReadBtns();
    uint8_t pressed = 0;
    if (labB.e1) pressed = 1;
    else if (labB.e2) pressed = 2;
    else if (labB.eb) pressed = 3;
    if (pressed != 0) {
      if (pressed == LAB_SECRET_PIN[labUnlockPos]) {
        labUnlockPos++;
        labUnlockUntil = now + 4000UL;
        labDrawStealthDots(labUnlockPos);
        if (labUnlockPos >= 4) {
          labUnlockStage = 0;
          labEnter();
          return true;
        }
      } else {
        // Errou: cancela silenciosamente sem mostrar aviso
        labUnlockStage = 0;
        ignoreUntilRelease = true;
        return false;
      }
    }
    delay(8);
    return true;
  }

  // Etapa 1: segurar os 3 botoes juntos por 1,5 s na tela do bichinho acordado
  bool all3 = k1 && k2 && kb;
  if (all3 && currentApp == APP_PET && !screenSleeping) {
    ignoreUntilRelease = true;
    if (!labComboAt) labComboAt = now;
    else if (now - labComboAt >= 1500UL) {
      labComboAt = 0;
      labUnlockStage = 1;
      labDrawStealthDots(0);
    }
    delay(8);
    return true;
  } else {
    labComboAt = 0;
  }
  return false;
}
