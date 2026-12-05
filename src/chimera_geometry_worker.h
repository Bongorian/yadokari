#pragma once
#include "alloc_policy.h"
namespace groove {
struct ChimeraGeometryWorkerContext;
extern "C" ChimeraGeometryWorkerContext* yadokari_chimera_geometry_worker(unsigned char*,size_t);
extern "C" bool yadokari_chimera_geometry_process(ChimeraGeometryWorkerContext*);
extern "C" void yadokari_chimera_geometry_stats(const ChimeraGeometryWorkerContext*,unsigned*,unsigned*);
// Construct before starting the worker cores. The arena has no references to
// projects or audio voices and lives for the lifetime of the worker.
class ChimeraGeometryWorker {
 static constexpr size_t capacity=512*1024;
 unsigned char* arena_=alloc_uninitialized_bytes(capacity);
 ChimeraGeometryWorkerContext* context_=arena_?yadokari_chimera_geometry_worker(arena_,capacity):nullptr;
public:
 ChimeraGeometryWorker()=default;
 ChimeraGeometryWorker(const ChimeraGeometryWorker&)=delete;
 ChimeraGeometryWorker& operator=(const ChimeraGeometryWorker&)=delete;
 ~ChimeraGeometryWorker(){delete[] arena_;}
 ChimeraGeometryWorkerContext* context()const{return context_;}
 bool process_one(){return context_ && yadokari_chimera_geometry_process(context_);}
};
}
