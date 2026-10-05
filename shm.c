#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h" //get PGSIZE
#include "shm.h"
#include "proc.h"
#include "memlayout.h"
#define SHM_BASE 0x70000000 //dedicated shared-memory virtual-address region begins.
#define SHM_SLOT_SIZE (SHM_MAX_PAGES * PGSIZE) //0x10000

/*
    Demonstration of layout
    SHM_BASE
    0x70000000
        │
        ├── slot 0: 64 KB
        │
    0x70010000
        │
        ├── slot 1: 64 KB
        │
    0x70020000
        │
        ├── slot 2: 64 KB
        │
        and so onnnn

*/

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

    //invalid size
    if(size <= 0) return -1;

    //calc no.of pages
    int npages = (size + PGSIZE - 1) / PGSIZE;

    //segment is too large
    if(npages > SHM_MAX_PAGES) return -1;

    //check key is already exists
    for(i = 0; i < SHM_MAX; i++){
        if(shm_table[i].key == key){
            return shm_table[i].id;
        }
    }

    //find free entry
    for(i = 0; i < SHM_MAX; i++){
        if(shm_table[i].key == -1) break;
    }

    //no free SHM slot
    if(i == SHM_MAX) return -1;

    //initialize SHM entry
    shm_table[i].key = key;
    shm_table[i].id = i;
    shm_table[i].size = size;
    shm_table[i].npages = npages;
    shm_table[i].refcnt = 0;
    shm_table[i].mode = mode;

    //allocate physical pages
    for(j = 0; j < npages; j++){
        shm_table[i].pages[j] = kalloc(); //allocate one physical memory page and store is address

        if(shm_table[i].pages[j] == 0){
            //if kalloc is failed to allocate physical page
            //Free already allocated pages
            for(int k = 0; k < j; k++){
                kfree(shm_table[i].pages[k]); //free physical memory page, jo physical pages pehle allocate kiye the unko release kar do
                shm_table[i].pages[k] = 0; //physical page ko free karne ke bad us arr entry ko reset kr do
            }

            //Reset SHM entry
            shm_table[i].key = -1;
            shm_table[i].id = -1;
            shm_table[i].size = 0;
            shm_table[i].npages = 0;
            shm_table[i].refcnt = 0;
            shm_table[i].mode = 0;
            return -1;
        }
        memset(shm_table[i].pages[j], 0, PGSIZE);//shared memory initially zero filled hoti hai
    }
    return shm_table[i].id;
}


char *
shmat(int shmid, void *shmaddr, int shmflg)
{
    int i;
    int j;

    //Find SHM segment
    for(i = 0; i < SHM_MAX; i++){
        if(shm_table[i].id == shmid) {
            break;
        }
    }

    if(i == SHM_MAX){
        cprintf("shmat: shmid %d not found\n", shmid);
        return (char*)-1;
    }

    struct shm *shm = &shm_table[i];

    //get current process
    struct proc *p = myproc(); //returns process that called shmat()

    uint base = SHM_BASE + (i * SHM_SLOT_SIZE); //decide where to map the shared memory
    
    // Find free mapping slot
    int map_slot = -1;

    for(i = 0; i < SHM_MAX; i++){
        if(p->shm_maps[i].used == 0){
            map_slot = i;
            break;
        }
    }

    if(map_slot == -1){
        cprintf("shmat: no free mapping slot\n");
        return (char*)-1;
    }

    // Map SHM pages
    for(j = 0; j < shm->npages; j++){
        uint va = base + j * PGSIZE;
        //shm->pages[j] contains allocated physical page address
        //we need PA for page table mapping from VA to PA
        uint pa = V2P(shm->pages[j]);
        if(mappages(p->pgdir, (char*)va, PGSIZE, pa,
                    PTE_W | PTE_U) < 0){ //user process allow to access page or allow writing
            cprintf("shmat: mappages failed for page %d\n", j);
            return (char*)-1;
        }
    }

    //Record mapping
    //after actual page table mappings are created
    p->shm_maps[map_slot].shmid = shmid;
    p->shm_maps[map_slot].addr = base;
    p->shm_maps[map_slot].size = shm->size;
    p->shm_maps[map_slot].used = 1;

    shm->refcnt++;

    return (char*)base; //return virtual address
    //if the page table mapping is failed When we get (char*)-1
}


