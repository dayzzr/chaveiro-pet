#pragma once
// ============================================================================
// LAB 2.4G / BLE v3  -  menu secreto do chaveiro DELE
//
// Entrada: segure K1+K2 JUNTOS por 0,7 s na tela do bichinho.
// Menu: K1 = descer | K2 = selecionar | BOOT = voltar/sair.
//
// Wi-Fi (roda no modo normal):  scan com detalhes, canais, AP de teste com
//   nome editavel e lista de quem conectou (IP + MAC).
// BLE (cada opcao roda em MODO SEPARADO): ao escolher, o chaveiro reinicia
//   so com BLE ligado (sem Wi-Fi/ESP-NOW/MQTT). BOOT sai e volta ao bichinho.
//   Se o BLE travar, o proximo boot mostra o motivo na tela e segue normal.
//
// Incluir com  #include "lab.h"  DEPOIS de handleWifiAndMqtt() no main.cpp.
// No setup(), logo depois de criar canvas/prevFrame:  labBootCheck();
// Na 1a linha do loop():                              if (labPoll()) return;
// ============================================================================
#include <esp_system.h>
#include <esp_wifi.h>
#include <NimBLEDevice.h>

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

// ------------------------------------------------------------ utilitarios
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

static void labMsg(const char* m) {
  canvas->fillScreen(C_BG);
  drawCenter(m, 58, C_GOLD, 1);
  pushCanvas();
}

static void labHeader(const String& t) {
  EyePalette pal = PALETTES[pet.eyeColor];
  drawCenter(t, 3, pal.glowCol, 1);
  canvas->drawFastHLine(0, 13, 128, C_TRACK);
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
  labMsg("Voltando...");
  delay(250);
  ESP.restart();
}

