#include <stdio.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <string.h>

int main() {
    int size = 2048;
    int id = shmget(9112, size, 0666 | IPC_CREAT);
    // printf("%d", id);
    char *p = shmat(id, NULL, 0);

    strcpy(p, "Hello Shared Memory");
    printf("%s\n", p);

    // Detach
    shmdt(p);
    // strcpy(p, "Hdfjnqodfbnwqny");
    // printf("%s\n", p);

    // Delete shared memory
    shmctl(id, IPC_RMID, NULL);
    return 0;
}