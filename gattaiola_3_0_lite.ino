#include <Wire.h>
#include <RTClib.h>

RTC_DS3231 rtc;

// Pin definitions
#define RTC_INTERRUPT_PIN 4    // Pin connected to DS3231 SQW/INT
#define LED_PIN 2              // Debug LED pin

// Store boot counter in RTC memory (persists after deep sleep)
RTC_DATA_ATTR int bootCount = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);  // Allow time for serial monitor to open

  // Increment boot number each reset/wakeup
  ++bootCount;
  Serial.println("Boot number: " + String(bootCount));

  // Print the reason why ESP32 woke up
  print_wakeup_reason();

  // Initialize LED (ON when active)
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // Start I2C and initialize RTC
  Wire.begin();
  if (!rtc.begin()) {
    // If RTC is not detected, show wiring help and halt
    Serial.println("ERROR: Couldn't find RTC DS3231!");
    Serial.println("Please check wiring:");
    Serial.println("  DS3231 VCC -> ESP32 3.3V");
    Serial.println("  DS3231 GND -> ESP32 GND"); 
    Serial.println("  DS3231 SDA -> ESP32 GPIO21");
    Serial.println("  DS3231 SCL -> ESP32 GPIO22");
    Serial.println("  DS3231 SQW -> ESP32 GPIO4");
    while (1) delay(1000);
  }

  // Configure RTC interrupt pin (pulled up internally)
  pinMode(RTC_INTERRUPT_PIN, INPUT_PULLUP);

  // Check if RTC lost power (time may be invalid)
  if (rtc.lostPower()) {
    Serial.println("RTC lost power, time may be incorrect!");
    Serial.println("Use 'settime' command to set the correct time");
  }

  // Get current RTC time
  DateTime now = rtc.now();
  if (now.year() < 2000) {
    Serial.println("WARNING: RTC time seems invalid!");
  } else {
    Serial.println("RTC initialized. Current time: " + formatDateTime(now));
  }

  // Clear any alarms still active after reset
  if (rtc.alarmFired(1)) {
    Serial.println("Alarm 1 was fired! Clearing...");
    rtc.clearAlarm(1);
  }
  if (rtc.alarmFired(2)) {
    Serial.println("Alarm 2 was fired! Clearing...");
    rtc.clearAlarm(2);
  }

  // Display alarms state
  showAlarmsStatus();

  Serial.println("\n=== ESP32 DS3231 Alarm Deep Sleep ===");
  printHelp();

  // Give user 30 seconds to send commands before sleeping
  Serial.println("Device will enter deep sleep in 30 seconds...");
  Serial.println("Send commands now or type 'sleep' to sleep immediately");

  unsigned long startTime = millis();
  while (millis() - startTime < 30000) {
    handleSerialInput();   // Process incoming serial commands
    delay(100);
  }

  // Enter deep sleep after waiting
  goToDeepSleep();
}

void loop() {
  // Should never run because ESP32 goes into deep sleep
  handleSerialInput();
  delay(1000);
}

// ===================================================================
// SERIAL INPUT HANDLING
// ===================================================================

void handleSerialInput() {
  static String inputBuffer = "";

  // Read characters from Serial until newline
  while (Serial.available() > 0) {
    char c = Serial.read();

    if (c == '\n' || c == '\r') {
      // Process complete command
      if (inputBuffer.length() > 0) {
        processCommand(inputBuffer);
        inputBuffer = "";
      }
    } else {
      // Append character to buffer
      inputBuffer += c;
    }
  }
}

void processCommand(String command) {
  command.trim();
  command.toLowerCase();

  Serial.println("Received: " + command);

  // Split command and arguments
  int spaceIndex = command.indexOf(' ');
  String cmd = (spaceIndex > 0) ? command.substring(0, spaceIndex) : command;
  String args = (spaceIndex > 0) ? command.substring(spaceIndex + 1) : "";

  // Handle supported commands
  if (cmd == "setalarm") {
    handleSetAlarm(args);
  }
  else if (cmd == "clearalarm") {
    handleClearAlarm(args);
  }
  else if (cmd == "getalarms" || cmd == "alarms") {
    showAlarmsStatus();
  }
  else if (cmd == "time") {
    showCurrentTime();
  }
  else if (cmd == "settime") {
    handleSetTime(args);
  }
  else if (cmd == "sleep") {
    goToDeepSleep();
  }
  else if (cmd == "test") {
    testAlarm();
  }
  else if (cmd == "help") {
    printHelp();
  }
  else {
    Serial.println("Unknown command. Type 'help' for available commands.");
  }
}

