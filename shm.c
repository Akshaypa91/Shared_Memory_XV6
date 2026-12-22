/*
shmget-> create / look up a segment
shmat-> map a segment into the callers address space
shmdt -> unmap it again
shmctl -> IPC_STAT / IPC_SET / IPC_RMID
shminfo -> enumerate segments (used by the "ipcs" command)

Physical pages of a segment are allocated once, at shmget() time, and are
shared by every process that attaches it.  Because those pages are mapped
into several page tables, they must NEVER be freed through freevm() /
deallocuvm(). Every path that destroys an address space (exit, exec, failed
fork) therefore calls shm_detach_all() first.
*/

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "memlayout.h"
#include "spinlock.h"
#include "x86.h"
#define XV6_KERNEL_SHM
#include "shm.h"
#include "proc.h"
#include "fcntl.h"

pte_t *walkpgdir(pde_t *pgdir, const void *va, int alloc);

static struct {
  struct spinlock lock;
  struct shm seg[SHM_MAX];
  int next_seq; //bumped on every create; makes shmids unique
} shmtab;

void shminit(void) {
  initlock(&shmtab.lock, "shm");
  memset(shmtab.seg, 0, sizeof(shmtab.seg));
  shmtab.next_seq = 0;
}

//Find a live segment by id
static struct shm* seg_by_id(int shmid) {
  //invalid
  if(shmid < 0) return 0;
  
  struct shm *s = &shmtab.seg[shmid % SHM_MAX];
  if(s->used && s->id == shmid){
    return s; //return live segment id
  }
  return 0; //if id is stale or invalid
}

//A segment may be freed only when nobody maps it AND nobody holds an open
//POSIX file descriptor for it.
static int seg_idle(struct shm *s) {
  return s->refcnt == 0 && s->fdref == 0;
}

//Free the physical pages and recycle the slot.
static void seg_destroy(struct shm *s) {
  for(uint i = 0; i < s->npages; i++){
    if(s->pages[i]) {
      kfree(s->pages[i]);
    }
  }
  memset(s, 0, sizeof(*s));
}

//Remove npages PTEs starting at va does NOT free physical pages
//Ye physical pages ko free nahi karta
static void unmap_pages(pde_t *pgdir, uint va, uint npages) {
  for(uint i = 0; i < npages; i++){
    //walkpgdir() corresponding page-table entry (PTE) ka pointer deta hai
    //last 0 means agar page-table structure missing ho, toh naya allocate mat karo
    pte_t *pte = walkpgdir(pgdir, (char*)(va + i*PGSIZE), 0); //4096 decimal = 0x1000 hexadecimal
    if(pte && (*pte & PTE_P)) { //PTE ka present bit set hai
      *pte = 0; //PTE clear karke mapping hata do
    }
  }
}

//Map every page of s at va.  On failure nothing stays mapped
//iska kaam segment ke saare physical pages ko process ke virtual address space mein map karna hai.
static int map_pages(pde_t *pgdir, uint va, struct shm *s, int perm) {
  for(uint i = 0; i < s->npages; i++){
    if(mappages(pgdir, (char*)(va + i*PGSIZE), PGSIZE, V2P(s->pages[i]), perm) < 0){ //perm-> mapping permissions
      //V2P(s->pages[i])-> kernel virtual pointer ko physical address mein convert karna
      //s->pages[i] har attaching process ke liye naya physical page nahi hai. Ye segment ke same shared physical page ko refer karta hai
      //if the mapping is failed-> so unmap allocated pages
      unmap_pages(pgdir, va, i);
      return -1; //for mapping is failure
    }
  }
  return 0; //if mapping is sucessful
}

//Is [va, va+npages*PGSIZE) completely unused in this address space?
//actual page table ke PTEs check karta hai
static int range_free(struct proc *p, uint va, uint npages) {
  if(va < SHM_BASE || va + npages*PGSIZE > SHM_TOP || va + npages*PGSIZE < va){
    return 0;
  }
  for(uint i = 0; i < npages; i++){
    pte_t *pte = walkpgdir(p->pgdir, (char*)(va + i*PGSIZE), 0); //pte pointer
    if(pte && (*pte & PTE_P)) {
      return 0;
    }
  }
  return 1;
}

