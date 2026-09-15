// Writer and Reader using two processes
//Writer
//ipcs -m to check shared memory

#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <string.h>

int main() {
    int shmid = shmget(9112, 2048, 0666 | IPC_CREAT);
    char *p = shmat(shmid, NULL, 0);

    strcpy(p, "Message from Writer");
    printf("Written successfully\n");
    return 0;
}