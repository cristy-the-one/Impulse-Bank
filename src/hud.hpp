#pragma once
#include "render.hpp"

namespace ib {
enum class Screen { Title, Play, Demo, Pause, Guide, Won, Graphics };
struct Interface {
    Screen screen=Screen::Title;
    int selected{};
    bool timer{}, hidden{}, muted{}, hints=true;
    float sensitivity=.002f;
    float fps{};
    bool telemetry{},uncapped{};
};
struct Glyph { float x,y,w,h,advance; };
class Hud {
    Glyph glyphs[3][96]{};
    float left,top,scale,w,h;
    Overlay ui;
    void quad(float x,float y,float a,float b,uint32_t color,uint32_t texture=0,
              float u=0,float v=0,float s=1,float t=1,float shear=0);
    void line(float x,float y,float a,float b,float thickness,uint32_t color);
    float text(const std::string& str,float x,float y,float height,uint32_t color,
               int font=0,float spacing=0,bool center=false,float skew=0);
    void menu(const Game&,const Interface&,const Stats&);
    void graphics(const Interface&,const Stats&);
    void inGame(const Game&,const Interface&,const Stats&,const std::vector<Fx>&);
public:
    PixelData atlas;
    Hud(int width,int height);
    int hover(float x,float y,Screen screen) const;
    const Overlay& draw(const Game&,const Interface&,const Stats&,const std::vector<Fx>&);
};
}
