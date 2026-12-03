/*
 * Copyright (C) 2018 - 2025 John Forecast. All Rights Reserved.
 * 
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. The name of the author may not be used to endorse or promote products
 *    derived from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY JOHN FORECAST "AS IS" AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO
 * EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 * SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
 * ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/* DOS/XXDP access is bounded by a validated, immutable-in-use volume view.
 * Writes are prepared in memory, checked in full, then committed by changed
 * blocks. This prevents capacity/metadata rejection from modifying the disk;
 * it is not a power-loss transaction. No disk image is created by this cache.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/stat.h>
#include "fsio.h"

extern int args, quiet;
extern char **words;
int dos11ParseFilespec(char *, struct dos11FileSpec *, unsigned char,
                      unsigned char, int);
void dos11DisplayDir(uint16_t *, int);

struct dos11Directory { uint16_t uic, first, parent, word; };
struct dos11Entry { uint16_t block, word, uic; int valid; };
struct dos11Volume {
  unsigned char *image;
  size_t bytes;
  unsigned physical, supported, preallocated, interleave;
  unsigned combined, mapCount, ufdCount;
  uint16_t maps[128];
  uint32_t *owner;
  struct dos11Directory *dirs;
  struct dos11Entry *entries;
  size_t dirCount, entryCount;
  int unsafe;
};
static const char *const profiles[] = {
  "legacy", "dos-v004a", "dos-v09-19", "dos-v10-01a",
  "xxdp-rk05-1976", "xxdp-rl02-xm25"
};

static uint16_t get16(const void *p) {
  const unsigned char *b=p;
  return (uint16_t)(b[0] | ((unsigned)b[1]<<8));
}
static void put16(void *p, unsigned value) {
  unsigned char *b=p; b[0]=(unsigned char)value; b[1]=(unsigned char)(value>>8);
}
static unsigned char *blockAt(struct mountedFS *m, unsigned b) {
  struct dos11Volume *v=m->dos11data.volume;
  return b<v->physical ? v->image+(size_t)b*m->blocksz : NULL;
}
static int fail(struct mountedFS *m, const char *message) {
  ERROR("dos11 %s: %s\n", m->name, message); m->ioerror=1; return 0;
}
static int isXxdp(struct mountedFS *m) {
  return m->dos11data.profile>=DOS11_XXDP_RK05;
}
static int fullPayload(struct mountedFS *m) {
  return m->dos11data.profile==DOS11_V004A || isXxdp(m);
}
static int bitUsed(struct mountedFS *m, unsigned b) {
  struct dos11Volume *v=m->dos11data.volume;
  unsigned map=b/MAP_BLOCKS, bit=b%MAP_BLOCKS;
  if(b>=v->supported || map>=v->mapCount) return 1;
  return (get16(blockAt(m,v->maps[map])+8+2*(bit/16))>>(bit%16))&1;
}
static void changeBit(struct mountedFS *m, unsigned b, int used) {
  struct dos11Volume *v=m->dos11data.volume;
  unsigned bit=b%MAP_BLOCKS;
  unsigned char *p=blockAt(m,v->maps[b/MAP_BLOCKS])+8+2*(bit/16);
  unsigned mask=1u<<(bit%16), value=get16(p);
  put16(p,used ? value|mask : value&~mask);
}
static unsigned freeBlocks(struct mountedFS *m) {
  unsigned count=0;
  for(unsigned b=0;b<m->dos11data.volume->supported;b++) count+=!bitUsed(m,b);
  return count;
}
static void clearModel(struct dos11Volume *v) {
  free(v->owner); free(v->dirs); free(v->entries);
  v->owner=NULL; v->dirs=NULL; v->entries=NULL;
  v->dirCount=v->entryCount=0; v->mapCount=v->ufdCount=0; v->unsafe=0;
}
static void freeVolume(struct dos11Volume *v) {
  if(v) { clearModel(v); free(v->image); free(v); }
}
static int metadataBlock(struct mountedFS *m, unsigned b) {
  struct dos11Volume *v=m->dos11data.volume;
  if(b==0 || b>=v->supported || v->owner[b])
    return fail(m,"out-of-range, cyclic or overlapping metadata block");
  v->owner[b]=1; return 1;
}
static int addDirectory(struct mountedFS *m,unsigned uic,unsigned first,
                        unsigned parent,unsigned word) {
  struct dos11Volume *v=m->dos11data.volume;
  for(size_t i=0;i<v->dirCount;i++) if(v->dirs[i].uic==uic)
    return fail(m,"duplicate UIC in MFD");
  if(v->dirCount>=65535) return fail(m,"too many user directories");
  void *p=realloc(v->dirs,(v->dirCount+1)*sizeof(*v->dirs));
  if(!p) return fail(m,"out of memory for directory index");
  v->dirs=p;
  v->dirs[v->dirCount++]=(struct dos11Directory){uic,first,parent,word};
  return 1;
}
static int addEntry(struct mountedFS *m,unsigned block,unsigned word,unsigned uic) {
  struct dos11Volume *v=m->dos11data.volume;
  void *p=realloc(v->entries,(v->entryCount+1)*sizeof(*v->entries));
  if(!p) return fail(m,"out of memory for file index");
  v->entries=p;
  v->entries[v->entryCount++]=(struct dos11Entry){block,word,uic,1}; return 1;
}

/* Validate the allocation independently of logical EOF. A bounded block vector
 * is also the only route used by the byte reader and deletion code. */
