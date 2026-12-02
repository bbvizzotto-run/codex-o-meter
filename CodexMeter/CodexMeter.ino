#include <TFT_eSPI.h>
#include <ArduinoJson.h>

TFT_eSPI tft;
TFT_eSprite barSprite(&tft);
bool barSpriteReady=false;
constexpr unsigned long BAR_ANIMATION_MS=850;
constexpr unsigned long FRAME_MS=33;
// A short data-packet animation only when a valid USB message arrives.
constexpr unsigned long PACKET_MS=900;
unsigned long packetStart=0;
bool packetActive=false;
uint16_t packetColor=0;
struct BarMotion {
  int from=0, to=0, shown=0;
  unsigned long started=0;
  bool moving=false;
};
BarMotion motion[2];
unsigned long lastFrame=0;
const int BL = 21;
const uint8_t ROTATION = 1; // 1 ou 3: paisagem
const bool LCD_INVERT = true; // false se as cores estiverem negativas
const bool LCD_GAMMA_FIX = true; // correcao de gamma para variantes CYD ILI9341_2
#if !defined(ILI9341_2_DRIVER)
#error "Configure TFT_eSPI com o User_Setup.h fornecido (ILI9341_2_DRIVER)."
#endif
const uint16_t BG=0x10A3, CARD=0x1925, DIM=0xA534, WHITE=0xF7BE, GREEN=0x4F10, YELLOW=0xFDE8, RED=0xFB08, TRACK=0x39C8;
struct Window { bool valid=false; int pct=0; long mins=-1; long reset=-1; };
Window a,b;
String state="waiting";
unsigned long lastGood=0, lastRx=0, lastDraw=0;
unsigned long expected=60000;
bool hasData=false, gotRx=false;
char line[768]; size_t n=0; bool overflow=false;

