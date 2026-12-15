#define LOCAL_BUILD

const String unitID = "2"; //"* * * set this before compile * * *"; // 'n' for giga, 'Nano-Iot-n" for Nano 33 Io

#ifdef LOCAL_BUILD
String  elapsedTime;
String  gridAsString;
int     maxTemperature;
int     avgTemperature;
int     elapsedTimeInSeconds;
bool    showGrid;
bool    stoveOnTooLong;

#define CLOUD_TIME time_t
class CloudWrapper {
  public:
    void setup() {}
    void loop() {}
    bool isConnected() { return false; }
    CLOUD_TIME getLocalTime() { return 0; }
};
#else
#define CLOUD_TIME CloudTime
#include "thingProperties.h"
class CloudWrapper {
  public:
    void setup() {
      initProperties();
      ArduinoCloud.begin(ArduinoIoTPreferredConnection);
      setDebugMessageLevel(2);
      ArduinoCloud.printDebugInfo();
    }
    void loop() {
      ArduinoCloud.update();
    }
    bool isConnected() {
      return ArduinoCloud.connected();
    }
    CLOUD_TIME getLocalTime() {
      return ArduinoCloud.getLocalTime();
    }
};
#endif
CloudWrapper cloudWrapper;

#include <time.h>
class TimeSupport {
  private:
    static const unsigned long  NO_TIME = 0;
  public:
    static const int            N_DUMP_STRINGS = 4;
                TimeSupport();
    CLOUD_TIME  getCurrentTime();
    struct tm*  getBrokenDownTime(CLOUD_TIME t, struct tm* result);
    String      timeStr(CLOUD_TIME t);
    String      now();
    String      dump();
    void        getDump(String s[N_DUMP_STRINGS]);
};

TimeSupport::TimeSupport() {}
CLOUD_TIME TimeSupport::getCurrentTime() {
  return cloudWrapper.getLocalTime();
}
struct tm* TimeSupport::getBrokenDownTime(CLOUD_TIME t, struct tm* result) {
  if ((unsigned long)t == NO_TIME) {
    return nullptr;
  }
  time_t rawTime = (time_t)t;
  return localtime_r(&rawTime, result);
}
String TimeSupport::timeStr(CLOUD_TIME t) {
  if ((unsigned long)t == NO_TIME) {
    return "unknown time, no time from cloud";
  }
  time_t rawTime = (time_t)t;
  char buffer[128];
  char* timeStr = ctime_r(&rawTime, buffer);
  if (timeStr == NULL) {
    return "unknown time, ctime_r failed";
  }
  String s(buffer);
  s.trim();
  return s;
}
String TimeSupport::now() {
  return timeStr(getCurrentTime());
}
void TimeSupport::getDump(String s[N_DUMP_STRINGS]) {
    s[0] = "getCurrentTime(): ";
    s[0].concat((unsigned long)getCurrentTime());
    s[1] = "now(): ";
    s[1].concat(now());
    s[2] = "NO_TIME: ";
    s[2].concat(NO_TIME);
    struct tm brokenDownTime;
    struct tm* result = getBrokenDownTime(getCurrentTime(), &brokenDownTime);
    s[3] = "hour: ";
    s[3].concat(result ? result->tm_hour : -1);
}
TimeSupport*    timeSupport = nullptr;

#include <Wire.h>
#include <vector>
#include <set>

class Utils {
  public:
    const static bool DO_SERIAL = true;
    static String msToString(unsigned long ms);
    static void publishWithSep(String s, String sep);
    static void publish(String s);
    static String toString(bool b);
    static void waitForSomeSeconds(String msg) {
      const int WAIT_SECONDS = 3;
      Serial.print("Waiting for " + String(WAIT_SECONDS) + " seconds: " + msg);
      for (int i = 0; i < WAIT_SECONDS; i++) {
        Serial.print(".");
        delay(1000);
      }
      Serial.println("");
    }

    // Modified from https://playground.arduino.cc/Main/I2cScanner/
    static void scanI2C() {
      Wire.begin();
    
      Serial.println("I2C: Scanning for devices...");    
      std::vector<byte> foundDevices;
      String ss("I2C: Error numbers returned: ");
      for( byte address = 1; address < 127; address++ ) {
        // The i2c_scanner uses the return value of
        // the Write.endTransmisstion to see if
        // a device did acknowledge to the address.
        Wire.beginTransmission(address);
        byte error = Wire.endTransmission();
    
        if (error == 0) {
          foundDevices.push_back(address);
        } else {
          String err(address);
          err.concat(":");
          err.concat(error);
          err.concat(", ");
          ss.concat(err);
        }    
      }
      Serial.print("I2C: Devices found at: ");
      for (byte b : foundDevices) {
        Serial.print(b);
        Serial.print(" ");
      }
      Serial.println("");
      Serial.println(ss);
    }
};