struct range{
  uint start,end;
};

//calculate required pages from segment size
static uint map_pages_of(struct shm_mapping *m){
  return (m->size + PGSIZE - 1) / PGSIZE;
}

//Occupied ranges of p sorted by start address, ignoring record "skip"
//(-1 = ignore none). Returns how many ranges.
//process ki shared memory mappings collect karta hai aur unhe starting
//address ke order me sort karta hai
static int occupied(struct proc *p, int skip, struct range *r) {
  int i, j, n = 0;
  for(i = 0; i < SHM_MAX; i++){
    struct shm_mapping *m = &p->shm_maps[i];
    if(!m->used || i == skip) continue;
    struct range x = {m->addr, m->addr + map_pages_of(m) * PGSIZE};
    for(j = n; j > 0 && r[j-1].start > x.start; j--) {
      r[j] = r[j-1];
    }
    r[j] = x;
    n++;
  }
  return n;
}

//Walk the gaps of the window. Calls nothing; fills gap[] (start, end) and
//returns the number of gaps. gap[] needs SHM_MAX + 1 entries.
//occupied ranges ke beech ke free spaces calculate karta hai
static int gaps_of(struct proc *p, int skip, struct range *gap) {
  struct range r[SHM_MAX];
  int n = occupied(p, skip, r), i, g = 0;
  uint cur = SHM_BASE;
  for(i = 0; i < n; i++){
    if(r[i].start > cur){
      gap[g].start = cur;
      gap[g].end = r[i].start;
      g++;
    }
    if(r[i].end > cur) {
      cur = r[i].end;
    }
  }
  if(cur < SHM_TOP){
    gap[g].start = cur;
    gap[g].end = SHM_TOP;
    g++;
  }
  return g;
}


//Totals: free bytes, number of gaps, largest gap
//ye gaps_of() ka result use karke teen cheezein calculate karta hai
//total free bytes, total free gaps, largest free gap.Ye vslue shm_frag me use hoti hai
static void gap_stats(struct proc *p, uint *freeb, uint *ngaps, uint *largest) {
  struct range gap[SHM_MAX + 1];
  int g = gaps_of(p, -1, gap), i;
  *freeb = 0; *largest = 0; *ngaps = g;
  for(i = 0; i < g; i++){
    uint len = gap[i].end - gap[i].start;
    *freeb += len;
    if(len > *largest) *largest = len;
  }
}

//BEST-fit: the smallest gap that still holds npages (lowest address on a
//tie). The block goes to the bottom of that gap. Big gaps are kept whole,
//small gaps get used up first.  Returns 0 if nothing fits.
static uint find_va(struct proc *p, uint npages) {
  struct range gap[SHM_MAX + 1];
  int g = gaps_of(p, -1, gap), i, best = -1;
  uint need = npages * PGSIZE;

  for(i = 0; i < g; i++){
    uint len = gap[i].end - gap[i].start;
    if(len >= need && (best < 0 || len < gap[best].end - gap[best].start)) {
      best = i;
    }
  }

  if(best < 0) return 0;

  if(!range_free(p, gap[best].start, npages)) {
    panic("find_va: gap list and page table disagree");
  }
  return gap[best].start;
}

//LOWEST-fit for compaction: the first gap (lowest address) that holds
//npages, pretending record "skip" is not mapped.
static uint lowest_va(struct proc *p, int skip, uint npages) {
  struct range gap[SHM_MAX + 1];
  int g = gaps_of(p, skip, gap);

  for(int i = 0; i < g; i++) {
    if(gap[i].end - gap[i].start >= npages * PGSIZE) {
      return gap[i].start;
    }
  }
  return 0;
}