// ===================================================================
// ALARM MANAGEMENT
// ===================================================================

void handleSetAlarm(String orario) {
  // Supponiamo che orario sia "08:30"
  int ore = orario.substring(0, 2).toInt();
  int minuti = orario.substring(3, 5).toInt();

  // Imposta l’allarme sul DS3231
  rtc.clearAlarm(1);  // cancella stato precedente

  // Creiamo un DateTime fittizio per settare l’orario
  DateTime now = rtc.now();
  DateTime target(now.year(), now.month(), now.day(), ore, minuti, 0);

  // Configura Alarm1 per scattare a ore:minuti ogni giorno
  rtc.setAlarm1(
    target,
    DS3231_A1_Hour  // confronta ora e minuti
  );

  Serial.print("Allarme impostato per ");
  Serial.print(ore);
  Serial.print(":");
  Serial.println(minuti);
}

void handleClearAlarm(String alarmNumStr) {
  int alarmNum = alarmNumStr.toInt();
  if (alarmNum == 1) {
    rtc.clearAlarm(1);
    Serial.println("Allarme 1 cancellato");
  } else if (alarmNum == 2) {
    rtc.clearAlarm(2);
    Serial.println("Allarme 2 cancellato");
  }
}

void showAlarmsStatus() {
  Serial.println("Checking alarms:");
  Serial.println("  Alarm 1 active: " + String(rtc.alarmFired(1) ? "YES" : "NO"));
  Serial.println("  Alarm 2 active: " + String(rtc.alarmFired(2) ? "YES" : "NO"));
}

// ===================================================================
// TIME MANAGEMENT
// ===================================================================

void showCurrentTime() {
  DateTime now = rtc.now();
  Serial.println("Current RTC time: " + formatDateTime(now));
}

void handleSetTime(String args) {
  // Expected format: YYYY-MM-DD HH:MM:SS
  if (args.length() < 19) {
    Serial.println("Usage: settime YYYY-MM-DD HH:MM:SS");
    return;
  }

  int year = args.substring(0, 4).toInt();
  int month = args.substring(5, 7).toInt();
  int day = args.substring(8, 10).toInt();
  int hour = args.substring(11, 13).toInt();
  int minute = args.substring(14, 16).toInt();
  int second = args.substring(17, 19).toInt();

  rtc.adjust(DateTime(year, month, day, hour, minute, second));
  Serial.println("RTC time updated to " + args);
}

// ===================================================================
// DEEP SLEEP AND ALARMS
// ===================================================================

void goToDeepSleep() {
  Serial.println("Preparing to go into deep sleep...");

  // Attach wake-up source: external RTC interrupt on GPIO
  esp_sleep_enable_ext0_wakeup((gpio_num_t)RTC_INTERRUPT_PIN, 0);

  Serial.println("Going to sleep now...");
  delay(100);

  digitalWrite(LED_PIN, LOW);
  esp_deep_sleep_start();
}

void testAlarm() {
  if (rtc.alarmFired(1)) {
    Serial.println("Allarme 1 scattato!");
    rtc.clearAlarm(1);  // resetta lo stato
  }
  if (rtc.alarmFired(2)) {
    Serial.println("Allarme 2 scattato!");
    rtc.clearAlarm(2);
  }
}


// ===================================================================
// UTILITIES
// ===================================================================

String formatDateTime(DateTime dt) {
  char buf[20];
  sprintf(buf, "%04d-%02d-%02d %02d:%02d:%02d", 
          dt.year(), dt.month(), dt.day(), 
          dt.hour(), dt.minute(), dt.second());
  return String(buf);
}

void print_wakeup_reason() {
  // Show reason why ESP32 woke up
  esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();

  switch (wakeup_reason) {
    case ESP_SLEEP_WAKEUP_EXT0: Serial.println("Wakeup caused by external signal (RTC Alarm)"); break;
    case ESP_SLEEP_WAKEUP_TIMER: Serial.println("Wakeup caused by timer"); break;
    default: Serial.println("Wakeup not caused by alarm"); break;
  }
}

void printHelp() {
  Serial.println("\nAvailable commands:");
  Serial.println("  setalarm HH:MM      - Set alarm at given time");
  Serial.println("  clearalarm [1|2]    - Clear specific alarm");
  Serial.println("  getalarms           - Show alarms status");
  Serial.println("  time                - Show current RTC time");
  Serial.println("  settime YYYY-MM-DD HH:MM:SS - Set RTC time");
  Serial.println("  sleep               - Enter deep sleep");
  Serial.println("  test                - Set alarm 30s from now and sleep");
  Serial.println("  help                - Show this help message");
}