class Timer {
  private:
    String        msg;
    unsigned long start;
  public:
    Timer(String msg) {
      this->msg = msg;
      start = millis();
    }
    ~Timer() {
      unsigned long ms = millis() - start;
      unsigned long seconds = ms / 1000;
      unsigned long remainingMS = ms % 1000;
      String msg("time for ");
      msg.concat(this->msg);
      msg.concat(": ");
      char buf[100];
      sprintf(buf, "%02u.%03u", seconds, remainingMS);
      msg.concat(String(buf));
      msg.concat(" seconds");
      Serial.println(msg);
    }
};

class DisplayParams {
  private:
    const int MIN_TEMP = 80; // for production
    const int MAX_TEMP = 100;
    const int THRESHOLD = 90;
    const int TOO_LONG_INTERVAL = 60 * 60; // seconds, e.g., 1 hour
    const int TEST_MIN_TEMP = 50; // for testing with skin temperature
    const int TEST_MAX_TEMP = 80;
    const int TEST_THRESHOLD = 60;
    const int TEST_TOO_LONG_INTERVAL = TOO_LONG_INTERVAL; // test worked, turn it down

  public:
    const bool PRODUCTION = unitID.equals("1") || unitID.equals("Nano-Iot-5");
    int minTemp;
    int maxTemp;
    int threshold;
    int tooLongInterval;
    DisplayParams() {
      if (PRODUCTION) {
        setParams();
      } else {
        setTestParams();
      }
    }
    void setTestParams() {
      this->minTemp = TEST_MIN_TEMP;
      this->maxTemp = TEST_MAX_TEMP;
      this->threshold = TEST_THRESHOLD;
      this->tooLongInterval = TEST_TOO_LONG_INTERVAL;
    }
    void setParams() {
      this->minTemp = MIN_TEMP;
      this->maxTemp = MAX_TEMP;
      this->threshold = THRESHOLD;
      this->tooLongInterval = TOO_LONG_INTERVAL;
    }
};
DisplayParams displayParams;

#include <float.h>

// #define USE_128_X_128

#ifdef USE_128_X_128
#include <U8g2lib.h>
U8G2_SSD1327_EA_W128128_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
class OLEDWrapper {
  private:
      const int START_BASELINE = 50;
      const int VERTICAL_SHIFT = 2;
      const int HORIZONTAL_SHIFT = 4;
      int   baseLine = START_BASELINE;
      int   leftMargin = HORIZONTAL_SHIFT;
      int getHeight() {
        return 96; // ??? why does u8g2.getHeight() return 128 ???
      }
      int getWidth() {
        return u8g2.getWidth();
      }

  public:
    // For showing hands/fingers. Stove burner temps will be different.
    static const long   MIN_TEMP_IN_F = 80;   // degrees F that will display as black superpixel.
    static const long   MAX_TEMP_IN_F = 90;   // degrees F that will display as white superpixel.

    void u8g2_prepare(void) {
      u8g2.setFont(u8g2_font_fur49_tn);
      u8g2.setFontRefHeightExtendedText();
      u8g2.setDrawColor(1);
      u8g2.setFontDirection(0);
    }
    void startup() {
      pinMode(10, OUTPUT);
      pinMode(9, OUTPUT);
      digitalWrite(10, 0);
      digitalWrite(9, 0);
      u8g2.begin();
      u8g2.setBusClock(400000);
    }
    void showMessages(String s[], int nStrings) {
      u8g2_prepare();
      u8g2.clearBuffer();
      u8g2.drawFrame(0, 0, getWidth(), getHeight());
      u8g2.setFont(u8g2_font_fur11_tf);
      for (int i = 0; i < nStrings; i++) {
        display(s[i], 0, 16 + (i * 16));
      }
      u8g2.sendBuffer();
    }
    void showTemp(int val) {
      u8g2_prepare();
      u8g2.clearBuffer();
      u8g2.drawUTF8(leftMargin, this->baseLine, String(val).c_str());
      u8g2.setFont(u8g2_font_fur11_tf);
      u8g2.drawUTF8(leftMargin + 4, this->baseLine + 20, "Fahrenheit");
      u8g2.sendBuffer();
    }
    void clear() {
      u8g2_prepare();
      u8g2.clearBuffer();
      u8g2.sendBuffer();
    }
    void setupBlurFilter() {}
    void startDisplay(const uint8_t *font) {
      u8g2_prepare();
      u8g2.clearBuffer();
      u8g2.setFont(font);
    }
    void endDisplay() {
      u8g2.sendBuffer();
    }
    void shiftDisplay() {
      baseLine += VERTICAL_SHIFT;
      leftMargin += HORIZONTAL_SHIFT;
      if (baseLine > 63) {
        baseLine = START_BASELINE;
        leftMargin = HORIZONTAL_SHIFT;
      }
    }
    void display(String s, int x, int y) {
      u8g2.drawUTF8(x, y, s.c_str());
    }
    void display(String s) {
      display(s, 0, 0);
    }
    void dump() {}
    void  displayDynamicGrid(float vals[]) {}
};
#else
#include <limits.h>

