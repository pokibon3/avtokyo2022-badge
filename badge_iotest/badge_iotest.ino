// AVTokyo 2022 Badge - full I/O test  (Arduino / LovyanGFX)
// ESP32-D0WD-V3, 8MB. Board: esp32:esp32:esp32
// LCD: ST7789 240x280 (landscape 280x240), SPI no-CS.  I2C: SHTC3 @0x70, KXTJ3-1057 @0x0E
// Results are shown on the LCD AND printed to Serial @115200.

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <Wire.h>

// ---------------- pin map (confirmed) ----------------
static const int PIN_TFT_SCLK = 18;
static const int PIN_TFT_MOSI = 23;
static const int PIN_TFT_DC   = 2;
static const int PIN_TFT_RST  = 4;
static const int PIN_TFT_BL   = 27;   // PWM backlight
static const int PIN_I2C_SDA  = 21;
static const int PIN_I2C_SCL  = 22;
static const int PIN_JOY_RIGHT= 32;
static const int PIN_JOY_DOWN = 33;
static const int PIN_JOY_UP   = 34;   // input-only
static const int PIN_JOY_LEFT = 35;   // input-only
static const int PIN_JOY_SEL  = 39;   // input-only
static const int PIN_BTN_A    = 25;
static const int PIN_BTN_B    = 26;
static const int PIN_USER_LED = 14;
static const int PIN_BAT_ADC  = 36;   // ADC1_CH0, input-only
static const int PIN_EXP_12   = 12;   // strap (flash V) - read only
static const int PIN_EXP_13   = 13;
static const int PIN_EXP_15   = 15;

static const uint8_t ADDR_SHTC3 = 0x70;
static const uint8_t ADDR_KXTJ3 = 0x0E;

// ---------------- LovyanGFX config -------------------
class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI      _bus;
public:
  LGFX(void) {
    { auto c = _bus.config();
      c.spi_host    = SPI3_HOST;      // VSPI
      c.spi_mode    = 0;
      c.freq_write  = 40000000;
      c.freq_read   = 16000000;
      c.spi_3wire   = false;
      c.use_lock    = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = PIN_TFT_SCLK;
      c.pin_mosi = PIN_TFT_MOSI;
      c.pin_miso = -1;
      c.pin_dc   = PIN_TFT_DC;
      _bus.config(c); _panel.setBus(&_bus);
    }
    { auto c = _panel.config();
      c.pin_cs   = 5;                 // original firmware drives GPIO5 as CS
      c.pin_rst  = PIN_TFT_RST;
      c.pin_busy = -1;
      c.memory_width  = 240;
      c.memory_height = 320;
      c.panel_width   = 240;
      c.panel_height  = 280;
      c.offset_x      = 0;
      c.offset_y      = 20;           // 240x280 panel centred in 240x320 CGRAM
      c.offset_rotation = 0;
      c.readable   = false;
      c.invert     = true;            // ST7789 typically needs inversion
      c.rgb_order  = false;
      c.dlen_16bit = false;
      c.bus_shared = false;
      _panel.config(c);
    }
    setPanel(&_panel);
  }
};
LGFX lcd;

// ---------------- raw I2C sensors --------------------
bool i2cPresent(uint8_t a){ Wire.beginTransmission(a); return Wire.endTransmission()==0; }

bool shtc3Read(float &t, float &h){
  Wire.beginTransmission(ADDR_SHTC3); Wire.write(0x35); Wire.write(0x17); // wakeup
  if (Wire.endTransmission()!=0) return false;
  delay(1);
  Wire.beginTransmission(ADDR_SHTC3); Wire.write(0x78); Wire.write(0x66); // T first, normal, no stretch
  if (Wire.endTransmission()!=0) return false;
  delay(20);
  if (Wire.requestFrom((int)ADDR_SHTC3, 6)!=6) return false;
  uint8_t b[6]; for(int i=0;i<6;i++) b[i]=Wire.read();
  uint16_t rT=(b[0]<<8)|b[1], rH=(b[3]<<8)|b[4];
  t = -45.0f + 175.0f*rT/65535.0f;
  h = 100.0f*rH/65535.0f;
  Wire.beginTransmission(ADDR_SHTC3); Wire.write(0xB0); Wire.write(0x98); Wire.endTransmission(); // sleep
  return true;
}