pte_t *walkpgdir(pde_t *pgdir, const char *va, int alloc);

//remove npages virtual mappings
int unmap(pde_t *pgdir, uint va, int npages) {
    uint i; //i is for current virtual page ka address

    //check whether va page ke exact st address pr hai ya nahi
    if(va % PGSIZE != 0) return -1;

    for(i = va; i < va+npages*PGSIZE; i += PGSIZE) {
        pte_t *pte; //virtual page ki page table entry ka address, mmu.h, pte_t=unit
        pte = walkpgdir(pgdir, (char*)i, 0); //3rd argument alloc hai. sirf existing page table dhundo
        //why not 1 => page table nahi mila to naya page table banayega but lekin hm unmap kr rahe hai.
        //walkpgdir hume PTE ka address return karta hai

        //check pte va present or not
        if(pte == 0) return -1;

        //check pte value and present bit
        if((*pte & PTE_P) == 0) return -1; 
        //PTE_P --> kya ye virtual page currently physical memory page se mapped hai?

        *pte = 0; //sirf VA to PA wali mapping remove karta hai. ue kfree() nahi karta
    }
    return 0;
}


//shmdt
int shmdt(void *shmaddr) {
    
    struct proc *p = myproc(); //current process ka record deta hai
    int i; //fir current process mapping index

    //shm_maps me sirf current process ki mapping ki infornamtion hai.
    //but actual shared-memory information shm_table[] main hai.

    //search shm address 
    for(i = 0; i < SHM_MAX; i++) {
        if(p->shm_maps[i].used && p->shm_maps[i].addr == (uint)shmaddr) {
            break;
        }
    }

    if(i == SHM_MAX) return -1; //for invalid address

    int shmid = p->shm_maps[i].shmid; //get user address matched shmid

    int j; //global shm table index
    for(j = 0; j < SHM_MAX; j++) {
        if(shm_table[j].id == shmid) break;
    }

    if(j == SHM_MAX) return -1; //corresponding shm segment global table me nahi mila

    //hm sirf page table mappings remove kar rahe hai
    if(unmap(p->pgdir, p->shm_maps[i].addr, shm_table[j].npages) < 0){
        return -1;
    }
    if(shm_table[j].refcnt > 0) shm_table[j].refcnt--; //refcnt-- se physical mapping remove nahi hoti
    
    p->shm_maps[i].used = 0; //process mapping slot ko free kr diya
    
    //If the segment was marked for deletion and
    //no process is attached anymore, free it.
    if(shm_table[j].refcnt == 0 && shm_table[j].marked_for_del){
        for(int k = 0; k < shm_table[j].npages; k++){
            if(shm_table[j].pages[k]){
                kfree(shm_table[j].pages[k]);
                shm_table[j].pages[k] = 0;
            }
        }

        // Reset SHM table entry
        shm_table[j].key = -1;
        shm_table[j].id = -1;
        shm_table[j].size = 0;
        shm_table[j].npages = 0;
        shm_table[j].refcnt = 0;
        shm_table[j].mode = 0;
        shm_table[j].marked_for_del = 0;
    }
        
    return 0;
    
}



int shmctl(int shmid,int cmd){
    int i, j;

    // Find the shared-memory segment
    for(i = 0; i < SHM_MAX; i++){
        if(shm_table[i].id == shmid) {
            break;
        }
    }

    // Invalid shmid
    if(i == SHM_MAX) return -1;

    // Currently support only IPC_RMID
    if(cmd != IPC_RMID) return -1;

    // Mark the segment for deletion
    shm_table[i].marked_for_del = 1;
    // cprintf("refcnt: %d\n", shm_table[i].refcnt);

    // If nobody is attached, we can delete it immediately
    if(shm_table[i].refcnt == 0){
        //Free all physical pages
        for(j = 0; j < shm_table[i].npages;j++){
            if(shm_table[i].pages[j]){
                kfree(shm_table[i].pages[j]);
                shm_table[i].pages[j] = 0;
            }
        }

        // Reset SHM table entry
        shm_table[i].key = -1;
        shm_table[i].id = -1;
        shm_table[i].size = 0;
        shm_table[i].npages = 0;
        shm_table[i].refcnt = 0;
        shm_table[i].mode = 0;
        shm_table[i].marked_for_del = 0;
    }

    return 0;
}