#include "Arduino_GigaDisplay_GFX.h"
#include "Fonts/FreeSans12pt7b.h"
#include "Fonts/FreeSans18pt7b.h"
#include "Fonts/FreeSans24pt7b.h"
#include "Fonts/Org_01.h"
#include "Fonts/Picopixel.h"
#include "Fonts/Tiny3x3a2pt7b.h"
#include "Fonts/TomThumb.h"

GigaDisplay_GFX display_;
const int COLOR_WHITE = display_.color565(255, 255, 255);
const int COLOR_BLACK = display_.color565(0, 0, 0);
const int COLOR_GRAY = display_.color565(27, 27, 27);
const int BACKGROUND_COLOR = COLOR_GRAY;

class OLEDWrapper {
  private:
    uint16_t currentColor = COLOR_WHITE;
    const int DEFAULT_FONT_SIZE = 3;
    const int backlightPin = 74; // D74 controls the backlight driver
    const GFXfont* font24 = &FreeSans24pt7b;
    const GFXfont* font18 = &FreeSans18pt7b;
    void display(String s, int textSize, uint16_t x, uint16_t y) {
      display(s, &FreeSans24pt7b, textSize, x, y);
    }
    void display(String s, const GFXfont* font, int textSize, uint16_t x, uint16_t y) {
      display_.setCursor(x, y);
      display_.setFont(font);
      display_.setTextSize(textSize);
      display_.print(s);
    }
    void doDisplaySmoothedDynamicGrid(uint16_t colors[], int size, int width, int height) {
      const int   FACTOR = height / 8; // 8x8 sensor grid
      const int   MASK_SIZE = FACTOR / 2;
      const int   DIV = MASK_SIZE * MASK_SIZE;
      const int   HALF_MASK_SIZE = MASK_SIZE / 2;
      const int   SUPER_PIXEL_SIZE = 32;
      const int   ROTATE_FACTOR = height - HALF_MASK_SIZE;
      int         sumR = 0;
      int         sumG = 0;
      int         sumB = 0;

      display_.startWrite();
      for (int row = HALF_MASK_SIZE; row < height - HALF_MASK_SIZE; row += SUPER_PIXEL_SIZE) {
        for (int col = HALF_MASK_SIZE; col < width - HALF_MASK_SIZE; col += SUPER_PIXEL_SIZE) {
          sumR = sumG = sumB = 0;
          for (int m = -HALF_MASK_SIZE; m <= HALF_MASK_SIZE; m++) {
            for (int n = -HALF_MASK_SIZE; n <= HALF_MASK_SIZE; n++) {
              int sensorX = (col + n) / FACTOR;
              int sensorY = (row + m) / FACTOR;
              int sensorIndex = (sensorX * 8) + sensorY;
              uint16_t color(colors[sensorIndex]);
              sumR += (color >> 8) & 0xF8;
              sumG += (color >> 3) & 0xFC;
              sumB += (color << 3) & 0xF8;
            }
          }
          int color = display_.color565(sumR / DIV, sumG / DIV, sumB / DIV);
          display_.fillRect(col, ROTATE_FACTOR - row, SUPER_PIXEL_SIZE, SUPER_PIXEL_SIZE, color);
        }
      }
      display_.endWrite();
    }
    void clampValues(int iVals[], float vals[], int nVals, int minVal, int maxVal) {
      for (int i = 0; i < nVals; i++) {
        if (vals[i] < minVal) {
          iVals[i] = minVal;
        } else {
          iVals[i] = (int)vals[i];
        }
        if (vals[i] > maxVal) {
          iVals[i] = maxVal;
        } else {
          iVals[i] = (int)vals[i];
        }
      }
    }
    uint16_t getColor(float percent) {
      const int START_RED = 173; // light blue
      const int START_GREEN = 216;
      const int START_BLUE = 230;
      const int END_RED = 255;
      const int END_GREEN = 0;
      const int END_BLUE = 0;
      return display_.color565((uint8_t)(abs(END_RED - START_RED) / percent),
                               (uint8_t)(abs(END_GREEN - START_GREEN) / percent),
                               (uint8_t)(abs(END_BLUE - START_BLUE) / percent));
    }
    void getMinMax(float vals[], int* min, int* max) {
      *min = INT_MAX;
      *max = INT_MIN;
      for (int i = 0; i < 64; i++) {
        if (vals[i] < *min) {
          *min = (int)vals[i];
        }
        if (vals[i] > *max) {
          *max = (int)vals[i];
        }
      }
    }
    void getTextBox(const GFXfont* font, String str, int textSize, int16_t x0, int16_t y0,
                    int16_t* x, int16_t* y, uint16_t* w, uint16_t* h) {
      display_.setFont(font);
      display_.setTextSize(textSize);
      display_.getTextBounds(str, x0, y0, x, y, w, h);
      // https://github.com/mrcodetastic/ESP32-HUB75-MatrixPanel-DMA/issues/43
      *w += (textSize * 2);
      *h += (textSize * 2);
    }
    void displayAtXY_(String s, int textSize, uint16_t x0, uint16_t y0) {
      clear_(s, textSize, x0, y0);
      int16_t   x;
      int16_t   y;
      uint16_t  w;
      uint16_t  h;

      getTextBox(font24, s, 1, x0, y0, &x, &y, &w, &h);
      display_.setTextColor(COLOR_WHITE);
      display_.setCursor(x0, y0 + h);
      display_.setFont(font24);
      display_.setTextSize(textSize);
      display_.print(s);
    }
    void clear_(String s, int textSize, uint16_t x0, uint16_t y0) {
      int16_t   x;
      int16_t   y;
      uint16_t  w;
      uint16_t  h;

      getTextBox(font24, s, 1, x0, y0, &x, &y, &w, &h);
      const int KLUDGE = 8;
      display_.fillRect(x0, y0, w + KLUDGE, h + KLUDGE, BACKGROUND_COLOR);
    }
    void displayNextToGrid_(String s, bool rightJustified) {
      fillRectWH(getHeight() + 1, 0, getWidth() - getHeight(), getHeight(), COLOR_BLACK);
      int16_t   x;
      int16_t   y;
      uint16_t  w;
      uint16_t  h;

      getTextBox(font24, "00:00:00", 1, 0, 0, &x, &y, &w, &h);
      display_.setTextColor(COLOR_WHITE);
      if (rightJustified) {
        display(s, font24, 1, getWidth() - w - 20, h); // right-justified
      } else {
        display(s, font24, 1, getHeight(), h); // left-justified
      }
    }
    void displayGridValues_(float vals[]) {
      int min;
      int max;
      getMinMax(vals, &min, &max);
      
      int16_t   x0;
      int16_t   y0;
      uint16_t  w;
      uint16_t  h;

      getTextBox(font18, "1", 1, 0, 0, &x0, &y0, &w, &h);
      for (int x = 0; x < 8; x++) {
        for (int y = 0; y < 8; y++) {
          int rotatedX = y;
          int rotatedY = 7 - x;
          int x0 = rotatedX * 64;
          int y0 = rotatedY * 64;
          int index = (y * 8) + x;
          uint16_t color = getColor((vals[index] - min) / (max - min));
          // display_.setTextColor(color);
          display(String((int)vals[index]), font18, 1, x0, y0 + h);
        }
      }
    }

