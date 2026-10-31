#define ENABLE_USER_AUTH
#define ENABLE_DATABASE

#include <Adafruit_Fingerprint.h>
#include <FirebaseClient.h>
#include <U8g2lib.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "secrets.h"


#define ATM_ID "ATM0001"

// DY50: TX -> GPIO16, RX -> GPIO17.
HardwareSerial fingerprintSerial(2);
Adafruit_Fingerprint finger(&fingerprintSerial);

// ERM12864SBS-6 / ST7920 serial mode. LCD PSB -> GND.
U8G2_ST7920_128X64_F_SW_SPI lcd(
  U8G2_R0,
  18,  // Clock -> LCD E
  23,  // Data  -> LCD R/W
  5,   // CS    -> LCD RS
  4    // Reset -> LCD RST
);

UserAuth firebaseUser(
  FIREBASE_API_KEY,
  FIREBASE_USER_EMAIL,
  FIREBASE_USER_PASSWORD,
  3000
);
FirebaseApp firebaseApp;
WiFiClientSecure firebaseSslClient;
using AsyncClient = AsyncClientClass;
AsyncClient firebaseClient(firebaseSslClient);
RealtimeDatabase database;

bool firebaseStarted = false;
bool wifiWasConnected = false;
bool fingerLatched = false;
unsigned long lastWiFiReconnectAttempt = 0;
unsigned long lastScanAttempt = 0;


// -----------------------------------------------------------------------------
// LCD
// -----------------------------------------------------------------------------

void drawCentered(const String &text, int baselineY) {
  int x = (lcd.getDisplayWidth() - lcd.getStrWidth(text.c_str())) / 2;
  if (x < 0) x = 0;
  lcd.drawStr(x, baselineY, text.c_str());
}

void showScreen(
  const String &line1,
  const String &line2 = "",
  const String &line3 = ""
) {
  lcd.clearBuffer();
  lcd.setDrawColor(1);
  lcd.setFontMode(1);
  lcd.setFontPosBaseline();

  if (line3.length() == 0) {
    lcd.setFont(u8g2_font_helvB10_tr);
    drawCentered(line1, 27);
    drawCentered(line2, 52);
  } else {
    lcd.setFont(u8g2_font_helvB08_tr);
    drawCentered(line1, 17);
    drawCentered(line2, 38);
    drawCentered(line3, 59);
  }
  lcd.sendBuffer();
}

void showReadyScreen() {
  showScreen("INSTA-PAY", "PLACE FINGER");
}


// -----------------------------------------------------------------------------
// WI-FI AND FIREBASE
// -----------------------------------------------------------------------------

bool connectWiFi(unsigned long timeoutMs = 20000) {
  if (WiFi.status() == WL_CONNECTED) return true;

  showScreen("CONNECTING", "WI-FI");
  Serial.print("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long startedAt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startedAt < timeoutMs) {
    Serial.print(".");
    delay(300);
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WI-FI CONNECTION FAILED.");
    showScreen("WI-FI ERROR", "CHECK NETWORK");
    return false;
  }

  wifiWasConnected = true;
  Serial.print("WI-FI CONNECTED. Local IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

void startFirebase() {
  if (firebaseStarted) return;

  // Prototype setting. For production, install and verify the CA certificate.
  firebaseSslClient.setInsecure();
  initializeApp(firebaseClient, firebaseApp, getAuth(firebaseUser));
  firebaseApp.getApp<RealtimeDatabase>(database);
  database.url(FIREBASE_DATABASE_URL);
  firebaseStarted = true;
}

void maintainConnections() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiWasConnected) {
      wifiWasConnected = true;
      Serial.println("WI-FI RECONNECTED.");
    }
    if (firebaseStarted) firebaseApp.loop();
    return;
  }

  if (wifiWasConnected) {
    wifiWasConnected = false;
    Serial.println("Wi-Fi disconnected.");
  }

  unsigned long now = millis();
  if (now - lastWiFiReconnectAttempt >= 10000) {
    lastWiFiReconnectAttempt = now;
    WiFi.reconnect();
  }
}