void label(int x,int y,const String &s,uint16_t c=WHITE,int size=1){
  tft.setTextSize(size); tft.setTextColor(c); tft.setCursor(x,y); tft.print(s);
}
uint16_t accent(int p){return p<20?RED:p<50?YELLOW:GREEN;}
String duration(long mins){
  if(mins<=0)return "JANELA";
  if(mins%10080==0)return String(mins/10080)+(mins==10080?" SEMANA":" SEMANAS");
  if(mins%1440==0)return String(mins/1440)+(mins==1440?" DIA":" DIAS");
  if(mins%60==0)return String(mins/60)+(mins==60?" HORA":" HORAS");
  return String(mins)+" MIN";
}
String countdown(long s){
  if(s<0)return "Sem previsao de renovacao";
  if(s==0)return "Aguardando nova consulta";
  char buf[45];
  snprintf(buf,sizeof(buf),"Renova em %ldd %02ldh %02ldm",s/86400,(s%86400)/3600,(s%3600)/60);
  return String(buf);
}
Window parseWindow(JsonVariantConst j){
  Window w;
  if(j.isNull() || j["remaining"].isNull())return w;
  w.valid=true; w.pct=constrain((int)round(j["remaining"].as<float>()),0,100);
  w.mins=j["minutes"] | -1L; w.reset=j["reset"] | -1L;
  return w;
}
// Percentuais em fonte grande, centralizados dentro do painel.
// 100% usa tamanho 5 para preservar a margem horizontal.
void largePercent(int x,int y,const String &value,uint16_t color){
  uint8_t size = value.length() >= 4 ? 5 : 6;
  int width = value.length() * 6 * size;
  int height = 8 * size;
  label(x+(146-width)/2,y+28+(48-height)/2,value,color,size);
}
// The controller and rotation are identical to the working TFT_eSPI version.
// Draw the animated bar in a small off-screen buffer to reduce flicker.
void drawBar(int i,int width){
  int x=(i==0?10:164)+10, y=40+96;
  const Window &w=(i==0?a:b);
  uint16_t c=accent(w.pct);
  width=constrain(width,0,126);
  if(barSpriteReady){
    barSprite.fillSprite(CARD);
    barSprite.fillRoundRect(0,0,126,10,4,TRACK);
    if(width>=8)barSprite.fillRoundRect(0,0,width,10,4,c);
    else if(width>0)barSprite.fillRect(0,0,width,10,c);
    barSprite.pushSprite(x,y);
  }else{
    tft.fillRoundRect(x,y,126,10,4,TRACK);
    if(width>=8)tft.fillRoundRect(x,y,width,10,4,c);
    else if(width>0)tft.fillRect(x,y,width,10,c);
  }
}
void drawCountdown(int x,const Window &w){
  if(!w.valid)return;
  tft.fillRect(x+10,40+135,126,9,CARD);
  long seconds=w.reset;
  if(seconds>=0){long elapsed=(millis()-lastGood)/1000; seconds=max(0L,seconds-elapsed);}
  if(seconds>0){
    char buf[24];
    snprintf(buf,sizeof(buf),"%ldd %02ldh %02ldm",seconds/86400,(seconds%86400)/3600,(seconds%3600)/60);
    label(x+10,40+135,String(buf),WHITE,1);
  }else label(x+10,40+135,seconds==0?"Aguardando consulta":"Sem previsao",DIM,1);
}
void drawCard(int i){
  int x=i==0?10:164, y=40;
  const Window &w=i==0?a:b;
  tft.fillRoundRect(x,y,146,154,8,CARD);
  label(x+10,y+12,w.valid?duration(w.mins):String(i==0?"PRINCIPAL":"SECUNDARIO"),DIM,1);
  if(!w.valid){largePercent(x,y,"--%",DIM);label(x+10,y+119,"Sem dados",DIM,1);return;}
  largePercent(x,y,String(w.pct)+"%",accent(w.pct));
  label(x+43,y+81,"DISPONIVEL",DIM,1);
  drawBar(i,motion[i].shown);
  label(x+10,y+117,"RENOVACAO",DIM,1);
  drawCountdown(x,w);
}
void updateCard(int i,const Window &old){
  const Window &w=i==0?a:b;
  BarMotion &m=motion[i];
  if(!w.valid){
    m=BarMotion();
    if(old.valid)drawCard(i);
    return;
  }
  if(!old.valid)m=BarMotion();
  if(!old.valid || old.pct!=w.pct){
    m.from=m.shown; m.to=126*w.pct/100; m.started=millis();
    m.moving=(m.from!=m.to);
  }
  if(!old.valid || old.pct!=w.pct || old.mins!=w.mins)drawCard(i);
}
bool isStale(){return gotRx && (millis()-lastRx>expected+30000UL);}
void drawFooter(){
  tft.fillRect(0,202,320,38,BG);
  if(isStale())label(12,210,"USB / DADOS DESATUALIZADOS",YELLOW,1);
  else if(state=="error")label(12,210,"ERRO CODEX - CONFIRA O PC",RED,1);
  else if(state=="demo")label(12,210,"DEMO - VALORES FICTICIOS",YELLOW,1);
  else if(state=="ok")label(12,210,"USB ONLINE",GREEN,1);
  else label(12,210,"AGUARDANDO WINDOWS / USB",DIM,1);
  if(hasData)label(12,225,"Ultimos dados: "+String((millis()-lastGood)/1000)+"s",DIM,1);
}
// RGB565 interpolation for a small breathing USB indicator.
uint16_t mix565(uint16_t aColor,uint16_t bColor,int level){
  int r=(((aColor>>11)&31)*(255-level)+((bColor>>11)&31)*level)/255;
  int g=(((aColor>>5)&63)*(255-level)+((bColor>>5)&63)*level)/255;
  int b=((aColor&31)*(255-level)+(bColor&31)*level)/255;
  return (r<<11)|(g<<5)|b;
}
// The packet track occupies only x=278..309, y=10..24.
// It is separate from the USB label and the existing breathing indicator.
void drawPacketTrack(){
  tft.fillRect(278,10,32,15,BG);
  tft.drawFastHLine(282,17,24,TRACK);
  tft.fillCircle(282,17,2,DIM);
  tft.fillCircle(305,17,2,DIM);
}
void animatePacket(unsigned long now){
  if(!packetActive)return;
  unsigned long elapsed=now-packetStart;
  drawPacketTrack();
  if(elapsed>=PACKET_MS){packetActive=false;return;}
  int x=282+(int)(23UL*elapsed/PACKET_MS);
  // Fading trail, clamped to the track.
  if(x>=288)tft.fillCircle(x-6,17,1,mix565(BG,packetColor,95));
  if(x>=285)tft.fillCircle(x-3,17,2,mix565(BG,packetColor,170));
  tft.fillCircle(x,17,3,packetColor);
}
void animate(unsigned long now){
  if(now-lastFrame<FRAME_MS)return;
  lastFrame=now;
  animatePacket(now);
  for(int i=0;i<2;i++){
    BarMotion &m=motion[i];
    if(!m.moving)continue;
    unsigned long elapsed=now-m.started;
    // Ease-out, with exact endpoint and no overshoot.
    float t=elapsed>=BAR_ANIMATION_MS?1.0f:(float)elapsed/BAR_ANIMATION_MS;
    float easing=t*(2.0f-t);
    int width=(int)round(m.from+(m.to-m.from)*easing);
    if(width!=m.shown){m.shown=width;drawBar(i,width);}
    if(elapsed>=BAR_ANIMATION_MS)m.moving=false;
  }
  uint16_t c=DIM;
  if(isStale())c=YELLOW;
  else if(state=="error")c=RED;
  else if(state=="demo")c=YELLOW;
  else if(state=="ok")c=GREEN;
  unsigned long phase=now%1800UL;
  int triangle=phase<=900UL?phase:1800UL-phase;
  int level=85+170*triangle/900;
  uint16_t dot=mix565(BG,c,level);
  static uint16_t previous=0;
  if(dot!=previous){tft.fillCircle(242,17,3,dot);previous=dot;}
}
void receive(){
  JsonDocument doc;
  if(deserializeJson(doc,line) || doc["v"].as<int>()!=1)return;
  const char* s=doc["status"] | "";
  if(strcmp(s,"ok") && strcmp(s,"demo") && strcmp(s,"error"))return;
  state=s; gotRx=true; lastRx=millis();
  packetColor=state=="error"?RED:state=="demo"?YELLOW:GREEN;
  packetStart=lastRx; packetActive=true;
  expected=(unsigned long)constrain(doc["interval"] | 60,15,3600)*1000UL;
  if(state!="error"){
    Window oldA=a, oldB=b;
    a=parseWindow(doc["primary"]); b=parseWindow(doc["secondary"]);
    hasData=true; lastGood=millis();
    updateCard(0,oldA); updateCard(1,oldB);
  }
  drawCountdown(10,a); drawCountdown(164,b);
  drawFooter(); lastDraw=millis();
}
void setup(){
  Serial.begin(115200);
  pinMode(BL,OUTPUT); digitalWrite(BL,LOW);
  tft.init();
  tft.setRotation(ROTATION);
  tft.invertDisplay(LCD_INVERT);
  // Selecao de curva gamma documentada para variantes CYD ILI9341_2.
  // Nao altera MADCTL, rotacao, formato de pixel ou configuracao SPI.
  if(LCD_GAMMA_FIX){
    tft.writecommand(0x26);
    tft.writedata(0x02);
    delay(120);
    tft.writecommand(0x26);
    tft.writedata(0x01);
  }
  tft.setTextFont(1); tft.setTextWrap(false);
  if(tft.width()!=320 || tft.height()!=240){
    Serial.printf("Invalid display geometry: %d x %d\n",tft.width(),tft.height());
    tft.fillScreen(TFT_BLACK); label(5,10,"GEOMETRY ERROR",TFT_RED,1);
    digitalWrite(BL,HIGH);
    while(true)delay(1000);
  }
  barSprite.setColorDepth(16);
  barSpriteReady=(barSprite.createSprite(126,10)!=nullptr);
  tft.fillScreen(BG); label(12,10,"Codex-O-Meter",WHITE,2); label(253,14,"USB",DIM,1); drawPacketTrack();
  drawCard(0); drawCard(1); drawFooter();
  digitalWrite(BL,HIGH);
  lastDraw=millis();
}
void loop(){
  while(Serial.available()){
    char c=Serial.read();
    if(c=='\n'){
      if(!overflow){line[n]=0; receive();}
      n=0; overflow=false;
    }else if(c!='\r' && !overflow){
      if(n<sizeof(line)-1)line[n++]=c;else overflow=true;
    }
  }
  unsigned long now=millis();
  animate(now);
  if(now-lastDraw>=1000){
    drawCountdown(10,a); drawCountdown(164,b); drawFooter(); lastDraw=millis();
  }
  delay(10);
}