//Defragment the shared window of the calling process.
//compact == 0: only report.   compact != 0: slide every attach whose
//address the KERNEL chose down to the lowest free spot, then report.
//Attaches at an address the caller chose (shmat(id, addr, ...)) are never
//moved. Only the address of an attach changes: the physical pages and their
//contents stay. Returns the number of attaches moved, -1 on a bad argument.
int shm_defrag(int compact, struct shm_frag *out) {
  struct proc *p = myproc(); //current calling process structure
  int order[SHM_MAX]; //movable shared mem mappings ke indices store karta hai
  int n = 0; //movable mapping cnt
  int i, j;

  acquire(&shmtab.lock); //lock acquire
  memset(out, 0, sizeof(*out)); //output str ko zero initialize, isse purane ya garbage values result mein nahi aayengi
  //calc initial fragmentation statistics
  gap_stats(p, &out->free_bytes, &out->gaps_before, &out->largest_before);

  if(compact){
    //kernel-placed attaches, lowest address first
    for(i = 0; i < SHM_MAX; i++){
      //sort movable mappings
      if(!p->shm_maps[i].used || p->shm_maps[i].fixed) continue;

      //mapping indices ko ascending virtual-address order mein insert karta hai
      for(j = n; j > 0 && p->shm_maps[order[j-1]].addr > p->shm_maps[i].addr; j--) {
        order[j] = order[j-1];
      }
      order[j] = i;
      n++;
    }

    //find new address for each mapping
    for(j = 0; j < n; j++){
      struct shm_mapping *m = &p->shm_maps[order[j]]; //curr mapping record
      struct shm *s = seg_by_id(m->shmid); //us mapping ka shared mem seg find karta hai
      //if segment not found then kernal get fatal error
      if(s == 0) panic("shm_defrag: segment vanished");

      //find lower address for each mapping
      uint to = lowest_va(p, order[j], s->npages); //find lowest suitable address
      if(to == 0 || to >= m->addr) continue; //already as low as it can go

      //decide permissions
      int perm = m->rdonly ? PTE_U : (PTE_U | PTE_W);
      uint from = m->addr; //old va

      //remove old mapping
      unmap_pages(p->pgdir, from, s->npages); //remove va & pa ke beech ki mapping

      //Create mappping at new address
      if(map_pages(p->pgdir, to, s, perm) < 0){
        //could not allocate a page table page: put the attach back, old address pr
        if(map_pages(p->pgdir, from, s, perm) < 0) {
          panic("shm_defrag: cannot restore mapping");
        }
        continue;
      }
      m->addr = to; //update new va
      //Move records
      if(out->moved < SHM_FRAG_MAX){
        out->moves[out->moved].shmid = m->shmid;
        out->moves[out->moved].from = from;
        out->moves[out->moved].to = to;
      }
      out->moved++;
    }

    //agar kam se kam ek mapping move hui hai, toh lcr3() current process
    //ka page directory reload karta hai.
    //Isse stale TLB translations flush ho jaati hain, taaki CPU purane
    //virtual-to-physical address translations use na kare.
    if(out->moved) {
      lcr3(V2P(p->pgdir)); //flush stale tlb translations
    }
  }

  //calc after compaction gaps cnt and largest free gap 
  uint fb; //receive final free bytes
  gap_stats(p, &fb, &out->gaps_after, &out->largest_after);
  release(&shmtab.lock);
  return out->moved; //return successfull moves cnt
}

