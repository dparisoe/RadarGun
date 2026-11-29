// Host test for the sketch's pitch history, buttons, screens and serial commands.
// Compiles radar_gun.ino against minimal Arduino stand-ins in test/stub.
//
// Build:  g++ -std=gnu++17 -Itest/stub -I. test/test_ui.cpp -o test_ui && ./test_ui
#include "Arduino.h"
#include "../radar_gun/radar_gun.ino"

// host test for the UI: pitches, buttons, serial
static int fails = 0;
static void expect(bool ok, const char* what){ printf("  [%s] %s\n", ok?"PASS":"FAIL", what); if(!ok) ++fails; }
static void press(int pin, uint32_t holdMs){
  g_pin[pin]=LOW; for(uint32_t t=0;t<holdMs;t+=5){ g_millis+=5; handleButtons(); }
  g_pin[pin]=HIGH; for(int i=0;i<10;i++){ g_millis+=5; handleButtons(); }
}
static void pressBoth(uint32_t holdMs){
  g_pin[kBtnPrev]=LOW; g_millis+=30; g_pin[kBtnNext]=LOW;
  for(uint32_t t=0;t<holdMs;t+=5){ g_millis+=5; handleButtons(); }
  g_pin[kBtnPrev]=HIGH; g_pin[kBtnNext]=HIGH; for(int i=0;i<10;i++){ g_millis+=5; handleButtons(); }
}
// One simulated drive-by, as frame detections: true speed V (as the gun sees it with
// factor 1.0), passing 1.5 m from the gun, seen out to ~25 m each side.
static void driveBy(double V){
  const double tau = 1.5 / (V * 0.44704), t0 = 1.6;
  for (int k = 0; k < 320; ++k) {
    const double t = k * radar::kFrameMs / 1000.0, dt = fabs(t - t0);
    radar::Detection d;
    const double sp = V * dt / sqrt(dt * dt + tau * tau) * cfg.calibration;
    d.valid = sp > 10.0; d.mph = (float)sp; d.snrDb = 25;
    g_millis += 10; calibrationFrame(d);
  }
  radar::Detection none;
  for (int k = 0; k < 60; ++k) { g_millis += 10; calibrationFrame(none); }
}

