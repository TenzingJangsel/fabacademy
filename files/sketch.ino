// Personal timetable device: ESP32 + 128x64 OLED + 2 buttons
// Downloads the timetable as a text file over Wi-Fi and shows the
// current class, minutes left and what's next.
// Button 1 (VIEW): look through the day's classes. Button 2 (REFRESH): download again.
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>

#ifndef DEMO_CLOCK
#define DEMO_CLOCK 1          // 1 = fast clock for testing (1 second = 1 minute), 0 = real time
#endif

const char* WIFI_SSID = "Wokwi-GUEST";   // on the real device: school Wi-Fi
const char* WIFI_PASS = "";
// Link to your timetable.txt (GitHub "Raw" link)
const char* DATA_URL = "https://raw.githubusercontent.com/YOUR-NAME/timetable-data/main/timetable.txt";

const int BTN_VIEW = 32, BTN_REFRESH = 33;
const long UTC_OFFSET = 6 * 3600;                 // Bhutan = UTC+6
const unsigned long FETCH_EVERY = 300000UL;       // download every 5 minutes
const unsigned long RETRY_EVERY = 30000UL;        // try again every 30 s when offline
const unsigned long BROWSE_TIMEOUT = 15000UL;     // go back to normal screen after 15 s
const int DEMO_START_MIN = 8 * 60 + 35;           // demo clock starts Monday 08:35

struct Block { uint8_t day; uint16_t start; uint16_t end; char title[21]; };
const int MAX_BLOCKS = 200;
Block blocks[MAX_BLOCKS];
Block fresh[MAX_BLOCKS];
int blockCount = 0;
char className[22] = "";
char freshClass[22] = "";
const char* DAY_NAMES[7] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};

// Saved copy, used until the first download works (and if the internet is down)
static const char FALLBACK[] = R"TT(
# week 2026-08-31 to 2026-09-06  (format: DAY start end title, sorted by start time)
CLASS Grade 10, Group 1
MON 06:00 06:01 Wakeup
MON 06:15 06:45 Morning Physical
MON 06:45 07:15 Washup
MON 07:25 08:05 Breakfast
MON 08:10 08:30 Ngondro
MON 08:40 09:30 Mathematics
MON 09:37 10:27 English
MON 10:27 10:52 Tea Break
MON 10:55 11:45 Economics
MON 11:52 12:42 History
MON 12:45 13:45 Lunch
MON 13:45 14:35 Biology
MON 14:42 15:32 Library
MON 15:40 16:30 Free period
MON 16:30 17:00 Tea Break
MON 17:00 18:50 Sports Learning Exp.
MON 19:00 19:50 Dinner
MON 22:00 22:05 Lights off
TUE 06:00 06:01 Wakeup
TUE 06:15 06:45 Morning Physical
TUE 06:45 07:15 Washup
TUE 07:25 08:05 Breakfast
TUE 08:10 08:30 Ngondro
TUE 08:40 09:30 Mathematics
TUE 09:37 10:27 Dzongkha
TUE 10:27 10:52 Tea Break
TUE 10:55 11:45 Library
TUE 11:52 12:42 Biology
TUE 12:45 13:45 Lunch
TUE 13:45 14:35 English
TUE 14:42 15:32 Physics
TUE 15:40 16:30 Geography
TUE 16:30 17:00 Tea Break
TUE 17:00 18:50 Sports Learning Exp.
TUE 19:00 19:50 Dinner
TUE 20:00 21:00 Self-study
TUE 22:00 22:05 Lights off
WED 06:00 06:01 Wakeup
WED 06:15 06:45 Morning Physical
WED 06:45 07:15 Washup
WED 07:25 08:05 Breakfast
WED 08:10 08:30 Ngondro
WED 08:40 09:30 English
WED 09:37 10:27 Mathematics
WED 10:27 10:52 Tea Break
WED 10:55 11:45 History
WED 11:52 12:42 Geography
WED 12:45 13:45 Lunch
WED 13:45 14:35 Library
WED 14:42 15:32 Dzongkha
WED 15:40 16:30 Chemistry
WED 16:30 17:00 Tea Break
WED 17:00 18:50 Mathematics
WED 19:00 19:50 Dinner
WED 20:00 21:00 Self-study
WED 22:00 22:05 Lights off
THU 06:00 06:01 Wakeup
THU 06:15 06:45 Morning Physical
THU 06:45 07:15 Washup
THU 07:25 08:05 Breakfast
THU 08:10 08:30 Ngondro
THU 08:40 09:30 English
THU 09:37 10:27 Physics
THU 10:27 10:52 Tea Break
THU 10:55 11:45 Dzongkha
THU 11:52 12:42 Economics
THU 12:45 13:45 Lunch
THU 13:45 14:35 History
THU 14:42 15:32 Library
THU 15:40 16:30 Mathematics
THU 16:30 17:00 Tea Break
THU 17:00 18:50 Biology
THU 19:00 19:50 Dinner
THU 20:00 21:00 Dzongkha Debate
THU 22:00 22:05 Lights off
FRI 06:00 06:01 Wakeup
FRI 06:15 06:45 Morning Physical
FRI 06:45 07:15 Washup
FRI 07:25 08:05 Breakfast
FRI 08:10 08:30 Ngondro
FRI 08:40 09:30 Geography
FRI 09:37 10:27 Physics
FRI 10:27 10:52 Tea Break
FRI 10:55 11:45 Chemistry
FRI 11:52 12:42 Dzongkha
FRI 12:45 13:45 Lunch
FRI 13:45 14:35 Mathematics
FRI 14:42 15:32 English
FRI 15:40 16:30 Aesthetics Learning
FRI 16:30 17:00 Tea Break
FRI 17:00 18:50 Life Science Webcast
FRI 19:00 19:50 Dinner
FRI 20:00 21:00 Self-study
FRI 22:00 22:05 Lights off
SAT 06:00 06:01 Wakeup
SAT 06:15 06:45 Morning Physical
SAT 06:45 07:15 Washup
SAT 07:25 08:05 Breakfast
SAT 08:10 08:30 Ngondro
SAT 08:40 09:30 Sports Meet-Stadium
SAT 09:37 10:27 Sports Meet-Stadium
SAT 10:27 10:52 Tea Break
SAT 10:55 11:45 Sports Meet-Stadium
SAT 11:52 12:42 Sports Meet-Stadium
SAT 12:45 13:45 Lunch
SAT 13:45 14:35 Mentor-mentee Mtg
SAT 14:42 15:32 Mentor-mentee Mtg
SAT 16:30 17:00 Tea Break
SAT 17:00 18:50 Machine Learning
SAT 19:00 19:50 Dinner
SAT 22:00 22:05 Lights off
)TT";

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool dataLive = false, tried = false, forceFetch = false;
unsigned long lastTry = 0, lastDraw = 0, lastBtnTime = 0;
bool browsing = false;
int browseDay = 0, browsePage = 0;
bool lastViewBtn = HIGH, lastRefBtn = HIGH;