uint8_t kxRead1(uint8_t reg){
  Wire.beginTransmission(ADDR_KXTJ3); Wire.write(reg); Wire.endTransmission(false);
  Wire.requestFrom((int)ADDR_KXTJ3,1); return Wire.read();
}
void kxWrite(uint8_t reg,uint8_t val){
  Wire.beginTransmission(ADDR_KXTJ3); Wire.write(reg); Wire.write(val); Wire.endTransmission();
}
uint8_t kxWho=0;
void kxInit(){
  kxWho = kxRead1(0x0F);          // WHO_AM_I, expect 0x35
  kxWrite(0x1B, 0x00);            // standby to configure
  kxWrite(0x1B, 0xC0);            // PC1=1, RES=1 (12-bit high-res), GSEL=00 (+/-2g)
  delay(10);
}
void kxReadXYZ(float &x,float &y,float &z){
  Wire.beginTransmission(ADDR_KXTJ3); Wire.write(0x06); Wire.endTransmission(false);
  Wire.requestFrom((int)ADDR_KXTJ3,6);
  uint8_t b[6]; for(int i=0;i<6;i++) b[i]=Wire.read();
  int16_t rx=(int16_t)((b[1]<<8)|b[0])>>4;
  int16_t ry=(int16_t)((b[3]<<8)|b[2])>>4;
  int16_t rz=(int16_t)((b[5]<<8)|b[4])>>4;
  x=rx/1024.0f; y=ry/1024.0f; z=rz/1024.0f;   // 1024 counts/g @ +/-2g 12-bit
}

// ---------------- LCD dashboard ----------------------
static const int C_BG=0x0000, C_HDR=0x04A0, C_LBL=0x8410, C_VAL=0xFFFF;
static const int C_OK=0x07E0, C_NG=0xF800, C_ON=0x07E0, C_OFF=0x39E7;

void drawStatic(){
  lcd.fillScreen(C_BG);
  lcd.fillRect(0,0,lcd.width(),18,C_HDR);
  lcd.setTextColor(C_VAL,C_HDR); lcd.setTextDatum(textdatum_t::middle_left);
  lcd.setFont(&fonts::Font2); lcd.drawString("AVTokyo22 Badge  I/O TEST",4,9);
  lcd.setTextDatum(textdatum_t::top_left);
}
void label(const char*s,int x,int y){ lcd.setTextColor(C_LBL,C_BG); lcd.setFont(&fonts::Font2); lcd.drawString(s,x,y); }
void pad(const String&s,int n,int x,int y,int col){ String t=s; while((int)t.length()<n)t+=' '; lcd.setTextColor(col,C_BG); lcd.setFont(&fonts::Font2); lcd.drawString(t,x,y); }
void dot(int x,int y,bool on){ lcd.fillRoundRect(x,y,30,16,3,on?C_ON:C_OFF); lcd.setTextColor(C_BG,on?C_ON:C_OFF); lcd.setFont(&fonts::Font2); lcd.setTextDatum(textdatum_t::middle_center); lcd.drawString(on?"ON":"--",x+15,y+8); lcd.setTextDatum(textdatum_t::top_left); }

bool have_shtc3=false, have_kxtj3=false;

void setup(){
  Serial.begin(115200); delay(300);
  Serial.println("\n=== AVTokyo 2022 Badge  full I/O test ===");

  pinMode(PIN_USER_LED, OUTPUT); digitalWrite(PIN_USER_LED, LOW);
  pinMode(PIN_BTN_A, INPUT_PULLUP);
  pinMode(PIN_BTN_B, INPUT_PULLUP);
  pinMode(PIN_JOY_RIGHT, INPUT_PULLUP);
  pinMode(PIN_JOY_DOWN,  INPUT_PULLUP);
  pinMode(PIN_JOY_UP,    INPUT);   // input-only, board has ext pull-up
  pinMode(PIN_JOY_LEFT,  INPUT);   // input-only
  pinMode(PIN_JOY_SEL,   INPUT);   // input-only
  pinMode(PIN_EXP_12, INPUT);      // strap: read only
  pinMode(PIN_EXP_13, INPUT_PULLUP);
  pinMode(PIN_EXP_15, INPUT_PULLUP);
  analogSetPinAttenuation(PIN_BAT_ADC, ADC_11db);

  // Backlight: drive GPIO27 directly HIGH (bypass LovyanGFX light control)
  pinMode(PIN_TFT_BL, OUTPUT);
  digitalWrite(PIN_TFT_BL, HIGH);

  bool ok = lcd.init();
  Serial.printf("lcd.init() = %s\n", ok ? "true" : "false");
  lcd.setRotation(1);              // landscape 280x240
  // RGB splash x3 so there is time to see if the panel shows anything
  for (int i=0;i<3;i++){
    lcd.fillScreen(0xF800); delay(500);
    lcd.fillScreen(0x07E0); delay(500);
    lcd.fillScreen(0x001F); delay(500);
  }
  lcd.fillScreen(0x0000);
  drawStatic();

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
  Serial.print("I2C scan:");
  for(uint8_t a=0x08;a<0x78;a++) if(i2cPresent(a)){ Serial.printf(" 0x%02X",a); }
  Serial.println();
  have_shtc3 = i2cPresent(ADDR_SHTC3);
  have_kxtj3 = i2cPresent(ADDR_KXTJ3);
  if(have_kxtj3) kxInit();
  Serial.printf("SHTC3(0x70): %s   KXTJ3(0x0E): %s  WHO_AM_I=0x%02X (exp 0x35)\n",
                have_shtc3?"FOUND":"MISSING", have_kxtj3?"FOUND":"MISSING", kxWho);
}