    enum GridType { SMOOTHED, NOT_SMOOTHED, VALUES };
    
  public:
    void clear() {
      display_.fillScreen(COLOR_BLACK);
    }
    void startup() {
      pinMode(backlightPin, OUTPUT);
      delay(1000);
      display_.begin(); //init library
      clear();
      display_.setRotation(1);
    }
    void turnBackLightOn() {
      digitalWrite(backlightPin, HIGH);
    }
    void turnBackLightOff() {
      digitalWrite(backlightPin, LOW);
    }
    void fillRectWH(int x0, int y0, int w, int h, int color) {
      display_.fillRect(x0, y0, w, h, color);
    }  
    void display(String s) {
      display(s, DEFAULT_FONT_SIZE, 10, 10);
    }
    void displayAtXY(String s, int textSize, uint16_t x0, uint16_t y0) {
      displayAtXY_(s, textSize, x0, y0);
    }
    void clear(String s, int textSize, uint16_t x0, uint16_t y0) {
      clear_(s, textSize, x0, y0);
    }
    void displayNextToGrid(String s, bool rightJustified) {
      displayNextToGrid_(s, rightJustified);
    }
    void displaySmoothedDynamicGrid(float vals[]) {
      int iVals[64];
      clampValues(iVals, vals, 64, displayParams.minTemp, displayParams.maxTemp);
      uint16_t colors[64];
      for (int i = 0; i < 64; i++) {
        int val = map(iVals[i], displayParams.minTemp, displayParams.maxTemp, 0, 255);
        colors[i] = display_.color565(val, 0, 0);
      }      
      doDisplaySmoothedDynamicGrid(colors, 64, getHeight(), getHeight());
    }
    void displayUnsmoothedDynamicGrid(float vals[]) {
      int min;
      int max;
      getMinMax(vals, &min, &max);
      const int SHIFT = getWidth() - getHeight();
      display_.startWrite();
      for (int x = 0; x < 8; x++) {
        for (int y = 0; y < 8; y++) {
          int index = (y * 8) + x;
          int val = map(vals[index], min, max, 0, 255);
          int color = display_.color565(val, 0, 0);
          int rotatedX = y;
          int rotatedY = 7 - x;
          int blockWidth = getHeight() / 8;
          int x0 = rotatedX * blockWidth;
          int y0 = rotatedY * blockWidth;
          for (int i = 0; i < blockWidth; i++) {
            for (int j = 0; j < blockWidth; j++) {
              display_.drawPixel(x0 + j + SHIFT, y0 + i, color);
            }
          }
        }
      }
      display_.endWrite();
    }
    void displayGridValues(float vals[]) {
      displayGridValues_(vals);
    }
    void displayDynamicGrid(float vals[]) {
      GridType gridType = NOT_SMOOTHED;
      switch (gridType) {
        case SMOOTHED:
          displaySmoothedDynamicGrid(vals);
          break;
        case NOT_SMOOTHED:
          displayUnsmoothedDynamicGrid(vals);
          break;
        case VALUES:
          displayGridValues(vals);
          break;
      }
    }
    int getHeight() {
      return display_.height();
    }
    int getWidth() {
      return display_.width();
    }
    void showTemp(int temp) {
      const int Y_OFFSET = 48;
      String s(temp);
      s.concat(" F");
      displayAtXY(s, 1, 0, Y_OFFSET);
    }
    void setDrawColor(int color) {
      currentColor = color;
    }
    void drawLine(int x0, int y0, int x1, int y1) {
      // Rotate not happening automatically?
      display_.drawLine(y0, x0, y1, x1, currentColor);
    }
};
#endif
OLEDWrapper oledWrapper;