static int allocation(struct mountedFS *m,const unsigned char *e,uint16_t **chain) {
  struct dos11Volume *v=m->dos11data.volume;
  unsigned count=get16(e+12), first=get16(e+10), b=first;
  int contiguous=(get16(e+6)&UFD_TYPE)!=0;
  uint16_t *path=NULL;
  unsigned char *seen=NULL;
  *chain=NULL;
  if(count==0) return first==0 && get16(e+14)==0;
  if(first==0 || count>v->supported || first>=v->supported ||
     (contiguous && count>v->supported-first)) return 0;
  path=malloc(count*sizeof(*path)); seen=calloc(v->supported,1);
  if(!path || !seen) { free(path); free(seen); return 0; }
  for(unsigned i=0;i<count;i++) {
    if(b==0 || b>=v->supported || seen[b] || v->owner[b]==1 || !bitUsed(m,b)) {
      free(path); free(seen); return 0;
    }
    path[i]=(uint16_t)b; seen[b]=1;
    b=contiguous ? b+1 : get16(blockAt(m,b));
  }
  free(seen);
  if(!contiguous && b!=0) { free(path); return 0; }
  *chain=path; return 1;
}

/* All directory/map walks terminate at the physical geometry, independently
 * of their on-disk termination fields. Unknown combined-MFD words stay opaque. */
static int buildModel(struct mountedFS *m) {
  struct dos11Volume *v=m->dos11data.volume;
  unsigned char *header=blockAt(m,1);
  unsigned map, expectedMaps=0, expectedUfd=0;
  clearModel(v);
  v->owner=calloc(v->physical,sizeof(*v->owner));
  if(!v->owner) return fail(m,"out of memory for ownership map");
  v->owner[0]=v->owner[1]=1;
  v->combined=get16(header)==0;
  v->supported=v->physical; v->preallocated=0;
  if(v->combined) {
    v->supported=get16(header+14); v->preallocated=get16(header+16);
    expectedUfd=get16(header+4); expectedMaps=get16(header+8);
    map=get16(header+6); v->interleave=1;
    if(m->dos11data.profile!=DOS11_LEGACY && m->dos11data.profile!=DOS11_XXDP_RL02)
      return fail(m,"profile conflicts with combined MFD");
    if(v->supported<2 || v->supported>v->physical || v->preallocated<2 ||
       v->preallocated>v->supported || !expectedMaps || expectedMaps>128 ||
       !expectedUfd || !get16(header+2)) return fail(m,"invalid combined-MFD geometry");
    if(m->dos11data.profile==DOS11_XXDP_RL02 &&
       (v->physical!=20480 || v->supported!=20460 || expectedMaps!=22))
      return fail(m,"profile requires RL02 20480 physical / 20460 supported blocks");
    if(!addDirectory(m,0401,get16(header+2),1,1)) return 0;
  } else {
    if(m->dos11data.profile==DOS11_XXDP_RL02)
      return fail(m,"RL02 profile requires combined MFD");
    map=get16(header+4); v->interleave=get16(header+2);
    for(unsigned b=get16(header);b;) {
      if(!metadataBlock(m,b)) return 0;
      unsigned char *p=blockAt(m,b);
      for(unsigned w=1;w+4<=m->blocksz/2;w+=4) {
        unsigned uic=get16(p+2*w);
        if(uic) {
          if(get16(p+2*(w+2))!=9) return fail(m,"wrong directory entry size");
          if(!addDirectory(m,uic,get16(p+2*(w+1)),b,w+1)) return 0;
        }
      }
      b=get16(p);
    }
  }
  while(map) {
    if(v->mapCount>=128 || !metadataBlock(m,map)) return fail(m,"invalid bitmap chain");
    unsigned char *p=blockAt(m,map);
    if(get16(p+4)!=MAP_LEN || get16(p+2)!=v->mapCount+1 ||
       get16(p+6)!=(v->mapCount?v->maps[0]:map)) return fail(m,"invalid bitmap header");
    v->maps[v->mapCount++]=(uint16_t)map; map=get16(p);
  }
  if(v->mapCount*MAP_BLOCKS<v->supported || !v->mapCount ||
     (expectedMaps && expectedMaps!=v->mapCount)) return fail(m,"insufficient or inconsistent bitmap coverage");
  for(size_t d=0;d<v->dirCount;d++) {
    for(unsigned b=v->dirs[d].first;b;) {
      if(!metadataBlock(m,b)) return 0;
      v->ufdCount++;
      unsigned char *p=blockAt(m,b);
      for(unsigned w=1;w+9<=m->blocksz/2;w+=9)
        if(get16(p+2*w) || get16(p+2*w+2) || get16(p+2*w+4))
          if(!addEntry(m,b,w,v->dirs[d].uic)) return 0;
      b=get16(p);
    }
  }
  if(expectedUfd && expectedUfd!=v->ufdCount) return fail(m,"combined MFD UFD count differs from chain");
  for(unsigned b=0;b<v->preallocated;b++) v->owner[b]=1;
  if(m->dos11data.profile==DOS11_XXDP_RK05)
    for(unsigned b=4784;b<4800;b++) v->owner[b]=1;
  for(unsigned b=0;b<v->supported;b++)
    if(v->owner[b] && !bitUsed(m,b)) return fail(m,"metadata or reserved block is marked free");
  for(size_t i=0;i<v->entryCount;i++) {
    struct dos11Entry *entry=&v->entries[i];
    unsigned char *e=blockAt(m,entry->block)+2*entry->word;
    for(size_t previous=0;previous<i;previous++) {
      struct dos11Entry *other=&v->entries[previous];
      if(other->uic==entry->uic &&
         !memcmp(e,blockAt(m,other->block)+2*other->word,6)) {
        entry->valid=other->valid=0; v->unsafe=1;
      }
    }
    uint16_t *path=NULL;
    if(!allocation(m,e,&path)) { entry->valid=0; v->unsafe=1; continue; }
    for(unsigned j=0;j<get16(e+12);j++) {
      uint32_t owner=v->owner[path[j]];
      if(owner) {
        entry->valid=0; v->unsafe=1;
        if(owner>=2) v->entries[owner-2].valid=0;
      } else v->owner[path[j]]=(uint32_t)i+2;
    }
    free(path);
  }
  return 1;
}

