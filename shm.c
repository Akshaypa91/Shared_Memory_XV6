#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "shm.h"
#include "spinlock.h"
#include "shm.h"

struct {
    struct spinlock lock; //Multiple processes simultaneously shmget() call kar sakte hain
    struct shm segments[MAX_SHM];
} shm_table;


void shminit(void) {
    initlock(&shm_table.lock, "shm"); //initiallize lock
    //initially all shared mem tab entries are empty
    for(int i = 0; i < MAX_SHM; i++) {
        shm_table.segments[1].used = 0;
    }
}


int shmget(int key, int size, int flags) {
    if(size <= 0) return -1;
    acquire(&shm_table.lock); //lock shared memory table

    //check already exist shared mem with this key
    int i;
    for(i = 0; i < MAX_SHM; i++) {
        if(shm_table.segments[i].used && shm_table.segments[i].key == key) {
            int id = shm_table.segments[i].id;
            release (&shm_table.lock);
            return id;
        }
    }

    //key not esist and ipc_create not given
    if(!(flags & IPC_CREATE)) {
        release(&shm_table.lock);
        return -1;
    }

    //find empty entry
    for(i = 0; i < MAX_SHM; i++) {
        if(!shm_table.segments[i].used) {
            break;
        }
    }

    //no empty entry available
    if(i == MAX_SHM) {
        release(&shm_table.lock);
        return -1;
    }

    //create new share memory segment
    shm_table.segments[i].used = 1;
    shm_table.segments[i].key = key;
    shm_table.segments[i].id = i+1;
    shm_table.segments[i].size = size;
    
    release(&shm_table.lock);
    return i+1;
}