// ---- 3) Anunciar: mostra o nome do chaveiro; K1 muda o alcance ----
static void labBleBeacon() {
  static const esp_power_level_t LV[3] = {ESP_PWR_LVL_N12, ESP_PWR_LVL_N0, ESP_PWR_LVL_P9};
  static const char* LVN[3] = {"curto", "medio", "longo"};
  int lv = 2;
  NimBLEDevice::init(labBleName.c_str());
  NimBLEDevice::setPower(LV[lv]);
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData advData;
  advData.setFlags(0x06);
  advData.setName(labBleName.c_str());
  adv->setAdvertisementData(advData);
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
      drawCenter("ANUNCIANDO BLE", 4, pal.glowCol, 1);
      for (int i = 0; i < 3; i++) {
        float ph = fmodf(t / 1800.0f + i / 3.0f, 1.0f);
        int r = 8 + (int)(ph * (lv == 0 ? 22 : (lv == 1 ? 36 : 50)));
        canvas->drawCircle(64, 62, r, ph > 0.7f ? C_DGRAY : pal.mainCol);
      }
      drawHeart(64, 61, 5, C_HEART);
      drawCenter(labBleName, 94, C_WHITE, 1);
      drawCenter(String("Alcance: ") + LVN[lv], 106, C_GOLD, 1);
      drawCenter("K1:alcance BOOT:sair", 118, C_GRAY, 1);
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
  NimBLEAdvertisementData advData;
  advData.setFlags(0x06);
  advData.setName(full.c_str());
  adv->setAdvertisementData(advData);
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
      drawCenter("CORREIO SEM FIO", 4, pal.glowCol, 1);
      for (int i = 0; i < 3; i++) {
        float ph = fmodf(t / 1600.0f + i / 3.0f, 1.0f);
        int r = 10 + (int)(ph * 40);
        canvas->drawCircle(64, 52, r, ph > 0.7f ? C_DGRAY : pal.mainCol);
      }
      drawHeart(64, 51, 8, C_HEART);
      canvas->setTextColor(C_GRAY); canvas->setTextSize(1); canvas->setCursor(2, 86); canvas->print("No ar:");
      drawWrapped(labMailMsg, 96, 19, C_WHITE, 10);
      drawCenter("BOOT: sair", 120, C_GRAY, 1);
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
  void onConnect(NimBLEServer* s) override {}
  void onConnect(NimBLEServer* s, ble_gap_conn_desc* desc) override {
    labChatConn = labChatConn + 1;
    NimBLEAddress a(desc->peer_ota_addr);
    for (int i = 0; i < 3; i++) if (!labConnUsed[i]) { labConns[i] = a; labConnUsed[i] = true; break; }
    labLastConnAddr = a;
    s->startAdvertising();
  }
  void onDisconnect(NimBLEServer* s) override {}
  void onDisconnect(NimBLEServer* s, ble_gap_conn_desc* desc) override {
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
  canvas->setTextSize(1);
  canvas->setTextColor(pal.glowCol); canvas->setCursor(2, 3); canvas->print("CHAT BLE");
  canvas->setTextColor(labChatConn > 0 ? C_OK : C_GRAY); canvas->setCursor(56, 3);
  canvas->print((int)labChatConn); canvas->print(" con  B:sai");
  canvas->drawFastHLine(0, 12, 128, C_TRACK);
  if (labChatLogN == 0) {
    canvas->setTextColor(C_GRAY);
    canvas->setCursor(2, 18); canvas->print("No celular, abra o app");
    canvas->setCursor(2, 28); canvas->print("nRF Connect (ou Serial");
    canvas->setCursor(2, 38); canvas->print("Bluetooth Terminal) e");
    canvas->setCursor(2, 48); canvas->print("conecte em:");
    canvas->setTextColor(C_GOLD); canvas->setCursor(2, 60); canvas->print(labBleName);
    canvas->setTextColor(C_GRAY); canvas->setCursor(2, 74); canvas->print("Ate 3 amigos juntos.");
  } else {
    for (int i = 0; i < labChatLogN; i++) {
      bool mine = labChatLog[i].startsWith(">");
      canvas->setTextColor(mine ? pal.glowCol : C_WHITE);
      canvas->setCursor(1, 16 + i * 10);
      canvas->print(labChatLog[i]);
    }
  }
  canvas->setTextColor(C_GRAY); canvas->setCursor(2, 100); canvas->print("K1:troca K2:envia");
  canvas->setCursor(2, 108); canvas->print("Segure BOOT: salvar amigo");
  canvas->fillRoundRect(0, 118, 128, 10, 4, C_CARD2);
  drawCenter(LAB_CHAT_MSGS[sel], 120, C_WHITE, 1);
  pushCanvas();
}

// ---- editor de texto (3 botoes), usado para nomes, mensagem e apelidos ----
enum { LV_MENU, LV_WLIST, LV_WDET, LV_CHAN, LV_AP, LV_EDIT, LV_INFO };
static int labView = LV_MENU;
static const char LAB_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -_.!?<3";
#define LAB_NCH ((int)(sizeof(LAB_CHARS) - 1))
#define LAB_WHEEL (LAB_NCH + 3)                       // + APAGAR, SALVAR, CANCELAR
static int labEditTarget = 0, labEditIdx = 0, labEditMax = 20;
static String labEditBuf;
static uint32_t labRepAt = 0;

// Declaracoes antecipadas usadas pelo editor
static void labApApply();
static void labLaunchBle(uint8_t tool);
static void labHandle(uint32_t t);
static void labDraw();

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

static void labChatFriendFlow() {
  int connected = 0;
  for (int i = 0; i < 3; i++) if (labConnUsed[i]) connected++;
  if (connected == 0) { labMsg("Ninguem conectado p/ salvar"); delay(1100); return; }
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
  adv->addServiceUUID(LAB_NUS_SVC);
  adv->setScanResponse(true);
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
      if (labChatTx && labChatConn > 0) {
        labChatTx->setValue((const uint8_t*)m, strlen(m));
        labChatTx->notify();
        labChatPush("> ", m);
      } else {
        labChatPush("! ", "ninguem conectado");
      }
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

// ---- 2) Radar: lista aparelhos BLE por forca de sinal; K2 rastreia um ----
struct LabDev { char name[17]; char addr[18]; int rssi; uint32_t seen; bool used; };
static LabDev labDev[14];
static portMUX_TYPE labDevMux = portMUX_INITIALIZER_UNLOCKED;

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

static void labStartScan(NimBLEAdvertisedDeviceCallbacks* cb) {
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setAdvertisedDeviceCallbacks(cb, true);
  sc->setActiveScan(false);            // passivo: cada anuncio atualiza o sinal na hora
  sc->setInterval(100); sc->setWindow(99);
  sc->setMaxResults(0);                // nao acumula memoria; so usa o callback
  sc->start(0, nullptr, false);        // 0 = continuo
}

static void labDrawHotCold(const char* title, const char* nm, bool found, int rssi, int& trendRef, int& trend, uint32_t& trendAt) {
  EyePalette pal = PALETTES[pet.eyeColor];
  drawCenter(String(title) + nm, 3, pal.glowCol, 1);
  canvas->drawFastHLine(0, 13, 128, C_TRACK);
  if (!found) { drawCenter("SINAL PERDIDO", 52, C_HEART, 2); drawCenter("Chegue mais perto", 82, C_GRAY, 1); return; }
  uint32_t t = millis();
  if (t - trendAt > 1500) { trend = (trendAt == 0) ? 0 : rssi - trendRef; trendRef = rssi; trendAt = t; }
  drawCenter(String(rssi), 20, C_WHITE, 3);
  drawCenter("dBm", 46, C_GRAY, 1);
  int pct = (rssi + 100) * 100 / 60; if (pct < 0) pct = 0; if (pct > 100) pct = 100;
  canvas->drawRoundRect(8, 58, 112, 12, 5, C_GRAY);
  uint16_t bc = rssi >= -58 ? C_OK : (rssi >= -75 ? C_GOLD : C_LOCAL);
  if (pct > 0) canvas->fillRoundRect(10, 60, pct * 108 / 100, 8, 3, bc);
  const char* msg; uint16_t mc;
  if (rssi >= -45)      { msg = "ESTA AQUI!"; mc = C_HEART; }
  else if (rssi >= -58) { msg = "FERVENDO!";  mc = C_HEART; }
  else if (rssi >= -70) { msg = "QUENTE";     mc = C_FOOD; }
  else if (rssi >= -82) { msg = "MORNO";      mc = C_GOLD; }
  else if (rssi >= -92) { msg = "FRIO";       mc = C_LOCAL; }
  else                  { msg = "GELADO";     mc = C_TEAR; }
  drawCenter(msg, 76, mc, 2);
  float dist = powf(10.0f, (-59.0f - rssi) / 25.0f);
  char db[32]; snprintf(db, sizeof(db), "~%.1f m  %s", dist, trend >= 3 ? "chegando" : (trend <= -3 ? "afastando" : "estavel"));
  drawCenter(db, 100, C_WHITE, 1);
}

static void labBleRadar() {
  static LabScanCB cb;
  NimBLEDevice::init("ChaveiroRadar");
  labStartScan(&cb);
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
      if (labB.e2 && n > 0) { strncpy(track, list[sel].addr, 17); track[17] = 0; tracking = true; trendAt = 0; }
    } else if (labB.e2 || labB.eb) tracking = false;

    uint32_t t = millis();
    if (t - lastDraw >= 100) {
      lastDraw = t;
      canvas->fillScreen(C_BG);
      canvas->setTextSize(1);
      if (!tracking) {
        canvas->setTextColor(pal.glowCol); canvas->setCursor(2, 3);
        canvas->print("RADAR BLE: "); canvas->print(n);
        canvas->setTextColor(C_GRAY); canvas->setCursor(98, 3); canvas->print("B:sai");
        canvas->drawFastHLine(0, 12, 128, C_TRACK);
        int first = sel - 3; if (first > n - 8) first = n - 8; if (first < 0) first = 0;
        for (int i = first; i < n && i < first + 8; i++) {
          int y = 15 + (i - first) * 12;
          int pct = (list[i].rssi + 100) * 100 / 60; if (pct < 0) pct = 0; if (pct > 100) pct = 100;
          uint16_t bc = list[i].rssi >= -55 ? 0x0320 : (list[i].rssi >= -70 ? 0x4200 : C_CARD);
          canvas->fillRect(0, y, pct * 128 / 100, 11, bc);
          if (i == sel) canvas->drawRect(0, y, 128, 11, pal.mainCol);
          char nm[24], row[32]; labDevLabel(list[i], nm, sizeof(nm));
          snprintf(row, sizeof(row), "%-11s %4d", nm, list[i].rssi);
          canvas->setTextColor(C_WHITE); canvas->setCursor(3, y + 2); canvas->print(row);
        }
        if (n == 0) { drawCenter("Procurando...", 54, C_GRAY, 1); drawCenter("(deixe um celular", 70, C_GRAY, 1); drawCenter("anunciando BLE)", 80, C_GRAY, 1); }
        canvas->setTextColor(C_GRAY); canvas->setCursor(2, 118); canvas->print("K1:desce K2:rastrear");
      } else {
        LabDev cur; memset(&cur, 0, sizeof(cur)); bool found = false;
        for (int i = 0; i < n; i++) if (strcmp(list[i].addr, track) == 0) { cur = list[i]; found = true; break; }
        char nm[24]; if (found) labDevLabel(cur, nm, sizeof(nm)); else snprintf(nm, sizeof(nm), "%s", track + 9);
        labDrawHotCold("Alvo: ", nm, found, cur.rssi, trendRef, trend, trendAt);
        drawCenter("K2/BOOT: voltar", 118, C_GRAY, 1);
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
  labStartScan(&cb);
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
      else if (labHoldTap(holdK2) && n > 0) { strncpy(track, list[sel].addr, 17); track[17] = 0; tracking = true; trendAt = 0; }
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
        canvas->setTextColor(pal.glowCol); canvas->setCursor(2, 3); canvas->print("AMIGOS: "); canvas->print(n);
        canvas->setTextColor(C_GRAY); canvas->setCursor(94, 3); canvas->print("B:sai");
        canvas->drawFastHLine(0, 12, 128, C_TRACK);
        int first = sel - 3; if (first > n - 8) first = n - 8; if (first < 0) first = 0;
        for (int i = first; i < n && i < first + 8; i++) {
          int y = 15 + (i - first) * 12;
          int fi = labFriendFindIdx(list[i].addr);
          int pct = (list[i].rssi + 100) * 100 / 60; if (pct < 0) pct = 0; if (pct > 100) pct = 100;
          uint16_t bc = fi >= 0 ? (list[i].rssi >= -60 ? C_PINK : 0x4010) : (list[i].rssi >= -55 ? 0x0320 : (list[i].rssi >= -70 ? 0x4200 : C_CARD));
          canvas->fillRect(0, y, pct * 128 / 100, 11, bc);
          if (i == sel) canvas->drawRect(0, y, 128, 11, pal.mainCol);
          char row[32];
          if (fi >= 0) snprintf(row, sizeof(row), "<3 %-9s %4d", labFriends[fi].nick, list[i].rssi);
          else { char nm[24]; labDevLabel(list[i], nm, sizeof(nm)); snprintf(row, sizeof(row), "%-11s %4d", nm, list[i].rssi); }
          canvas->setTextColor(C_WHITE); canvas->setCursor(3, y + 2); canvas->print(row);
        }
        if (n == 0) drawCenter("Ninguem por perto", 54, C_GRAY, 1);
        canvas->setTextColor(C_GRAY); canvas->setCursor(2, 118); canvas->print("K1:desce K2:rastrear");
      } else {
        LabDev cur; memset(&cur, 0, sizeof(cur)); bool found = false;
        for (int i = 0; i < n; i++) if (strcmp(list[i].addr, track) == 0) { cur = list[i]; found = true; break; }
        int fi = labFriendFindIdx(track);
        char nm[16]; if (fi >= 0) snprintf(nm, sizeof(nm), "%s", labFriends[fi].nick);
        else if (found) labDevLabel(cur, nm, sizeof(nm)); else snprintf(nm, sizeof(nm), "%s", track + 9);
        labDrawHotCold("Alvo: ", nm, found, cur.rssi, trendRef, trend, trendAt);
        drawCenter("K2/BOOT: voltar", 118, C_GRAY, 1);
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
    NimBLEAdvertisementData advData;
    advData.setFlags(0x06);
    advData.setManufacturerData(std::string((char*)buf, 6));
    adv->stop();
    adv->setAdvertisementData(advData);
    adv->start();
  };
  sendMyData();
  sc->start(0, nullptr, false);
  labBleMark(3);
  labWaitRelease();

  EyePalette pal = PALETTES[pet.eyeColor];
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
      drawCenter("DUELO DE SINAL", 4, pal.glowCol, 1);
      canvas->drawFastHLine(0, 13, 128, C_TRACK);

      bool haveOpp; uint16_t oScore; int oRssi;
      portENTER_CRITICAL(&labDuelMux);
      haveOpp = (labDuelOppId != 0 && t - labDuelOppSeen < 4000);
      oScore = labDuelOppScore; oRssi = labDuelOppRssi;
      portEXIT_CRITICAL(&labDuelMux);

      canvas->setTextColor(C_WHITE); canvas->setCursor(4, 20); canvas->print("Voce");
      canvas->drawRoundRect(4, 30, 56, 10, 4, C_GRAY);
      canvas->fillRoundRect(5, 31, (int)(54 * myScore / 100), 8, 3, C_PINK);
      canvas->setCursor(4, 44); canvas->print((int)myScore); canvas->print("%");

      canvas->setTextColor(haveOpp ? C_WHITE : C_GRAY); canvas->setCursor(68, 20); canvas->print(haveOpp ? "Parceiro" : "Parceiro?");
      canvas->drawRoundRect(68, 30, 56, 10, 4, C_GRAY);
      if (haveOpp) canvas->fillRoundRect(69, 31, (int)(54 * oScore / 100), 8, 3, 0x4A5F);
      canvas->setCursor(68, 44); if (haveOpp) canvas->print((int)oScore); else canvas->print("--"); canvas->print(haveOpp ? "%" : "");

      if (!haveOpp) { drawCenter("Procurando par...", 60, C_GRAY, 1); drawCenter("(outro chaveiro no Duelo)", 72, C_GRAY, 1); }
      else {
        const char* msg; uint16_t mc;
        if (oRssi >= -55) { msg = "PERTINHO!"; mc = C_HEART; }
        else if (oRssi >= -70) { msg = "Quase la"; mc = C_FOOD; }
        else { msg = "Aproximem-se"; mc = C_GOLD; }
        drawCenter(msg, 62, mc, 1);
      }
      if (winAt != 0) {
        int hop = (int)(4 * fabsf(sinf(t / 150.0f)));
        drawCenter("ENCHERAM JUNTOS!", 86 - hop, C_GOLD, 1);
        for (int i = 0; i < 5; i++) drawMiniHeart(10 + i * 24, 104 - ((int)(t / 40 + i * 13) % 40), i % 2 ? C_HEART : C_PINK);
      } else {
        drawCenter("Fiquem perto p/ encher", 92, C_GRAY, 1);
      }
      drawCenter("BOOT: sair", 118, C_GRAY, 1);
      pushCanvas();
    }
    delay(8);
  }
}