static int dos11Mount(struct mountedFS *m) {
  struct DOS11data *d=&m->dos11data;
  struct stat st;
  d->profile=DOS11_LEGACY;
  if(SWISSET('p')) {
    int found=0;
    for(unsigned i=1;i<sizeof(profiles)/sizeof(*profiles);i++)
      if(!strcasecmp(SWGETVAL('p'),profiles[i])) { d->profile=(enum dos11Profile)i; found=1; }
    if(!found) return fail(m,"unknown DOS/XXDP profile");
  }
  if(SWISSET('o') || SWISSET('t') || SWISSET('x'))
    return fail(m,"DOS profiles do not support offset, device translation or extended flags");
  if(fstat(fileno(m->container),&st) || st.st_size<1024 || st.st_size%128)
    return fail(m,"invalid or truncated container");
  m->blocksz=512;
  if(d->profile==DOS11_LEGACY) {
    /* Recognize only the combined-header geometry; never infer an OS version. */
    unsigned char h[34];
    if(fseeko(m->container,512,SEEK_SET) || fread(h,1,sizeof(h),m->container)!=sizeof(h))
      return fail(m,"short header read");
    if(!(get16(h)==0 && get16(h+14)>0 && (uint64_t)get16(h+14)*512<=(uint64_t)st.st_size))
      m->blocksz=st.st_size/512<4800 ? 128 : (st.st_size/512>4800 ? 1024 : 512);
  } else if(st.st_size!=(d->profile==DOS11_XXDP_RL02 ? 20480LL : 4800LL)*512)
    return fail(m,"profile conflicts with physical medium size");
  if(st.st_size%m->blocksz || st.st_size/m->blocksz>65536)
    return fail(m,"unaligned or unaddressable container");
  struct dos11Volume *v=calloc(1,sizeof(*v));
  if(!v) return fail(m,"out of memory");
  d->volume=v; v->bytes=(size_t)st.st_size; v->physical=(unsigned)(v->bytes/m->blocksz);
  v->image=malloc(v->bytes);
  if(!v->image || fseeko(m->container,0,SEEK_SET) || fread(v->image,1,v->bytes,m->container)!=v->bytes) {
    fail(m,"short volume read or memory allocation failure"); goto rejected;
  }
  if(!buildModel(m)) goto rejected;
  if(v->unsafe && !(m->flags&FS_READONLY)) {
    fail(m,"unsafe allocation or cross-links; writable access refused (use mount -r to inspect)"); goto rejected;
  }
  d->blocks=v->supported; d->group=d->user=1;
  if(!quiet) printf("%s: successfully mounted; profile %s\nTotal blocks: %u, Free blocks: %u, Interleave: %u\n",
                    m->name,profiles[d->profile],v->supported,freeBlocks(m),v->interleave);
  return 1;
rejected:
  freeVolume(v); d->volume=NULL; return 0;
}
static void dos11Umount(struct mountedFS *m) {
  freeVolume(m->dos11data.volume); m->dos11data.volume=NULL;
}

