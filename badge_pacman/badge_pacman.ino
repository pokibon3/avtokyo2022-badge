// PAC-MAN (classic maze) for AVTokyo 2022 Badge  (Arduino / LovyanGFX)
// LCD ST7789 240x280 round-corner panel, landscape 280x240. CS=5, BL=27 (direct HIGH).
// Controls: joystick UP=34 DOWN=33 LEFT=35 RIGHT=32 SELECT=39, buttons A=25 B=26.
// Authentic 28x31 maze. Portrait-shaped maze sits centred with wide side margins,
// so nothing lands in the display's rounded corners. One full-screen sprite -> no flicker.

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include "types.h"

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel; lgfx::Bus_SPI _bus;
public:
  LGFX(){
    { auto c=_bus.config(); c.spi_host=SPI3_HOST; c.spi_mode=0;
      c.freq_write=40000000; c.freq_read=16000000; c.spi_3wire=false;
      c.use_lock=true; c.dma_channel=SPI_DMA_CH_AUTO;
      c.pin_sclk=18; c.pin_mosi=23; c.pin_miso=-1; c.pin_dc=2;
      _bus.config(c); _panel.setBus(&_bus); }
    { auto c=_panel.config(); c.pin_cs=5; c.pin_rst=4; c.pin_busy=-1;
      c.memory_width=240; c.memory_height=320; c.panel_width=240; c.panel_height=280;
      c.offset_x=0; c.offset_y=20; c.readable=false; c.invert=true;
      c.rgb_order=false; c.dlen_16bit=false; c.bus_shared=false;
      _panel.config(c); }
    setPanel(&_panel);
  }
};
LGFX lcd;
LGFX_Sprite fb(&lcd);

#define P_UP 34
#define P_DN 33
#define P_LT 35
#define P_RT 32
#define P_SEL 39
#define P_A 25
#define P_B 26
#define P_BL 27

// ---------------- classic maze ----------------
static const int GW=28, GH=31, T=7;
static const int MW=GW*T, MH=GH*T;          // 196 x 217
static const int SW=280, SH=240;
static const int OX=(SW-MW)/2, OY=20;       // centred; HUD in left/right margins
static const int TUNROW=14;

const char* MAZE[GH] = {
"############################",
"#............##............#",
"#.####.#####.##.#####.####.#",
"#o####.#####.##.#####.####o#",
"#.####.#####.##.#####.####.#",
"#..........................#",
"#.####.##.########.##.####.#",
"#.####.##.########.##.####.#",
"#......##....##....##......#",
"######.##### ## #####.######",
"     #.##### ## #####.#     ",
"     #.##          ##.#     ",
"     #.## ###--### ##.#     ",
"######.## #      # ##.######",
"      .   #      #   .      ",
"######.## #      # ##.######",
"     #.## ######## ##.#     ",
"     #.##          ##.#     ",
"######.## ######## ##.######",
"######.## ######## ##.######",
"#............##............#",
"#.####.#####.##.#####.####.#",
"#.####.#####.##.#####.####.#",
"#o..##.......  .......##..o#",
"###.##.##.########.##.##.###",
"###.##.##.########.##.##.###",
"#......##....##....##......#",
"#.##########.##.##########.#",
"#.##########.##.##########.#",
"#..........................#",
"############################",
};
char mc(int c,int r){ if(r<0||r>=GH||c<0||c>=GW) return '#'; const char*s=MAZE[r]; int n=0; while(s[n])n++; return c<n ? s[c] : ' '; }

uint8_t cellg[GH][GW];     // 0 empty, 1 dot, 2 power
int totalDots=0, eaten=0;

enum { D_NONE=0, D_UP, D_DN, D_LT, D_RT };
int DX[5]={0,0,0,-1,1}, DY[5]={0,-1,1,0,0};

Ent pac;
Ghost gh[4];

int score=0, lives=3, frightened=0, want=D_NONE;
uint32_t frame=0;

static const uint16_t C_WALL=0x043F, C_DOOR=0xFD5F, C_DOT=0xFED4, C_POW=0xFC60, C_PAC=0xFFE0,
  C_RED=0xF800, C_PNK=0xFD5F, C_CYN=0x07FF, C_ORG=0xFCA0,
  C_FRI=0x241F, C_EYE=0xFFFF, C_PUP=0x0008, C_TXT=0xFFFF;