uint32_t frame=0;
void loop(){
  bool led = frame & 1; digitalWrite(PIN_USER_LED, led);

  bool a   = !digitalRead(PIN_BTN_A);
  bool b   = !digitalRead(PIN_BTN_B);
  bool jr  = !digitalRead(PIN_JOY_RIGHT);
  bool jd  = !digitalRead(PIN_JOY_DOWN);
  bool ju  = !digitalRead(PIN_JOY_UP);
  bool jl  = !digitalRead(PIN_JOY_LEFT);
  bool js  = !digitalRead(PIN_JOY_SEL);
  int  e12 = digitalRead(PIN_EXP_12);
  int  e13 = digitalRead(PIN_EXP_13);
  int  e15 = digitalRead(PIN_EXP_15);
  int  batmv = analogReadMilliVolts(PIN_BAT_ADC);

  float t=NAN,h=NAN,ax=NAN,ay=NAN,az=NAN;
  if(have_shtc3) shtc3Read(t,h);
  if(have_kxtj3) kxReadXYZ(ax,ay,az);

  // ---- Serial report ----
  Serial.printf("[%lu] BTN A:%d B:%d | JOY U:%d D:%d L:%d R:%d SEL:%d | EXP io12:%d io13:%d io15:%d | LED:%d\n",
                frame,a,b,ju,jd,jl,jr,js,e12,e13,e15,led);
  Serial.printf("      SHTC3 %s T:%.2fC H:%.1f%% | KXTJ3 %s X:%.2f Y:%.2f Z:%.2fg | VBAT_adc:%dmV (x2=%dmV)\n",
                have_shtc3?"ok":"--", t,h, have_kxtj3?"ok":"--", ax,ay,az, batmv, batmv*2);

  // ---- LCD dashboard ----
  int y=24;
  label("SHTC3",6,y);  pad(have_shtc3?String(t,1)+"C "+String(h,0)+"%":"MISSING",14,86,y, have_shtc3?C_VAL:C_NG); y+=20;
  label("KXTJ3",6,y);  pad(have_kxtj3?("x"+String(ax,1)+" y"+String(ay,1)+" z"+String(az,1)):"MISSING",18,86,y, have_kxtj3?C_VAL:C_NG); y+=20;
  label("WHOAMI",6,y); pad("0x"+String(kxWho,HEX)+(kxWho==0x35?" OK":" NG"),10,86,y, kxWho==0x35?C_OK:C_NG); y+=20;
  label("VBAT",6,y);   pad(String(batmv)+"mV (x2 "+String(batmv*2)+")",16,86,y,C_VAL); y+=22;

  label("BTN",6,y);  dot(50,y-2,a); dot(84,y-2,b);
  lcd.setTextColor(C_LBL,C_BG); lcd.drawString("A    B",120,y); y+=22;

  label("JOY",6,y);
  dot(44,y-2,ju); lcd.setTextColor(C_LBL,C_BG); lcd.drawString("U",78,y);
  dot(92,y-2,jd); lcd.drawString("D",126,y);
  dot(140,y-2,jl);lcd.drawString("L",174,y);
  dot(188,y-2,jr);lcd.drawString("R",222,y); y+=20;
  label("SEL",6,y); dot(44,y-2,js); y+=22;

  label("EXP",6,y);
  pad("io12="+String(e12),8,44,y,C_VAL);
  pad("io13="+String(e13),8,120,y,C_VAL);
  pad("io15="+String(e15),8,196,y,C_VAL); y+=20;

  // LED heartbeat marker (top-right)
  lcd.fillCircle(lcd.width()-12,9,5, led?C_OK:C_OFF);

  frame++;
  delay(250);
}