#include <SparkFun_GridEYE_Arduino_Library.h>

class GridEyeSupport {
public:
  GridEYE grideye;
  int     mostRecentValue = INT_MIN;

  void begin() {
    grideye.begin();
  }

  float readOneSensor(int i) {
    return (grideye.getPixelTemperature(i) * 9.0 / 5.0 + 32.0);
  }

  String getRowAsString(int row) {
    String ret;
    for (int i = 0; i < 8; i++) {
      int val = (int)(readOneSensor((row * 8) + i));
      char buf[80];
      int len = snprintf(buf, 80, (val < 100) ? " %2d" : "%3d", val);
      if (len < 0) {
        ret.concat(" --");
      } else if (val > 0) {
        ret.concat(String(buf));
      } else {
        ret.concat(" --");
      }
    }
    return ret;
  }

  // This will timeout after 15-20 seconds if the GridEye isn't connected.
  int getMax() {
    int theMax = INT_MIN;
    for (int i = 0; i < 64; i++) {
      int t = (int)(readOneSensor(i));
      if (t > theMax) {
        theMax = t;
      }
    }
    return theMax;
  }
  int getAverage() {
    long sum = 0;
    for (int i = 0; i < 64; i++) {
      sum += (long)(readOneSensor(i));
    }
    return (int)(sum / 64);
  }
};
GridEyeSupport gridEyeSupport;

String Utils::msToString(unsigned long ms) {
  int totalSeconds = ms / 1000;
  int secs = totalSeconds % 60;
  int minutes = (totalSeconds / 60) % 60;
  int hours = (totalSeconds / 60) / 60;

  char buf[100];
  sprintf(buf, "%02u:%02u:%02u", hours, minutes, secs);
  return String(buf);
}
void Utils::publishWithSep(String s, String sep) {
  if (DO_SERIAL) {
    String s1(msToString(millis()));
    s1.concat(sep);
    s1.concat(s);
    Serial.println(s1);
  }
}
void Utils::publish(String s) {
  publishWithSep(s, " ");
}
String Utils::toString(bool b) {
  if (b) {
    return "true";
  }
  return "false";
}

