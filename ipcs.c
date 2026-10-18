//ipcs-> list System V shared memory segments like "ipcs -m" on linux
// ipcs ek read only diagnostic command hai
#include "types.h"
#include "stat.h"
#include "user.h"
#include "shm.h"

//printf %o is not supported by xv6 printf, so print permissions by hand
//xv6 ka limited printf %o format support nahi karta. isliye permission ke
//teen octal digits manually calculate karke print kiye jaate hain
static void printperm(int mode) {
  printf(1, "%d%d%d", (mode >> 6) & 7, (mode >> 3) & 7, mode & 7);
}

int main(int argc, char *argv[]) {
  struct shmid_ds ds;
  int slot, id, n = 0;

  printf(1, "Shared Memory Segments\n");
  printf(1, "key shmid perms bytes pages nattch cpid lpid status\n");
  //slot = 0 se table traversal start hota hai
  for(slot = 0; slot < SHM_MAX; slot++){
    id = shminfo(slot, &ds); //slot ki details from kernal
    if(id < 0) continue; //if return value is -ve then skip slot
    n++; //valid segment milne pr cnt badhata hai

    //print command segment details
    printf(1, "%d", ds.shm_perm.key); //segment key
    printf(1, "\t   %d\t  ", id); //segment id
    printperm(ds.shm_perm.mode & SHM_MODE_MASK); //permission bits
    //segment size, physical page cnt, current attachments, creator process PID,
    //last recorder process PID, dest deletion pending status indicate
    printf(1, "%d\t %d\t %d\t %d\t%d %s\n", ds.shm_segsz, ds.shm_npages, ds.shm_nattch, 
            ds.shm_cpid, ds.shm_lpid,  (ds.shm_perm.mode & SHM_DEST) ? "dest" : "");
  }
  //print segment count and available free physical pages, segment singular/plural
  printf(1, "(%d segment%s, %d free physical pages)\n", n, n == 1 ? "" : "s", freepages());
  exit();
}