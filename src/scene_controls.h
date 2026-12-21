#pragma once
#include "ui/control_descriptor.h"
namespace groove {
enum class SceneAction:uint8_t {None,Panel,Scenes,Auto,All,NoneArmed,SaveTone,ClearTone,Run,Bypass,Store,Follow,LaunchMode,Perform,ClipFollow,PatNext,Undo,Redo,Duplicate,Glide,Peaks};
constexpr ui::TopWork top_work(SceneAction a){switch(a){case SceneAction::None:return ui::TopWork::Empty;case SceneAction::Scenes:case SceneAction::Auto:case SceneAction::All:case SceneAction::NoneArmed:case SceneAction::Follow:case SceneAction::LaunchMode:case SceneAction::ClipFollow:case SceneAction::Glide:return ui::TopWork::Selection;case SceneAction::Panel:case SceneAction::Peaks:case SceneAction::Perform:case SceneAction::PatNext:return ui::TopWork::Exit;default:return ui::TopWork::Execute;}}
constexpr uint8_t icon_for(SceneAction action){switch(action){case SceneAction::Duplicate:return ui::icons::Copy;case SceneAction::Store:return ui::icons::Store;case SceneAction::Follow:return ui::icons::Follow;case SceneAction::ClipFollow:return ui::icons::Follow;case SceneAction::PatNext:return ui::icons::Forward;case SceneAction::Undo:return ui::icons::Undo;case SceneAction::Redo:return ui::icons::Redo;default:return ui::icons::None;}}

using SceneControl=ui::ControlDescriptor<SceneAction>;
inline SceneControl scene_button(unsigned index,bool launch_quantized,bool following,bool chain_enabled,unsigned,unsigned,bool shift=false,unsigned glide=0,bool panel=false,bool automatic=false,uint16_t mask=0xffff){
 SceneControl d;
 if(panel){
  switch(index){
   case 0:return shift?SceneControl{"CLEAR",SceneAction::ClearTone,true}:SceneControl{"STORE",SceneAction::SaveTone,mask!=0};
   case 1:return {"SCENES",SceneAction::Scenes,true};
   case 2:d={"AUTO",SceneAction::Auto,true};d.selected=automatic;return d;
   case 3:return {"RUN",SceneAction::Run,mask!=0};
   case 4:d={"ALL",SceneAction::All,true};d.selected=mask==0xffff;return d;
   case 5:return {"BYPASS",SceneAction::Bypass,true};
   case 6:d={"NONE",SceneAction::NoneArmed,true};d.selected=!mask;return d;
   case 7:return {"PEAKS",SceneAction::Peaks,true};
  }
 }
 switch(index){
 case 0:d=shift?SceneControl{"DUP SCENE",SceneAction::Duplicate,true}:SceneControl{"STORE SCENE",SceneAction::Store,true};break;
 case 1:d={"FOLLOW",SceneAction::Follow,true};d.selected=chain_enabled;break;
 case 2:d={launch_quantized?"QUANTIZED":"IMMEDIATE",SceneAction::LaunchMode,true};d.selected=launch_quantized;break;
 case 3:d=shift?SceneControl{"MORPH",SceneAction::Panel,true}:SceneControl{"PERFORM",SceneAction::Perform,true};break;
 case 4:d={"CLIP FOLLOW",SceneAction::ClipFollow,true};d.selected=following;break;
 case 5:d={"PAT NEXT",SceneAction::PatNext,true};break;
 case 6:{
  static const char* labels[]={"GLIDE OFF","1/4 BEAT","1 BEAT","4 BEATS"};
  d={labels[glide%4],SceneAction::Glide,true};d.selected=glide!=0;break;
 }
 case 7:d={"PEAKS",SceneAction::Peaks,true};break;
 }
 return d;
}
}