// Reads lines like "MON 08:40 09:30 Mathematics" and "CLASS Grade 10, Group 1"
int parseText(const char* text, Block* out, int maxOut, char* cls) {
  int count = 0;
  const char* p = text;
  while (*p && count < maxOut) {
    char line[64]; int n = 0;
    while (*p && *p != '\n' && n < 63) line[n++] = *p++;
    while (*p && *p != '\n') p++;
    if (*p == '\n') p++;
    line[n] = 0;
    if (n && line[n - 1] == '\r') line[--n] = 0;
    if (line[0] == 0 || line[0] == '#') continue;
    if (strncmp(line, "CLASS ", 6) == 0) { strncpy(cls, line + 6, 21); cls[21] = 0; continue; }
    char d[4]; int h1, m1, h2, m2, pos = 0;
    if (sscanf(line, "%3s %d:%d %d:%d %n", d, &h1, &m1, &h2, &m2, &pos) != 5) continue;
    int di = -1;
    for (int i = 0; i < 7; i++) if (strcmp(d, DAY_NAMES[i]) == 0) di = i;
    if (di < 0 || h1 > 23 || h2 > 23 || m1 > 59 || m2 > 59) continue;
    int s = h1 * 60 + m1, e = h2 * 60 + m2;
    if (e <= s || pos == 0 || line[pos] == 0) continue;
    Block& b = out[count++];
    b.day = di; b.start = s; b.end = e;
    strncpy(b.title, line + pos, 20); b.title[20] = 0;
  }
  return count;
}

bool getNow(int& day, int& mins) {
#if DEMO_CLOCK
  long total = DEMO_START_MIN + (long)(millis() / 1000);
  day = (total / 1440) % 7; mins = total % 1440;
  return true;
#else
  struct tm ti;
  if (!getLocalTime(&ti, 0)) return false;
  day = (ti.tm_wday + 6) % 7; mins = ti.tm_hour * 60 + ti.tm_min;
  return true;
#endif
}

int findCurrent(int day, int mins) {
  for (int i = 0; i < blockCount; i++)
    if (blocks[i].day == day && mins >= blocks[i].start && mins < blocks[i].end) return i;
  return -1;
}
int findNext(int day, int mins) {
  int best = -1;
  for (int i = 0; i < blockCount; i++)
    if (blocks[i].day == day && blocks[i].start > mins && (best < 0 || blocks[i].start < blocks[best].start)) best = i;
  return best;
}

void text(int x, int y, int size, const char* s) { oled.setTextSize(size); oled.setCursor(x, y); oled.print(s); }