static struct dos11Directory *directory(struct mountedFS *m,unsigned uic) {
  struct dos11Volume *v=m->dos11data.volume;
  for(size_t i=0;i<v->dirCount;i++) if(v->dirs[i].uic==uic) return &v->dirs[i];
  return NULL;
}
static struct dos11Entry *lookup(struct mountedFS *m,struct dos11FileSpec *spec) {
  struct dos11Volume *v=m->dos11data.volume;
  for(size_t i=0;i<v->entryCount;i++) {
    struct dos11Entry *e=&v->entries[i]; unsigned char *p=blockAt(m,e->block)+2*e->word;
    if(e->uic==((spec->group<<8)|spec->user) && get16(p)==spec->name[0] &&
       get16(p+2)==spec->name[1] && get16(p+4)==spec->ext) return e;
  }
  return NULL;
}
static void loadEntry(struct dos11OpenFile *f,const unsigned char *e) {
  /* On-disk portion remains little endian, as in the historical interface. */
  memcpy(&f->name[0],e,18);
  f->contiguous=(get16(e+6)&UFD_TYPE)!=0;
}
static int endpoint(struct dos11OpenFile *f) {
  struct mountedFS *m=f->mount;
  unsigned n=le16toh(f->length), ebp=le16toh(f->nfb), last=le16toh(f->last);
  size_t payload=m->blocksz-(f->contiguous?0:2);
  f->streamBytes=n*payload;
  if(f->raw) return 1;
  if(!isXxdp(m) && (le16toh(f->lup)&UFD_LOCK)) return fail(m,"file is open/locked");
  if(!n) return ebp==0 ? 1 : fail(m,"empty allocation has invalid EOF metadata");
  if(!fullPayload(m) && f->contiguous && last==0 && ebp==0) { f->streamBytes=0; return 1; }
  if(f->contiguous && last==le16toh(f->start)-1u)
    return fail(m,"native empty-CLOSE anomaly (last=first-1); use copy -r for allocation payload");
  if(fullPayload(m)) return last==f->chain[n-1] ? 1 : fail(m,"last block disagrees with full-payload allocation");
  unsigned index=0;
  while(index<n && f->chain[index]!=last) index++;
  if(index==n) return fail(m,"logical last block lies outside allocation");
  if(ebp==0 && f->contiguous && (m->dos11data.profile==DOS11_V09 ||
      m->dos11data.profile==DOS11_V10)) ebp=(unsigned)m->blocksz;
  /* V10: 252 counted reads, supplied MONLIB/PIP and full/empty ALLOC,
   * warm/cold, in putr-fsio-implementation-20261117/v10-zero-ebp-... . */
  if(ebp>m->blocksz || ebp<(f->contiguous?1u:2u))
    return fail(m,"ambiguous or invalid EOF field; select the named profile or use copy -r");
  f->streamBytes=index*payload+ebp-(f->contiguous?0:2);
  return 1;
}
static void *dos11OpenFileR(struct mountedFS *m,uint8_t UNUSED(unit),char *name) {
  struct dos11FileSpec spec;
  m->ioerror=0;
  if(!dos11ParseFilespec(name,&spec,m->dos11data.user,m->dos11data.group,DOS11_M_NONE)) {
    fail(m,"invalid file specification"); return NULL;
  }
  struct dos11Entry *e=lookup(m,&spec);
  if(!e) return NULL;
  if(!e->valid) { fail(m,"invalid or cross-linked allocation"); return NULL; }
  struct dos11OpenFile *f=calloc(1,sizeof(*f));
  if(!f) { fail(m,"out of memory"); return NULL; }
  f->mount=m; f->mode=M_RD; f->spec=spec; f->ufdblk=e->block; f->ufdoffset=e->word;
  f->raw=SWISSET('r');
  unsigned char *p=blockAt(m,e->block)+2*e->word;
  loadEntry(f,p);
  if(!allocation(m,p,&f->chain) || !endpoint(f)) { free(f->chain); free(f); return NULL; }
  return f;
}

/* The actual reader has no sentinel/equality-only cursor. Each memcpy is
 * bounded by validated stream length, allocation length and block payload. */
