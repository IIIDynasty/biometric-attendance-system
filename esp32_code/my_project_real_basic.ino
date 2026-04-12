#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Adafruit_Fingerprint.h>
#include <HardwareSerial.h>
#include <Preferences.h>

// ---------- CONFIG ----------
#define WIFI_SSID     "Masneem"
#define WIFI_PASSWORD "masooma3"
#define WEBHOOK_URL   "https://script.google.com/macros/s/AKfycbycV5UTiE0le_e3Cnx2tB1VhhxKIhBYAWribMvCNbcEmSjF7-RXw5cYq0ohuscFt5cslg/exec"
#define ADMIN_PIN     "1234"
#define MAX_PENDING   60

// ---------- LCD ----------
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ---------- KEYPAD ----------
const byte ROWS = 4;
const byte COLS = 3;

char keys[ROWS][COLS] = {
  {'1','2','3'},
  {'4','5','6'},
  {'7','8','9'},
  {'*','0','#'}
};

byte rowPins[ROWS] = {7,6,5,4};
byte colPins[COLS] = {3,2,1};

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

// ---------- FINGERPRINT ----------
HardwareSerial mySerial(1);
Adafruit_Fingerprint finger(&mySerial);

// ---------- OFFLINE BUFFER ----------
struct PendingRecord {
  char  type;
  int   fingerId;
  char  reg[8];
  char  week[8];
};

PendingRecord pendingQueue[MAX_PENDING];
int           pendingCount = 0;

Preferences   prefs;

// ---------- GLOBALS ----------
int    selectedWeek      = 0;
int    nextFingerprintID = 1;
String input             = "";

// ---------- FORWARD DECLARATIONS ----------
void home();
void studentAttend();
void adminMenu();
void enroll();
void setWeek();
void sendPending();

// ---------- SAVE / LOAD QUEUE ----------
void saveQueue() {
  prefs.begin("queue", false);
  prefs.putInt("count", pendingCount);
  for (int i = 0; i < pendingCount; i++) {
    String key = "r" + String(i);
    prefs.putBytes(key.c_str(), &pendingQueue[i], sizeof(PendingRecord));
  }
  prefs.end();
}

void loadQueue() {
  prefs.begin("queue", true);
  pendingCount = prefs.getInt("count", 0);
  if (pendingCount > MAX_PENDING) pendingCount = 0;
  for (int i = 0; i < pendingCount; i++) {
    String key = "r" + String(i);
    prefs.getBytes(key.c_str(), &pendingQueue[i], sizeof(PendingRecord));
  }
  prefs.end();
}

void clearQueue() {
  pendingCount = 0;
  prefs.begin("queue", false);
  prefs.clear();
  prefs.end();
}

// ---------- DUPLICATE CHECK ----------
bool isDuplicate(char type, int fingerId, const char* reg, const char* week) {
  for (int i = 0; i < pendingCount; i++) {
    if (strcmp(pendingQueue[i].week, week) != 0) continue;
    if (type == 'f' && pendingQueue[i].type == 'f') {
      if (pendingQueue[i].fingerId == fingerId) return true;
    }
    if (type == 'b' && pendingQueue[i].type == 'b') {
      if (strcmp(pendingQueue[i].reg, reg) == 0) return true;
    }
  }
  return false;
}

// ---------- QUEUE A RECORD ----------
bool saveRecord(char type, int fingerId, const char* reg, const char* week) {
  if (pendingCount >= MAX_PENDING) return false;
  if (isDuplicate(type, fingerId, reg, week)) return false;

  pendingQueue[pendingCount].type     = type;
  pendingQueue[pendingCount].fingerId = fingerId;
  strncpy(pendingQueue[pendingCount].reg,  reg,  7);
  strncpy(pendingQueue[pendingCount].week, week, 7);
  pendingQueue[pendingCount].reg[7]  = '\0';
  pendingQueue[pendingCount].week[7] = '\0';

  pendingCount++;
  saveQueue();
  return true;
}