// ---- falha anterior do BLE: mostra o motivo ----
static void labShowFail() {
  canvas->fillScreen(C_BG);
  drawCenter("BLE FALHOU", 6, C_HEART, 2);
  canvas->setTextSize(1); canvas->setTextColor(C_WHITE);
  canvas->setCursor(4, 34); canvas->print("Fase / motivo:");
  canvas->setTextColor(C_GOLD); canvas->setCursor(4, 46); canvas->print(labFailMsg);
  canvas->setTextColor(C_WHITE); canvas->setCursor(4, 64);
  canvas->print("Heap: "); canvas->print((int)(ESP.getFreeHeap() / 1024)); canvas->print(" KB");
  drawCenter("Me mande essa tela", 88, C_PINK, 1);
  drawCenter("Seguindo p/ o bichinho", 112, C_GRAY, 1);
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
  if (st == 1 && tool >= 1 && tool <= 6) {
    lp.putUChar("bleSt", 2); lp.end();         // se travar daqui pra frente, o proximo boot avisa
    labLoadPrefs();
    switch (tool) {
      case 1: labBleChat(); break;
      case 2: labBleRadar(); break;
      case 3: labBleBeacon(); break;
      case 4: labBleMail(); break;
      case 5: labBleFriends(); break;
      default: labBleDuel(); break;
    }
  }
  lp.end();
}