//shmget 1st system call
int shmget(int key, int size, int flags) {
  struct shm *s;
  int i;

  acquire(&shmtab.lock);

  // Look for an existing not-being-removed segment with this key.
  if(key != IPC_PRIVATE){
    for(i = 0; i < SHM_MAX; i++){
      s = &shmtab.seg[i];
      if(s->used && !s->marked_for_del && s->key == key){
        //Agar IPC_CREAT aur IPC_EXCL dono set hain,
        //aur segment pehle se exist karta hai, toh operation fail hota hai
        if((flags & IPC_CREAT) && (flags & IPC_EXCL)) {
          release(&shmtab.lock);
          return -1;
        }
        if(size > 0 && (uint)size > s->size) { //Agar caller existing segment se zyada size maangta hai, to fail
          release(&shmtab.lock);
          return -1;
        }
        int id = s->id; //Lock release karne se pehle ID copy kar li,
        //taaki baad mein lock ke bina table entry ko dobara access na karna pade
        release(&shmtab.lock);
        return id;
      }
    }
    //IPC_CREAT set nhi hai To function naya segment create nahi karega
    if(!(flags & IPC_CREAT)) {
      release(&shmtab.lock);
      return -1;
    }
  }

  //Create a new segment.
  if(size <= 0) {
    release(&shmtab.lock);
    return -1;
  }

  uint npages = ((uint)size + PGSIZE - 1) / PGSIZE;

  if(npages > SHM_MAX_PAGES){ //SHM_MAX_PAGES ki limit exceed 16*4=64KB 
    release(&shmtab.lock);
    return -1;  
  }

  //find free slot 
  for(i = 0; i < SHM_MAX; i++) {
    if(!shmtab.seg[i].used) {
      break;
    }
  }

  if(i == SHM_MAX) {
    release(&shmtab.lock);
    return -1;
  }

  s = &shmtab.seg[i]; //s ab selected slot ko point karta hai
  memset(s, 0, sizeof(*s)); //memset() us descriptor ko clean state mein initialize karta hai
  //allocate physica pages
  for(uint j = 0; j < npages; j++){
    s->pages[j] = kalloc(); //ek physical page allocate karta hai

    if(s->pages[j] == 0){
      for(uint k = 0; k < j; k++) {
        //allocation failure par pehle allocate hue pages free karta hai
        kfree(s->pages[k]);
      }
      memset(s, 0, sizeof(*s)); //har page ko zero se filled karta hai
      release(&shmtab.lock);
      return -1;
    }
    memset(s->pages[j], 0, PGSIZE); //new segments start zero-filled
  }

  s->used = 1;
  // id % SHM_MAX == slot, id / SHM_MAX == generation-> a recycled slot never
  //hands out the same shmid twice, so stale ids are detected
  s->id = i + SHM_MAX * (++shmtab.next_seq); //unique segment identifier
  s->key = key; //segment key
  s->size = size; //requested size bytes
  s->npages = npages; //allocated physical pages cnt
  s->mode = flags & SHM_MODE_MASK; //permission bits
  s->cpid = myproc() ? myproc()->pid : 0; //creator process PID, agar current process available hai
  s->ctime = ticks; //creation time represented by kernel ticks
  //Kernel ticks-> kernel ke start hone ke baad se count hue timer interrupts/ticks
  //Why we need kernal ticks-> for time trak 
  {
    int id = s->id;
    release(&shmtab.lock);
    return id;
  }
}

char* shmat(int shmid, void *shmaddr, int shmflg) {
  struct proc *p = myproc(); //current running process ka struct proc pointer deta hai
  //Ye zaroori hai kyunki har process ka apna page directory aur virtual address space hota hai,
  //Shared physical pages ko isi process ke page table mein map karna hai.
  struct shm *s; //baad mein shmid se mila shared-memory segment store hoga
  struct shm_mapping *m = 0; //current process ke mapping records me available slot ko point karega
  uint va; //shared memory ka starting virtual address
  int i; //slot/page index
  int perm; //page table permissions

  //check segment is valid or not
  acquire(&shmtab.lock); //aquire lock
  //if segment is not valid return char, and then release lock
  if((s = seg_by_id(shmid)) == 0) {
    release(&shmtab.lock);
    return (char*)-1;
  }

  //a POSIX object that was never ftruncate()d has no pages to map
  if(s->npages == 0) {
    release(&shmtab.lock);
    return (char*)-1;
  }

  //find free slot in process mapping table
  for(i = 0; i < SHM_MAX; i++) {
    if(!p->shm_maps[i].used){
      m = &p->shm_maps[i]; //m ko us free slot ka address milta hai jaha attachment ki details store hongi
      break;
    }
  } 
  
  //if the slots is occupied then function fail hoga
  if(m == 0) { //too many attaches
    release(&shmtab.lock);
    return (char*)-1;  
  }

  //set page permission
  if(shmflg & SHM_RDONLY) { //read permission
    perm = PTE_U; //user process access kr sakte ho
  }
  else { //read write permission
    perm = PTE_U | PTE_W; //PTE_W-> write kr sakte ho
  }

  if(shmaddr == 0){ //shmaddr=0 hai to caller ne prefered address specify nhi kiya
    //The kernel chooses the address.
    //search enough consecutive free pages range,
    //if find_va failed then return 0 and attachment fail hota hai
    if((va = find_va(p, s->npages)) == 0) {
        release(&shmtab.lock);
        return (char*)-1;
    }
  }
  else { //caller ne address diya hai
    va = (uint)shmaddr; //pointer to integer form me store kiya
    if(shmflg & SHM_RND) { //SHM_RND set hai to page boundry tak round down karo
      va = PGROUNDDOWN(va);
    }
    //adress page not aligned or required virtual address range not free
    if(va % PGSIZE != 0 || !range_free(p, va, s->npages)){
      release(&shmtab.lock);
      return (char*)-1;
    }
  }

  //mapping
  //map_pages() segment ke existing physical pages ko calling process ke
  //page directory p->pgdir mein map karta hai.
  if(map_pages(p->pgdir, va, s, perm) < 0) {
    //Agar mapping fail ho, toh helper pehle se mapped pages ki mappings
    //rollback karta hai. shmat() phir fail path par jaata hai.
    release(&shmtab.lock);
    return (char*)-1;
  }

  //Mapping successful hone ke baad attachment record save hota hai
  m->used = 1; //slot occupied
  m->shmid = shmid; //which segment attached
  m->addr = va; //mapping starting va
  m->size = s->size; //segment size
  m->rdonly = (shmflg & SHM_RDONLY) ? 1 : 0; //check attachment is read only or not?
  m->fixed = (shmaddr != 0); //caller chose the address -> defrag must not move it
  
  //update reference count and then return address
  s->refcnt++; //seg active attachment cnt
  s->lpid  = p->pid; //latest attaching process PID
  s->atime = ticks; //last attachement time, kernal ticks
  release(&shmtab.lock); //lock release
  return (char*)va; //return region starting address to caller
}

