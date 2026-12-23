#pragma once
#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace groove {
// Lossy oral waveguide. Section areas are squared inner-to-outer distances
// sampled from the 16 sections of CHIMERA's male HumanAirway geometry.
// The four corners are O, A, U, I. E is an intermediate front vowel.
class TalkShape {
 static constexpr unsigned sections=16;
 static constexpr float area[5][sections]={
  {2.007f,1.456f,1.071f,.346f,.352f,1.199f,1.552f,.657f,.926f,1.799f,5.495f,7.479f,6.948f,5.703f,3.290f,.171f},
  {2.029f,1.652f,2.460f,2.295f,4.302f,7.161f,7.634f,4.747f,4.599f,5.199f,7.110f,7.602f,6.765f,5.595f,3.963f,.836f},
  {2.008f,1.466f,1.403f,.599f,.188f,.332f,.274f,.035f,.035f,.244f,2.663f,4.056f,3.620f,2.692f,1.785f,.097f},
  {2.072f,2.072f,7.648f,9.548f,9.670f,10.540f,8.881f,4.027f,2.230f,.843f,.065f,.035f,.035f,.035f,1.567f,.907f},
  {2.068f,2.028f,7.823f,8.887f,7.923f,9.053f,8.023f,4.027f,2.954f,2.129f,1.221f,.694f,.364f,.226f,2.552f,.865f}
 };
 bool initialized_=false;
 float x_=-1,y_=-1;
 unsigned phase_=0;
public:
 // A read-only snapshot for the UI. Keep the pressure wave and all
 // smoothing state on the audio thread.
 static void areas(float x,float y,float (&result)[sections],unsigned model=0){
  const float front_mid=1-__builtin_fabsf(2*y-1);
  for(unsigned i=0;i<sections;++i){
   float back=area[0][i]+y*(area[2][i]-area[0][i]);
   float front=(y<.5f?area[1][i]:area[3][i])*(1-front_mid)+area[4][i]*front_mid;
   result[i]=back+x*(front-back);
  }
  if(model<3)return;
  // Radii in cm from CHIMERA's resting tubes. Reduce each branching
  // airway to a single path, normalized at the inlet. Keep the vowel
  // gesture as a positive, multiplicative constriction along that path.
  static constexpr float radius[4][sections]={
   {.120f,.120f,.120f,.120f,.120f,.120f,.120f,.120f,.120f,.120f,.120f,.120f,.132f,.164f,.191f,.215f},
   {.977f,.977f,.977f,.977f,.977f,.977f,.977f,.977f,1.070f,1.070f,1.070f,1.070f,1.070f,1.070f,.736f,.736f},
   {1.493f,1.493f,1.493f,1.493f,1.493f,1.493f,1.493f,1.382f,1.382f,1.382f,1.382f,1.382f,1.382f,1.382f,.304f,.304f},
   {2.111f,2.111f,1.382f,1.153f,1.129f,1.103f,1.071f,1.010f,.982f,.946f,.916f,.844f,.801f,.765f,.678f,.624f}
  };
  const auto& path=radius[model-3];
  for(unsigned i=0;i<sections;++i){
   const float r=path[i]/path[0];
   result[i]=r*r*(.65f+.55f*result[i]);
  }
 }
 void update(float x,float y,float* reflection,unsigned stride,unsigned model=0,unsigned count=sections){
  if(!phase_){
   if(x_<0){x_=x;y_=y;}
   const bool update=x!=x_ || y!=y_ || !initialized_;
   if(update){
    x_=__builtin_fabsf(x-x_)<.0001f?x:x_+.25f*(x-x_);
    y_=__builtin_fabsf(y-y_)<.0001f?y:y_+.25f*(y-y_);
    float a[sections];
    areas(x_,y_,a,model);
    float previous=a[0];
    for(unsigned i=1;i<count;++i){
     const float next=a[count==sections?i:(i*15+(count-1)/2)/(count-1)];
     reflection[(i-1)*stride]=(previous-next)/(previous+next);
     previous=next;
    }
    initialized_=true;
   }
  }
  phase_=(phase_+1)&31;
 }
};
// A uniform-time 16-cell line remains the original TALK path. For the
// other bodies, distribute the propagation delay over at most 16 cells.
// Both wave directions reuse the slot's otherwise idle modulation memory.
class TalkResonance {
 TalkShape shape_;
 float reflection_[16]{};
 unsigned count_=0;
 // All section delays are either floor(frames/count) or one frame
 // longer. Time-major rows keep all 16 sections contiguous. A short
 // section reads the next row. The others read the row being replaced.
 unsigned row_=0,size_=0;
 unsigned short_mask_[16]{};
 bool split_=false;
#if defined(__aarch64__)
 template<bool split>
 void scatter(float* line,unsigned next,float excitation)const{
  auto read=[&](unsigned base,unsigned i){
   const auto old=vld1q_f32(line+base+row_+i);
   if constexpr(!split)return old;
   return vbslq_f32(vld1q_u32(short_mask_+i),vld1q_f32(line+base+next+i),old);
  };
  auto left=read(capacity,0);
  auto carry=vdupq_n_f32(.25f*excitation+.70f*vgetq_lane_f32(left,0));
  for(unsigned i=0;i<16;i+=4){
   const auto right=read(0,i);
   const auto ahead=i==12?vdupq_n_f32(0):read(capacity,i+4);
   const auto reverse=vextq_f32(left,ahead,1);
   const auto delta=vmulq_f32(vld1q_f32(reflection_+i),vaddq_f32(right,reverse));
   const auto forward=vmulq_n_f32(vsubq_f32(right,delta),.989f);
   vst1q_f32(line+capacity+row_+i,vmulq_n_f32(vaddq_f32(reverse,delta),.989f));
   vst1q_f32(line+row_+i,vextq_f32(carry,forward,3));
   left=ahead;
   carry=forward;
  }
 }
#endif
public:
 static constexpr unsigned capacity=2048; // per direction
 void reset(unsigned model,unsigned rate,float* line){
  // Human lengths use the same body scales as the synthesizer. Creature
  // paths: trachea + beak, pharynx + oral, or pharynx + nasal + trunk.
  static constexpr float cm[]={11.44f,10.296f,8.4656f,4.9f,23.f,42.f,231.f};
  const float length=cm[model]*float(rate)/34300.f;
  const unsigned frames=length<2?2:length>=capacity?capacity:unsigned(length+.5f);
  count_=frames<16?frames:16;
  shape_={};
  row_=0;
  const unsigned rows=(frames+count_-1)/count_;
  size_=16*rows;
  split_=frames%count_!=0;
  for(unsigned i=0;i<16;++i){
   reflection_[i]=0;
   const unsigned delay=(i+1)*frames/count_-i*frames/count_;
   short_mask_[i]=delay<rows?~0u:0u;
  }
  if(line){
   __builtin_memset(line,0,size_*sizeof(float));
   __builtin_memset(line+capacity,0,size_*sizeof(float));
  }
 }
 float process(unsigned model,float excitation,float x,float y,float* line){
  if(!line || count_<2)return 0;
  shape_.update(x,y,reflection_,1,model,count_);
  const unsigned next=row_+16==size_?0:row_+16;
  // The last section always has the longer delay. Its reflection
  // replaces the unused terminal junction after the vector stores.
  const unsigned outlet=row_+count_-1;
  const float mouth=line[outlet];
#if defined(__aarch64__)
  if(split_)scatter<true>(line,next,excitation);
  else scatter<false>(line,next,excitation);
#else
  auto read=[&](unsigned i){return i+(short_mask_[i]?next:row_);};
  float forward=.25f*excitation+.70f*line[capacity+read(0)];
  for(unsigned i=0;i+1<count_;++i){
   const float r=line[read(i)],l=line[capacity+read(i+1)];
   const float delta=reflection_[i]*(r+l);
   line[capacity+row_+i]=.989f*(l+delta);
   line[row_+i]=forward;
   forward=.989f*(r-delta);
  }
  line[outlet]=forward;
#endif
  line[capacity+outlet]=-.78f*mouth;
  row_=next;
  // Scattering carries volume flow. Refer the outlet to the inlet
  // impedance for comparable radiated power across dissimilar openings.
  // Match the resting radii, independent of the moving vowel gesture.
  static constexpr float radiation[]={1,1,1,.120f/.215f,.977f/.736f,1.493f/.304f,2.111f/.624f};
  return mouth*radiation[model];
 }
};

