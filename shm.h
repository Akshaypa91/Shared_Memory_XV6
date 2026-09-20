#define SHM_MAX 16 //maximum 16 shared-memory segments
#define SHM_MAX_PAGES 16 //ek segment maximum 16 pages. 16*4096 = 64kb

struct shm {
    int key;
    int id;
    int size;

    int npages; //actual pages kitne chahiye. one page ka hai4096 bytes
    int refcnt; //kitne processes ne shared memory attach ki hai
    int mode;

    char *pages[SHM_MAX_PAGES]; //actual allocated physical pages ke addresses store karega
};