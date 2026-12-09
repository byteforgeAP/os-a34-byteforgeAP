// pgtbl: print this process's page table with vmprint().
#include "kernel/types.h"
#include "user/user.h"

int
main(void)
{
  if (vmprint() != 0) {
    printf("pgtbl: vmprint failed\n");
    exit(1);
  }
  exit(0);
}
