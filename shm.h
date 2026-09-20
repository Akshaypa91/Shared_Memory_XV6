#define MAX_SHM 64 //maxi 64 shared memory segments
#define SHM_MAX_PAGES 16 //ek shared memory seg maxi 16pages use kr sakta hai
#define IPC_CREATE 01000

struct shm {
    int used; //table entry occupied or not
    int key;
    int id;
    int size;
    // int npages; //actual pages kitne chahiye. one page ka hai4096 bytes
    // int refcnt; //kitne processes ne shared memory attach ki hai
    // int mode;
    // char *pages[SHM_MAX_PAGES]; //actual allocated physical pages ke addresses store karega
};