bool wallPac(int c,int r){ char m=mc(c,r); return m=='#'||m=='-'; }
bool wallGho(int c,int r){ return mc(c,r)=='#'; }
int ctr(int i){ return i*T+T/2; }
int col(int x){ return (x-T/2)/T; }
bool aligned(Ent&e){ return ((e.x-T/2)%T==0)&&((e.y-T/2)%T==0); }

void buildMaze(){
  totalDots=0;
  for(int r=0;r<GH;r++) for(int c=0;c<GW;c++){
    char m=mc(c,r);
    cellg[r][c] = (m=='.')?1 : (m=='o')?2 : 0;
    if(cellg[r][c]) totalDots++;
  }
}
void resetPositions(){
  pac={ctr(13),ctr(23),D_LT}; want=D_NONE;
  gh[0]={ctr(13),ctr(13),D_UP,C_RED,13,13,false,false};
  gh[1]={ctr(12),ctr(14),D_UP,C_PNK,12,14,false,false};
  gh[2]={ctr(14),ctr(14),D_UP,C_CYN,14,14,false,false};
  gh[3]={ctr(15),ctr(13),D_UP,C_ORG,15,13,false,false};
  frightened=0;
}
void newGame(){ buildMaze(); score=0; lives=3; eaten=0; resetPositions(); }

bool inHouse(int c,int r){ return r>=13&&r<=15&&c>=11&&c<=16; }

int ghostDir(Ghost&g){
  int c=col(g.x), r=col(g.y), pc=col(pac.x), pr=col(pac.y), tc,tr;
  if(g.eaten){ tc=g.sc; tr=g.sr; }
  else if(!g.out){ tc=13; tr=11; }                 // climb out of the house
  else if(g.col==C_RED){ tc=pc; tr=pr; }
  else if(g.col==C_PNK){ tc=pc+4*DX[pac.dir]; tr=pr+4*DY[pac.dir]; }
  else if(g.col==C_CYN){ tc=pc+2*DX[pac.dir]; tr=pr+2*DY[pac.dir]; }
  else { int d=abs(pc-c)+abs(pr-r); if(d>8){tc=pc;tr=pr;} else {tc=1;tr=GH-2;} }
  int rev=g.dir==D_UP?D_DN:g.dir==D_DN?D_UP:g.dir==D_LT?D_RT:g.dir==D_RT?D_LT:D_NONE;
  int best=D_NONE; long bv=(frightened&&!g.eaten)?-1:0x7fffffffL;
  for(int d=D_UP; d<=D_RT; d++){
    if(d==rev) continue;
    int nc=c+DX[d], nr=r+DY[d];
    if(r==TUNROW&&(nc<0||nc>=GW)) nc=(nc<0)?GW-1:0;
    if(wallGho(nc,nr)) continue;
    long dist=(long)(nc-tc)*(nc-tc)+(long)(nr-tr)*(nr-tr);
    if(frightened&&!g.eaten){ if(dist>bv){bv=dist;best=d;} }
    else { if(dist<bv){bv=dist;best=d;} }
  }
  return best==D_NONE?rev:best;
}
void stepGhost(Ghost&g){
  Ent e{g.x,g.y,g.dir};
  if(aligned(e)){
    g.dir=ghostDir(g);
    if(!g.out && col(g.y)<=11) g.out=true;
    if(g.eaten && col(g.x)==g.sc && col(g.y)==g.sr){ g.eaten=false; g.out=false; }
  }
  e.dir=g.dir;
  if(aligned(e)&&col(e.y)==TUNROW){
    if(col(e.x)<=0&&e.dir==D_LT) e.x=ctr(GW-1);
    else if(col(e.x)>=GW-1&&e.dir==D_RT) e.x=ctr(0);
  }
  int nc=col(e.x)+DX[e.dir], nr=col(e.y)+DY[e.dir];
  if(!(aligned(e)&&wallGho(nc,nr))){ e.x+=DX[e.dir]; e.y+=DY[e.dir]; }
  g.x=e.x; g.y=e.y;
}
void stepPac(){
  if(aligned(pac)){
    int nc=col(pac.x)+DX[want], nr=col(pac.y)+DY[want];
    bool tun=(col(pac.y)==TUNROW)&&(nc<0||nc>=GW);
    if(want!=D_NONE&&(tun||!wallPac(nc,nr))) pac.dir=want;
    int c=col(pac.x), r=col(pac.y);
    if(cellg[r][c]==1){ cellg[r][c]=0; score+=10; eaten++; }
    else if(cellg[r][c]==2){ cellg[r][c]=0; score+=50; eaten++; frightened=240; }
  }
  if(aligned(pac)&&col(pac.y)==TUNROW){
    if(col(pac.x)<=0&&pac.dir==D_LT) pac.x=ctr(GW-1);
    else if(col(pac.x)>=GW-1&&pac.dir==D_RT) pac.x=ctr(0);
  }
  int nc=col(pac.x)+DX[pac.dir], nr=col(pac.y)+DY[pac.dir];
  if(!(aligned(pac)&&wallPac(nc,nr))){ pac.x+=DX[pac.dir]; pac.y+=DY[pac.dir]; }
}