static void labLaunchBle(uint8_t tool) {
  labMsg("Entrando no modo BLE...");
  if (labApOn) WiFi.softAPdisconnect(true);
  savePetStats();
  Preferences lp; lp.begin("lab", false);
  lp.putUChar("bleTool", tool); lp.putUChar("bleSt", 1);
  lp.end();
  delay(300);
  ESP.restart();
}

// ============================================================================
//  MODO NORMAL DO LAB (Wi-Fi + nomes + info)
// ============================================================================
static const char* LAB_ITEMS[] = {"Scan Wi-Fi", "Canais 2.4G", "AP de teste", "BLE: Chat",
                                  "BLE: Radar", "BLE: Anunciar", "BLE: Correio", "BLE: Amigos",
                                  "BLE: Duelo", "Nome do BLE", "Info do sistema", "Sair"};
#define LAB_N 12

static bool labActive = false, labWait = false;
static uint32_t labComboAt = 0, labLastDraw = 0;
static int labSel = 0;
static String labPrevSsid, labPrevIp; static bool labPrevMqtt = false;

// ---- Wi-Fi: lista e detalhes ----
struct LabNet { char ssid[33]; uint8_t bssid[6]; int rssi; int ch; int enc; };
static LabNet labNets[20];
static int labNetN = 0, labNetSel = 0;
static uint8_t labCh[14];

