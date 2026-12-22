#ifndef XV6_SHM_H
#define XV6_SHM_H

#define SHM_MAX 16 //maximum number of shared-memory segments, poore system ke segments ki limit hai
#define SHM_NAME_MAX 32 //longest POSIX segment name, including the NUL
#define SHM_MAX_PAGES 16 //maximum pages per segment (16 * 4KB = 64KB), ek segment ke pages ki limit hai

//Key/flag values for shmget(), same val linux jaisa
#define IPC_PRIVATE 0 //key: always create a brandn new segment
#define IPC_CREAT 01000 //create segment if the key does not exist
#define IPC_EXCL 02000 //with IPC_CREAT: fail if the key exists
#define SHM_MODE_MASK 0777 //permission bits live in the low 9 bits

//Commands for shmctl()
#define IPC_RMID 0 //mark segment for removal
#define IPC_SET 1 //set permission bits (shm_perm.mode)
#define IPC_STAT 2 //copy segment info into a shmid_ds

//Flags for shmat()
#define SHM_RDONLY 010000 //attach read-only
#define SHM_RND 020000 //round shmaddr down to a page boundary

//Where the kernel looks for free address space when shmat(shmid, 0, ...)
#define SHM_BASE 0x70000000
#define SHM_TOP 0x7F000000
#define HEAP_LIMIT SHM_BASE

// Segment states reported by IPC_STAT / ipcs
#define SHM_DEST 01000 //in shm_perm.mode-> removal pending

struct ipc_perm {
  int key; //key given to shmget()
  int mode; //low 9 bits-> permissions; SHM_DEST bit-> marked for removal
};

//What IPC_STAT returns-> struct shmid_ds
struct shmid_ds {
  struct ipc_perm shm_perm;
  uint shm_segsz; //size requested by the creator, in bytes
  uint shm_npages; //number of 4KB pages backing the segment
  int  shm_cpid; //pid of creator
  int  shm_lpid; //pid of last shmat()/shmdt()
  uint shm_nattch;//number of current attaches
  uint shm_atime; // time of last shmat() (kernel ticks)
  uint shm_dtime;//time of last shmdt() (kernel ticks)
  uint shm_ctime; //time of last change (kernel ticks)
};

#define SHM_FRAG_MAX 16
struct shm_move{
  int  shmid; //segment that was moved
  uint from; //old attach address
  uint to; //new attach address
};
struct shm_frag{
  uint free_bytes; //free space left in the shared window
  uint gaps_before; //number of separate free gaps before compaction
  uint largest_before; //largest contiguous free gap (bytes) before
  uint gaps_after; //same numbers after compaction (equal to "before"
  uint largest_after; //when compact == 0)
  uint moved; //number of attaches that were moved
  struct shm_move moves[SHM_FRAG_MAX];
};

#ifdef XV6_KERNEL_SHM
//Kernel-private segment descriptor (not visible to user programs)
struct shm {
  int  used;//slot in use?
  int  id; //shmid handed to user space
  int  key;
  uint size; //bytes requested
  uint npages; //pages backing the segment
  int  mode; //permission bits
  int  marked_for_del; //IPC_RMID issued, waiting for last detach
  int  refcnt; //current attaches (shm_nattch)
  int  fdref; //open POSIX file descriptors (one per struct file)
  char name[SHM_NAME_MAX]; //POSIX name like "/demo"; empty for System V segments
  int  cpid, lpid; //Creator and last user ke PIDs
  uint atime, dtime, ctime; //attach, detach and change timestamps
  char *pages[SHM_MAX_PAGES]; //kernel virtual addresses of backing pages
};
#endif

#endif //XV6_SHM_H