// ---------- drawing ----------
int PR=T/2;
// quarter-circle arc, centre (cx,cy), radius R, into quadrant (qx,qy) in {-1,+1}
void arcQ(int cx,int cy,int R,int qx,int qy,uint16_t col){
  for(int dx=0;dx<=R;dx++){ int dy=(int)lround(sqrt((double)(R*R-dx*dx)));
    fb.drawPixel(cx+qx*dx, cy+qy*dy, col); }
}
static const int WR=3;   // wall corner radius (max for T=7)
void drawMaze(){
  for(int r=0;r<GH;r++) for(int c=0;c<GW;c++){
    int X=OX+c*T, Y=OY+r*T; char m=mc(c,r);
    if(m=='-'){ fb.fillRect(X,Y+T/2-1,T,2,C_DOOR); continue; }
    if(cellg[r][c]==1){ fb.fillCircle(X+T/2,Y+T/2,1,C_DOT); continue; }
    if(cellg[r][c]==2 && ((frame/8)&1)){ fb.fillCircle(X+T/2,Y+T/2,2,C_POW); continue; }
    if(m!='#') continue;
    // authentic hollow walls with rounded bends: outline only edges facing a corridor
    bool up=mc(c,r-1)!='#', dn=mc(c,r+1)!='#', lt=mc(c-1,r)!='#', rt=mc(c+1,r)!='#';
    int il=lt?WR:0, ir=rt?WR:0, iu=up?WR:0, idn=dn?WR:0;
    if(up) fb.drawFastHLine(X+il,     Y,      T-il-ir, C_WALL);
    if(dn) fb.drawFastHLine(X+il,     Y+T-1,  T-il-ir, C_WALL);
    if(lt) fb.drawFastVLine(X,        Y+iu,   T-iu-idn,C_WALL);
    if(rt) fb.drawFastVLine(X+T-1,    Y+iu,   T-iu-idn,C_WALL);
    if(up&&lt) arcQ(X+WR,     Y+WR,     WR,-1,-1,C_WALL);
    if(up&&rt) arcQ(X+T-1-WR, Y+WR,     WR, 1,-1,C_WALL);
    if(dn&&lt) arcQ(X+WR,     Y+T-1-WR, WR,-1, 1,C_WALL);
    if(dn&&rt) arcQ(X+T-1-WR, Y+T-1-WR, WR, 1, 1,C_WALL);
  }
}
void drawPac(){
  int X=OX+pac.x, Y=OY+pac.y, o=((frame/4)&1)?PR:1;
  fb.fillCircle(X,Y,PR,C_PAC);
  int d=pac.dir?pac.dir:D_RT, ex=DX[d], ey=DY[d];
  int mx=X+ex*(PR+1), my=Y+ey*(PR+1);
  if(ex) fb.fillTriangle(X,Y,mx,my-o,mx,my+o,TFT_BLACK);
  else   fb.fillTriangle(X,Y,mx-o,my,mx+o,my,TFT_BLACK);
}
void drawGhost(Ghost&g){
  int X=OX+g.x, Y=OY+g.y;
  uint16_t cc=g.eaten?0:(frightened?((frightened<60&&((frame/4)&1))?C_EYE:C_FRI):g.col);
  if(!g.eaten){ fb.fillCircle(X,Y-1,PR,cc); fb.fillRect(X-PR,Y-1,PR*2+1,PR+1,cc); }
  int ex=DX[g.dir?g.dir:D_RT], ey=DY[g.dir?g.dir:D_RT];
  fb.fillCircle(X-2,Y-1,1,C_EYE); fb.fillCircle(X+2,Y-1,1,C_EYE);
  fb.drawPixel(X-2+ex,Y-1+ey,C_PUP); fb.drawPixel(X+2+ex,Y-1+ey,C_PUP);
}
void drawHUD(){
  fb.setTextColor(C_TXT); fb.setFont(&fonts::Font2); fb.setTextDatum(textdatum_t::top_left);
  // left margin
  fb.setCursor(2,24); fb.print("SCORE");
  fb.setCursor(2,40); fb.printf("%d",score);
  // right margin: lives
  fb.setCursor(SW-36,24); fb.print("LIFE");
  for(int i=0;i<lives;i++) fb.fillCircle(SW-30+i*12,46,4,C_PAC);
}
void msg(const char*a,const char*b){
  fb.setTextDatum(textdatum_t::middle_center);
  fb.setTextColor(C_PAC); fb.setFont(&fonts::Font4); fb.drawString(a,SW/2,SH/2-8);
  if(b){ fb.setTextColor(C_TXT); fb.setFont(&fonts::Font2); fb.drawString(b,SW/2,SH/2+18); }
  fb.setTextDatum(textdatum_t::top_left);
}
void renderPlay(){
  fb.fillScreen(TFT_BLACK);
  drawMaze(); drawPac();
  for(auto&g:gh) drawGhost(g);
  drawHUD();
}

