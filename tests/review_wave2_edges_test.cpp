#include "../platform/desktop/file_access.h"
#include <cassert>
#include <cstring>
#include <filesystem>
#include <memory>
#include <cstdio>
#include <unistd.h>
using namespace groove;
int main(){
 auto old=std::filesystem::current_path();char root[]="/tmp/wave2-files-XXXXXX";assert(mkdtemp(root) && chdir(root)==0);DesktopFiles development,volume(true);assert(!development.browser_file_management_allowed() && volume.browser_file_management_allowed());
 assert(volume.directory("PROJECTS"));assert(volume.write("PROJECTS/first.mgxs",0,"first",5,true));FileEntry entries[2];unsigned count=0;assert(volume.list("PROJECTS",entries,1)==1 && !std::strcmp(entries[0].name,"first.mgxs"));assert(volume.list_checked("PROJECTS",entries,1,count) && count==1);
 // Exact-full browsing must not inspect an extra entry. Checked enumeration
 // must distinguish truncation and include hidden transfer files.
 assert(volume.write("PROJECTS/second.mgxs",0,"second",6,true));assert(volume.list("PROJECTS",entries,1)==1);assert(!volume.list_checked("PROJECTS",entries,1,count) && count==1);assert(volume.list_checked("PROJECTS",entries,2,count) && count==2);
 assert(volume.write("PROJECTS/.MGX-TRANSFER.tmp",0,"owned",5,true));assert(volume.list("PROJECTS",entries,2)==2);assert(!volume.list_checked("PROJECTS",entries,2,count) && count==2);
 assert(volume.list("../",entries,2)==0 && volume.list(root,entries,2)==0 && !volume.list_checked("../",entries,2,count));assert(symlink("/tmp","escape")==0);assert(!volume.list("escape",entries,2) && !volume.list_checked("escape",entries,2,count));
 assert(volume.list("PROJECTS",nullptr,0)==0);assert(!volume.list_checked("PROJECTS",nullptr,0,count) && count==0);std::filesystem::current_path(old);std::filesystem::remove_all(root);
 std::puts("Wave2 edges: explicit DATA management, bounded listing/truncation/hidden files and path/symlink boundary passed");
}
