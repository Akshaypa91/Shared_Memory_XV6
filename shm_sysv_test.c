// system_v memory and defragmentation test cases
//test check() through pass/fail print

#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

#define PAGE 4096

// Test result print-> condition true or false check
void check(char *name, int ok) {
  if(ok) {
     printf(1, "%s pass\n", name);
  }
  else {
    printf(1, "%s fail\n", name);
  }
}

// Test shmget(): segment creation, key lookup, flags and size validation
void test_shmget(void) {
  int id, id2;
  struct shmid_ds ds;//segment ki metadata store karne ke liye

  //IPC_CREAT ke saath nayi key par segment create hona chahiye
  id = shmget(1001, PAGE, IPC_CREAT | 0666);
  check("shmget.newkey.creat", id >= 0);
  shmctl(id, IPC_RMID, 0);//test ke baad segment remove karo

  //key exist nahi karti and IPC_CREAT bhi nahi hai isliye fail expected
  id = shmget(1002, PAGE, 0666);
  check("shmget.missingkey.nocreat", id < 0);

  // IPC_PRIVATE se naya private segment request hota hai
  id = shmget(IPC_PRIVATE, PAGE, 0666);
  check("shmget.private.creat", id >= 0);
  shmctl(id, IPC_RMID, 0);

  //nayi key ke saath IPC_CREAT | IPC_EXCL successful
  id = shmget(1003, PAGE, IPC_CREAT | IPC_EXCL | 0666);
  check("shmget.excl.newkey", id >= 0);

  //same key pe IPC_EXCL ke sath dobara create karna fail hona chahiye
  id2 = shmget(1003, PAGE, IPC_CREAT | IPC_EXCL | 0666);
  check("shmget.excl.existingkey", id2 < 0);
  shmctl(id, IPC_RMID, 0);

  //zero size segment invalid mana gaya hai
  id = shmget(1004, 0, IPC_CREAT | 0666);
  check("shmget.size.zero", id < 0);

  //maximum allowed capacity se bada segment reject hona chahiye
  id = shmget(1005, SHM_MAX_PAGES * PAGE + 1, IPC_CREAT | 0666);
  check("shmget.size.toobig", id < 0);

  //100 bytes request karne par bhi kam se kam ek full page allocate hota hai
  id = shmget(1006, 100, IPC_CREAT | 0666);
  shmctl(id, IPC_STAT, &ds); //IPC_STAT metadata ko ds mein fill karta hai
  check("shmget.size.roundedtopage", ds.shm_npages == 1);
  shmctl(id, IPC_RMID, 0);

  //existing key and same size mangne par same segment ID milni chahiye
  id = shmget(1007, PAGE, IPC_CREAT | 0666);
  id2 = shmget(1007, PAGE, 0);
  check("shmget.existingkey.samesize", id2 == id);

  //existing segment 1 page ka hai
  //2 pages mangna fail hona chahiye
  id2 = shmget(1007, 2 * PAGE, 0);
  check("shmget.existingkey.biggersize", id2 < 0);
  shmctl(id, IPC_RMID, 0);
}