class TalkTract {
 static constexpr unsigned sections=16;
 TalkShape shape_;
 float right_[sections]{},left_[sections]{},reflection_[sections]{};
public:
 void reset(){*this=TalkTract{};}
 float process(float excitation,float x,float y){
  shape_.update(x,y,reflection_,1);
  float forward=.25f*excitation+.70f*left_[0],out=right_[sections-1];
#if defined(__aarch64__)
  // Read the old waves before writing this sample. Four adjacent junctions
  // are independent: only the shift of the transmitted wave crosses lanes.
  const float last_left = left_[15];
  for(unsigned i=0;i<12;i+=4){
   const auto r=vld1q_f32(right_+i);
   const auto l=vld1q_f32(left_+i+1);
   const auto scatter=vmulq_f32(vld1q_f32(reflection_+i),vaddq_f32(r,l));
   const auto transmitted=vmulq_n_f32(vsubq_f32(r,scatter),.989f);
   vst1q_f32(left_+i,vmulq_n_f32(vaddq_f32(l,scatter),.989f));
   vst1q_f32(right_+i,vextq_f32(vdupq_n_f32(forward),transmitted,3));
   forward=vgetq_lane_f32(transmitted,3);
  }
  // The final three junctions share a padded, zero-reflection terminal lane.
  const auto r=vld1q_f32(right_+12);
  const auto l=vextq_f32(vld1q_f32(left_+12),vdupq_n_f32(last_left),1);
  const auto scatter=vmulq_f32(vld1q_f32(reflection_+12),vaddq_f32(r,l));
  const auto transmitted=vmulq_n_f32(vsubq_f32(r,scatter),.989f);
  vst1q_f32(right_+12,vextq_f32(vdupq_n_f32(forward),transmitted,3));
  vst1q_f32(left_+12,vmulq_n_f32(vaddq_f32(l,scatter),.989f));
  left_[sections-1]=-.78f*out;
#else
  for(unsigned i=0;i<sections-1;++i){
   float scatter=reflection_[i]*(right_[i]+left_[i+1]);
   float transmitted=.989f*(right_[i]-scatter);
   left_[i]=.989f*(left_[i+1]+scatter);
   right_[i]=forward;forward=transmitted;
  }
  right_[sections-1]=forward;left_[sections-1]=-.78f*out;
#endif
  return out;
 }
};

