// Print this process's page table.
#include "kernel/types.h"
#include "user/user.h"

int
main(void)
{
  if(vmprint() < 0){
    fprintf(2, "pgtbl: vmprint failed\n");
    exit(1);
  }
  exit(0);
}