// ---------- WIFI CONNECT ----------
void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lcd.clear();
  lcd.print("Connecting...");
  while (WiFi.status() != WL_CONNECTED) delay(500);
  lcd.clear();
  lcd.print("WiFi OK");
  delay(1000);
}

// ---------- ENSURE WIFI (reconnect if dropped) ----------
void ensureWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  lcd.clear();
  lcd.print("WiFi lost...");
  lcd.setCursor(0, 1);
  lcd.print("Reconnecting");

  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int tries = 0;
  while (WiFi.status() != WL_CONNECTED && tries < 20) {
    delay(500);
    tries++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    lcd.clear();
    lcd.print("WiFi OK");
    delay(800);
  } else {
    lcd.clear();
    lcd.print("WiFi FAILED");
    lcd.setCursor(0, 1);
    lcd.print("Check router");
    delay(3000);
  }
}

// ---------- HTTPS GET (15s timeout + 3 retries) ----------
String httpsGet(String url) {
  WiFiClientSecure client;
  client.setInsecure();

  String payload = "";

  for (int attempt = 1; attempt <= 3; attempt++) {
    HTTPClient http;
    http.begin(client, url);
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);

    int code = http.GET();

    if (code > 0) {
      payload = http.getString();
      payload.trim();
      http.end();
      return payload;
    }

    http.end();

    if (attempt < 3) {
      lcd.clear();
      lcd.print("Retrying...");
      lcd.setCursor(0, 1);
      lcd.print("Attempt ");
      lcd.print(attempt + 1);
      lcd.print(" of 3");
      delay(2000);
    }
  }

  return "HTTP_ERR_TIMEOUT";
}

// ---------- FIND NEXT FREE SLOT ON SENSOR ----------
int getNextAvailableID() {
  for (int id = 1; id < 128; id++) {
    uint8_t p = finger.loadModel(id);
    if (p != FINGERPRINT_OK) return id;
  }
  return -1;
}

// ---------- ADMIN PIN CHECK ----------
bool checkAdminPin() {
  lcd.clear();
  lcd.print("Enter PIN:");
  lcd.setCursor(0, 1);

  String entered = "";
  int attempts   = 0;

  while (attempts < 3) {
    entered = "";
    lcd.setCursor(0, 1);
    lcd.print("    ");
    lcd.setCursor(0, 1);

    while (entered.length() < 4) {
      char k = keypad.getKey();
      if (k == '#') return false;
      if (k == '*') {
        if (entered.length() > 0) {
          entered.remove(entered.length() - 1);
          lcd.setCursor(0, 1);
          lcd.print("    ");
          lcd.setCursor(0, 1);
          for (int i = 0; i < (int)entered.length(); i++) lcd.print("*");
        }
        continue;
      }
      if (k >= '0' && k <= '9') {
        entered += k;
        lcd.print("*");
      }
    }

    if (entered == ADMIN_PIN) {
      lcd.clear();
      lcd.print("Access Granted");
      delay(1000);
      return true;
    }

    attempts++;
    lcd.clear();
    if (attempts < 3) {
      lcd.print("Wrong PIN!");
      lcd.setCursor(0, 1);
      lcd.print("Try ");
      lcd.print(3 - attempts);
      lcd.print(" more");
      delay(1500);
      lcd.clear();
      lcd.print("Enter PIN:");
      lcd.setCursor(0, 1);
    }
  }

  lcd.clear();
  lcd.print("LOCKED!");
  lcd.setCursor(0, 1);
  lcd.print("Wait 30 secs");
  delay(30000);
  return false;
}

// ---------- HOME ----------
void home() {
  lcd.clear();
  lcd.print("1.Attend");
  lcd.setCursor(0, 1);
  if (pendingCount > 0) {
    lcd.print("2.Admin [");
    lcd.print(pendingCount);
    lcd.print("pnd]");
  } else {
    lcd.print("2.Admin");
  }

  char k = keypad.getKey();
  while (!k) k = keypad.getKey();

  if (k == '1') studentAttend();
  if (k == '2') adminMenu();
}