static const char* labEncName(int e) {
  switch (e) {
    case WIFI_AUTH_OPEN:            return "Aberta";
    case WIFI_AUTH_WEP:             return "WEP";
    case WIFI_AUTH_WPA_PSK:         return "WPA";
    case WIFI_AUTH_WPA2_PSK:        return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/WPA2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-Enterprise";
    case WIFI_AUTH_WPA3_PSK:        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/WPA3";
    default:                        return "Outra";
  }
}

static void labScanWifi() {
  labMsg("Escaneando Wi-Fi...");
  int n = WiFi.scanNetworks(false, true);
  labNetN = 0;
  for (int i = 0; i < n && labNetN < 20; i++) {
    LabNet& x = labNets[labNetN++];
    strncpy(x.ssid, WiFi.SSID(i).c_str(), 32); x.ssid[32] = 0;
    uint8_t* b = WiFi.BSSID(i);
    if (b) memcpy(x.bssid, b, 6); else memset(x.bssid, 0, 6);
    x.rssi = WiFi.RSSI(i); x.ch = WiFi.channel(i); x.enc = WiFi.encryptionType(i);
  }
  WiFi.scanDelete();
  labNetSel = 0; labView = LV_WLIST;
}

static void labScanChannels() {
  labMsg("Medindo canais...");
  int n = WiFi.scanNetworks(false, true);
  memset(labCh, 0, sizeof(labCh));
  for (int i = 0; i < n; i++) { int c = WiFi.channel(i); if (c >= 1 && c <= 13) labCh[c]++; }
  WiFi.scanDelete();
  labView = LV_CHAN;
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
  labPrevMqtt = mqtt.connected();
  if (WiFi.status() == WL_CONNECTED) { labPrevSsid = WiFi.SSID(); labPrevIp = WiFi.localIP().toString(); }
  else { labPrevSsid = ""; labPrevIp = ""; }
  wifiScanning = false; WiFi.scanDelete();
  if (mqtt.connected()) mqtt.disconnect();
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
}

