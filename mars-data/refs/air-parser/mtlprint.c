#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "air_module.h"
static uint64_t rd64(const uint8_t*p){uint64_t v=0;for(int i=7;i>=0;i--)v=v<<8|p[i];return v;}
static uint32_t rd32(const uint8_t*p){return p[0]|p[1]<<8|p[2]<<16|(uint32_t)p[3]<<24;}
static uint16_t rd16(const uint8_t*p){return p[0]|p[1]<<8;}
int main(int argc,char**argv){
  if(argc<3){fprintf(stderr,"usage: mtlprint FILE SUBSTR [list]\n");return 2;}
  FILE*f=fopen(argv[1],"rb"); if(!f){perror("open");return 1;} fseek(f,0,SEEK_END); long n=ftell(f); fseek(f,0,SEEK_SET);
  uint8_t*b=malloc(n); if(fread(b,1,n,f)!=(size_t)n) return 1; fclose(f);
  if(n<0x58||memcmp(b,"MTLB",4)){fprintf(stderr,"not MTLB\n");return 1;}
  uint64_t funcs=rd64(b+0x18),bc_off=rd64(b+0x48),bc_len=rd64(b+0x50);
  uint64_t p=funcs; uint32_t count=rd32(b+p); p+=4;
  for(uint32_t i=0;i<count;i++){
    uint32_t len=rd32(b+p); uint64_t q=p+4,end=p+len; const char*name="?"; uint64_t moff=0,msz=0;
    while(q+6<end && memcmp(b+q,"ENDT",4)){
      uint16_t vlen=rd16(b+q+4); const uint8_t*v=b+q+6;
      if(!memcmp(b+q,"NAME",4)){static char nb[256]; int l=vlen<255?vlen:255; memcpy(nb,v,l); nb[l]=0; name=nb;}
      else if(!memcmp(b+q,"OFFT",4)&&vlen>=24) moff=rd64(v+16);
      else if(!memcmp(b+q,"MDSZ",4)&&vlen>=8) msz=rd64(v);
      q+=6+vlen;
    }
    p=end;
    if(strcmp(argv[2],"list")==0){ printf("[%u] %s (%llu B)\n",i,name,(unsigned long long)msz); continue; }
    if(!strstr(name,argv[2])) continue;
    if(moff+msz>bc_len){fprintf(stderr,"module out of range\n");return 1;}
    const char*e=NULL; struct air_module*m=air_module_read(NULL,b+bc_off+moff,msz,&e);
    if(!m){fprintf(stderr,"parse fail: %s\n",e?e:"?");return 1;}
    fprintf(stderr,"printing [%u] %s (%llu B)\n",i,name,(unsigned long long)msz);
    air_module_print(m,stdout);
  }
  return 0;
}