int main(){
  setup();
  expect(cfg.calibration == 1.0f, "no saved calibration: factor 1.0");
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

  printf("  -- calibration --\n");
  for (int i=0;i<3;i++){ radar::Pitch p; p.mph=70; p.hits=20; p.durationMs=400; p.snrDb=20; recordPitch(p); }
  pressBoth(2300);
  expect(screen==Screen::CalMeasure, "hold both 2 s enters calibration");
  printf("    screen: %s\n", oled.screen.c_str());
  expect(cfg.snrDb == 11.0f && calibrationConfig().snrDb == kCalMinSnrDb && kCalMinSnrDb == 13.0f,
         "calibration listens at 13 dB while pitches use 11 dB");
  { const std::string before = oled.screen;   // a few stray readings with no car
    const float strays[] = {87.3f, 23.9f, 61.0f, 112.4f, 44.4f};
    for (int k = 0; k < 300; ++k) {
      radar::Detection d;
      if (k % 60 == 7) { d.valid = true; d.mph = strays[k / 60]; d.snrDb = 14; }
      g_millis += 10; calibrationFrame(d);
    }
    expect(!calibrator.inRun() && calibrator.runs()==0 && calStatus[0]==0 && oled.screen==before,
           "stray readings don't start a run or show 'too short'"); }
  driveBy(35.14);
  printf("    after a run: %s\n", oled.screen.c_str());
  expect(calibrator.runs()==1 && fabsf(calibrator.measuredMph()-35.14f) < 0.02f, "drive-by measured as 35.14 (angle removed)");
  driveBy(35.14); driveBy(35.14);
  expect(calibrator.runs()==3, "three runs accepted");
  press(kBtnPrev, 50);
  expect(calibrator.runs()==2, "tap left removes the last run");
  press(kBtnNext, 50);
  expect(screen==Screen::CalEnter && fabsf(calEntry-35.1f) < 0.01f, "tap right: enter GPS speed, starts at 35.1");
  press(kBtnPrev, 50);
  expect(fabsf(calEntry-35.0f) < 0.01f, "tap left: -0.1");
  press(kBtnNext, 1500);
  printf("    entry after holding right 1.5 s: %.1f\n", calEntry);
  expect(calEntry > 38.5f && calEntry < 41.5f, "hold right: +1 steps with auto-repeat");
  for (int i=0;i<10 && calEntry > 35.05f;i++) press(kBtnPrev, 50);
  while (calEntry > 35.05f) { if (calEntry - 35.0f > 0.95f) press(kBtnPrev, 750); else press(kBtnPrev, 50); }
  expect(fabsf(calEntry-35.0f) < 0.01f, "set back to 35.0");
  pressBoth(2300);
  printf("    saved: %s  factor %.5f\n", oled.screen.c_str(), cfg.calibration);
  expect(screen==Screen::Live && fabsf(cfg.calibration - 35.0f/35.14f) < 0.0002f, "hold both: saves factor 0.9960");
  expect(fabsf(loadCalibration() - cfg.calibration) < 1e-6f, "factor stored in EEPROM, reloads after power-off");
  g_millis += 3000; handleButtons();
  expect(oled.screen.find("#")!=std::string::npos, "message clears back to the live screen");

  pressBoth(2300); driveBy(35.0f/0.996f);
  press(kBtnNext, 50);
  calEntry = 45.0f; pressBoth(2300);
  expect(screen==Screen::CalEnter && oled.screen.find("CHECK | SPEED")!=std::string::npos, "implausible GPS speed refused, stays on entry");
  const float before = cfg.calibration;
  calEntry = 35.0f; pressBoth(2300);
  expect(screen==Screen::Live, "corrected speed saves");
  pressBoth(2300); pressBoth(2300);
  expect(screen==Screen::Live && oled.screen.find("CANCELLED")!=std::string::npos && fabsf(cfg.calibration-before) < 0.0005f,
         "hold both again without entering a speed: cancelled, factor kept");
  press(kBtnPrev, 50);
  expect(screen==Screen::Browse, "buttons browse pitches again after calibration");
  g_pin[kBtnPrev]=LOW; for(int t=0;t<300;t+=5){ g_millis+=5; handleButtons(); }
  g_pin[kBtnNext]=LOW; for(int t=0;t<1000;t+=5){ g_millis+=5; handleButtons(); }
  g_pin[kBtnPrev]=g_pin[kBtnNext]=HIGH; for(int i=0;i<10;i++){ g_millis+=5; handleButtons(); }
  expect(screen==Screen::Browse, "both held under 2 s: nothing happens (no summary, no calibration)");

  Serial.out.clear(); Serial.in="cal 0.5\n"; handleSerial();
  expect(Serial.out.find("Refused")!=std::string::npos, "serial: cal 0.5 refused");
  Serial.out.clear(); Serial.in="cal 1.0123\ncal\n"; handleSerial();
  expect(fabsf(cfg.calibration-1.0123f) < 1e-6f && fabsf(loadCalibration()-1.0123f) < 1e-6f && Serial.out.find("1.0123")!=std::string::npos,
         "serial: cal 1.0123 sets and saves");
  Serial.out.clear(); Serial.in="cal reset\n"; handleSerial();
  expect(cfg.calibration == 1.0f && loadCalibration() == 1.0f, "serial: cal reset");

  printf("  -- trigger mode --\n");
  auto pitch = [](float mph){ radar::Pitch p; p.mph=mph; p.hits=20; p.durationMs=400; p.snrDb=20; return p; };
  auto step = [](uint32_t ms){ for(uint32_t t=0;t<ms;t+=5){ g_millis+=5; handleButtons(); } };
  history.clear(); screen = Screen::Live; g_millis += 5000; handleButtons();
  Serial.out.clear(); Serial.in="mode\n"; handleSerial();
  expect(!triggerMode && Serial.out.find("AUTO")!=std::string::npos, "starts in AUTO mode");
  press(kBtnPrev, 2000);
  expect(!triggerMode, "hold left 2 s: no mode change");
  press(kBtnPrev, 4200);
  printf("    after holding left 4 s: %s\n", oled.screen.c_str());
  expect(triggerMode && oled.screen.find("TRIGGER | MODE")!=std::string::npos, "hold left 4 s: TRIGGER MODE");
  expect(loadTriggerMode(), "mode saved in EEPROM, survives power-off");
  g_millis += 3000; handleButtons();
  printf("    live, no pitches: %s\n", oled.screen.c_str());
  expect(oled.screen.find("READY | TRIGGER")!=std::string::npos, "live screen says READY TRIGGER");
  onPitch(pitch(70));
  expect(history.empty() && Serial.out.find("trigger not held")!=std::string::npos, "pitch without the trigger is ignored");

  // Pull the trigger, ball seen 150-550 ms later, reported 250 ms after that.
  g_pin[kBtnNext]=LOW; step(100);
  printf("    trigger held: %s\n", oled.screen.c_str());
  expect(armed && oled.screen.find("ARMED")!=std::string::npos, "holding right arms: ARMED");
  step(700); onPitch(pitch(71.5f));
  expect(history.size()==1 && history.recent(0).mph==71.5f, "pitch during the hold is recorded");
  printf("    after the pitch: %s\n", oled.screen.c_str());
  expect(oled.screen.find("71.5")!=std::string::npos && oled.screen.find("ARMED")!=std::string::npos, "shows the speed while still held");
  step(300); onPitch(pitch(40));
  expect(history.size()==1 && history.recent(0).mph==71.5f, "slower second reading in the same pull ignored");
  step(300); onPitch(pitch(73));
  expect(history.size()==1 && history.recent(0).mph==73.0f && history.recent(0).number==1, "faster one in the same pull replaces it");
  g_pin[kBtnNext]=HIGH; step(50);
  expect(!armed && oled.screen.find("NO PITCHES")==std::string::npos && oled.screen.find("TRIGGER")!=std::string::npos,
         "let go: disarmed, no NO PITCHES message, back to TRIGGER");
  step(2000); onPitch(pitch(35));
  expect(history.size()==1, "throw back 2 s after letting go is ignored");

  // Let go as the ball arrives: reported after release, but it was seen during the hold.
  g_pin[kBtnNext]=LOW; step(400); g_pin[kBtnNext]=HIGH; step(100);
  onPitch(pitch(80));
  expect(history.size()==2 && history.recent(0).mph==80.0f, "pitch reported just after letting go still counts");
  g_pin[kBtnNext]=LOW; step(3000); g_pin[kBtnNext]=HIGH; step(50);
  expect(history.size()==2, "a long hold with nothing thrown records nothing");

  press(kBtnPrev, 50);
  expect(screen==Screen::Browse && history.recent(browseIdx).mph==73.0f, "left still browses in TRIGGER mode");
  press(kBtnNext, 50);
  expect(screen==Screen::Browse && browseIdx==0 && !armed, "right in browse steps to the newer pitch (doesn't arm)");
  press(kBtnNext, 50);
  expect(screen==Screen::Live && !armed, "right again: back to live, still not armed");
  g_pin[kBtnNext]=LOW; step(100); g_pin[kBtnPrev]=LOW; step(2200);
  g_pin[kBtnPrev]=g_pin[kBtnNext]=HIGH; step(50);
  expect(screen==Screen::CalMeasure && !armed, "both buttons still enter calibration");
  pressBoth(2300);
  Serial.out.clear(); Serial.in="mode auto\n"; handleSerial();
  expect(!triggerMode && !loadTriggerMode(), "serial: mode auto");
  onPitch(pitch(66));
  expect(history.size()==3, "AUTO mode records without the trigger");

  printf("  -- field log --\n");
  auto entry = [](int i){ LogRec r; EEPROM.get(kLogRecAddr + ((logHead.head - logHead.count + i + kLogCap) % kLogCap) * (int)sizeof(LogRec), r); return r; };
  expect(logHead.magic==kLogMagic && logHead.boot==1, "power-on counted (first boot is #1)");
  Serial.out.clear(); Serial.in="log clear\n"; handleSerial();
  expect(logHead.count==0 && logPendCount==0 && Serial.out.find("cleared")!=std::string::npos, "log clear empties it, waiting entries too");
  { radar::Pitch p = pitch(82.4f); p.hits=37; p.durationMs=380; p.snrDb=23.6f; g_millis = 754000; recordPitch(p); }
  expect(logPendCount==1 && logHead.count==0, "a pitch waits in RAM, not written straight away");
  armed = true; loop();
  expect(logPendCount==1, "not written while the trigger is held");
  armed = false; loop();
  expect(logPendCount==0 && logHead.count==1, "written on the next idle loop");
  expect(nextEnd == writeCount + radar::kN, "after a write the next frame starts past the pause");
  { const LogRec r = entry(0);
    expect(r.kind=='P' && r.mph10==824 && r.snrDb==24 && r.frames==37 && r.durMs==380 && r.secs==754 && r.boot==1,
           "entry holds kind, speed, SNR, frames, duration, time and power-on number"); }
  setTriggerMode(true); onPitch(pitch(70)); setTriggerMode(false); loop();
  expect(logHead.count==2 && entry(1).kind=='I', "a pitch ignored in TRIGGER mode is logged as I");
  { radar::Pitch p = pitch(45.3f); p.hits=3; logEvent('N', p); loop(); }
  Serial.out.clear(); Serial.in="log\n"; handleSerial();
  printf("%s", Serial.out.c_str());
  expect(Serial.out.find("3 entries")!=std::string::npos && Serial.out.find("0:12:34  P     82.4   24      37   380")!=std::string::npos
         && Serial.out.find("  N     45.3")!=std::string::npos, "log prints every entry, oldest first");
  // Power off and on: RAM is lost, EEPROM isn't.
  logHead = LogHead{}; logPendCount = 0; loadLog();
  expect(logHead.count==3 && logHead.boot==2 && entry(0).mph10==824, "log survives power-off; power-on #2");
  for (int i = 0; i < 110; ++i) { logEvent('P', pitch(20.0f + i)); loop(); }
  expect(logHead.count==kLogCap && entry(kLogCap-1).mph10==(20+109)*10 && entry(0).mph10==(20+110-kLogCap)*10,
         "when full, the oldest entries are overwritten");
  for (int i = 0; i < 20; ++i) logEvent('P', pitch(50));
  expect(logPendCount==kLogPending, "waiting entries are capped, never overrun");
  logPendCount = 0;
  { radar::Detection d; d.valid=true; d.snrDb=14; radar::Pitch p, nm; radar::PitchTracker t; t.begin(cfg);
    bool got=false;
    for (int k=0;k<40;++k){ d.valid = k<3; d.mph=45.0f+0.1f*k; t.update(d,p); got = got || t.takeNearMiss(nm); }
    expect(got && nm.hits==3 && fabsf(nm.mph-45.1f)<0.15f, "tracker reports a 3-frame event as a near miss"); }

  printf("%s\n", fails? "UI TESTS FAILED":"All UI tests passed");
  return fails;
}