// ---------- STUDENT ATTEND ----------
void studentAttend() {

  if (selectedWeek == 0) {
    lcd.clear();
    lcd.print("No Week Set!");
    lcd.setCursor(0, 1);
    lcd.print("See Admin");
    delay(2000);
    home();
    return;
  }

  lcd.clear();
  lcd.print("Wk");
  lcd.print(selectedWeek);
  lcd.print(" *=Bk #=Help");
  lcd.setCursor(0, 1);
  lcd.print("Place Finger...");

  while (true) {
    char k = keypad.getKey();

    if (k == '*') { home(); return; }

    // ── # = admin bypass ──────────────────────────────
    if (k == '#') {
      lcd.clear();
      lcd.print("Admin PIN:");
      lcd.setCursor(0, 1);

      String pinEntered  = "";
      bool   pinCancelled = false;

      while (pinEntered.length() < 4) {
        char p = keypad.getKey();
        if (p == '*') {
          if (pinEntered.length() > 0) {
            pinEntered.remove(pinEntered.length() - 1);
            lcd.setCursor(0, 1);
            lcd.print("    ");
            lcd.setCursor(0, 1);
            for (int i = 0; i < (int)pinEntered.length(); i++) lcd.print("*");
          }
        } else if (p == '#') {
          pinCancelled = true;
          break;
        } else if (p >= '0' && p <= '9') {
          pinEntered += p;
          lcd.setCursor(pinEntered.length() - 1, 1);
          lcd.print("*");
        }
      }

      if (pinCancelled) {
        lcd.clear();
        lcd.print("Wk");
        lcd.print(selectedWeek);
        lcd.print(" *=Bk #=Help");
        lcd.setCursor(0, 1);
        lcd.print("Place Finger...");
        continue;
      }

      if (pinEntered != ADMIN_PIN) {
        lcd.clear();
        lcd.print("Wrong PIN!");
        lcd.setCursor(0, 1);
        lcd.print("Access Denied");
        delay(2000);
        lcd.clear();
        lcd.print("Wk");
        lcd.print(selectedWeek);
        lcd.print(" *=Bk #=Help");
        lcd.setCursor(0, 1);
        lcd.print("Place Finger...");
        continue;
      }

      lcd.clear();
      lcd.print("Enter RegNo:");
      lcd.setCursor(0, 1);
      input = "";
      bool regDone = false;

      while (!regDone) {
        char r = keypad.getKey();

        if (r >= '0' && r <= '9') {
          if (input.length() < 4) {
            input += r;
            lcd.setCursor(0, 1);
            lcd.print(input);
          }
        }

        if (r == '*') {
          if (input.length() > 0) {
            input.remove(input.length() - 1);
            lcd.setCursor(0, 1);
            lcd.print("    ");
            lcd.setCursor(0, 1);
            lcd.print(input);
          }
        }

        if (r == '#') {
          if (input.length() == 0) {
            lcd.clear();
            lcd.print("Enter RegNo!");
            delay(1000);
            lcd.clear();
            lcd.print("Enter RegNo:");
            lcd.setCursor(0, 1);
            continue;
          }

          String weekStr = "WEEK" + String(selectedWeek);

          if (isDuplicate('b', 0, input.c_str(), weekStr.c_str())) {
            lcd.clear();
            lcd.print("Already Marked");
            lcd.setCursor(0, 1);
            lcd.print("This Week");
          } else {
            bool ok = saveRecord('b', 0, input.c_str(), weekStr.c_str());
            lcd.clear();
            if (ok) {
              lcd.print("Saved Locally");
              lcd.setCursor(0, 1);
              lcd.print("Total: ");
              lcd.print(pendingCount);
            } else {
              lcd.print("Buffer Full!");
              lcd.setCursor(0, 1);
              lcd.print("Send Now");
            }
          }

          delay(2000);
          regDone = true;
        }
      }

      lcd.clear();
      lcd.print("Wk");
      lcd.print(selectedWeek);
      lcd.print(" *=Bk #=Help");
      lcd.setCursor(0, 1);
      lcd.print("Place Finger...");
      continue;
    }

    // ── Normal finger scan ────────────────────────────
    uint8_t imgResult = finger.getImage();

    if (imgResult == FINGERPRINT_OK) {

      if (finger.image2Tz(1) != FINGERPRINT_OK) {
        lcd.clear();
        lcd.print("Image Error");
        lcd.setCursor(0, 1);
        lcd.print("Try Again");
        delay(1500);
        lcd.clear();
        lcd.print("Wk");
        lcd.print(selectedWeek);
        lcd.print(" *=Bk #=Help");
        lcd.setCursor(0, 1);
        lcd.print("Place Finger...");
        continue;
      }

      if (finger.fingerFastSearch() != FINGERPRINT_OK) {
        lcd.clear();
        lcd.print("Not Recognised");
        lcd.setCursor(0, 1);
        lcd.print("Press # 4 Help");
        delay(2000);
        lcd.clear();
        lcd.print("Wk");
        lcd.print(selectedWeek);
        lcd.print(" *=Bk #=Help");
        lcd.setCursor(0, 1);
        lcd.print("Place Finger...");
        continue;
      }

      int matchedID  = finger.fingerID;
      String weekStr = "WEEK" + String(selectedWeek);

      if (isDuplicate('f', matchedID, "", weekStr.c_str())) {
        lcd.clear();
        lcd.print("Already Marked");
        lcd.setCursor(0, 1);
        lcd.print("This Week");
      } else {
        bool ok = saveRecord('f', matchedID, "", weekStr.c_str());
        lcd.clear();
        if (ok) {
          lcd.print("Saved! ID:");
          lcd.print(matchedID);
          lcd.setCursor(0, 1);
          lcd.print("Total: ");
          lcd.print(pendingCount);
        } else {
          lcd.print("Buffer Full!");
          lcd.setCursor(0, 1);
          lcd.print("Go Admin>Send");
        }
      }

      delay(2000);

      lcd.clear();
      lcd.print("Wk");
      lcd.print(selectedWeek);
      lcd.print(" *=Bk #=Help");
      lcd.setCursor(0, 1);
      lcd.print("Place Finger...");
    }
  }
}