// The current mouth output is already known before the wave travels to the
// next section. Collect independent tracts during the track mix, then advance
// them once before the next sample. Serial A/B inserts keep their signal order.
class TalkGroup {
 TalkShape shapes_[4];
 alignas(16) float right_[16][4]{},left_[16][4]{},reflection_[15*4]{},forward_[4]{};
 unsigned active_=0;
public:
 void reset(unsigned lane){
  active_&=~(1u<<lane);shapes_[lane]={};
  for(unsigned i=0;i<16;++i)right_[i][lane]=left_[i][lane]=0;
 }
 float collect(unsigned lane,float excitation,float x,float y){
  shapes_[lane].update(x,y,reflection_+lane,4);
  forward_[lane]=.25f*excitation+.70f*left_[0][lane];
  active_|=1u<<lane;
  return right_[15][lane];
 }
 void flush(){
#if defined(__aarch64__)
  if(active_){if(active_==15)advance<true>();else advance<false>();active_=0;return;}
#endif
  while(active_){
   const unsigned lane=unsigned(__builtin_ctz(active_));active_&=active_-1;
   float forward=forward_[lane],mouth=right_[15][lane];
   for(unsigned i=0;i<15;++i){
    float r=right_[i][lane],l=left_[i+1][lane];
    float scatter=reflection_[4*i+lane]*(r+l);
    right_[i][lane]=forward;forward=.989f*(r-scatter);
    left_[i][lane]=.989f*(l+scatter);
   }
   right_[15][lane]=forward;left_[15][lane]=-.78f*mouth;
  }
 }
#if defined(__aarch64__)
private:
 template<bool full> void advance(){
  const uint32x4_t bits={1,2,4,8};
  const auto mask=vtstq_u32(vdupq_n_u32(active_),bits);
  auto write=[&](float* where,float32x4_t value){
   if constexpr(!full)value=vbslq_f32(mask,value,vld1q_f32(where));
   vst1q_f32(where,value);
  };
  auto forward=vld1q_f32(forward_);
  const auto mouth=vld1q_f32(right_[15]);
  for(unsigned i=0;i<15;++i){
   const auto r=vld1q_f32(right_[i]),l=vld1q_f32(left_[i+1]);
   const auto scatter=vmulq_f32(vld1q_f32(reflection_+4*i),vaddq_f32(r,l));
   write(right_[i],forward);
   forward=vmulq_n_f32(vsubq_f32(r,scatter),.989f);
   write(left_[i],vmulq_n_f32(vaddq_f32(l,scatter),.989f));
  }
  write(right_[15],forward);write(left_[15],vmulq_n_f32(mouth,-.78f));
 }
#endif
};
class TrackTalkGroups {
 TalkGroup groups_[8];
 unsigned pending_=0;
public:
 void reset(unsigned index){groups_[index/4].reset(index%4);}
 float collect(unsigned index,float excitation,float x,float y){
  unsigned group=index/4;pending_|=1u<<group;
  return groups_[group].collect(index%4,excitation,x,y);
 }
 void flush(){
  while(pending_){unsigned group=unsigned(__builtin_ctz(pending_));pending_&=pending_-1;groups_[group].flush();}
 }
 bool pending()const{return pending_!=0;}
};
}