//Test shmat(): segment attach and fixed address and shared data
void test_shmat(void) {
  int id, id2;
  char *p, *q; //Shared memory ke mapped virtual addresses

  id = shmget(IPC_PRIVATE, PAGE, 0666);

  //address 0 dene par kernel suitable address choose karta hai
  p = shmat(id, 0, 0);
  check("shmat.default.ok", p != (char*)-1);
  shmdt(p);  // Mapping detach karo.

  //invalid segment ID se attach fail
  p = shmat(-5, 0, 0);
  check("shmat.badid", p == (char*)-1);

  //segment ko remove mark karne ke baad usse attach karna fail expected
  id2 = shmget(IPC_PRIVATE, PAGE, 0666);
  shmctl(id2, IPC_RMID, 0);

  p = shmat(id2, 0, 0);
  check("shmat.removedid", p == (char*)-1);

  // Specific page aligned virtual address par mapping request karo
  p = shmat(id, (void*)0x71000000, 0);
  check("shmat.fixedaddr.ok", p == (char*)0x71000000);

  //wahi address already occupied hai isliye second mapping fail honi chahiye
  q = shmat(id, (void*)0x71000000, 0);
  check("shmat.fixedaddr.inuse", q == (char*)-1);
  shmdt(p);

  //address page aligned nahi hai
  //mapping reject honi chahiye
  p = shmat(id, (void*)0x71000010, 0);
  check("shmat.fixedaddr.unaligned", p == (char*)-1);

  //ye address is implementation ke shared memory mapping window ke bahar hai
  p = shmat(id, (void*)0x1000, 0);
  check("shmat.fixedaddr.outsidewindow", p == (char*)-1);

  // same segment ko do bar attach karke sharing verify karo
  p = shmat(id, 0, 0);
  q = shmat(id, 0, 0);

  strcpy(p, "hello");  //p ke through shared memory mein data likho
  //q ke through wahi data read hona chahiye
  check("shmat.twice.sharedmemory", strcmp(q, "hello") == 0);

  shmdt(p);
  shmdt(q);

  //SHM_RDONLY read only mapping request karta hai
  //existing data read ho sakta hai
  p = shmat(id, 0, SHM_RDONLY);
  check("shmat.rdonly.canreaddata", p != (char*)-1 && strcmp(p, "hello") == 0);
  shmdt(p);

  shmctl(id, IPC_RMID, 0); //Segment cleanup
}

// Test shmdt(): valid mapping detach and invalid detach reject tests
void test_shmdt(void) {
  int id;
  char *p;

  id = shmget(IPC_PRIVATE, PAGE, 0666);
  p = shmat(id, 0, 0);

  //Attached mapping ko detach karna successful
  check("shmdt.attached.ok", shmdt(p) == 0);

  //same mapping dobara detach karna fail
  check("shmdt.twice", shmdt(p) < 0);

  //jo address attached nahi hai, usse detach karna fail
  check("shmdt.notattached", shmdt((void*)0x75000000) < 0);

  shmctl(id, IPC_RMID, 0);

  //Removal request ke baad bhi existing attachment detach ho sakta hai
  id = shmget(IPC_PRIVATE, PAGE, 0666);
  p = shmat(id, 0, 0);

  shmctl(id, IPC_RMID, 0);
  check("shmdt.afterrmid", shmdt(p) == 0);
}

