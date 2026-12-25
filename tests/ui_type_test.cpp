#include "ui_renderer.h"
#include <cassert>
#include <cstring>
#include <memory>
#include <cstdio>
using namespace groove;
int main(){
 char precise[24];SoftwareCanvas::format_value(precise,.005f,3);assert(!std::strcmp(precise,"0.005"));SoftwareCanvas::format_value(precise,-1.234f,3);assert(!std::strcmp(precise,"-1.234"));SoftwareCanvas::format_value(precise,10000000,6);assert(!std::strcmp(precise,"10000000.000000"));
 for(unsigned r=0;r<6;++r){auto role=ui::FontRole(r);const auto& f=ui::font_face(role,true);int width=ui::glyph(f,'0').advance;for(char ch='1';ch<='9';++ch)assert(ui::glyph(f,ch).advance==width);assert(ui::text_width("111.00",role,true)==ui::text_width("888.00",role,true));for(bool number:{false,true}){const auto& face=ui::font_face(role,number);int top=ui::centered_text_y(role,20,34),center=2*ui::cap_top(face,top)+face.cap_height;assert(center>=73 && center<=75);}}
 auto canvas=std::make_unique<SoftwareCanvas>();canvas->fill(0,0,0,480,272,0xff000000);canvas->value(0,40,20,80,99,0xffffffff,ui::FontRole::Body,0);canvas->label(0,135,20,"BPM",0xffffffff);uint32_t stable[30*40]{};for(int y=0;y<30;++y)for(int x=0;x<40;++x)stable[y*40+x]=canvas->pixels[0][(y+15)*480+x+130];canvas->fill(0,0,0,480,272,0xff000000);canvas->value(0,40,20,80,100,0xffffffff,ui::FontRole::Body,0);canvas->label(0,135,20,"BPM",0xffffffff);for(int y=0;y<30;++y)for(int x=0;x<40;++x)assert(stable[y*40+x]==canvas->pixels[0][(y+15)*480+x+130]);
 // A field exactly as wide as the text must preserve kerning across
 // the final pair, even when the ellipsis is wider than its last letter.
 for(unsigned r=0;r<6;++r)for(auto word:{"PLAY","WAVE","TRACK","MIDI","127 %"}){
  auto role=ui::FontRole(r);int w=ui::text_width(word,role);
  for(unsigned side=0;side<2;++side){
   canvas->fill(side,0,0,480,40,canvas->theme.background);
   canvas->label(side,0,0,word,canvas->theme.text,role,side?w:240);
  }
  for(int y=0;y<40;++y)assert(!std::memcmp(canvas->pixels[0]+y*480,canvas->pixels[1]+y*480,w*4));
 }
 // A long number must never paint into the label or unit beside a narrow field.
 canvas->fill(0,0,0,480,272,canvas->theme.background);
 canvas->value(0,100,90,20,123456,canvas->theme.text,ui::FontRole::Body,0);
 unsigned numeric_ink=0;
 for(int y=90;y<111;++y)for(int x=48;x<145;++x){
  if(canvas->pixels[0][y*480+x]==canvas->theme.background)continue;
  assert(x>=100 && x<120);++numeric_ink;
 }
 assert(numeric_ink);
 auto sweep=std::make_unique<ui::Widgets>();sweep->fill(0,0,0,480,272,sweep->theme.background);sweep->outline(0,10,10,109,24,4,sweep->theme.border);assert(sweep->pixels[0][10*480+35]!=sweep->theme.amber);sweep->pending_sweep(0,10,10,109,24,.5f,sweep->theme.amber);assert(sweep->pixels[0][10*480+35]==sweep->theme.amber);
 ui::PageTransition slide;slide.begin(0,1);assert(slide.offset(0)==16);assert(slide.offset(0)==16);assert(slide.offset(33)==8);assert(slide.offset(66)==0 && !slide.active());slide.begin(100,-1);assert(slide.offset(100)==-16);slide.begin(101,1);slide.changed_sides(2);assert(slide.sides()==2 && slide.offset(101)==16);assert(slide.offset(250)==0);
 auto project=std::make_unique<ProjectState>();make_empty_project(*project);auto engine=std::make_unique<Engine>();assert(engine->stage_project(*project));float audio[2]{};engine->render(audio,0);Performance perf(*engine,*project);perf.set_mode(UiMode::Project);perf.animate(3000);perf.notify(UiNotice::None);auto view=std::make_unique<UiRenderer>();view->draw(*project,perf);auto body=std::make_unique<uint32_t[]>(480*(ui::Layout::overlay_y-ui::Layout::body_y));std::memcpy(body.get(),view->pixels[0]+ui::Layout::body_y*480,480*(ui::Layout::overlay_y-ui::Layout::body_y)*4);perf.dispatch({ControllerInput::Type::KnobTouch,0,1});view->draw(*project,perf);assert(!std::memcmp(body.get(),view->pixels[0]+ui::Layout::body_y*480,480*(ui::Layout::overlay_y-ui::Layout::body_y)*4));perf.dispatch({ControllerInput::Type::KnobTouch,0,0});
 perf.set_mode(UiMode::Step);perf.animate(5000);perf.control(4,0x08);perf.animate(5400);assert(perf.help_visible() && perf.note_edit());perf.control(4,0);assert(!perf.help_visible() && perf.note_edit());
 perf.set_mode(UiMode::Settings);perf.animate(6000);perf.control(7,0x02);perf.animate(6400);assert(perf.help_visible());perf.control(7,0);assert(!perf.help_visible());assert(ui::Layout::tracker_rows==9);
 perf.animate(7000);perf.notify(UiNotice::Saved);view->invalidate();view->draw(*project,perf);auto pixels=std::make_unique<uint32_t[]>(2*480*272);std::memcpy(pixels.get(),view->pixels,sizeof view->pixels);perf.animate(7033);view->draw(*project,perf);for(unsigned side=0;side<2;++side)assert(!std::memcmp(pixels.get()+side*480*272+64*480,view->pixels[side]+64*480,(272-64)*480*4));
 perf.control(7,0x02);perf.animate(7433);assert(perf.help_visible());view->draw(*project,perf);std::memcpy(pixels.get(),view->pixels,sizeof view->pixels);perf.animate(7466);view->draw(*project,perf);for(unsigned side=0;side<2;++side)assert(!std::memcmp(pixels.get()+side*480*272+64*480,view->pixels[side]+64*480,(272-64)*480*4));perf.control(7,0);
 std::puts("Wave6 type: frozen tnum, cap centering, fixed numeric field, overlay invariance, three-frame slides and non-gating held help passed");
}
