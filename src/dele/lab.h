#pragma once
// ============================================================================
// LAB 2.4G / BLE  -  menu secreto do chaveiro DELE
// Entrada: segure K1+K2 JUNTOS por 0,7 s na tela do bichinho.
// Dentro: K1 = descer | K2 = selecionar | BOOT = voltar/sair.
// Incluir com  #include "lab.h"  DEPOIS de handleWifiAndMqtt() (usa os helpers
// de desenho, canvas, pet, mqtt, wifiScanning, savePetStats do main.cpp).
// Sair do LAB reinicia o chaveiro (volta limpo pro bichinho).
// ============================================================================
#include <NimBLEDevice.h>

static bool labActive = false, labWait = false, labApOn = false;
static bool labBleAdv = false, labBleInit = false;
static bool labP1 = false, labP2 = false, labPB = false;
static uint32_t labComboAt = 0, labLastBtn = 0, labLastDraw = 0;
static int labSel = 0, labView = 0;   // view: 0 menu, 1 lista, 2 canais, 3 info
static int labN = 0;
static String labTitle, labLines[10];
static uint8_t labCh[14];
static const char* LAB_ITEMS[6] = {"Scan Wi-Fi", "Canais 2.4G", "AP de teste",
                                   "Scan BLE", "Beacon BLE", "Sair"};

static void labMsg(const char* m) {
  canvas->fillScreen(C_BG);
  drawCenter(m, 58, C_GOLD, 1);
  pushCanvas();
}

static void labEnter() {
  labActive = true; labWait = true; labSel = 0; labView = 0;
  wifiScanning = false; WiFi.scanDelete();
  if (mqtt.connected()) mqtt.disconnect();
  WiFi.disconnect();
  WiFi.mode(WIFI_STA);
  esp_wifi_set_ps(WIFI_PS_NONE);
}

static void labExit() {
  if (labApOn) WiFi.softAPdisconnect(true);
  labMsg("Voltando...");
  savePetStats();
  delay(300);
  ESP.restart();
}

static void labScanWifi() {
  labMsg("Escaneando Wi-Fi...");
  int n = WiFi.scanNetworks(false, true);
  labTitle = "Wi-Fi 2.4G: " + String(max(n, 0));
  labN = 0;
  for (int i = 0; i < n && i < 10; i++) {
    String s = stripAccents(WiFi.SSID(i));
    if (s.length() == 0) s = "(oculta)";
    if (s.length() > 10) s = s.substring(0, 10);
    labLines[labN++] = s + " " + String(WiFi.RSSI(i)) + " c" + String(WiFi.channel(i)) +
                       (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "" : "*");
  }
  WiFi.scanDelete();
  labView = 1;
}

static void labScanChannels() {
  labMsg("Medindo canais...");
  int n = WiFi.scanNetworks(false, true);
  memset(labCh, 0, sizeof(labCh));
  for (int i = 0; i < n; i++) {
    int c = WiFi.channel(i);
    if (c >= 1 && c <= 13) labCh[c]++;
  }
  labTitle = "Canais ocupados";
  WiFi.scanDelete();
  labView = 2;
}

static void labToggleAp() {
  if (!labApOn) {
    WiFi.mode(WIFI_AP_STA);
    labApOn = WiFi.softAP("Chaveiro-Lab", "12345678", 6);
  } else {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    labApOn = false;
  }
  labView = 3;
}

static void labBleBegin() {
  if (!labBleInit) { NimBLEDevice::init("Chaveiro-Lab"); labBleInit = true; }
}

static void labScanBle() {
  labMsg("Escaneando BLE 4s...");
  labBleBegin();
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setActiveScan(true); sc->setInterval(100); sc->setWindow(99);
  NimBLEScanResults r = sc->start(4, false);
  labTitle = "BLE: " + String(r.getCount());
  labN = 0;
  for (int i = 0; i < (int)r.getCount() && i < 10; i++) {
    NimBLEAdvertisedDevice d = r.getDevice(i);
    String nm = stripAccents(String(d.getName().c_str()));
    if (nm.length() == 0) nm = String(d.getAddress().toString().c_str());
    if (nm.length() > 14) nm = nm.substring(0, 14);
    labLines[labN++] = nm + " " + String(d.getRSSI());
  }
  sc->clearResults();
  labView = 1;
}

static void labToggleBleAdv() {
  labBleBegin();
  NimBLEAdvertising* a = NimBLEDevice::getAdvertising();
  if (!labBleAdv) { a->start(); labBleAdv = true; }
  else            { a->stop();  labBleAdv = false; }
  labView = 3;
}