// ---------- ADMIN MENU ----------
void adminMenu() {

  if (!checkAdminPin()) { home(); return; }

  lcd.clear();
  lcd.print("1.Wk 2.En 3.Send");
  lcd.setCursor(0, 1);
  lcd.print("#.Back Pnd:");
  lcd.print(pendingCount);

  char k = keypad.getKey();
  while (!k) k = keypad.getKey();

  if (k == '1') setWeek();
  else if (k == '2') enroll();
  else if (k == '3') sendPending();
  else home();
}

// ---------- SEND PENDING RECORDS ----------
void sendPending() {

  if (pendingCount == 0) {
    lcd.clear();
    lcd.print("Nothing to Send");
    delay(2000);
    adminMenu();
    return;
  }

  ensureWiFi();

  lcd.clear();
  lcd.print("Sending ");
  lcd.print(pendingCount);
  lcd.print(" rec...");
  delay(1000);

  int sent        = 0;
  int skipped     = 0;
  int failed      = 0;

  PendingRecord failedQueue[MAX_PENDING];
  int           failedCount = 0;

  for (int i = 0; i < pendingCount; i++) {

    lcd.clear();
    lcd.print("Sending ");
    lcd.print(i + 1);
    lcd.print("/");
    lcd.print(pendingCount);
    lcd.setCursor(0, 1);

    PendingRecord& rec = pendingQueue[i];
    String response    = "";

    ensureWiFi();

    if (rec.type == 'f') {
      String url = String(WEBHOOK_URL)
                 + "?action=attendance"
                 + "&fingerId=" + String(rec.fingerId)
                 + "&week="     + String(rec.week);
      response = httpsGet(url);
    } else {
      String url = String(WEBHOOK_URL)
                 + "?action=bypass"
                 + "&reg="  + String(rec.reg)
                 + "&week=" + String(rec.week);
      response = httpsGet(url);
    }

    response.trim();

    if (response.indexOf("OK") >= 0) {
      lcd.print("OK");
      sent++;
    } else if (response.indexOf("DUPLICATE") >= 0) {
      lcd.print("Duplicate-skip");
      skipped++;
    } else if (response.indexOf("NOT_FOUND") >= 0 ||
               response.indexOf("FP_NOT_MAPPED") >= 0) {
      lcd.print("Not found-skip");
      skipped++;
    } else {
      lcd.print("ERR-keep");
      failedQueue[failedCount++] = rec;
      failed++;
    }

    delay(600);
  }

  pendingCount = failedCount;
  for (int i = 0; i < failedCount; i++) pendingQueue[i] = failedQueue[i];
  saveQueue();

  lcd.clear();
  lcd.print("Done! OK:");
  lcd.print(sent);
  lcd.setCursor(0, 1);
  lcd.print("Skip:");
  lcd.print(skipped);
  lcd.print(" Fail:");
  lcd.print(failed);
  delay(3000);

  adminMenu();
}

