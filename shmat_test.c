#include "types.h"
#include "stat.h"
#include "user.h"

int
main(void)
{
    printf(1, "calling shmat\n");

    shmat(1, 0, 0);

    printf(1, "returned from shmat\n");

    exit();
}