// Test shmctl(): metadata, attachment count, permissions and removal lifecycle.
void test_shmctl(void) {
  int id, id2;
  char *p, *q;
  struct shmid_ds ds;

  //Invalid ID on IPC_STAT fail
  check("shmctl.badid", shmctl(999999, IPC_STAT, &ds) < 0);

  // PAGE+1 bytes ke liye 2 pages chahiye
  id = shmget(IPC_PRIVATE, PAGE+1, 0640);
  check("shmctl.stat.ok", shmctl(id, IPC_STAT, &ds) == 0);
  check("shmctl.stat.size", ds.shm_segsz == PAGE+1 && ds.shm_npages == 2);

  //reject unknown command
  check("shmctl.badcommand", shmctl(id, 99, &ds) < 0);

  //same segment ko do baar attach karo
  p = shmat(id, 0, 0);
  q = shmat(id, 0, 0);

  shmctl(id, IPC_STAT, &ds);
  //dono attachments count mein reflect hone chahiye
  check("shmctl.stat.nattch", ds.shm_nattch == 2);

  //IPC_SET ke through requested permission mode update karo
  ds.shm_perm.mode = 0600;
  check("shmctl.set.ok", shmctl(id, IPC_SET, &ds) == 0);

  //metadata dobara read karke updated mode verify karo
  shmctl(id, IPC_STAT, &ds);
  check("shmctl.set.modechanged", (ds.shm_perm.mode & SHM_MODE_MASK) == 0600);

  p[0] = 'x';//Mapping abhi usable hai

  // Attached segment ko removal ke liye mark karo
  check("shmctl.rmid.whileattached", shmctl(id, IPC_RMID, 0) == 0);

  shmctl(id, IPC_STAT, &ds);
  // SHM_DEST flag indicate karta hai ki segment removal ke liye marked hai
  check("shmctl.rmid.destflag", (ds.shm_perm.mode & SHM_DEST) != 0);

  //removal mark hone ke bad existing mapping ka data abhi accessible hona chahiye
  check("shmctl.rmid.memorystillworks", p[0] == 'x');

  shmdt(p);
  shmdt(q);

  //Last attachment detach hone ke bad removed segment ka ID invalid hona chahiye
  check("shmctl.rmid.iddeadafterlastdetach", shmctl(id, IPC_STAT, &ds) < 0);

  //removed key ko dobara use karke new segment create karna
  id = shmget(2001, PAGE, IPC_CREAT | 0666);
  shmctl(id, IPC_RMID, 0);

  id2 = shmget(2001, PAGE, IPC_CREAT | IPC_EXCL | 0666);
  check("shmctl.rmid.keyreusable", id2 >= 0 && id2 != id);
  shmctl(id2, IPC_RMID, 0);
}

//Test fork(): parentc hild shared data and child exit pr attachment cleanup
void test_fork(void) {
  int id;
  char *p;
  struct shmid_ds ds;

  id = shmget(IPC_PRIVATE, PAGE, 0666);
  p = shmat(id, 0, 0);
  strcpy(p, "parent");//Parent shared segment mein initial data likhta hai

  if(fork() == 0){
    //child inherited shared mapping ke through same memory modify karta hai
    strcpy(p, "child");
    exit();
  }

  wait();//wait for child finish
  //parent ko child ka updated data dikhna chahiye
  check("fork.attach.sharedwithchild", strcmp(p, "child") == 0);

  shmdt(p);
  shmctl(id, IPC_RMID, 0);

  //naya segment-> child attach and then exit
  id = shmget(IPC_PRIVATE, PAGE, 0666);

  if(fork() == 0){
    shmat(id, 0, 0);
    exit();
  }

  wait();
  shmctl(id, IPC_STAT, &ds);

  // Expected behavior: child exit par uski attachment release ho jaye
  check("exit.attached.attachreleased", ds.shm_nattch == 0);
  shmctl(id, IPC_RMID, 0);
}