int dos11ReadBytes(struct dos11OpenFile *f,char *buffer,int len) {
  if(len<=0 || f->failed) return 0;
  struct mountedFS *m=f->mount;
  struct dos11Volume *v=m->dos11data.volume;
  size_t count=0, payload=m->blocksz-(f->contiguous?0:2);
  if(f->position>f->streamBytes) { f->failed=1; return fail(m,"invalid reader position"); }
  size_t left=f->streamBytes-f->position;
  if(left>(size_t)len) left=(size_t)len;
  while(left) {
    size_t index=f->position/payload, offset=f->position%payload;
    if(index>=le16toh(f->length) || !f->chain || f->chain[index]>=v->supported) {
      f->failed=1; fail(m,"reader allocation boundary exceeded"); break;
    }
    size_t chunk=payload-offset;
    if(chunk>left) chunk=left;
    memcpy(buffer+count,blockAt(m,f->chain[index])+(f->contiguous?0:2)+offset,chunk);
    count+=chunk; left-=chunk; f->position+=chunk;
  }
  return (int)count;
}
static size_t dos11ReadFile(void *file,void *buffer,size_t len) {
  struct dos11OpenFile *f=file;
  if(len>0x7fffffffU) len=0x7fffffffU;
  if(SWISSET('a')) {
    size_t n=0; char ch;
    while(n<len && dos11ReadBytes(f,&ch,1)==1) {
      ((char *)buffer)[n++]=ch&0177; if((ch&0177)=='\n') break;
    }
    return n;
  }
  return (size_t)dos11ReadBytes(f,buffer,(int)len);
}
static off_t dos11FileSize(void *file) { return (off_t)((struct dos11OpenFile *)file)->streamBytes; }

/* A rejected transaction never reaches this function. An I/O failure during
 * commit is reported and makes the mount read-only; no recovery is claimed. */
