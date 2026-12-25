#include <stdio.h>
#include "../../ai/enemy_state.h"
static int f=0;
#define CK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); ++f; } }while(0)
int main(void){
  CK(EsFlags(26296,0)==(ES_VULN|ES_SHRUNK));
  CK(EsFlags(30383,0)&ES_UNTRANSFORMED); CK(EsFlags(30383,0)&ES_VULN);
  CK(!(EsFlags(30408,0)&ES_VULN)); CK(EsFlags(30408,0)&ES_ONI);
  CK(EsFlags(26815,0)==ES_GROWN); CK(EsFlags(29321,0)==ES_BIGVAR);
  CK(EsFlags(48404,0x100)==ES_BIWA); CK(EsFlags(48404,0xC53)&ES_VULN); CK(EsFlags(48404,0xC55)&ES_VULN); CK(!(EsFlags(48404,0xC56)&ES_VULN));
  CK(EsFlags(12345,0xC53)==0);
  for(int i=0;i<ES_NROWS;++i) for(int j=i+1;j<ES_NROWS;++j) CK(kEsRows[i].id!=kEsRows[j].id);
  printf(f?"enemy_state: %d FAIL\n":"enemy_state: all ok\n",f); return f!=0;
}