#ifdef LOCAL_BUILD
const int DATA_ROWS = 821; // get this value from the output of the python script
String gridEyeRows[DATA_ROWS * 2] = {
#if defined(__linux__)
#include "/home/ck/Documents/github/arduino-heat-sensor/data.txt"
#else
#include "C:\Users\chris\Documents\github\arduino-heat-sensor\data.txt"
#endif
};
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
class SensorData {
public:
  String    theTime;
  float     gridEyeValues[64];
  SensorData() {
    for (int i = 0; i < 64; i++) {
      gridEyeValues[i] = 0;
    }
  }
};
class DataProvider {
  private:
    void getItemAt(unsigned int index, SensorData& sensorData) {
      if (index >= DATA_ROWS) {
        Serial.println("index out of range: " + String(index) + " (max: " + String(DATA_ROWS - 1) + ")");
        return;
      }
      String t = gridEyeRows[index * 2];
      sensorData.theTime = t.substring(0, t.indexOf("."));
      String vals = gridEyeRows[index * 2 + 1];
      int charIndex = 1;
      for (int j = 0; j < 64; j++) {
        String valStr(vals[charIndex++]);
        valStr.concat(vals[charIndex++]);
        sensorData.gridEyeValues[j] = valStr.toFloat();
        charIndex++;
      }
    }
  public:
    void run() {
      oledWrapper.turnBackLightOn();
      for (unsigned int i = 0; i < DATA_ROWS; i++) {
        SensorData sensorData;
        getItemAt(i, sensorData);
        oledWrapper.displayUnsmoothedDynamicGrid(sensorData.gridEyeValues);
        oledWrapper.displayNextToGrid(sensorData.theTime, false);
        delay(2000);
      }
    }
};
#else
class DataProvider {
  public:
    void run() {}
};
#endif

class ButtonHandler {
  private:
    const int           BUTTON_PIN = 2;
    bool                lastButtonState = LOW;
    unsigned long       lastTimeButtonStateChanged = 0;
    const unsigned long DEBOUNCE_DURATION = 50; // milliseconds
  public:
    ButtonHandler() {
      pinMode(BUTTON_PIN, INPUT);
    }
    bool isPressed() {
      if (millis() - lastTimeButtonStateChanged > DEBOUNCE_DURATION) {
        byte buttonState = digitalRead(BUTTON_PIN);
        if (buttonState != lastButtonState) {
          lastTimeButtonStateChanged = millis();
          lastButtonState = buttonState;
          if (buttonState == HIGH) {
            return true;
          }
        }
      }
      return false;
    }
};
ButtonHandler buttonHandler;

#include <vector>
#include <cmath>
#include <tuple>
class Spinner {
  private:
    int middleX = oledWrapper.getWidth() / 2;
    int middleY = oledWrapper.getHeight() / 2;
    int lineLength = min(middleX, middleY);
    int color = COLOR_WHITE;
    int deg = 0;
    unsigned long msWhenOn = 0;
    unsigned long baseline = 0;
    unsigned long lastShift = 0;
    int incrementDegrees = 1;
    unsigned long lastDisplayTime = 0;
    const unsigned long DISPLAY_INTERVAL = 200; // milliseconds
  public:
    Spinner(int incrementDegrees) {
      this->incrementDegrees = incrementDegrees;
    }
    void reset() {
      deg = 0;
      color = COLOR_WHITE;
      msWhenOn = millis();
    }
    void display() {
      if (millis() - lastDisplayTime < DISPLAY_INTERVAL) {
        return;
      }
      int xEnd = lineLength * cos(deg * M_PI / 180.0);
      int yEnd = lineLength * sin(deg * M_PI / 180.0);

      oledWrapper.setDrawColor(color);
      oledWrapper.drawLine(middleX, middleY, middleX + xEnd, middleY + yEnd);
      deg += incrementDegrees;
      if (deg >= 360) {
        deg = 0;
        if (color == COLOR_WHITE) {
          color = COLOR_BLACK;
        } else {
          color = COLOR_WHITE;
        }
      }
      lastDisplayTime = millis();
    }
    void dump() {
      String s("Spinner: middleX: ");
      s.concat(middleX);
      s.concat(", middleY: ");
      s.concat(middleY);
      s.concat(", lineLength: ");
      s.concat(lineLength);
      s.concat(", ");
      Utils::publish(s);
    }
};
Spinner spinner(5);

class Sensor {
  private:
    int     pin;
    String  name;
    int     nSamples;
    double  total;
    unsigned long lastPublish = 0;

  public:
    const int THRESHOLD = 15;
    bool on = false;
    bool publish = false;

    bool      testing = false;
    int       testValue = -1;
    int       lastTestSpinnerMillis = millis();
    const int TEST_SPINNER_DURATION_MS = 3000;

