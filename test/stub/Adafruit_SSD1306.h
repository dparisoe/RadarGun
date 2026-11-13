// OLED stand-in that records what would be drawn (tests only).
#pragma once
#include <string>
#define SSD1306_SWITCHCAPVCC 2
#define SSD1306_WHITE 1
struct Adafruit_SSD1306{ std::string screen;
 Adafruit_SSD1306(int,int,TwoWire*,int){} bool begin(int,int){return true;}
 void clearDisplay(){ screen.clear(); } void setTextSize(int){} void setTextColor(int){} void setCursor(int,int){ if(!screen.empty()) screen+=" | "; }
 void print(const char*s){ screen+=s; } void display(){}
 template<class...A> void printf(const char*f,A...a){ char b[128]; snprintf(b,sizeof b,f,a...); screen+=b; } };
