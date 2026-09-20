#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h" //get PGSIZE
#include "shm.h"

struct shm shm_table[SHM_MAX];

void shminit(void) {
    int i, j;
    for(i = 0; i < SHM_MAX; i++){
        shm_table[i].key = -1;
        shm_table[i].id = -1;
        shm_table[i].size = 0;
        shm_table[i].npages = 0;
        shm_table[i].refcnt = 0;
        shm_table[i].mode = 0;

        for(j = 0; j < SHM_MAX_PAGES; j++) {
            shm_table[i].pages[j] = 0;
        }
    }
}

int shmget_internal(int key, int size, int mode) {
    int i, j;

    // Invalid size
    if(size <= 0) return -1;

    // Calculate number of pages
    int npages = (size + PGSIZE - 1) / PGSIZE;

    // Segment too large
    if(npages > SHM_MAX_PAGES)
        return -1;

    // Check whether key already exists
    for(i = 0; i < SHM_MAX; i++){
        if(shm_table[i].key == key){
            return shm_table[i].id;
        }
    }

    // Find free entry
    for(i = 0; i < SHM_MAX; i++){
        if(shm_table[i].key == -1) break;
    }

    // No free SHM slot
    if(i == SHM_MAX)
        return -1;

    // Initialize SHM entry
    shm_table[i].key = key;
    shm_table[i].id = i;
    shm_table[i].size = size;
    shm_table[i].npages = npages;
    shm_table[i].refcnt = 0;
    shm_table[i].mode = mode;

    // Allocate physical pages
    for(j = 0; j < npages; j++){
        shm_table[i].pages[j] = kalloc();

        if(shm_table[i].pages[j] == 0){
            //Free already allocated pages
            for(int k = 0; k < j; k++){
                kfree(shm_table[i].pages[k]);
                shm_table[i].pages[k] = 0;
            }

            // Reset SHM entry
            shm_table[i].key = -1;
            shm_table[i].id = -1;
            shm_table[i].size = 0;
            shm_table[i].npages = 0;
            shm_table[i].refcnt = 0;
            shm_table[i].mode = 0;
            return -1;
        }
        memset(shm_table[i].pages[j], 0, PGSIZE);
    }
    return shm_table[i].id;
}


char *
shmat(int shmid, void *shmaddr, int shmflg)
{
    return (char*)-1;
}