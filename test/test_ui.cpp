// Host test for the sketch's pitch history, buttons, screens and serial commands.
// Compiles radar_gun.ino against minimal Arduino stand-ins in test/stub.
//
// Build:  g++ -std=gnu++17 -Itest/stub -I. test/test_ui.cpp -o test_ui && ./test_ui
#include "Arduino.h"
#include "../radar_gun.ino"

// host test for the UI: pitches, buttons, serial
static int fails = 0;
static void expect(bool ok, const char* what){ printf("  [%s] %s\n", ok?"PASS":"FAIL", what); if(!ok) ++fails; }
static void press(int pin, uint32_t holdMs){
  g_pin[pin]=LOW; for(uint32_t t=0;t<holdMs;t+=5){ g_millis+=5; handleButtons(); }
  g_pin[pin]=HIGH; for(int i=0;i<10;i++){ g_millis+=5; handleButtons(); }
}
int main(){
  setup();
  readyShown = true;
  press(kBtnPrev, 50);
  expect(oled.screen.find("NO PITCHES")!=std::string::npos, "button with no pitches says NO PITCHES");
  for (int i=0;i<55;i++){ radar::Pitch p; p.mph=60.0f+i*0.5f; p.hits=20; p.durationMs=400; p.snrDb=20;
                          g_millis += 20000; recordPitch(p); }
  expect(history.size()==50 && history.total()==55, "keeps the newest 50 of 55 pitches");
  expect(history.recent(0).number==55 && history.recent(49).number==6, "numbering survives roll-over");
  printf("    live screen: %s\n", oled.screen.c_str());
  expect(screen==Screen::Live && oled.screen.find("#55")!=std::string::npos, "live shows newest pitch #55");
  press(kBtnPrev, 50);
  printf("    after 1 prev: %s\n", oled.screen.c_str());
  expect(screen==Screen::Browse && history.recent(browseIdx).number==54, "first PREV shows #54");
  for(int i=0;i<60;i++) press(kBtnPrev, 50);
  expect(history.recent(browseIdx).number==6, "PREV stops at the oldest kept pitch");
  press(kBtnNext, 50);
  expect(history.recent(browseIdx).number==7, "NEXT steps forward");
  press(kBtnNext, 900);
  expect(screen==Screen::Live, "hold NEXT returns to live");
  press(kBtnPrev, 900);
  printf("    summary: %s\n", oled.screen.c_str());
  expect(screen==Screen::Summary, "hold PREV opens summary");
  g_millis += 31000; handleButtons();
  expect(screen==Screen::Live, "idle 30 s returns to live");
  press(kBtnPrev, 50);
  { radar::Pitch p; p.mph=88.8f; p.hits=20; p.durationMs=400; p.snrDb=21; recordPitch(p); }
  expect(screen==Screen::Live && history.recent(0).number==56, "new pitch while browsing jumps to live");
  Serial.out.clear(); Serial.in="csv\r\n"; handleSerial();
  std::string o=Serial.out; int lines=0; for(char c:o) if(c=='\n') ++lines;
  printf("    csv head: %s", o.substr(0, o.find('\n', o.find('\n')+1)+1).c_str());
  printf("    csv last: %s\n", o.substr(o.rfind('\n', o.size()-9)+1).c_str());
  expect(o.rfind("# radargun-csv v1",0)==0 && o.find("# end")!=std::string::npos && lines==53, "csv: header, column row, 50 rows, end marker");
  expect(o.find("\n7,63.0,101.4,")!=std::string::npos, "csv rows oldest first with mph and km/h");
  Serial.out.clear(); Serial.in="list\n"; handleSerial();
  printf("%s", Serial.out.substr(0, Serial.out.find('\n', Serial.out.find('\n')+1)+1).c_str());
  expect(Serial.out.find("Top 88.8")!=std::string::npos, "list includes summary");
  Serial.out.clear(); Serial.in="clear\n"; handleSerial();
  expect(history.empty() && Serial.out.find("cleared")!=std::string::npos, "clear empties history");
  Serial.out.clear(); Serial.in="bogus\n"; handleSerial();
  expect(Serial.out.find("Commands:")!=std::string::npos, "unknown command prints help");
  printf("%s\n", fails? "UI TESTS FAILED":"All UI tests passed");
  return fails;
}
