// Writer and Reader using two processes
//Reader

#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>

int main() {
    int shmid = shmget(9112, 1024, 0666);
    char *p = shmat(shmid, NULL, 0);
    printf("Reader got: %s\n", p);
    return 0;
}