static void labExit() {
  if (labApOn) WiFi.softAPdisconnect(true);
  labMsg("Voltando...");
  savePetStats();
  delay(300);
  ESP.restart();
}

static void labRun() {
  switch (labSel) {
    case 0: labScanWifi(); break;
    case 1: labScanChannels(); break;
    case 2: labApSel = 0; labView = LV_AP; break;
    case 3: labLaunchBle(1); break;
    case 4: labLaunchBle(2); break;
    case 5: labLaunchBle(3); break;
    case 6: labEditStart(2); break;             // compoe a mensagem, depois entra sozinho no Correio
    case 7: labLaunchBle(5); break;
    case 8: labLaunchBle(6); break;
    case 9: labEditStart(1); break;
    case 10: labView = LV_INFO; break;
    case 11: labExit(); break;
  }
}

// ---- desenho ----
static void labDrawMenu() {
  EyePalette pal = PALETTES[pet.eyeColor];
  drawCenter("LAB 2.4G / BLE", 3, pal.glowCol, 1);
  int first = labSel - 3; if (first > LAB_N - 7) first = LAB_N - 7; if (first < 0) first = 0;
  for (int i = first; i < LAB_N && i < first + 7; i++) {
    int y = 17 + (i - first) * 14; bool sel = (i == labSel);
    if (sel) { canvas->fillRoundRect(4, y - 2, 120, 13, 4, C_CARD2); canvas->drawRoundRect(4, y - 2, 120, 13, 4, pal.mainCol); }
    canvas->setTextColor(sel ? C_WHITE : C_GRAY); canvas->setCursor(10, y + 1); canvas->print(LAB_ITEMS[i]);
    if (i == 2 && labApOn) { canvas->setTextColor(C_OK); canvas->setCursor(100, y + 1); canvas->print("ON"); }
  }
  if (first > 0) canvas->fillTriangle(120, 14, 124, 14, 122, 11, C_GRAY);
  if (first + 7 < LAB_N) canvas->fillTriangle(120, 113, 124, 113, 122, 116, C_GRAY);
  drawCenter("K1:desce K2:ok B:sair", 118, C_GRAY, 1);
}

static void labDrawWlist() {
  EyePalette pal = PALETTES[pet.eyeColor];
  labHeader(String("Wi-Fi: ") + labNetN + " redes");
  if (labNetN == 0) drawCenter("Nenhuma rede", 56, C_GRAY, 1);
  int first = labNetSel - 4; if (first > labNetN - 9) first = labNetN - 9; if (first < 0) first = 0;
  for (int i = first; i < labNetN && i < first + 9; i++) {
    int y = 17 + (i - first) * 10; bool sel = (i == labNetSel);
    if (sel) { canvas->fillRect(0, y - 1, 128, 10, C_CARD2); canvas->drawRect(0, y - 1, 128, 10, pal.mainCol); }
    char row[28];
    snprintf(row, sizeof(row), "%-10.10s %4d c%-2d%s", labNets[i].ssid[0] ? labNets[i].ssid : "(oculta)",
             labNets[i].rssi, labNets[i].ch, labNets[i].enc == WIFI_AUTH_OPEN ? "" : "*");
    canvas->setTextColor(sel ? C_WHITE : C_GRAY); canvas->setCursor(2, y); canvas->print(row);
  }
  drawCenter("K1:desce K2:ver B:sai", 118, C_GRAY, 1);
}

