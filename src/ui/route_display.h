#pragma once
#include "../parameter_target.h"

namespace groove { namespace ui {
// Routes use target units, except that a multiplier is dimensionless.
inline ControlDisplay route_display(ParameterTarget id,LayerMode mode,float raw){
 if(mode==LayerMode::Multiply)return {raw,"x",2};
 const auto* target=target_descriptor(id);
 if(!target)return {raw,"",2};
 if(mode==LayerMode::Replace && engine_target(id) && !unavailable_target(id)){
  const auto* parameter=engine_parameter(target_engine(id),target_local(id));
  if(parameter && parameter->display!=EngineDisplay::Native)
   return instrument_control_display(target_engine(id),target_local(id),raw);
 }
 const auto* unit=target->unit;
 const bool percent=unit && unit[0]=='%' && !unit[1];
 return {percent?raw*100:raw,unit?unit:"",target->precision};
}
}}
