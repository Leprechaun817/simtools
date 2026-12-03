/* Exercise the production reader against inaccessible Windows guard pages.
 * No filesystem image is written: allocation and metadata are memory fixtures.
 */
#include <windows.h>
#undef ERROR /* WinGDI's unrelated constant conflicts with fsio's diagnostic macro. */
#include "../dos11.c"

uint32_t swPresent;
char *command, *swValue[26], **words;
int args, quiet=1;
FILE *DEBUGout;
static int writeCalls, failWrite;
int FSioWriteBlock(struct mountedFS *m,unsigned int b,void *p) {
  (void)m; (void)b; (void)p; writeCalls++; return !failWrite;
}
#define CHECK(c) do { if(!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); return 1; } } while(0)

int main(void) {
  SYSTEM_INFO info; GetSystemInfo(&info); size_t page=info.dwPageSize;
  unsigned char *source=VirtualAlloc(NULL,2*page,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
  unsigned char *dest=VirtualAlloc(NULL,2*page,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
  CHECK(source && dest); DWORD old;
  CHECK(VirtualProtect(source+page,page,PAGE_NOACCESS,&old));
  CHECK(VirtualProtect(dest+page,page,PAGE_NOACCESS,&old));
  struct mountedFS m={0}; struct dos11Volume v={0}; struct dos11OpenFile f={0};
  uint16_t chain[]={1};
  m.blocksz=512; strcpy(m.name,"guard"); m.dos11data.volume=&v;
  v.image=source+page-1024; v.physical=v.supported=2; v.bytes=1024;
  for(unsigned i=0;i<510;i++) v.image[514+i]=(unsigned char)(i*37+11);
  f.mount=&m; f.chain=chain; f.length=htole16(1); f.start=f.last=htole16(1);
  f.nfb=htole16(512); f.streamBytes=510;
  dest[page-511]=0x6a;
  CHECK(dos11ReadBytes(&f,(char *)dest+page-510,511)==510);
  CHECK(!memcmp(dest+page-510,v.image+514,510)); CHECK(dest[page-511]==0x6a);
  for(int i=0;i<8;i++) CHECK(dos11ReadBytes(&f,(char *)dest+page,1)==0);
  f.position=0;
  for(unsigned i=0;i<510;i++) CHECK(dos11ReadBytes(&f,(char *)dest+page-1,1)==1 && dest[page-1]==v.image[514+i]);
  CHECK(dos11ReadBytes(&f,(char *)dest+page,1)==0);
  const unsigned ebps[]={0,1,2,511,512,513,65535};
  for(unsigned i=0;i<sizeof(ebps)/sizeof(*ebps);i++) {
    f.nfb=htole16(ebps[i]); f.position=0; m.ioerror=0;
    CHECK(endpoint(&f)==(ebps[i]>=2 && ebps[i]<=512));
    if(!m.ioerror) CHECK(dos11ReadBytes(&f,(char *)dest+page-510,511)==(int)ebps[i]-2);
  }
  f.raw=1; f.nfb=0; CHECK(endpoint(&f) && f.streamBytes==510);
  f.position=0; CHECK(dos11ReadBytes(&f,(char *)dest+page-510,511)==510);
  f.position=511; CHECK(dos11ReadBytes(&f,(char *)dest+page,1)==0 && f.failed);
  f.failed=0; f.position=0; f.contiguous=1; f.raw=0; f.nfb=0;
  m.dos11data.profile=DOS11_V09; CHECK(endpoint(&f) && f.streamBytes==512);
  f.last=0; CHECK(endpoint(&f) && f.streamBytes==0);
  f.last=htole16(1); f.nfb=htole16(512); CHECK(endpoint(&f) && f.streamBytes==512);
  CHECK(dos11ReadBytes(&f,(char *)dest+page-512,513)==512);
  f.position=0; f.length=0; f.streamBytes=512;
  CHECK(dos11ReadBytes(&f,(char *)dest+page,1)==0 && f.failed);
  /* Commit failures cannot be reported as success or followed by more writes. */
  unsigned char *before=malloc(v.bytes); CHECK(before); memcpy(before,v.image,v.bytes);
  v.image[512]^=1; m.container=fopen("NUL","wb"); CHECK(m.container);
  failWrite=1; CHECK(!commit(&m,before)); CHECK(writeCalls==1 && m.ioerror && (m.flags&FS_READONLY));
  CHECK(beginWrite(&m)==NULL); fclose(m.container);
  VirtualFree(source,0,MEM_RELEASE); VirtualFree(dest,0,MEM_RELEASE);
  puts("PASS: actual DOS reader guard pages, EOF/canaries, endpoint matrix and failed-commit propagation");
  return 0;
}