enum { S_TITLE,S_READY,S_PLAY,S_DEAD,S_WIN,S_OVER };
int state=S_TITLE; uint32_t stateT=0;

void readInput(){
  if(!digitalRead(P_UP)) want=D_UP;
  else if(!digitalRead(P_DN)) want=D_DN;
  else if(!digitalRead(P_LT)) want=D_LT;
  else if(!digitalRead(P_RT)) want=D_RT;
}
bool pressStart(){ return !digitalRead(P_A)||!digitalRead(P_SEL)||!digitalRead(P_B); }

void setup(){
  Serial.begin(115200);
  pinMode(P_BL,OUTPUT); digitalWrite(P_BL,HIGH);
  pinMode(P_UP,INPUT); pinMode(P_LT,INPUT); pinMode(P_SEL,INPUT);
  pinMode(P_DN,INPUT_PULLUP); pinMode(P_RT,INPUT_PULLUP);
  pinMode(P_A,INPUT_PULLUP); pinMode(P_B,INPUT_PULLUP);
  lcd.init(); lcd.setRotation(1); lcd.fillScreen(TFT_BLACK);
  fb.setColorDepth(8);
  Serial.println(fb.createSprite(SW,SH)?"sprite OK":"sprite FAILED");
  newGame();
  Serial.printf("PAC-MAN classic ready, dots=%d\n",totalDots);
}

void loop(){
  frame++; readInput();

  if(state==S_TITLE){
    fb.fillScreen(TFT_BLACK);
    fb.fillCircle(SW/2-72,SH/2-8,16,C_PAC);
    fb.fillTriangle(SW/2-72,SH/2-8,SW/2-58,SH/2-16,SW/2-58,SH/2,TFT_BLACK);
    msg("PAC-MAN","push A / center to start");
    fb.pushSprite(0,0);
    if(pressStart()){ newGame(); state=S_READY; stateT=frame; }
    delay(60); return;
  }
  if(state==S_WIN||state==S_OVER){
    renderPlay(); msg(state==S_WIN?"YOU WIN!":"GAME OVER","push A / center");
    fb.pushSprite(0,0);
    if(pressStart()){ newGame(); state=S_READY; stateT=frame; }
    delay(60); return;
  }
  if(state==S_READY){
    renderPlay(); msg("READY!",nullptr); fb.pushSprite(0,0);
    if(frame-stateT>28) state=S_PLAY;
    delay(30); return;
  }
  if(state==S_DEAD){
    renderPlay(); fb.pushSprite(0,0);
    if(frame-stateT>22){ if(lives<0) state=S_OVER; else { resetPositions(); state=S_READY; stateT=frame; } }
    delay(30); return;
  }

  // ---- play ----
  stepPac();
  for(int i=0;i<4;i++){
    if(frightened && !gh[i].eaten && (frame&1)) continue;   // frightened = slower
    stepGhost(gh[i]);
  }
  if(frightened>0) frightened--;

  for(auto&g:gh) if(abs(g.x-pac.x)<T*3/5 && abs(g.y-pac.y)<T*3/5){
    if(g.eaten) continue;
    if(frightened){ score+=200; g.eaten=true; }
    else { lives--; state=S_DEAD; stateT=frame; }
  }
  if(eaten>=totalDots) state=S_WIN;

  renderPlay(); fb.pushSprite(0,0);
  delay(33);
}