int shmdt(void *shmaddr) {
  struct proc *p = myproc(); //current process
  struct shm_mapping *m = 0; //processs ke mapping table me matching attachment ka pointer
  struct shm *s; //attached shared memory segment ka pointer
  int i;

  acquire(&shmtab.lock); //ek time par sirf ek process us table ko safely modify kar sake
  //find attchment in mappign table
  for(i = 0; i < SHM_MAX; i++) {
  //check attchement is active and match address
    if(p->shm_maps[i].used && p->shm_maps[i].addr == (uint)shmaddr){
      m = &p->shm_maps[i];
      break;
    }
  }
  
  //if not get any matching attchment
  if(m == 0){
    release(&shmtab.lock);
    return -1; //not the start of an attach
  }

  //
  s = seg_by_id(m->shmid);//Mapping record me stored shmid se segment find hota hai
  //Agar segment nahi milta, to implementation panic() karti hai
  //kyunki mapping record aur segment table ke beech inconsistency hai.
  if(s == 0) {
    panic("shmdt: attached segment vanished");
  }

  //ye current process ke page table se shared-memory mappings remove karta hai
  //physical pages ko directly free nahi karta.
  unmap_pages(p->pgdir, m->addr, s->npages);
  //sirf page-table entry clear karne ke baad CPU ke TLB mein purani
  //translation cached reh sakti hai. lcr3() page-directory base register 
  //ko reload karta hai aur is xv6 setup mein stale TLB translations flush
  //karne mein madad karta hai.
  lcr3(V2P(p->pgdir)); //flush stale TLB entries
  m->used = 0; //mark mapping record as a free

  //reference cnt decrement and delection
  s->refcnt--;
  s->lpid = p->pid;
  s->dtime = ticks;
  //when refcnt is zero and mark for delection 
  if(seg_idle(s) && s->marked_for_del) {
     seg_destroy(s); //physical pages free karta hai aur segment descriptor reset karta hai
  }

  release(&shmtab.lock); //lock release
  return 0; //successful detach
}