bool waitForFirebase(unsigned long timeoutMs = 30000) {
  if (!connectWiFi()) return false;
  if (!firebaseStarted) startFirebase();
  if (firebaseApp.ready()) return true;

  showScreen("CONNECTING", "FIREBASE");
  Serial.print("Waiting for Firebase");
  unsigned long startedAt = millis();
  while (!firebaseApp.ready() && millis() - startedAt < timeoutMs) {
    firebaseApp.loop();
    Serial.print(".");
    delay(250);
  }
  Serial.println();

  if (!firebaseApp.ready()) {
    Serial.println("FIREBASE AUTHENTICATION FAILED.");
    showScreen("FIREBASE ERROR", "CHECK LOGIN");
    return false;
  }

  Serial.println("FIREBASE CONNECTED.");
  return true;
}

void printFirebaseError(const String &action) {
  Serial.print(action);
  Serial.print(" failed: ");
  Serial.print(firebaseClient.lastError().message());
  Serial.print(" (code ");
  Serial.print(firebaseClient.lastError().code());
  Serial.println(")");
}

bool firebasePathExists(const String &path) {
  firebaseApp.loop();
  bool exists = database.existed(firebaseClient, path);
  if (!exists && firebaseClient.lastError().code() != 0) {
    printFirebaseError("Firebase path check");
  }
  return exists;
}

bool firebaseReadString(const String &path, String &value) {
  firebaseApp.loop();
  value = database.get<String>(firebaseClient, path);
  if (firebaseClient.lastError().code() != 0) {
    printFirebaseError("Firebase string read");
    return false;
  }
  if (value == "null") value = "";
  return true;
}

bool firebaseReadBool(const String &path, bool &value) {
  firebaseApp.loop();
  value = database.get<bool>(firebaseClient, path);
  if (firebaseClient.lastError().code() != 0) {
    printFirebaseError("Firebase boolean read");
    return false;
  }
  return true;
}

bool firebaseReadInt(const String &path, int &value) {
  firebaseApp.loop();
  value = database.get<int>(firebaseClient, path);
  if (firebaseClient.lastError().code() != 0) {
    printFirebaseError("Firebase number read");
    return false;
  }
  return true;
}


// -----------------------------------------------------------------------------
// FIREBASE TRANSACTION FLOW
// -----------------------------------------------------------------------------

bool readFingerprintOwner(
  uint16_t fingerprintId,
  String &username,
  String &displayName
) {
  String mappingPath = "/fingerprintMappings/" + String(fingerprintId);
  if (!firebasePathExists(mappingPath)) return false;

  bool active = false;
  if (!firebaseReadBool(mappingPath + "/active", active) || !active) {
    return false;
  }

  if (!firebaseReadString(mappingPath + "/username", username) ||
      username.length() == 0) {
    if (!firebaseReadString(mappingPath + "/userId", username) ||
        username.length() == 0) {
      return false;
    }
  }

  if (!firebaseReadString(mappingPath + "/displayName", displayName) ||
      displayName.length() == 0) {
    displayName = username;
  }
  return true;
}

bool readPendingWithdrawal(
  const String &username,
  String &activePath,
  String &withdrawalId,
  int &amount
) {
  activePath = "/activeWithdrawals/" + username;
  if (!firebasePathExists(activePath)) return false;

  String status;
  if (!firebaseReadString(activePath + "/withdrawalId", withdrawalId) ||
      !firebaseReadString(activePath + "/status", status) ||
      !firebaseReadInt(activePath + "/amount", amount)) {
    return false;
  }

  return withdrawalId.length() > 0 && status == "PENDING";
}

bool requestFaceVerification(
  const String &activePath,
  uint16_t fingerprintId
) {
  String updateJson = "{\"status\":\"FACE_REQUIRED\",";
  updateJson += "\"verifiedFingerprintId\":";
  updateJson += String(fingerprintId);
  updateJson += ",\"verifiedByAtm\":\"";
  updateJson += ATM_ID;
  updateJson += "\",\"fingerprintVerifiedAt\":{\".sv\":\"timestamp\"}}";

  bool success = database.update<object_t>(
    firebaseClient,
    activePath,
    object_t(updateJson)
  );
  if (!success || firebaseClient.lastError().code() != 0) {
    printFirebaseError("Face request write");
    return false;
  }
  return true;
}

void showFailure(const String &status, const String &activePath) {
  String reason;
  firebaseReadString(activePath + "/failureReason", reason);
  Serial.print("WITHDRAWAL FAILED: ");
  Serial.println(reason.length() ? reason : status);

  if (status == "FACE_FAILED") {
    showScreen("FACE NOT", "RECOGNIZED");
  } else if (status == "EXPIRED") {
    showScreen("REQUEST", "EXPIRED");
  } else if (status == "CANCELLED") {
    showScreen("REQUEST", "CANCELLED");
  } else {
    showScreen("WITHDRAWAL", "FAILED");
  }
  delay(4000);
}

