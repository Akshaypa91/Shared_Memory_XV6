#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "shm.h"
#include "spinlock.h"

struct {
    struct spinlock lock; //Multiple processes simultaneously shmget() call kar sakte hain
    struct shm segments[MAX_SHM];
} shm_table;


int shmget(int key, int size, int flags) {
    if(size <= 0) return -1;
    acquire(&shm_table.lock); //shared-memory table access

}