int shmctl(int shmid, int cmd, struct shmid_ds *buf) {
  struct shm *s; //internal kernel segment pointer
  int r = 0; //operation result, initially zero->success

  //lock acquire and find segment if fail then rrturn -1
  acquire(&shmtab.lock);
  if((s = seg_by_id(shmid)) == 0){
    release(&shmtab.lock);
    return -1;
  }

  switch(cmd) {
    //read segment info
    //kernel ke internal segment metadata ko buf structure me copy karna
    case IPC_STAT:
      if(buf == 0){ //destination pointer not valid
        r = -1; //mark as a failed
        break;
      }
      buf->shm_perm.key = s->key;
      buf->shm_perm.mode = s->mode | (s->marked_for_del ? SHM_DEST : 0);
      buf->shm_segsz = s->size;
      buf->shm_npages = s->npages;
      buf->shm_cpid = s->cpid;
      buf->shm_lpid = s->lpid;
      buf->shm_nattch = s->refcnt;
      buf->shm_atime = s->atime;
      buf->shm_dtime = s->dtime;
      buf->shm_ctime = s->ctime;
      break;

    //permission bits change karna
    case IPC_SET:
      if(buf == 0){
        r = -1;
        break;
      }
      s->mode = buf->shm_perm.mode & SHM_MODE_MASK; //bitwise AND se sirf allowed permission bits retain hote hain. isse unrelated flag bits accidentally mode mein store nahi hote.
      s->ctime = ticks; //metadata update time record
      break;

    //mark segment for deletion
    case IPC_RMID:
      //Hide key immediately.
      //free pages after last process detaches.
      s->marked_for_del = 1;
      s->ctime = ticks;
      if(seg_idle(s)){ //if not active any process you can free phycal pages
        seg_destroy(s);
      }
      break;

    default:
      r = -1;
      break;
  }
  release(&shmtab.lock);
  return r;
}

//Report table slot "slot" for "ipcs". Returns the shmid, -1 if the slot is
//empty, -2 if "slot" is out of range.
int shminfo(int slot, struct shmid_ds *buf) {
  //slot-> shared memory table index
  struct shm *s; //selected table entry pointer
  int id; //temporarily store segment ID

  //check slot range
  if(slot < 0 || slot >= SHM_MAX) {
    return -2; // -2 mean slot out of range
  }

  //check slot is occupied or not
  acquire(&shmtab.lock);
  //lock ko shmctl() call karne se pehle release kyun karte hain?
  //agar shminfo() wahi lock hold karke shmctl() call kare
  //to same CPU spinlock dobara acquire karne ki koshish karega
  //shmctl() khud shmtab.lock acquire karta hai
  s = &shmtab.seg[slot]; //requested slot ka pointer
  if(s->used == 0){ //slot empty
    release(&shmtab.lock);
    return -1;
  }

  id = s->id; //copy segment ID from slot
  release(&shmtab.lock);
  if(shmctl(id, IPC_STAT, buf) < 0) { //fill metadata un buf
    return -1; //failed
  }
  return id; //if success then return segment ID
}

//fork()-> child gets same attaches at the same addresses
//child process shared memory inherit karta hai
int shm_fork(struct proc *parent, struct proc *child){
  int i;

  acquire(&shmtab.lock);
  for(i = 0; i < SHM_MAX; i++){
    struct shm_mapping *pm = &parent->shm_maps[i];

    if(!pm->used) continue; //if parent slot not active

    struct shm *s = seg_by_id(pm->shmid);
    if(s == 0) {
      panic("shm_fork: segment vanished");
    }

    int perm;
    if(pm->rdonly == 1){
      perm = PTE_U;
    }
    else {
      perm = PTE_U | PTE_W;
    }
    
    //child ke page table mein map karna
    if(map_pages(child->pgdir, pm->addr, s, perm) < 0){
      release(&shmtab.lock);
      return -1; //caller runs shm_detach_all(child) to undo the rest
    }
    child->shm_maps[i] = *pm; //copy mapping record
    s->refcnt++;
  }
  release(&shmtab.lock);
  return 0;
}