void drawLive(int day, int mins) {
  char buf[40];
  int cur = findCurrent(day, mins), nxt = findNext(day, mins);
  oled.clearDisplay();
  snprintf(buf, sizeof(buf), "%s %02d:%02d", DAY_NAMES[day], mins / 60, mins % 60);
  text(0, 0, 1, buf);
  text(dataLive ? 104 : 98, 0, 1, dataLive ? "LIVE" : "SAVED");
  text(0, 10, 1, className[0] ? className : "Timetable");
  oled.drawFastHLine(0, 20, 128, SSD1306_WHITE);
  const char* now = cur >= 0 ? blocks[cur].title : "Free time";
  text(0, 25, strlen(now) <= 10 ? 2 : 1, now);
  if (cur >= 0) { snprintf(buf, sizeof(buf), "%d min left", blocks[cur].end - mins); text(0, 43, 1, buf); }
  if (nxt >= 0) snprintf(buf, sizeof(buf), "Next %02d:%02d %.10s", blocks[nxt].start / 60, blocks[nxt].start % 60, blocks[nxt].title);
  else snprintf(buf, sizeof(buf), "No more today");
  text(0, 55, 1, buf);
  oled.display();
}

int dayIndexes(int day, int* idx) {
  int n = 0;
  for (int i = 0; i < blockCount && n < 40; i++) if (blocks[i].day == day) idx[n++] = i;
  return n;
}

void drawBrowse() {
  int idx[40], n = dayIndexes(browseDay, idx);
  int pages = (n + 4) / 5; if (pages < 1) pages = 1;
  char buf[40];
  oled.clearDisplay();
  snprintf(buf, sizeof(buf), "%s  page %d/%d", DAY_NAMES[browseDay], browsePage + 1, pages);
  text(0, 0, 1, buf);
  oled.drawFastHLine(0, 10, 128, SSD1306_WHITE);
  if (n == 0) text(0, 14, 1, "No classes");
  for (int r = 0; r < 5; r++) {
    int k = browsePage * 5 + r;
    if (k >= n) break;
    snprintf(buf, sizeof(buf), "%02d:%02d %.15s", blocks[idx[k]].start / 60, blocks[idx[k]].start % 60, blocks[idx[k]].title);
    text(0, 14 + r * 10, 1, buf);
  }
  oled.display();
}

bool fetchTimetable() {
  if (WiFi.status() != WL_CONNECTED) return false;
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  if (!http.begin(client, DATA_URL)) return false;
  bool ok = false;
  if (http.GET() == 200) {
    String body = http.getString();
    freshClass[0] = 0;
    int n = parseText(body.c_str(), fresh, MAX_BLOCKS, freshClass);
    if (n > 0) {                                   // keep the old timetable if the file is wrong
      memcpy(blocks, fresh, sizeof(Block) * n); blockCount = n;
      if (freshClass[0]) strcpy(className, freshClass);
      ok = true;
    }
  }
  http.end();
  return ok;
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_VIEW, INPUT_PULLUP);
  pinMode(BTN_REFRESH, INPUT_PULLUP);
  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { Serial.println("OLED not found"); while (true) delay(100); }
  oled.setTextColor(SSD1306_WHITE);
  oled.clearDisplay(); text(0, 0, 1, "Connecting to Wi-Fi..."); oled.display();
  blockCount = parseText(FALLBACK, blocks, MAX_BLOCKS, className);
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  configTime(UTC_OFFSET, 0, "pool.ntp.org", "time.nist.gov");
}

void loop() {
  unsigned long now = millis();
  int day, mins;
  bool haveTime = getNow(day, mins);

  bool v = digitalRead(BTN_VIEW), r = digitalRead(BTN_REFRESH);
  if (v == LOW && lastViewBtn == HIGH && now - lastBtnTime > 200) {
    lastBtnTime = now; lastDraw = 0;
    if (!browsing) {
      browsing = true; browseDay = haveTime ? day : 0; browsePage = 0;
      int idx[40], n = dayIndexes(browseDay, idx), k = 0;     // open on the page with the current class
      while (k < n && blocks[idx[k]].end <= mins) k++;
      browsePage = (k < n ? k : n - 1) / 5; if (browsePage < 0) browsePage = 0;
    } else {
      int idx[40], n = dayIndexes(browseDay, idx);
      int pages = (n + 4) / 5; if (pages < 1) pages = 1;
      if (++browsePage >= pages) { browsePage = 0; browseDay = (browseDay + 1) % 7; }
    }
  }
  if (r == LOW && lastRefBtn == HIGH && now - lastBtnTime > 200) { lastBtnTime = now; forceFetch = true; }
  lastViewBtn = v; lastRefBtn = r;
  if (browsing && now - lastBtnTime > BROWSE_TIMEOUT) { browsing = false; lastDraw = 0; }

  if (WiFi.status() == WL_CONNECTED && (forceFetch || !tried || now - lastTry >= (dataLive ? FETCH_EVERY : RETRY_EVERY))) {
    forceFetch = false; tried = true; lastTry = now;
    dataLive = fetchTimetable();
    Serial.println(dataLive ? "Timetable downloaded" : "Download failed, using saved timetable");
    lastDraw = 0;
  }

  if (lastDraw && now - lastDraw < 250) return;
  lastDraw = now ? now : 1;
  if (browsing) drawBrowse();
  else if (!haveTime) { oled.clearDisplay(); text(0, 0, 1, "Getting the time..."); oled.display(); }
  else drawLive(day, mins);
}