static void labRun() {
  switch (labSel) {
    case 0: labScanWifi(); break;
    case 1: labScanChannels(); break;
    case 2: labToggleAp(); break;
    case 3: labScanBle(); break;
    case 4: labToggleBleAdv(); break;
    case 5: labExit(); break;
  }
}

static void labDraw() {
  EyePalette pal = PALETTES[pet.eyeColor];
  canvas->fillScreen(C_BG);
  canvas->setTextSize(1);

  if (labView == 0) {
    drawCenter("LAB 2.4G / BLE", 4, pal.glowCol, 1);
    for (int i = 0; i < 6; i++) {
      int y = 20 + i * 15;
      bool sel = (i == labSel);
      if (sel) {
        canvas->fillRoundRect(6, y - 3, 116, 14, 4, C_CARD2);
        canvas->drawRoundRect(6, y - 3, 116, 14, 4, pal.mainCol);
      }
      canvas->setTextColor(sel ? C_WHITE : C_GRAY);
      canvas->setCursor(12, y);
      canvas->print(LAB_ITEMS[i]);
      if ((i == 2 && labApOn) || (i == 4 && labBleAdv)) {
        canvas->setTextColor(C_OK);
        canvas->setCursor(100, y);
        canvas->print("ON");
      }
    }
    drawCenter("K1:Desce K2:OK B:Sair", 118, C_GRAY, 1);

  } else if (labView == 1) {
    drawCenter(labTitle, 3, pal.glowCol, 1);
    canvas->setTextColor(C_WHITE);
    for (int i = 0; i < labN; i++) {
      canvas->setCursor(2, 16 + i * 10);
      canvas->print(labLines[i]);
    }
    if (labN == 0) drawCenter("Nada encontrado", 56, C_GRAY, 1);
    drawCenter("Qualquer tecla: voltar", 118, C_GRAY, 1);

  } else if (labView == 2) {
    drawCenter(labTitle, 3, pal.glowCol, 1);
    for (int c = 1; c <= 13; c++) {
      int h = min((int)labCh[c] * 10, 78);
      int x = 4 + (c - 1) * 9;
      uint16_t col = (c == 1 || c == 6 || c == 11) ? C_OK : C_LOCAL;
      canvas->drawRect(x, 22, 7, 80, C_TRACK);
      if (h > 0) canvas->fillRect(x, 102 - h, 7, h, col);
      canvas->setTextColor(C_GRAY);
      canvas->setCursor(x + 1, 106);
      canvas->print(c % 10);
    }
    drawCenter("Verde: 1, 6 e 11", 118, C_GRAY, 1);

  } else {
    if (labSel == 2) {
      drawCenter(labApOn ? "AP de teste: ON" : "AP de teste: OFF", 6, labApOn ? C_OK : C_GRAY, 1);
      if (labApOn) {
        drawCenter("Rede: Chaveiro-Lab", 30, C_WHITE, 1);
        drawCenter("Senha: 12345678", 44, C_WHITE, 1);
        drawCenter("IP: 192.168.4.1", 58, C_WHITE, 1);
        drawCenter("Canal: 6", 72, C_WHITE, 1);
        drawCenter("Conectados: " + String(WiFi.softAPgetStationNum()), 90, C_GOLD, 1);
      }
    } else {
      drawCenter(labBleAdv ? "Beacon BLE: ON" : "Beacon BLE: OFF", 6, labBleAdv ? C_OK : C_GRAY, 1);
      if (labBleAdv) {
        drawCenter("Nome: Chaveiro-Lab", 36, C_WHITE, 1);
        drawCenter("Procure no celular", 56, C_GRAY, 1);
        drawCenter("(app nRF Connect)", 68, C_GRAY, 1);
      }
    }
    drawCenter("Qualquer tecla: voltar", 118, C_GRAY, 1);
  }
  pushCanvas();
}

static void labTick() {
  uint32_t t = millis();
  bool k1 = !digitalRead(BTN_K1), k2 = !digitalRead(BTN_K2), kb = !digitalRead(BTN_BOOT);
  bool e1 = k1 && !labP1, e2 = k2 && !labP2, eb = kb && !labPB;
  labP1 = k1; labP2 = k2; labPB = kb;

  if (labWait) {                       // espera soltar os botoes da entrada
    if (!k1 && !k2 && !kb) labWait = false;
  } else if (t - labLastBtn > 180 && (e1 || e2 || eb)) {
    labLastBtn = t;
    if (labView == 0) {
      if (e1) labSel = (labSel + 1) % 6;
      if (e2) labRun();
      if (eb) labExit();
    } else {
      labView = 0;
    }
    labLastDraw = 0;
  }

  if (t - labLastDraw > 250) { labLastDraw = t; labDraw(); }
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