//Test defragmentation: report gaps, compact mappings and data preserve
void test_defrag(void) {
  struct shm_frag f; //Defrag result-> moved mappings and gaps ki information.
  int a, b, c;
  char *pa, *pb, *pc;

  //teen adjacent one page segments create & attach karo
  // b detach karne se a and c ke beech gap banega
  a = shmget(IPC_PRIVATE, PAGE, 0666);
  b = shmget(IPC_PRIVATE, PAGE, 0666);
  c = shmget(IPC_PRIVATE, PAGE, 0666);

  pa = shmat(a, 0, 0);
  pb = shmat(b, 0, 0);
  pc = shmat(c, 0, 0);

  strcpy(pc, "hello");//move ke baad data survive karta hai ya nahi ye test hoga
  shmdt(pb);//b ki mapping hata kar gap create karo.

  // Mode 0-> report only behavior expected
  //mappings move nahi honi chahiye
  shmdefrag(0, &f);
  check("defrag.report.nothingmoves", f.moved == 0 && f.gaps_before == 2);

  // Mode 1-> defragment/compact karne ki request
  shmdefrag(1, &f);
  check("defrag.compact.onemoved", f.moved == 1);

  //c mapping ka old address pc and expected new address pb hai
  check("defrag.compact.movedintohole", f.moves[0].from == (uint)pc &&
  f.moves[0].to == (uint)pb);

  //compaction ke bad expected hai ki ek gap bache
  check("defrag.compact.onegapleft", f.gaps_after == 1);

  //mapping move hone ke baad bhi destination par "hello" rehna chahiye
  check("defrag.compact.datasurvives", strcmp((char*)f.moves[0].to, "hello") == 0);

  //Dobara compact karne par agar layout already compact hai,
  //koi move nahi hona chahiye
  shmdefrag(1, &f);
  check("defrag.compact.alreadycompact", f.moved == 0);

  shmdt(pa);
  shmdt((char*)pb); //Moved mapping ke expected destination address ko detach karo

  shmctl(a, IPC_RMID, 0);
  shmctl(b, IPC_RMID, 0);
  shmctl(c,IPC_RMID, 0);

  //best fit test-> 3-page and 1-page ke gaps mein se 1-page segment ko
  //smaller gap milna chahiye
  {
    //Local scope-> is test ke variables sirf is block ke andar use honge
    int p1, h1, p2, h2, p3, n;
    char *q1, *x1, *q2, *x2, *q3, *qn;

    //expected layout-> 1-page, 3-page, 1-page, 1-page, 1-page.
    p1 = shmget(IPC_PRIVATE, PAGE, 0666);
    h1 = shmget(IPC_PRIVATE, 3 * PAGE, 0666);
    p2 = shmget(IPC_PRIVATE, PAGE, 0666);
    h2 = shmget(IPC_PRIVATE, PAGE, 0666);
    p3 = shmget(IPC_PRIVATE, PAGE, 0666);

    q1 = shmat(p1,0,0);
    x1 = shmat(h1, 0, 0);
    q2 = shmat(p2, 0, 0);
    x2 = shmat(h2, 0, 0);
    q3 = shmat(p3, 0, 0);

    shmdt(x1);//3-page ka free gap.
    shmdt(x2); //1-page ka free gap.

    //yaya 1-page segment attach karo
    //best fit ko 1-page gap choose karna chahiye
    n = shmget(IPC_PRIVATE, PAGE, 0666);
    qn = shmat(n, 0, 0);

    //expected small gap ka address q1 se 5 pages aage hai.
    check("defrag.bestfit.usessmallhole", (uint)qn == (uint)q1 + 5 * PAGE);

    //sari active mappings detach karo
    shmdt(qn);
    shmdt(q1);
    shmdt(q2);
    shmdt(q3);

    //Test ke saare segments remove karo
    shmctl(n, IPC_RMID, 0);
    shmctl(p1, IPC_RMID, 0);
    shmctl(h1, IPC_RMID, 0);
    shmctl(p2, IPC_RMID, 0);
    shmctl(h2, IPC_RMID, 0);
    shmctl(p3, IPC_RMID, 0);
  }

  //fixed address mapping ko defragmentation ke dandan move nahi hona chahiye
  a = shmget(IPC_PRIVATE, PAGE, 0666);
  b = shmget(IPC_PRIVATE, PAGE, 0666);

  pa = shmat(a, 0, 0);
  pb = shmat(b, (void*)0x71000000, 0); //Fixed virtual address

  shmdt(pa);//Ek gap create karo
  shmdefrag(1, &f);// Compaction request karo

  check("defrag.fixedaddr.notmoved", f.moved == 0 && pb == (char*)0x71000000);

  shmdt(pb);
  shmctl(a, IPC_RMID, 0);
  shmctl(b, IPC_RMID, 0);

  // Null result buffer invalid argument hai
  //function ko failure return karna chahiye
  check("defrag.nullbuffer", shmdefrag(1, 0) < 0);
}

int main(void){
  test_shmget();
  test_shmat();
  test_shmdt();
  test_shmctl();
  test_fork();
  test_defrag();

  exit();//terminate process
}