//detach everything "p" has attached, in page table "pgdir". Called from
//exit(), exec() and a failed fork() just before the address space is freed.
void shm_detach_all(struct proc *p, pde_t *pgdir) {
  // p-> jis process ke attachment records clean karne hain
  //pgdir-> jis page directory se shared-memory mappings remove karni hain

  //IMP-> ithe pgdir parameter vegla pass kela ahe. function pratyek p->pgdir
  // use nahi karat, but kahi cases madhe jya page table la clean karaych
  //ahe, te process chya current pgdir pasun vegla asu shakto.

  int i;
  acquire(&shmtab.lock);
  for(i = 0; i < SHM_MAX; i++){
    struct shm_mapping *m = &p->shm_maps[i]; //current slot ko point karta hai.

    if(m->used == 0) continue;

    //find segment
    struct shm *s = seg_by_id(m->shmid);
    if(s == 0) { //if segment not found then kernal panic
      panic("shm_detach_all: segment vanished");
    }
    
    //clean mapping and ref count
    //remove shared memory mapping from specified pagre directory
    unmap_pages(pgdir, m->addr, s->npages);
    m->used = 0; //process attachment record free
    s->refcnt--; //active attachments cnt decrement
    s->lpid = p->pid; //last detaching process PID
    s->dtime = ticks; //detach time

    //agar koi attachment nahi bacha aur segment deletion ke liye mark hua
    //hai, tab seg_destroy() physical pages free karta hai
    if(seg_idle(s) && s->marked_for_del) {
      seg_destroy(s);
    }
  }
  release(&shmtab.lock); //release shmtab lock
}


//exec() ke case me old page directory ko clean karna hota hai, new ko nahi.


// POSIX shared memory
//A POSIX object is a normal struct shm that also has a name, starts with
//size 0, and is referenced by open file descriptors (fdref) as well as by
//attaches (refcnt).

//Portable POSIX names: "/" followed by 1..SHM_NAME_MAX-2 characters, no
//further "/".
//check posix style names validation
//valid return 1 and for invalid return 0
static int name_ok(const char *name) {
  int n = 0;
  if(name[0] != '/') { //start me slash hona compusolry hai
    return 0;
  }
  
  for(n = 1; name[n]; n++) {
    if(name[n] == '/') return 0; //terminate loop
    if(n >= SHM_NAME_MAX - 1) { ////maximum 31 char name allowed
      return 0;
    }
  }
  return n >= 2; //slash ke bad ik character hona compulsory hai
}

//Open or create the object called "name" Returns its shmid and takes one
//descriptor reference (fdref), or returns -1.
//name validate, existing obj search karta hai, O_CREAT | O_EXCL ke sath
//existing name ho to fail karta hai, missing obj and O_CREAT absent ho to fail,
//if free slot found then new object create karta, increment fdref  and
//return object id
int shm_open_obj(char *name, int oflag, int mode) {
  struct shm *s; //points to shared mem table ke ik object
  int i; //table idx
  int id;//object id

  if(!name_ok(name)) return -1;

  acquire(&shmtab.lock);
  //check pure shared mem table ka each slot 
  for(i = 0; i < SHM_MAX; i++){
    s = &shmtab.seg[i];
    //check existing object tab match
    if(s->used && !s->marked_for_del && s->name[0] && strncmp(s->name, name, SHM_NAME_MAX) == 0){
      //check O_CREAT | O_EXCL specific flag set hai ya nahi
      //object already exist karta hai to -1
      if((oflag & O_CREAT) && (oflag & O_EXCL)){
        release(&shmtab.lock);
        return -1; //exists, caller demanded a new one
      }
      s->fdref++; //object open file descriptor
      id = s->id; //copy obj id
      release(&shmtab.lock);
      return id;//retunrn obj id
      //imp--> existing object open karne par naya shared-memory object
      //create nahi hota vahi object dobara reference hota hai.
    }
  }

  //if object not found and )_CREaT bhi nhi hai
  if(!(oflag & O_CREAT)){
    release(&shmtab.lock);
    return -1; // missing and not asked to create
  }

  //find free slot
  for(i = 0; i < SHM_MAX; i++) {
    if(!shmtab.seg[i].used) break;
  }
  //no free slot found
  if(i == SHM_MAX){
    release(&shmtab.lock);
    return -1;//table full
  }

  //initialize new object
  s = &shmtab.seg[i]; //s points to free slot
  memset(s, 0, sizeof(*s));
  s->used = 1;
  s->id = i + SHM_MAX * (++shmtab.next_seq); //generate new id
  s->key = IPC_PRIVATE;// never found by shmget(key)
  s->size = 0;
  s->npages = 0;
  s->mode = mode & SHM_MODE_MASK; //permission bits ko allowed mask se filter karta
  s->cpid = myproc() ? myproc()->pid : 0; //curr process available hai to uska PID creator PID ke roop me store hota hai
  s->ctime = ticks;
  s->fdref = 1; //initial open descriptor
  safestrcpy(s->name, name, SHM_NAME_MAX); //obj name ko bounded buffer mein copy karta
  id = s->id;
  release(&shmtab.lock);
  return id;
}

