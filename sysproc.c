#include "types.h"
#include "x86.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"

//shared memory
int sys_shmget(void){
  int key, size, flags;

  if(argint(0, &key) < 0 || argint(1, &size) < 0 || argint(2, &flags) < 0) {
    return -1;
  }
  return shmget(key, size, flags);
}

int sys_shmat(void) {
  int shmid, shmaddr, shmflg;

  if(argint(0, &shmid) < 0 || argint(1, &shmaddr) < 0 || argint(2, &shmflg) < 0) {
    return -1;
  }
  return (int)shmat(shmid, (void*)shmaddr, shmflg);
}

int sys_shmdt(void) {
  int shmaddr;

  if(argint(0, &shmaddr) < 0) {
    return -1;
  }
  return shmdt((void*)shmaddr);
}

int sys_shmctl(void) {
  int shmid; //jis shared-memory segment par operation karna hai
  int cmd; //which operation
  struct shmid_ds *buf = 0; //buf ek pointer hai jahan segment ki information
  //read ya update ki ja sakti hai

  if(argint(0, &shmid) < 0 || argint(1, &cmd) < 0) {
    return -1;
  }

  //IPC_RMID takes no buffer; IPC_STAT / IPC_SET need a valid user pointer.
  if(cmd == IPC_STAT || cmd == IPC_SET){
    //IPC_STAT-> information likhne ke liye valid output buffer chahiye
    //IPC_SET-> permission information padhne ke liye valid input buffer chahiye
    //argptr-> user pointer ko validate karta hai aur required buffer size
    //check karta hai
    if(argptr(2, (char**)&buf, sizeof(*buf)) < 0) {
      return -1;
    }
  }
  return shmctl(shmid, cmd, buf); //call actual operation
}

// ipcs support-> describe the shm table slot "slot".
int sys_shminfo(void) {
  int slot;
  struct shmid_ds *buf;

  if(argint(0, &slot) < 0 || argptr(1, (char**)&buf, sizeof(*buf)) < 0) {
    return -1;
  }
  return shminfo(slot, buf);
}

//Number of free physical pages (for leak checks in tests)
int sys_freepages(void) {
  return kfreepages();
}

int
sys_fork(void)
{
  return fork();
}

int
sys_exit(void)
{
  exit();
  return 0;  // not reached
}

int
sys_wait(void)
{
  return wait();
}

int
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

int
sys_getpid(void)
{
  return myproc()->pid;
}

int
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

int
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

// return how many clock tick interrupts have occurred
// since start.
int
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

int sys_shmdefrag(void){
  int compact;
  struct shm_frag *out;
  if(argint(0,&compact)< 0 || argptr(1, (char**)&out, sizeof(*out)) < 0 || out == 0) {
    return -1;
  }
  return shm_defrag(compact, out);
}


