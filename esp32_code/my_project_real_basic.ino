#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Adafruit_Fingerprint.h>
#include <HardwareSerial.h>

// ---------- CONFIG ----------
#define WIFI_SSID     "Masneem"
#define WIFI_PASSWORD "masooma3"
#define WEBHOOK_URL   "https://script.google.com/macros/s/AKfycbycV5UTiE0le_e3Cnx2tB1VhhxKIhBYAWribMvCNbcEmSjF7-RXw5cYq0ohuscFt5cslg/exec"
#define ADMIN_PIN     "1234"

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

// ---------- WIFI ----------
void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lcd.clear();
  lcd.print("Connecting...");
  while (WiFi.status() != WL_CONNECTED) delay(500);
  lcd.clear();
  lcd.print("WiFi OK");
  delay(1000);
}

// ---------- HTTPS GET ----------
String httpsGet(String url) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.begin(client, url);
  http.setTimeout(10000);
  http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);

  int code = http.GET();
  String payload = "";

  if (code > 0) {
    payload = http.getString();
    payload.trim();
  } else {
    payload = "HTTP_ERR_" + String(code);
  }

  http.end();
  return payload;
}

// ---------- FIND NEXT FREE SLOT ON SENSOR ----------
// Scans slot by slot so it always finds a truly empty slot
// Works correctly even if fingerprints were deleted or gaps exist
int getNextAvailableID() {
  for (int id = 1; id < 128; id++) {  // sensor supports up to 127 IDs
    uint8_t p = finger.loadModel(id);
    if (p != FINGERPRINT_OK) {
      return id;  // this slot is empty — use it
    }
  }
  return -1;  // sensor is completely full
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

      if (k == '#') {
        return false;
      }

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
  lcd.print("2.Admin");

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

    // * = go back to home
    if (k == '*') {
      home();
      return;
    }

    // # = admin bypass
    if (k == '#') {
      lcd.clear();
      lcd.print("Admin PIN:");
      lcd.setCursor(0, 1);

      String pinEntered = "";
      bool pinCancelled = false;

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

      // Cancelled
      if (pinCancelled) {
        lcd.clear();
        lcd.print("Wk");
        lcd.print(selectedWeek);
        lcd.print(" *=Bk #=Help");
        lcd.setCursor(0, 1);
        lcd.print("Place Finger...");
        continue;
      }

      // Wrong PIN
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

      // PIN correct — enter reg no
      lcd.clear();
      lcd.print("Bypass Mode");
      lcd.setCursor(0, 1);
      lcd.print("Enter RegNo:");
      delay(1000);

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

          lcd.clear();
          lcd.print("Sending...");

          String weekStr = "WEEK" + String(selectedWeek);
          String url = String(WEBHOOK_URL) +
                       "?action=bypass" +
                       "&reg=" + input +
                       "&week=" + weekStr;

          String response = httpsGet(url);
          response.trim();

          lcd.clear();
          if (response.indexOf("OK") >= 0) {
            lcd.print("Marked OK!");
          } else if (response.indexOf("DUPLICATE") >= 0) {
            lcd.print("Already Marked");
          } else if (response.indexOf("NOT_FOUND") >= 0) {
            lcd.print("Reg Not Found");
            lcd.setCursor(0, 1);
            lcd.print("Check RegNo");
          } else {
            lcd.print("Err:");
            lcd.setCursor(0, 1);
            lcd.print(response.substring(0, 16));
          }

          delay(2000);
          regDone = true;
        }
      }

      // Back to finger screen
      lcd.clear();
      lcd.print("Wk");
      lcd.print(selectedWeek);
      lcd.print(" *=Bk #=Help");
      lcd.setCursor(0, 1);
      lcd.print("Place Finger...");
      continue;
    }

    // ── Normal finger scan ──────────────────────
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

      int matchedID = finger.fingerID;

      lcd.clear();
      lcd.print("Sending...");

      String weekStr = "WEEK" + String(selectedWeek);
      String url = String(WEBHOOK_URL) +
                   "?action=attendance" +
                   "&fingerId=" + String(matchedID) +
                   "&week=" + weekStr;

      String response = httpsGet(url);
      response.trim();

      lcd.clear();
      if (response.indexOf("OK") >= 0) {
        lcd.print("Marked OK!");
      } else if (response.indexOf("DUPLICATE") >= 0) {
        lcd.print("Already Marked");
      } else if (response.indexOf("FP_NOT_MAPPED") >= 0) {
        lcd.print("Not Registered");
        lcd.setCursor(0, 1);
        lcd.print("Press # 4 Help");
      } else if (response.indexOf("NOT_FOUND") >= 0) {
        lcd.print("Reg Not Found");
        lcd.setCursor(0, 1);
        lcd.print("Press # 4 Help");
      } else {
        lcd.print("Err:");
        lcd.setCursor(0, 1);
        lcd.print(response.substring(0, 16));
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

  if (!checkAdminPin()) {
    home();
    return;
  }

  lcd.clear();
  lcd.print("1.Set Week");
  lcd.setCursor(0, 1);
  lcd.print("2.Enroll  #.Back");

  char k = keypad.getKey();
  while (!k) k = keypad.getKey();

  if (k == '1') setWeek();
  else if (k == '2') enroll();
  else home();
}

// ---------- SET WEEK ----------
void setWeek() {
  lcd.clear();
  lcd.print("Set Week (1-9):");
  lcd.setCursor(0, 1);
  lcd.print("# = cancel");

  char k = keypad.getKey();
  while (!k) k = keypad.getKey();

  if (k == '#') {
    adminMenu();
    return;
  }

  if (k < '1' || k > '9') {
    lcd.clear();
    lcd.print("Invalid Week");
    delay(1000);
    adminMenu();
    return;
  }

  selectedWeek = k - '0';

  lcd.clear();
  lcd.print("Week ");
  lcd.print(selectedWeek);
  lcd.print(" is set!");
  lcd.setCursor(0, 1);
  lcd.print("Students ready");
  delay(2000);

  home();
}

// ---------- ENROLL ----------
void enroll() {

  // Check if sensor is full before starting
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

  // Check if finger already enrolled on sensor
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

  // Store on sensor at next available slot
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

  // Enter reg no to link with this fingerprint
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

      String url = String(WEBHOOK_URL) +
                   "?action=enroll" +
                   "&fingerId=" + String(assignedID) +
                   "&reg=" + input;

      String response = httpsGet(url);
      response.trim();

      lcd.clear();
      if (response.indexOf("ENROLLED") >= 0) {
        lcd.print("Enrolled OK!");
        // Scan sensor for next truly free slot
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

  // Verify sensor is connected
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

  // Scan sensor slots to find next truly free ID
  // Reliable even after restarts or if fingerprints were deleted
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

  home();
}

// ---------- LOOP ----------
void loop() {}