void waitForFinalResult(
  const String &activePath,
  const String &expectedWithdrawalId,
  unsigned long timeoutMs = 120000
) {
  unsigned long startedAt = millis();
  String lastStatus = "";

  while (millis() - startedAt < timeoutMs) {
    maintainConnections();
    if (WiFi.status() != WL_CONNECTED || !firebaseApp.ready()) {
      delay(500);
      continue;
    }

    String currentWithdrawalId;
    String status;
    if (!firebaseReadString(activePath + "/withdrawalId", currentWithdrawalId) ||
        !firebaseReadString(activePath + "/status", status)) {
      delay(800);
      continue;
    }

    if (currentWithdrawalId != expectedWithdrawalId) {
      showScreen("REQUEST", "CHANGED");
      delay(3000);
      return;
    }

    if (status != lastStatus) {
      lastStatus = status;
      Serial.print("Transaction status: ");
      Serial.println(status);

      if (status == "FACE_REQUIRED") {
        showScreen("FINGERPRINT OK", "LOOK AT CAMERA");
      } else if (status == "FACE_PROCESSING") {
        showScreen("VERIFYING", "YOUR FACE");
      } else if (status == "FACE_VERIFIED" || status == "PROCESSING") {
        showScreen("FACE VERIFIED", "APPROVING CASH");
      }
    }

    if (status == "COMPLETED") {
      showScreen("WITHDRAWAL", "SUCCESSFUL");
      Serial.println("CASH WITHDRAWAL SUCCESSFUL");
      delay(6000);
      return;
    }

    if (status == "FACE_FAILED" || status == "FACE_ERROR" ||
        status == "FAILED" || status == "CANCELLED" ||
        status == "EXPIRED") {
      showFailure(status, activePath);
      return;
    }
    delay(700);
  }

  showScreen("PROCESSING", "TIMEOUT");
  Serial.println("WITHDRAWAL PROCESSING TIMEOUT.");
  delay(4000);
}

void processMatchedFingerprint(uint16_t fingerprintId) {
  showScreen("FINGERPRINT", "MATCHED");

  if (!waitForFirebase()) {
    showScreen("SYSTEM OFFLINE", "TRY AGAIN");
    delay(3500);
    return;
  }

  String username;
  String displayName;
  if (!readFingerprintOwner(fingerprintId, username, displayName)) {
    showScreen("FINGERPRINT", "NOT REGISTERED");
    delay(3500);
    return;
  }

  showScreen("CHECKING", "WITHDRAWAL");
  String activePath;
  String withdrawalId;
  int amount = 0;
  if (!readPendingWithdrawal(username, activePath, withdrawalId, amount)) {
    showScreen("NO ACTIVE", "WITHDRAWAL");
    Serial.println("NO ACTIVE WITHDRAWAL REQUEST.");
    delay(4000);
    return;
  }

  Serial.print("Pending withdrawal found: ");
  Serial.println(withdrawalId);
  Serial.print("Amount: Rs.");
  Serial.println(amount);

  if (!requestFaceVerification(activePath, fingerprintId)) {
    showScreen("REQUEST ERROR", "TRY AGAIN");
    delay(3500);
    return;
  }

  showScreen("FINGERPRINT OK", "LOOK AT CAMERA");
  waitForFinalResult(activePath, withdrawalId);
}


// -----------------------------------------------------------------------------
// DY50 AND ADMIN FUNCTIONS
// -----------------------------------------------------------------------------

bool isIdOccupied(uint8_t id) {
  return finger.loadModel(id) == FINGERPRINT_OK;
}

void waitForFingerRemoval() {
  while (finger.getImage() != FINGERPRINT_NOFINGER) {
    maintainConnections();
    delay(80);
  }
  fingerLatched = false;
  delay(350);
}

uint8_t readNumber() {
  uint8_t number = 0;
  while (number == 0) {
    while (!Serial.available()) {
      maintainConnections();
      delay(10);
    }
    number = Serial.parseInt();
  }
  return number;
}

bool captureFingerprint(uint8_t bufferNumber) {
  int result = -1;
  while (result != FINGERPRINT_OK) {
    maintainConnections();
    result = finger.getImage();
    delay(20);
  }
  return finger.image2Tz(bufferNumber) == FINGERPRINT_OK;
}