// ---------- SET WEEK (1-12, two-digit input) ----------
void setWeek() {
  lcd.clear();
  lcd.print("Set Week (1-12):");
  lcd.setCursor(0, 1);
  lcd.print("# confirm *=Bk");

  String weekInput = "";

  while (true) {
    char k = keypad.getKey();
    if (!k) continue;

    if (k == '*') { adminMenu(); return; }

    if (k >= '0' && k <= '9') {
      if (weekInput.length() < 2) {
        weekInput += k;
        lcd.setCursor(0, 1);
        lcd.print("                ");
        lcd.setCursor(0, 1);
        lcd.print("Week: ");
        lcd.print(weekInput);
      }
    }

    if (k == '#') {
      if (weekInput.length() == 0) {
        lcd.clear();
        lcd.print("Enter a number!");
        delay(1000);
        lcd.clear();
        lcd.print("Set Week (1-12):");
        lcd.setCursor(0, 1);
        lcd.print("# confirm *=Bk");
        continue;
      }

      int week = weekInput.toInt();

      if (week < 1 || week > 12) {
        lcd.clear();
        lcd.print("Invalid! 1-12");
        delay(1500);
        weekInput = "";
        lcd.clear();
        lcd.print("Set Week (1-12):");
        lcd.setCursor(0, 1);
        lcd.print("# confirm *=Bk");
        continue;
      }

      selectedWeek = week;
      lcd.clear();
      lcd.print("Week ");
      lcd.print(selectedWeek);
      lcd.print(" is set!");
      lcd.setCursor(0, 1);
      lcd.print("Students ready");
      delay(2000);
      home();
      return;
    }
  }
}