static int commit(struct mountedFS *m,unsigned char *before) {
  struct dos11Volume *v=m->dos11data.volume;
  int ok=1;
  for(unsigned b=0;b<v->physical;b++) {
    unsigned char *p=blockAt(m,b);
    if(memcmp(p,before+(size_t)b*m->blocksz,m->blocksz) &&
       !FSioWriteBlock(m,b,p)) { ok=0; break; }
  }
  if(fflush(m->container)) ok=0;
  free(before);
  if(!ok) {
    m->flags|=FS_READONLY; v->unsafe=1;
    return fail(m,"short write/flush failure; disk may be partially updated; remount read-only to inspect");
  }
  if(!buildModel(m) || v->unsafe) { m->flags|=FS_READONLY; return fail(m,"post-commit structure invalid"); }
  return 1;
}
static unsigned char *beginWrite(struct mountedFS *m) {
  struct dos11Volume *v=m->dos11data.volume;
  if((m->flags&FS_READONLY) || v->unsafe) { fail(m,"mutation refused on read-only or unsafe volume"); return NULL; }
  unsigned char *before=malloc(v->bytes);
  if(!before) { fail(m,"out of memory for transaction"); return NULL; }
  memcpy(before,v->image,v->bytes); return before;
}
static int abandon(struct mountedFS *m,unsigned char *before,const char *reason) {
  memcpy(m->dos11data.volume->image,before,m->dos11data.volume->bytes);
  free(before); return fail(m,reason);
}
static unsigned allocOne(struct mountedFS *m) {
  for(unsigned b=1;b<m->dos11data.volume->supported;b++)
    if(!bitUsed(m,b)) { changeBit(m,b,1); memset(blockAt(m,b),0,m->blocksz); return b; }
  return 0;
}
static unsigned allocContiguous(struct mountedFS *m,unsigned count) {
  unsigned run=0;
  if(!count || count>m->dos11data.volume->supported) return 0;
  for(unsigned b=1;b<m->dos11data.volume->supported;b++) {
    run=bitUsed(m,b)?0:run+1;
    if(run==count) {
      unsigned first=b-count+1;
      for(unsigned j=first;j<=b;j++) { changeBit(m,j,1); memset(blockAt(m,j),0,m->blocksz); }
      return first;
    }
  }
  return 0;
}
static int findSlot(struct mountedFS *m,struct dos11FileSpec *spec,unsigned *block,unsigned *word) {
  struct dos11Directory *d=directory(m,(spec->group<<8)|spec->user);
  if(!d) return fail(m,"user directory does not exist");
  unsigned previous=0;
  for(unsigned b=d->first;b;) {
    unsigned char *p=blockAt(m,b);
    for(unsigned w=1;w+9<=m->blocksz/2;w+=9)
      if(!get16(p+2*w) && !get16(p+2*w+2) && !get16(p+2*w+4)) { *block=b; *word=w; return 1; }
    previous=b; b=get16(p);
  }
  if(isXxdp(m) || m->dos11data.volume->combined) return fail(m,"fixed XXDP directory is full");
  unsigned next=allocOne(m);
  if(!next) return fail(m,"no space to extend UFD");
  /* Preserve the actual predecessor; never write the link into block zero. */
  if(previous) put16(blockAt(m,previous),next);
  else put16(blockAt(m,d->parent)+2*d->word,next);
  *block=next; *word=1; return 1;
}
static void *dos11OpenFileW(struct mountedFS *m,uint8_t UNUSED(unit),char *name,off_t estimate) {
  m->ioerror=0;
  struct dos11FileSpec spec;
  if((m->flags&FS_READONLY) || m->dos11data.volume->unsafe || estimate<0 ||
     (uint64_t)estimate>m->dos11data.volume->bytes) { fail(m,"invalid output size or unsafe volume"); return NULL; }
  if(!dos11ParseFilespec(name,&spec,m->dos11data.user,m->dos11data.group,DOS11_M_NONE)) {
    fail(m,"invalid file specification"); return NULL;
  }
  if(lookup(m,&spec)) { fail(m,"file already exists"); return NULL; }
  if(!directory(m,(spec.group<<8)|spec.user)) { fail(m,"user directory does not exist"); return NULL; }
  if(SWISSET('c') && (m->dos11data.profile==DOS11_XXDP_RL02 ||
     (estimate==0 && m->dos11data.profile==DOS11_XXDP_RK05))) {
    fail(m,"contiguous output is not supported for this profile/empty file"); return NULL;
  }
  struct dos11OpenFile *f=calloc(1,sizeof(*f));
  if(!f) { fail(m,"out of memory"); return NULL; }
  f->mount=m; f->mode=M_WR; f->spec=spec; f->contiguous=SWISSET('c');
  f->allocationHint=(size_t)estimate; return f;
}
size_t dos11WriteFile(void *file,void *buffer,size_t len) {
  struct dos11OpenFile *f=file;
  if(f->failed || len>f->mount->dos11data.volume->bytes-f->stagedBytes) {
    f->failed=1; fail(f->mount,"output exceeds volume capacity"); return 0;
  }
  if(f->stagedBytes+len>f->stagedCapacity) {
    size_t capacity=f->stagedBytes+len;
    void *p=realloc(f->staged,capacity);
    if(!p) { f->failed=1; fail(f->mount,"out of memory staging output"); return 0; }
    f->staged=p; f->stagedCapacity=capacity;
  }
  for(size_t i=0;i<len;i++) f->staged[f->stagedBytes+i]=((unsigned char *)buffer)[i]&(SWISSET('a')?0177:0377);
  f->stagedBytes+=len; return len;
}
void dos11AbortWrite(void *file) { ((struct dos11OpenFile *)file)->failed=1; }
int dos11PrepareCopy(void *source,void *destination) {
  struct dos11OpenFile *src=source,*dst=destination;
  if(src->mount->dos11data.profile!=dst->mount->dos11data.profile ||
     src->mount->dos11data.profile==DOS11_LEGACY || SWISSET('c') || SWISSET('a')) return 1;
  if(src->contiguous && dst->mount->dos11data.profile==DOS11_XXDP_RL02)
    return fail(dst->mount,"contiguous RL02 output is not qualified");
  dst->preserve=1; dst->contiguous=src->contiguous;
  dst->creation=src->creation; dst->nfb=src->nfb; dst->lup=src->lup;
  dst->length=src->length;
  dst->copyEmpty=src->last==0;
  for(unsigned i=0;i<le16toh(src->length);i++) if(src->chain[i]==le16toh(src->last)) dst->copyLastIndex=(uint16_t)i;
  src->streamBytes=(size_t)le16toh(src->length)*(src->mount->blocksz-(src->contiguous?0:2));
  return 1;
}
static int finishWrite(struct dos11OpenFile *f) {
  struct mountedFS *m=f->mount;
  size_t payload=m->blocksz-(f->contiguous?0:2), count;
  if(f->preserve) count=le16toh(f->length);
  else if(f->contiguous) {
    size_t n=f->stagedBytes>f->allocationHint?f->stagedBytes:f->allocationHint;
    count=(n+m->blocksz-1)/m->blocksz; if(!count) count=1;
  } else {
    count=f->stagedBytes/payload+1;
    if(m->dos11data.profile==DOS11_LEGACY && f->stagedBytes && !(f->stagedBytes%payload)) count--;
  }
  if(count>65535 || count>freeBlocks(m) || f->stagedBytes>count*payload)
    return fail(m,"no space for complete output allocation");
  if(f->contiguous && (m->dos11data.profile==DOS11_XXDP_RL02 ||
      (!f->stagedBytes && m->dos11data.profile==DOS11_XXDP_RK05)))
    return fail(m,"unsupported contiguous output");
  uint16_t *path=count?malloc(count*sizeof(*path)):NULL;
  if(count && !path) return fail(m,"out of memory");
  unsigned char *before=beginWrite(m);
  if(!before) { free(path); return 0; }
  unsigned dirBlock=0, dirWord=0;
  if(!findSlot(m,&f->spec,&dirBlock,&dirWord)) { free(path); return abandon(m,before,"output directory unavailable; disk unchanged"); }
  unsigned first=f->contiguous?allocContiguous(m,(unsigned)count):0;
  if(f->contiguous && count && !first) { free(path); return abandon(m,before,"insufficient contiguous space; disk unchanged"); }
  for(size_t i=0;i<count;i++) {
    path[i]=(uint16_t)(f->contiguous?first+(unsigned)i:allocOne(m));
    if(!path[i]) { free(path); return abandon(m,before,"no space for complete file; disk unchanged"); }
  }
  size_t used=0;
  for(size_t i=0;i<count;i++) {
    unsigned char *p=blockAt(m,path[i]);
    if(!f->contiguous) put16(p,i+1<count?path[i+1]:0);
    size_t n=f->stagedBytes-used; if(n>payload) n=payload;
    if(n) memcpy(p+(f->contiguous?0:2),f->staged+used,n);
    used+=n;
  }
  unsigned char *e=blockAt(m,dirBlock)+2*dirWord;
  memset(e,0,18); put16(e,f->spec.name[0]); put16(e+2,f->spec.name[1]); put16(e+4,f->spec.ext);
  struct tm tm; time_t now=time(NULL); localtime_r(&now,&tm); tm.tm_year-=28;
  unsigned date=(unsigned)((tm.tm_year-70)*1000+tm.tm_yday+1)&UFD_DATE;
  put16(e+6,f->preserve?le16toh(f->creation):date|(f->contiguous?UFD_TYPE:0));
  put16(e+10,count?path[0]:0); put16(e+12,(unsigned)count);
  unsigned last=0, ebp=0;
  if(f->preserve) {
    last=f->copyEmpty?0:path[f->copyLastIndex]; ebp=le16toh(f->nfb);
  } else if(fullPayload(m)) last=count?path[count-1]:0;
  else if(f->contiguous) {
    if(f->stagedBytes) { last=path[(f->stagedBytes-1)/payload]; ebp=(unsigned)((f->stagedBytes-1)%payload+1); }
  } else if(count) {
    last=path[count-1]; ebp=(unsigned)(f->stagedBytes-(count-1)*payload)+2;
  }
  put16(e+8,ebp); put16(e+14,last);
  put16(e+16,isXxdp(m)?0:(f->preserve?le16toh(f->lup)&~UFD_LOCK:0233));
  free(path);
  return commit(m,before);
}
static void dos11CloseFile(void *file) {
  struct dos11OpenFile *f=file;
  if(!f) return;
  if(f->mode==M_WR && !f->failed && !f->mount->ioerror) finishWrite(f);
  free(f->chain); free(f->staged); free(f);
}
static void dos11DeleteFile(void *file,char *UNUSED(name)) {
  struct dos11OpenFile *f=file;
  struct mountedFS *m=f->mount;
  unsigned char *before=beginWrite(m);
  if(before) {
    memset(blockAt(m,f->ufdblk)+2*f->ufdoffset,0,18);
    for(unsigned i=0;i<le16toh(f->length);i++) changeBit(m,f->chain[i],0);
    commit(m,before);
  }
  dos11CloseFile(f);
}