static void labDrawWdet() {
  EyePalette pal = PALETTES[pet.eyeColor];
  LabNet& x = labNets[labNetSel];
  labHeader("DETALHES DA REDE");
  canvas->setTextSize(1);
  canvas->setTextColor(C_GRAY); canvas->setCursor(2, 17); canvas->print("Nome:");
  canvas->setTextColor(C_WHITE);
  String nm = x.ssid[0] ? stripAccents(String(x.ssid)) : String("(oculta)");
  canvas->setCursor(2, 27); canvas->print(nm.substring(0, 21));
  if (nm.length() > 21) { canvas->setCursor(2, 37); canvas->print(nm.substring(21)); }
  char mac[20];
  snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X", x.bssid[0], x.bssid[1], x.bssid[2], x.bssid[3], x.bssid[4], x.bssid[5]);
  canvas->setTextColor(C_GRAY); canvas->setCursor(2, 50); canvas->print("MAC (BSSID):");
  canvas->setTextColor(C_WHITE); canvas->setCursor(2, 60); canvas->print(mac);
  canvas->setTextColor(C_GRAY); canvas->setCursor(2, 74); canvas->print("Canal: "); canvas->setTextColor(C_WHITE); canvas->print(x.ch);
  canvas->setTextColor(C_GRAY); canvas->setCursor(2, 84); canvas->print("Sinal: "); canvas->setTextColor(C_WHITE); canvas->print(x.rssi); canvas->print(" dBm");
  int pct = (x.rssi + 100) * 100 / 60; if (pct < 0) pct = 0; if (pct > 100) pct = 100;
  canvas->drawRoundRect(2, 94, 124, 7, 3, C_GRAY);
  if (pct > 0) canvas->fillRoundRect(3, 95, pct * 122 / 100, 5, 2, x.rssi >= -60 ? C_OK : (x.rssi >= -75 ? C_GOLD : C_LOCAL));
  canvas->setTextColor(C_GRAY); canvas->setCursor(2, 106); canvas->print("Seguranca: "); canvas->setTextColor(pal.glowCol); canvas->print(labEncName(x.enc));
  drawCenter("Qualquer tecla: voltar", 118, C_GRAY, 1);
}

static void labDrawChan() {
  labHeader("Canais ocupados");
  for (int c = 1; c <= 13; c++) {
    int h = min((int)labCh[c] * 10, 78), x = 4 + (c - 1) * 9;
    uint16_t col = (c == 1 || c == 6 || c == 11) ? C_OK : C_LOCAL;
    canvas->drawRect(x, 22, 7, 80, C_TRACK);
    if (h > 0) canvas->fillRect(x, 102 - h, 7, h, col);
    canvas->setTextColor(C_GRAY); canvas->setCursor(x + 1, 106); canvas->print(c % 10);
  }
  drawCenter("Verde: 1, 6 e 11", 118, C_GRAY, 1);
}

static void labDrawAp() {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->setTextSize(1);
  canvas->setTextColor(pal.glowCol); canvas->setCursor(2, 2); canvas->print("AP DE TESTE");
  canvas->setTextColor(labApOn ? C_OK : C_GRAY); canvas->setCursor(106, 2); canvas->print(labApOn ? "ON" : "OFF");
  canvas->drawFastHLine(0, 11, 128, C_TRACK);
  canvas->setTextColor(C_WHITE); canvas->setCursor(2, 15); canvas->print(labApName);
  canvas->setTextColor(C_GRAY);
  canvas->setCursor(2, 25); canvas->print(labApOpen ? "Sem senha (aberta)" : "Senha: 12345678");
  canvas->setCursor(2, 35); canvas->print("IP 192.168.4.1  c6");
  if (labApOn) {
    canvas->setTextColor(C_GOLD); canvas->setCursor(2, 47);
    canvas->print("Conectados: "); canvas->print(labCliN);
    if (labCliN == 0) { canvas->setTextColor(C_GRAY); canvas->setCursor(2, 58); canvas->print("(ninguem ainda)"); }
    for (int i = 0; i < labCliN && i < 4; i++) {
      char ip[20], row[32];
      if (labCli[i].ip) snprintf(ip, sizeof(ip), "%u.%u.%u.%u", (unsigned)(labCli[i].ip & 255), (unsigned)((labCli[i].ip >> 8) & 255),
                                 (unsigned)((labCli[i].ip >> 16) & 255), (unsigned)((labCli[i].ip >> 24) & 255));
      else snprintf(ip, sizeof(ip), "sem IP");
      snprintf(row, sizeof(row), "%-11s %02X:%02X:%02X", ip, labCli[i].mac[3], labCli[i].mac[4], labCli[i].mac[5]);
      canvas->setTextColor(C_WHITE); canvas->setCursor(2, 58 + i * 10); canvas->print(row);
    }
  } else {
    canvas->setTextColor(C_GRAY); canvas->setCursor(2, 50); canvas->print("Ligue para ver quem");
    canvas->setCursor(2, 60); canvas->print("conecta (IP e MAC).");
  }
  const char* opt[3] = {labApOn ? "Desligar AP" : "Ligar AP", "Editar nome", labApOpen ? "Senha: NENHUMA" : "Senha: 12345678"};
  for (int i = 0; i < 3; i++) {
    int y = 100 + i * 9;
    if (i == labApSel) { canvas->fillRect(0, y - 1, 128, 9, C_CARD2); canvas->drawRect(0, y - 1, 128, 9, pal.mainCol); }
    canvas->setTextColor(i == labApSel ? C_WHITE : C_GRAY); canvas->setCursor(4, y); canvas->print(opt[i]);
  }
}