// ---------- ENROLL ----------
void enroll() {

  if (nextFingerprintID == -1) {
    lcd.clear();
    lcd.print("Sensor Full!");
    lcd.setCursor(0, 1);
    lcd.print("Cannot Enroll");
    delay(2000);
    adminMenu();
    return;
  }

  lcd.clear();
  lcd.print("Place Finger");
  lcd.setCursor(0, 1);
  lcd.print("# = cancel");

  while (true) {
    char k = keypad.getKey();
    if (k == '#') { adminMenu(); return; }
    if (finger.getImage() == FINGERPRINT_OK) break;
  }

  if (finger.image2Tz(1) != FINGERPRINT_OK) {
    lcd.clear();
    lcd.print("Image Error");
    delay(1500);
    adminMenu();
    return;
  }

  if (finger.fingerFastSearch() == FINGERPRINT_OK) {
    lcd.clear();
    lcd.print("Already Exists");
    lcd.setCursor(0, 1);
    lcd.print("On Sensor");
    delay(1500);
    adminMenu();
    return;
  }

  lcd.clear();
  lcd.print("Lift Finger");
  delay(1500);

  while (finger.getImage() != FINGERPRINT_NOFINGER);
  lcd.clear();
  lcd.print("Place Again");
  while (finger.getImage() != FINGERPRINT_OK);

  if (finger.image2Tz(2) != FINGERPRINT_OK) {
    lcd.clear();
    lcd.print("Image Error");
    delay(1500);
    adminMenu();
    return;
  }

  if (finger.createModel() != FINGERPRINT_OK) {
    lcd.clear();
    lcd.print("Enroll Failed");
    lcd.setCursor(0, 1);
    lcd.print("Try Again");
    delay(1500);
    adminMenu();
    return;
  }

  if (finger.storeModel(nextFingerprintID) != FINGERPRINT_OK) {
    lcd.clear();
    lcd.print("Store Failed");
    delay(1500);
    adminMenu();
    return;
  }

  int assignedID = nextFingerprintID;
  lcd.clear();
  lcd.print("Finger Saved!");
  lcd.setCursor(0, 1);
  lcd.print("ID: ");
  lcd.print(assignedID);
  delay(1000);

  lcd.clear();
  lcd.print("Enter RegNo:");
  lcd.setCursor(0, 1);
  input = "";

  while (true) {
    char k = keypad.getKey();

    if (k >= '0' && k <= '9') {
      if (input.length() < 4) {
        input += k;
        lcd.setCursor(0, 1);
        lcd.print(input);
      }
    }

    if (k == '*') {
      if (input.length() > 0) {
        input.remove(input.length() - 1);
        lcd.setCursor(0, 1);
        lcd.print("    ");
        lcd.setCursor(0, 1);
        lcd.print(input);
      }
    }

    if (k == '#') {
      if (input.length() == 0) {
        lcd.clear();
        lcd.print("Enter RegNo!");
        delay(1000);
        lcd.clear();
        lcd.print("Enter RegNo:");
        lcd.setCursor(0, 1);
        continue;
      }

      lcd.clear();
      lcd.print("Saving...");

      String url = String(WEBHOOK_URL)
                 + "?action=enroll"
                 + "&fingerId=" + String(assignedID)
                 + "&reg="      + input;

      ensureWiFi();
      String response = httpsGet(url);
      response.trim();

      lcd.clear();
      if (response.indexOf("ENROLLED") >= 0) {
        lcd.print("Enrolled OK!");
        nextFingerprintID = getNextAvailableID();
      } else if (response.indexOf("FP_EXISTS") >= 0) {
        lcd.print("FP Duplicate");
        lcd.setCursor(0, 1);
        lcd.print("In Sheet");
        finger.deleteModel(assignedID);
        nextFingerprintID = getNextAvailableID();
      } else if (response.indexOf("REG_EXISTS") >= 0) {
        lcd.print("Reg Duplicate");
        lcd.setCursor(0, 1);
        lcd.print("Already Mapped");
        finger.deleteModel(assignedID);
        nextFingerprintID = getNextAvailableID();
      } else {
        lcd.print("Err:");
        lcd.setCursor(0, 1);
        lcd.print(response.substring(0, 16));
        finger.deleteModel(assignedID);
        nextFingerprintID = getNextAvailableID();
      }

      delay(2000);
      adminMenu();
      return;
    }
  }
}

// ---------- SETUP ----------
void setup() {
  lcd.init();
  lcd.backlight();

  mySerial.begin(57600, SERIAL_8N1, 20, 21);
  finger.begin(57600);

  if (finger.verifyPassword()) {
    lcd.clear();
    lcd.print("Sensor OK");
    delay(1000);
  } else {
    lcd.clear();
    lcd.print("Sensor ERROR!");
    lcd.setCursor(0, 1);
    lcd.print("Check wiring");
    while (true) delay(1000);
  }

  connectWiFi();

  lcd.clear();
  lcd.print("Scanning FP...");
  nextFingerprintID = getNextAvailableID();

  if (nextFingerprintID == -1) {
    lcd.clear();
    lcd.print("Sensor Full!");
    delay(2000);
  } else {
    lcd.clear();
    lcd.print("Next FP Slot:");
    lcd.setCursor(0, 1);
    lcd.print(nextFingerprintID);
    delay(1500);
  }

  loadQueue();
  if (pendingCount > 0) {
    lcd.clear();
    lcd.print("Resumed Queue:");
    lcd.setCursor(0, 1);
    lcd.print(pendingCount);
    lcd.print(" pending");
    delay(2000);
  }

  home();
}

// ---------- LOOP ----------
void loop() {}