    Sensor(int pin, String name) {
      this->pin = pin;
      this->name = name;
      clear();
      pinMode(pin, INPUT);
    }    
    void sample() {
      if (pin >= A0 && pin <= A5) {
          total += analogRead(pin);
      } else {
          total += digitalRead(pin);
      }
      nSamples++;
    }  
    void clear() {
      nSamples = 0;
      total = 0.0;
    }
    void publishData() {
      if (publish && (millis() > lastPublish + 2000)) {
        String s(Utils::msToString(millis()));
        s.concat(" Sensor_value: ");
        s.concat(getValue());
        Utils::publish(s);
        lastPublish = millis();
      }
    }
    int getValue() {
      if (testing) {
        if (millis() > lastTestSpinnerMillis + TEST_SPINNER_DURATION_MS) {
          if (testValue < THRESHOLD) {
            testValue = THRESHOLD + 10;
          } else {
            testValue = THRESHOLD - 10;  
          }
          lastTestSpinnerMillis = millis();
        }
        return testValue;
      }
      return round(total / nSamples);
    }
    void display_on_oled() {
      sample();
      int value = getValue();
      if ((value > THRESHOLD) != on) {
        on = !on;
        oledWrapper.clear();
        if (on) {
          spinner.reset();
          spinner.display();
        }
      } else {
        if (on) {
          spinner.display();
        }
      }
      publishData();
      clear();
    }
};
Sensor lightSensor1(A0, "Arduino light sensor");

class App {
  private:
    String configs[5] = {
      "Unit ID: " + unitID,
      "~Fri Oct  2 08:32:41 PM PDT 2026",
      "arduino-heat-sensor",
#ifdef USE_128_X_128
      "Using 128_X_128 OLED",
#else
      "Using GigaDisplay_GFX",
#endif
      "Production: " + Utils::toString(displayParams.PRODUCTION)
    };

    bool displayOn = false;

    void status() {
      for (String s : configs) {
        Utils::publish(s);
      }
    }

    const float DELTA = 3.0; // degrees F
    float previousVals[64] = {-1.0};
    bool changed(float vals[64]) {
      if (vals[0] < 0.0) {
        for (int i = 0; i < 64; i++) {
          previousVals[i] = vals[i];
        }
        return false;
      }
      bool changed = false;
      for (int i = 0; i < 64; i++) {
        if (abs(vals[i] - previousVals[i]) > DELTA) {
          return true;
        }
      }
      return false;
    }
    void getVals(float vals[64]) {
      for (int i = 0; i < 64; i++) {
        vals[i] = gridEyeSupport.readOneSensor(i);
      }
    }
    void displayGrid(float vals[64]) {
      oledWrapper.displayDynamicGrid(vals);
    }
    void runDemoData() {
      DataProvider dataProvider;
      dataProvider.run();
    }
    void checkSerial() {
      if (Utils::DO_SERIAL) {
        if (Serial.available() > 0) {
          String teststr = Serial.readString();  //read until timeout
          teststr.trim();                        // remove any \r \n whitespace at the end of the String
          if (teststr.equals("?")) {
            status();
          } else if (teststr.equals("runDemoData")) {
            runDemoData();
          } else if (teststr.equals("scan")) {
            Utils::scanI2C();
          } else if (teststr.equals("startTest")) {
            displayParams.setTestParams();
          } else if (teststr.equals("stopTest")) {
            displayParams.setParams();
          } else {
            String msg("Unknown command: '");
            msg.concat(teststr);
            Utils::publish(msg);
            return;
          }
          String msg("Command done: ");
          msg.concat(teststr);
          Utils::publish(msg);
         }
      }
    }
    unsigned long mostRecentDisplayTime = 0;
    void displayElapsed() {
      if (mostRecentDisplayTime > 0) {
        unsigned long elapsed = millis() - mostRecentDisplayTime;
        oledWrapper.displayAtXY(Utils::msToString(elapsed), 1, 0, 0);
      }
    }
    int prevMaxTemperature = -1;
    void display() {
      if (!displayOn) {
        oledWrapper.turnBackLightOn();
        displayOn = true;
        oledWrapper.fillRectWH(0, 0, oledWrapper.getWidth() - oledWrapper.getHeight(),
                          oledWrapper.getHeight(), BACKGROUND_COLOR);
      }
      float vals[64];
      getVals(vals);
      if (changed(vals)) {
#ifdef USE_128_X_128
        oledWrapper.showTemp(gridEyeSupport.getMax());
#else
        displayGrid(vals);
#endif
        for (int i = 0; i < 64; i++) {
          previousVals[i] = vals[i];
        }
      }
      if (prevMaxTemperature != gridEyeSupport.getMax()) {
        prevMaxTemperature = gridEyeSupport.getMax();
        oledWrapper.showTemp(prevMaxTemperature);
      }
      displayElapsed();
    }
    void publishValuesAsString() {
      for (int i = 0; i < 8; i++) {
        Utils::publish(gridEyeSupport.getRowAsString(i));
      }
    }
    String getGridAsString() {
      String ret;
      for (int i = 0; i < 8; i++) {
        ret.concat(gridEyeSupport.getRowAsString(i));
        if (i < 7) {
          ret.concat(" ");
        }
      }
      return ret;
    }
    class CloudData {
      public:
        const unsigned long CLOUD_PUBLISH_RATE_IN_MS = 5 * 1000; // every 5 seconds
        unsigned long       lastCloudPublish = 0;

