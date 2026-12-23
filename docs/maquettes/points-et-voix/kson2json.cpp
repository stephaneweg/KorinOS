// .kson -> voix en JSON : [nom, batterie, [debut ms, duree ms, note, force...]]
#include "engine/compile.h"
#include "engine/model.h"
#include <stdio.h>
#include <string>
using namespace kt;
int main(int c,char**v){FILE*f=fopen(v[1],"rb");std::string s;char b[4096];size_t n;while((n=fread(b,1,4096,f)))s.append(b,n);Project p;char e[200];if(!loadProject(s.c_str(),s.size(),p,e,200)){fprintf(stderr,"%s\n",e);return 1;}
CompiledSong*q=compileSong(p,48000);auto ms=[&](int sl){return(long)(q->sliceSample[sl]/48);};printf("{\"V\":[");bool z=false;
for(int t=0;t<q->tracks.size();t++){CTrack&k=q->tracks[t];if(k.silent||!k.events.size())continue;printf("%s[%d,[",z?",":"",k.drum?1:0);z=true;bool y=false;int on[128];for(int&o:on)o=-1;int ve[128];
for(int i=0;i<k.events.size();i++){CEvent&a=k.events[i];if(on[a.note]>=0){printf("%s%ld,%ld,%d,%d",y?",":"",ms(on[a.note]),ms(a.slice)-ms(on[a.note]),a.note,ve[a.note]);y=true;on[a.note]=-1;}if(a.kind==EV_ON){on[a.note]=a.slice;ve[a.note]=a.vel;}}printf("]]");}
printf("],\"B\":[");for(int i=0;i*CSPB<=q->totalSlices;i++)printf("%s%ld",i?",":"",ms(i*CSPB));printf("]}");return 0;}
