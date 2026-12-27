#include "factory_boot_gate.h"
#include "../platform/desktop/file_access.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <vector>
#include <unistd.h>
int main(int argc,char** argv){using namespace groove;assert(argc==2);
 FILE* sample_file=std::fopen(argv[1],"rb");assert(sample_file);std::vector<uint8_t> sample(96044);assert(std::fread(sample.data(),1,sample.size(),sample_file)==sample.size());std::fclose(sample_file);
 char tmp[]="/tmp/mk3-factory-test-XXXXXX";assert(mkdtemp(tmp) && chdir(tmp)==0);DesktopFiles fs;FactoryInstallReport first;
 assert(install_factory_content(fs,sample.data(),unsigned(sample.size()),first));constexpr unsigned required=sizeof kFactoryCatalog/sizeof *kFactoryCatalog;assert(first.checked==required && first.repaired==required);assert(!fs.exists("FACTORY/KITS/Techno-01.mgxk"));assert(!fs.exists("BENCH.MGXS"));assert(!fs.exists("FACTORY/DEBUG/Test-Tone.mgxp"));assert(data_content_kind(fs,"FACTORY/PRESETS/LIBRARY/GM Grand Piano.mgxp")==3);
 static_assert(kFutureFactoryPresets==22,"Declared built-in recipe inventory changed");
 auto p=std::make_unique<ProjectState>();uint8_t hashes[2][32]{};
 for(unsigned n=16;n<22;++n){char path[160];std::snprintf(path,sizeof path,"FACTORY/PRESETS/DRUMS/%s.mgxp",future_factory_preset_name(n));assert(read_project_file(fs,path,*p));assert(p->tracks[0].instrument==(n<19?Instrument::DaisyAnalogDrums:Instrument::DaisySyntheticDrums));assert(p->tracks[0].engine_parameters[0]==float((n-16)%3)*.5f);}
 for(const auto& file:kFactorySynthDrums){assert(fs.size(file.path)==file.bytes);if(data_mgx_file(file.path)){assert(read_project_file(fs,file.path,*p) && project_paths(*p,file.path,true));if(p->content_kind==ContentKind::Kit)for(unsigned n=0;n<6;++n)assert(fs.exists(p->assets[n].path) && p->tracks[0].kit.pads[n].sample[0]==n);}else{WavView wav;uint64_t at=0;assert(sample_file_header(fs,file.path,wav,at) && wav.rate==48000 && wav.channels==1 && wav.bits==16);}}
 auto digest=[&](const char* path,uint8_t* out){std::vector<uint8_t> bytes(fs.size(path));unsigned got=0;assert(fs.read(path,0,bytes.data(),unsigned(bytes.size()),got) && got==bytes.size());update::Sha256::hash(bytes.data(),bytes.size(),out);};
 static_assert(kFactoryDemoCount==8);
 for(const auto& song:demos::songs){
  assert(read_project_file(fs,song.path,*p) && p->content_kind==ContentKind::Song);
  assert(p->tempo==song.bpm && p->song.enabled && p->song.loop && p->song.length==8);
  assert(project_paths(*p,song.path,true));
  for(const auto& preset:p->sounds)assert(preset.instrument==Instrument::Empty);
  const bool sampled=p->tracks[0].instrument==Instrument::DrumKit;
  for(unsigned i=0;i<kSampleAssets;++i){
   const auto& asset=p->assets[i];
   if(sampled && i<kFactoryKitPads){
    uint32_t crc=0;
    assert(file_checksum(fs,asset.path,crc) && crc==asset.metadata.content_crc);
    assert(p->tracks[0].kit.pads[i].sample[0]==i);
   }else assert(!asset.path[0]);
  }
  unsigned parts=0;
  for(unsigned section=0;section<p->song.length;++section){
   const auto& cue=p->song.sections[section];
   assert(cue.bars==(sampled && (section==3 || section==7)?2:4) && cue.scene==section);
   bool audible=false;
   for(unsigned t=0;t<kTracks;++t){
    const auto& phrase=p->patterns[p->scenes[cue.scene].pattern_for_track[t]].tracks[t];
    assert(phrase.length==cue.bars*16);
    if(sampled && !t){
     auto tr=track_at(*p,cue.scene,t);
     for(unsigned pad=0;pad<kFactoryKitPads;++pad)
      for(unsigned step=0;step<phrase.length;++step)if(tr.kit.steps[pad][step].enabled){
       parts|=1;audible=true;
      }
    }
    for(unsigned step=0;step<phrase.length;++step)if(phrase.steps[step].enabled){
     assert(p->tracks[t].instrument!=Instrument::Empty);
     parts|=1u<<t;audible=true;
    }
   }
   assert(audible);
  }
  assert(parts==(sampled?0x3fu:0xffu));
 }
 // A normal kit original anchors the repair digest below.
 assert(read_project_file(fs,"FACTORY/KITS/Circuit.mgxk",*p));digest("FACTORY/KITS/Circuit.mgxk",hashes[0]);
 for(const char* file:kRetiredFactoryDemos){char path[160];assert(join_path(path,sizeof path,"FACTORY/DEMOS",file) && !fs.exists(path));}
 const uint8_t retired[]={1,2,3};assert(fs.write("FACTORY/DEMOS/01-Neon-House.mgx",0,retired,sizeof retired,true));
 assert(fs.directory("FACTORY/DEBUG"));assert(fs.write("FACTORY/DEBUG/Benchmark.mgx",0,retired,sizeof retired,true));
 assert(fs.write("FACTORY/PRESETS/LIBRARY/M1 Piano.mgxp",0,retired,sizeof retired,true));
 assert(fs.write("PRESETS/M1 Piano.mgxp",0,retired,sizeof retired,true));
 assert(fs.write("FACTORY/PRESETS/LIBRARY/DX7 Lately Bass.mgxp",0,retired,sizeof retired,true));
 assert(fs.write("PRESETS/DX7 Lately Bass.mgxp",0,retired,sizeof retired,true));
 for(const char* name:{"8bit PWM Bass","Game Boy Lead","Chip Arp Lead","Donk Stack"}){
  char path[128];std::snprintf(path,sizeof path,"FACTORY/PRESETS/LIBRARY/%s.mgxp",name);
  assert(fs.write(path,0,retired,sizeof retired,true));
 }
 assert(fs.write("PRESETS/Game Boy Lead.mgxp",0,retired,sizeof retired,true));
 FactoryInstallReport again;assert(install_factory_content(fs,sample.data(),unsigned(sample.size()),again) && again.repaired==0 && again.retired==8);assert(!fs.exists("FACTORY/DEMOS/01-Neon-House.mgx") && !fs.exists("FACTORY/DEBUG/Benchmark.mgx"));
 assert(!fs.exists("FACTORY/PRESETS/LIBRARY/M1 Piano.mgxp") && fs.exists("FACTORY/PRESETS/LIBRARY/GM Grand Piano.mgxp"));
 assert(!fs.exists("FACTORY/PRESETS/LIBRARY/Game Boy Lead.mgxp") && fs.size("PRESETS/Game Boy Lead.mgxp")==sizeof retired);
 assert(fs.size("PRESETS/M1 Piano.mgxp")==sizeof retired);assert(fs.size("PRESETS/DX7 Lately Bass.mgxp")==sizeof retired);assert(!fs.exists("FACTORY/PRESETS/LIBRARY/DX7 Lately Bass.mgxp"));
 // Restore edited factory songs, kits and damaged samples, preserving user files.
 const uint8_t bad[]={1,2,3};assert(read_project_file(fs,"FACTORY/KITS/Circuit.mgxk",*p));p->tracks[0].kit.pads[0].level=0.99f;assert(save_recoverable(fs,"FACTORY/KITS/Circuit.mgxk",*p));assert(read_project_file(fs,kFactoryStartupProject,*p));p->tempo=99;assert(save_recoverable(fs,kFactoryStartupProject,*p));assert(fs.write("FACTORY/DRUMS/Circuit-Kick.wav",0,bad,sizeof bad,true));assert(fs.write("PROJECTS/User.mgx",0,bad,sizeof bad,true));
 FactoryInstallReport repair;assert(install_factory_content(fs,sample.data(),unsigned(sample.size()),repair) && repair.repaired==3);assert(fs.size("PROJECTS/User.mgx")==3);digest("FACTORY/KITS/Circuit.mgxk",hashes[1]);assert(update::equal(hashes[1],hashes[0],32));assert(read_project_file(fs,kFactoryStartupProject,*p) && p->tempo==144);
 assert(factory_path("factory/DEMOS/01-Neon-House.mgx") && factory_path("PROJECTS/../FACTORY/DRUMS/Circuit-Kick.wav") && !factory_path("FACTORY-User/a.mgx"));
 // Cleanup is independent of decoding: even an unsupported/corrupt MGX and its
 // recoverable temporary must survive a firmware format bump.
 for(const char* path:{"PROJECTS/Recovery.mgxs","PROJECTS/v8.mgx","kits/old.mgxk","PRESETS/unknown.mgxp","PROJECTS/Recovery.mgxs.tmp"})assert(!data_disposable_file(path));
 assert(data_disposable_file("assets/catalog.CSV") && !data_disposable_file("wpa_supplicant.conf") && !data_disposable_file("assets/NOTICE.txt") && !data_disposable_file("RECORDINGS/take.wav") && !data_disposable_file("firmware/manifest.csv"));
 assert(data_browser_entry("","FACTORY",true) && !data_browser_entry("","GROOVE",true) && !data_browser_entry("","BENCH.MGXS",false));
 assert(data_browser_entry("assets","song.MGX",false) && data_browser_entry("assets","sequence.MIDI",false) && !data_browser_entry("assets","catalog.csv",false));
 for(unsigned i=0;i<90;++i){char name[40];std::snprintf(name,sizeof name,"PROJECTS/%03u.csv",i);assert(fs.write(name,0,bad,3,true));}
 FileEntry entries[64];assert(fs.list("PROJECTS",entries,64)==1 && data_equal(entries[0].name,"User.mgx"));
 // The fresh project action must clear arrangement and selected Morph set.
 p->song.enabled=true;p->song.length=8;p->morph_set=3;make_empty_project(*p);assert(!p->song.enabled && !p->song.length && !p->morph_set);
 std::printf("factory: eight embedded demos, empty pool, retired songs, repair/idempotence, user preservation, browser filtering passed (%s)\n",tmp);
}
