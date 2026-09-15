#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>

int main() {
    int shmid = shmget(9112, 2048, 0666);
    char *ptr = shmat(shmid, NULL, 0);

    printf("Data read: %s\n", ptr);
    return 0;
}