        int previousElapsedTime = -1;
        String previousGridAsString = String("");
        int previousMaxTemperature = -1;
        int previousAvgTemperature = -1;
        void setCloudValues(int elapsedTimeInMS, String gridAsString_, int maxTemperature_, int avgTemperature_) {
          if (millis() - lastCloudPublish > CLOUD_PUBLISH_RATE_IN_MS) {
            lastCloudPublish = millis();
            int elapsedTimeInSeconds_ = elapsedTimeInMS / 1000;
            if (elapsedTimeInSeconds_ != previousElapsedTime) {
              previousElapsedTime = elapsedTimeInSeconds_;
              elapsedTime = Utils::msToString(elapsedTimeInMS);
              if (elapsedTimeInSeconds_ > displayParams.tooLongInterval) {
                stoveOnTooLong = true;
              }
            }
            if (!gridAsString_.equals(previousGridAsString)) {
              previousGridAsString = gridAsString_;
              gridAsString = gridAsString_;
            }
            if (maxTemperature_ != previousMaxTemperature) {
              previousMaxTemperature = maxTemperature_;
              maxTemperature = maxTemperature_;
            }
            if (avgTemperature_ != previousAvgTemperature) {
              previousAvgTemperature = avgTemperature_;
              avgTemperature = avgTemperature_;
            }
          }
        }
    } cloudData;
    bool thresholdReached() {
      return gridEyeSupport.getMax() >= displayParams.threshold;
    }
    void stopDisplay() {
      if (displayOn) {
        oledWrapper.clear();
        oledWrapper.turnBackLightOff();
        displayOn = false;
        mostRecentDisplayTime = 0;
        cloudData.setCloudValues(0, " -- -- -- -- -- -- -- --", -1, -1);
      }
    }
    // If the flag has been set, turn it off at midnight, so that the user can be reminded again the next day if the stove is left on too long.
    void resetOnTooLong() {
      struct tm brokenDownTime;
      if (timeSupport->getBrokenDownTime(cloudWrapper.getLocalTime(), &brokenDownTime) != nullptr) {
        if ((brokenDownTime.tm_hour == 0) && (stoveOnTooLong)) {
          stoveOnTooLong = false;
        }
      }
    }
  public:
    void setup() {
      cloudWrapper.setup();
      Wire.begin();
      if (Utils::DO_SERIAL) {
        Serial.begin(115200);
        delay(1000);
      }
      gridEyeSupport.begin();
      status();
      oledWrapper.startup();
      oledWrapper.clear();
      if (displayParams.PRODUCTION) {
        oledWrapper.display("Unit ID: " + unitID);
        delay(3000);
        oledWrapper.clear();
      }
      timeSupport = new TimeSupport();
      showGrid = false;
      stoveOnTooLong = false;
      displayOn = false;
    }
    void loop() {
      cloudWrapper.loop();
      if (thresholdReached()) {
        unsigned long thisMS = millis();
        if (mostRecentDisplayTime == 0) {
          mostRecentDisplayTime = thisMS;
        }
        display();
        unsigned long elapsed = thisMS - mostRecentDisplayTime;
        cloudData.setCloudValues(elapsed, getGridAsString(), gridEyeSupport.getMax(), gridEyeSupport.getAverage());
      } else {
        stopDisplay();
      }
      resetOnTooLong();
      checkSerial();
    }
};
App app;

void setup() {
  app.setup();
}

void loop() {
  app.loop();
}

void onShowGridChange()  {
  oledWrapper.clear();
}
void onElapsedTimeInSecondsChange() {}
void onElapsedTimeChange() {}
void onGridAsStringChange() {}
void onMaxTemperatureChange() {}
void onStoveOnTooLongChange() {}

/*
  Since AvgTemperature is READ_WRITE variable, onAvgTemperatureChange() is
  executed every time a new value is received from IoT Cloud.
*/
void onAvgTemperatureChange()  {
  // Add your code here to act upon AvgTemperature change
}