static void dos11Dir(struct mountedFS *m,uint8_t UNUSED(unit),char *name) {
  struct dos11FileSpec spec;
  struct dos11Volume *v=m->dos11data.volume;
  if(!dos11ParseFilespec(name,&spec,m->dos11data.user,m->dos11data.group,DOS11_M_NONAME)) { fail(m,"invalid directory specification"); return; }
  for(size_t d=0;d<v->dirCount;d++) {
    unsigned uic=v->dirs[d].uic; int header=0;
    if(!(spec.flags&DOS11_WC_GROUP) && spec.group!=(uic>>8)) continue;
    if(!(spec.flags&DOS11_WC_USER) && spec.user!=(uic&255)) continue;
    for(size_t i=0;i<v->entryCount;i++) {
      struct dos11Entry *e=&v->entries[i]; if(e->uic!=uic) continue;
      unsigned char *p=blockAt(m,e->block)+2*e->word;
      if(!(spec.flags&DOS11_WC_NAME) && (get16(p)!=spec.name[0] || get16(p+2)!=spec.name[1])) continue;
      if(!(spec.flags&DOS11_WC_EXT) && get16(p+4)!=spec.ext) continue;
      if(!header) { printf("%s:[%o,%o]\n\n",m->name,uic>>8,uic&255); header=1; }
      uint16_t entry[9]; memcpy(entry,p,18); dos11DisplayDir(entry,SWISSET('f'));
    }
  }
}
static void dos11Info(struct mountedFS *m,uint8_t UNUSED(unit),uint8_t UNUSED(present)) {
  struct dos11Volume *v=m->dos11data.volume;
  printf("Profile: %s (interpretation, not OS provenance)\nPhysical blocks: %u, Supported blocks: %u, Block bytes: %zu\n",
         profiles[m->dos11data.profile],v->physical,v->supported,m->blocksz);
  printf("MFD: %s, UFD blocks: %u, Map blocks: %u, Free blocks: %u\n",
         v->combined?"combined":"separate",v->ufdCount,v->mapCount,freeBlocks(m));
  printf("File Ext          Start Length Last EBP\n");
  for(size_t i=0;i<v->entryCount;i++) {
    unsigned char *p=blockAt(m,v->entries[i].block)+2*v->entries[i].word;
    uint16_t entry[9]; memcpy(entry,p,18); dos11DisplayDir(entry,1);
    printf("  %u %u %u %u%s\n",get16(p+10),get16(p+12),get16(p+14),get16(p+8),v->entries[i].valid?"":" INVALID ALLOCATION");
  }
}
static void dos11Set(struct mountedFS *m,uint8_t UNUSED(unit),uint8_t UNUSED(present)) {
  unsigned group,user; int end=0;
  if(args!=3 || sscanf(words[2],"[%o,%o]%n",&group,&user,&end)!=2 || words[2][end] || !group || !user || group>255 || user>255) { fail(m,"invalid UIC syntax"); return; }
  if(!strcmp(words[1],"ufd")) {
    if(isXxdp(m) || m->dos11data.volume->combined) { fail(m,"fixed XXDP UFD; creation is not supported"); return; }
    unsigned uic=(group<<8)|user;
    if(!directory(m,uic)) {
      unsigned char *before=beginWrite(m); if(!before) return;
      unsigned b=get16(blockAt(m,1)); int found=0;
      while(b && !found) {
        unsigned char *p=blockAt(m,b);
        for(unsigned w=1;w+4<=m->blocksz/2;w+=4) if(!get16(p+2*w)) {
          put16(p+2*w,uic); put16(p+2*(w+1),0); put16(p+2*(w+2),9); put16(p+2*(w+3),0); found=1; break;
        }
        if(!found) {
          unsigned next=get16(p);
          if(!next) { next=allocOne(m); if(!next) { abandon(m,before,"no space to extend MFD"); return; } put16(p,next); }
          b=next;
        }
      }
      if(!found) { abandon(m,before,"missing MFD"); return; }
      if(!commit(m,before)) return;
    }
  } else if(strcmp(words[1],"uic")) { fail(m,"unknown set command"); return; }
  m->dos11data.group=(uint8_t)group; m->dos11data.user=(uint8_t)user;
}