static void labDrawEdit() {
  EyePalette pal = PALETTES[pet.eyeColor];
  const char* titles[4] = {"NOME DA REDE (AP)", "NOME DO BLE", "MENSAGEM DO CORREIO", "APELIDO DO AMIGO"};
  labHeader(titles[labEditTarget]);
  canvas->setTextSize(1);
  canvas->setTextColor(C_WHITE); canvas->setCursor(2, 20); canvas->print(labEditBuf);
  if ((millis() / 400) % 2 == 0) canvas->print("_");
  canvas->setTextColor(C_GRAY); canvas->setCursor(100, 30); canvas->print((int)labEditBuf.length()); canvas->print("/"); canvas->print(labEditMax);
  canvas->fillRoundRect(40, 46, 48, 48, 8, C_CARD2);
  canvas->drawRoundRect(40, 46, 48, 48, 8, pal.mainCol);
  if (labEditIdx < LAB_NCH) drawCenter(labWheelLabel(labEditIdx), 56, C_WHITE, 4);
  else if (labEditIdx == LAB_NCH) drawCenter("APAGAR", 66, C_FOOD, 1);
  else if (labEditIdx == LAB_NCH + 1) drawCenter("SALVAR", 66, C_OK, 1);
  else drawCenter("CANCELAR", 66, C_HEART, 1);
  canvas->setTextColor(C_GRAY); canvas->setTextSize(2);
  canvas->setCursor(10, 62); canvas->print(labWheelLabel((labEditIdx + LAB_WHEEL - 1) % LAB_WHEEL));
  canvas->setCursor(100, 62); canvas->print(labWheelLabel((labEditIdx + 1) % LAB_WHEEL));
  canvas->setTextSize(1);
  drawCenter("K1:> K2:< B:escolhe", 104, C_GRAY, 1);
  drawCenter("Role ate SALVAR", 116, C_GRAY, 1);
}

static void labDrawInfo() {
  labHeader("INFO DO SISTEMA");
  canvas->setTextSize(1);
  int y = 18;
  auto line = [&](const String& s, uint16_t col) { canvas->setTextColor(col); canvas->setCursor(2, y); canvas->print(s); y += 10; };
  line(String("Reset: ") + labResetName(), C_WHITE);
  line(String("Heap: ") + (int)(ESP.getFreeHeap() / 1024) + "K  max " + (int)(ESP.getMaxAllocHeap() / 1024) + "K", C_WHITE);
  line(String("MAC ") + WiFi.macAddress(), C_WHITE);
  line("Antes do LAB:", C_GRAY);
  line(labPrevSsid.length() ? stripAccents(labPrevSsid).substring(0, 21) : String("sem Wi-Fi"), C_GOLD);
  line(labPrevIp.length() ? String("IP ") + labPrevIp : String("sem IP"), C_GOLD);
  line(String("MQTT: ") + (labPrevMqtt ? "conectado" : "off"), C_WHITE);
  line(String("Amigos salvos: ") + labFriendCount, C_WHITE);
  line("BLE ultima falha:", C_GRAY);
  line(labFailMsg.length() ? labFailMsg : String("nenhuma"), labFailMsg.length() ? C_HEART : C_OK);
  drawCenter("Qualquer tecla: voltar", 118, C_GRAY, 1);
}

static void labDraw() {
  canvas->fillScreen(C_BG);
  canvas->setTextSize(1);
  switch (labView) {
    case LV_MENU:  labDrawMenu(); break;
    case LV_WLIST: labDrawWlist(); break;
    case LV_WDET:  labDrawWdet(); break;
    case LV_CHAN:  labDrawChan(); break;
    case LV_AP:    labDrawAp(); break;
    case LV_EDIT:  labDrawEdit(); break;
    case LV_INFO:  labDrawInfo(); break;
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
      if (labB.e2 && labNetN > 0) labView = LV_WDET;
      if (labB.eb) labView = LV_MENU;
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
    case LV_WDET:  if (any) labView = LV_WLIST; break;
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
  if (t - labLastDraw > 100) { labLastDraw = t; labDraw(); }
}

// Chame na PRIMEIRA linha do loop():   if (labPoll()) return;
static bool labPoll() {
  if (labActive) { labTick(); delay(5); return true; }
  bool both = (digitalRead(BTN_K1) == LOW) && (digitalRead(BTN_K2) == LOW);
  if (both && currentApp == APP_PET && !screenSleeping) {
    if (!labComboAt) labComboAt = millis();
    else if (millis() - labComboAt > 700) { labEnter(); return true; }
  } else {
    labComboAt = 0;
  }
  return false;
}