void enrolFingerprint() {
  Serial.println("Enter the ID number (1-127):");
  uint8_t id = readNumber();
  if (isIdOccupied(id)) {
    Serial.println("That ID is already occupied.");
    return;
  }

  showScreen("ENROLMENT", "PLACE FINGER");
  if (!captureFingerprint(1)) return;
  waitForFingerRemoval();
  showScreen("PLACE SAME", "FINGER AGAIN");
  if (!captureFingerprint(2)) return;

  if (finger.createModel() != FINGERPRINT_OK) {
    Serial.println("The two scans did not match.");
  } else if (finger.storeModel(id) == FINGERPRINT_OK) {
    Serial.print("Fingerprint saved as ID ");
    Serial.println(id);
  } else {
    Serial.println("Fingerprint could not be saved.");
  }
  waitForFingerRemoval();
}

void deleteFingerprint() {
  Serial.println("Enter the ID number to delete:");
  uint8_t id = readNumber();
  if (finger.deleteModel(id) == FINGERPRINT_OK) {
    Serial.println("Fingerprint deleted.");
  } else {
    Serial.println("Fingerprint delete failed.");
  }
}

void listFingerprints() {
  finger.getTemplateCount();
  Serial.print("Total enrolled: ");
  Serial.println(finger.templateCount);
  Serial.print("Occupied IDs: ");
  for (uint8_t id = 1; id <= 127; id++) {
    if (isIdOccupied(id)) {
      Serial.print(id);
      Serial.print(" ");
    }
    maintainConnections();
  }
  Serial.println();
}

void showAdminMenu() {
  Serial.println("\n========= INSTAPRINT ATM =========");
  Serial.println("Fingerprint verification is AUTOMATIC.");
  Serial.println("E = Enrol fingerprint (admin)");
  Serial.println("L = List enrolled IDs (admin)");
  Serial.println("D = Delete fingerprint (admin)");
  Serial.println("S = Connection status");
  Serial.println("==================================");
}

void handleAdminCommand() {
  if (!Serial.available()) return;
  char command = Serial.read();
  if (command == '\n' || command == '\r') return;

  if (command == 'E' || command == 'e') enrolFingerprint();
  else if (command == 'L' || command == 'l') listFingerprints();
  else if (command == 'D' || command == 'd') deleteFingerprint();
  else if (command == 'S' || command == 's') {
    Serial.print("Wi-Fi: ");
    Serial.println(WiFi.status() == WL_CONNECTED ? "CONNECTED" : "OFFLINE");
    Serial.print("Firebase: ");
    Serial.println(firebaseApp.ready() ? "READY" : "NOT READY");
  }
  showAdminMenu();
  showReadyScreen();
}

void automaticFingerprintScan() {
  if (millis() - lastScanAttempt < 80) return;
  lastScanAttempt = millis();

  int imageResult = finger.getImage();
  if (imageResult == FINGERPRINT_NOFINGER) {
    fingerLatched = false;
    return;
  }
  if (imageResult != FINGERPRINT_OK || fingerLatched) return;

  fingerLatched = true;
  showScreen("SCANNING", "FINGERPRINT");

  if (finger.image2Tz(1) != FINGERPRINT_OK ||
      finger.fingerFastSearch() != FINGERPRINT_OK) {
    showScreen("FINGERPRINT", "NOT RECOGNIZED");
    Serial.println("FINGERPRINT NOT RECOGNIZED.");
    delay(3000);
    waitForFingerRemoval();
    showReadyScreen();
    return;
  }

  uint16_t matchedId = finger.fingerID;
  Serial.print("MATCH FOUND! ID: ");
  Serial.println(matchedId);
  processMatchedFingerprint(matchedId);
  waitForFingerRemoval();
  showReadyScreen();
}


void setup() {
  Serial.begin(115200);
  delay(500);

  lcd.begin();
  lcd.setPowerSave(0);
  showScreen("INSTAPRINT ATM", "STARTING");

  fingerprintSerial.begin(57600, SERIAL_8N1, 16, 17);
  finger.begin(57600);
  if (!finger.verifyPassword()) {
    Serial.println("DY50 NOT FOUND.");
    showScreen("DY50 ERROR", "CHECK WIRING");
    while (true) delay(1000);
  }
  Serial.println("DY50 CONNECTED.");

  if (connectWiFi()) {
    startFirebase();
    waitForFirebase();
  }

  showAdminMenu();
  showReadyScreen();
}

void loop() {
  maintainConnections();
  handleAdminCommand();
  automaticFingerprintScan();
  delay(5);
}
