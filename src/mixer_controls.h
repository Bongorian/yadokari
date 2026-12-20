#pragma once
#include "ui/control_descriptor.h"
namespace groove {
enum class MixerAction:uint8_t {None,Signal,Peaks,Master,LastClip,Loudest,ClearPeaks,Freeze,Twin,PatPrev,PatNext,Undo,Redo};
constexpr ui::TopWork top_work(MixerAction a){switch(a){case MixerAction::None:return ui::TopWork::Empty;case MixerAction::Signal:case MixerAction::Master:case MixerAction::Peaks:return ui::TopWork::Selection;case MixerAction::PatPrev:case MixerAction::PatNext:return ui::TopWork::Exit;default:return ui::TopWork::Execute;}}
constexpr uint8_t icon_for(MixerAction action){switch(action){case MixerAction::Twin:case MixerAction::Freeze:return ui::icons::Bake;case MixerAction::PatPrev:return ui::icons::Back;case MixerAction::PatNext:return ui::icons::Forward;case MixerAction::Undo:return ui::icons::Undo;case MixerAction::Redo:return ui::icons::Redo;default:return ui::icons::None;}}

using MixerControl=ui::ControlDescriptor<MixerAction>;
inline MixerControl mixer_button(unsigned index,bool frozen,unsigned view,bool has_peak,bool has_clip,unsigned history_cursor,unsigned history_size){
 if(index>=2 && index<=4){
  static const MixerControl tabs[]={{"SIGNAL",MixerAction::Signal,true},{"PEAKS",MixerAction::Peaks,true},{"MASTER",MixerAction::Master,true}};
  auto tab=tabs[index-2];tab.selected=view==index-2;return tab;
 }
 if(view==2 && index==0)return {"LAST CLIP",MixerAction::LastClip,has_clip};
 if(view==1 && index==0)return {"LOUDEST",MixerAction::Loudest,has_peak};
 if(view && index==1)return {"CLEAR PK",MixerAction::ClearPeaks,has_peak || has_clip};
 if(index==0)return {frozen?"UNFREEZE":"FREEZE",MixerAction::Freeze,true};
 if(index==1)return {"TWIN",MixerAction::Twin,true};
 if(index==5)return {"PAT NEXT",MixerAction::PatNext,true};
 if(index==6)return {"UNDO",MixerAction::Undo,history_cursor>0};
 if(index==7)return {"REDO",MixerAction::Redo,history_cursor<history_size};
 return {};
}
}