//A descriptor for object "shmid" has been closed (last reference to its
//struct file). Free the object if it was unlinked/removed and nothing else
//uses it
//close descriptor
void shm_close_obj(int shmid) {
  struct shm *s;

  acquire(&shmtab.lock);
  s = seg_by_id(shmid); //find shared mem table segment from object id
  if(s == 0) {///if not found
    panic("shm_close_obj: object vanished");
  }
  s->fdref--; //decrease open descriptor ref cnt
  //destroy when refcnt = 0, fdref = 0, marked_for_del = 1
  if(seg_idle(s) && s->marked_for_del) {
    seg_destroy(s);
  }
  release(&shmtab.lock);
}

//ftruncate on a shared-memory descriptor: make the object exactly len bytes
//Growing allocates zero filled pages, shrinking frees the pages above len.
//Refused (-1) when len is -ve or above SHM_MAX_PAGES pages, or when the
//size would change while the object is attached somewhere.
//(an existing mapping always covers the whole object).
int shm_truncate(int shmid, int len) {
  struct shm *s;
  uint newpages, i, j;

  //fail when -ve size and max capacity reach
  if(len < 0 || (uint)len > SHM_MAX_PAGES * PGSIZE) {
    return -1;
  }

  //calc required pages
  newpages = ((uint)len + PGSIZE - 1) / PGSIZE;

  //find segment
  acquire(&shmtab.lock);
  if((s = seg_by_id(shmid)) == 0){ //obj not found
    release(&shmtab.lock);
    return -1;
  }

  /* Agar object currently kisi process mein attached hai aur page count
  change hone wali hai, toh resize reject hota hai.
  Kyun? existing virtual-memory mapping purane size ke according bani hai.
  page count badalne ya ghatane se active mappings inconsistent ho sakti hain.
  Note-> Ye check page count compare karta hai, exact byte size nahi. Agar
  requested length same page count mein hai, toh logical size change allowed
  hai.*/
  //attached object ka size change rokna
  if(newpages != s->npages && s->refcnt > 0){
    release(&shmtab.lock);
    return -1;// would invalidate live mappings
  }

  //agar extra pages chahiye, toh loop old page count se new page count
  //tak chalta hai. Har iteration mein kalloc() ek physical page allocate
  //karta hai
  if(newpages > s->npages){
    for(i = s->npages; i < newpages; i++){
      s->pages[i] = kalloc();
      //if kalloc failed
      if(s->pages[i] == 0){
        for(j = s->npages; j < i; j++){//roll back: all or nothing
          kfree(s->pages[j]);
          s->pages[j] = 0;
        }
        release(&shmtab.lock);
        return -1;
      }
      memset(s->pages[i], 0, PGSIZE);
    }
  }
  //object shrink
  else {
    //if requested page cnt kam hai
    //agar newpages curr pages se kam hain to extra pages free kiye jate hai
    for(i = newpages; i < s->npages; i++){
      kfree(s->pages[i]);
      s->pages[i] = 0;
    }
  }
  //if operation is successfull then update metadata
  s->npages = newpages;
  s->size = len;
  s->ctime = ticks;
  release(&shmtab.lock);
  return 0;
}

//Size in bytes of the object behind a descriptor (used by fstat).
int shm_obj_size(int shmid) {
  struct shm *s;
  int size;

  acquire(&shmtab.lock);
  //obj is missing
  if((s = seg_by_id(shmid)) == 0){
    release(&shmtab.lock);
    return -1;
  }
  //object found 
  size = s->size;
  release(&shmtab.lock);
  return size;
}