/* Preserve the existing synthetic RK05 formatter; named native profiles do
 * not add formatters. Production compatibility tests initialize in the guest. */
static size_t dos11Size(void) { return 4800u*512; }
static int dos11Newfs(struct mountedFS *m,size_t size) {
  if(size!=4800u*512 || m->blocksz!=512) return fail(m,"legacy newfs requires RK05 geometry");
  unsigned char buf[512]={0};
  put16(buf,2); put16(buf+2,1);
  for(unsigned i=0;i<5;i++) put16(buf+4+2*i,3+i);
  if(!FSioWriteBlock(m,1,buf)) return fail(m,"newfs write failed");
  memset(buf,0,sizeof(buf));
  if(!FSioWriteBlock(m,2,buf)) return fail(m,"newfs write failed");
  for(unsigned i=0;i<5;i++) {
    memset(buf,0,sizeof(buf)); put16(buf,i==4?0:4+i); put16(buf+2,i+1); put16(buf+4,60); put16(buf+6,3);
    if(i==0) put16(buf+8,0377);
    if(!FSioWriteBlock(m,3+i,buf)) return fail(m,"newfs write failed");
  }
  return fflush(m->container)==0 ? 1 : fail(m,"newfs flush failed");
}
struct FSdef dos11FS = {
  NULL,"dos11","dos11            PDP-11 DOS/BATCH-11 and named DOS/XXDP profiles\n",
  0,512,dos11Mount,dos11Umount,dos11Size,dos11Newfs,NULL,
  dos11Set,dos11Info,dos11Dir,dos11OpenFileR,dos11OpenFileW,dos11FileSize,
  dos11CloseFile,dos11ReadFile,dos11WriteFile,dos11DeleteFile,NULL,NULL,NULL,NULL
};
