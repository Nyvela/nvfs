#include <nyvela/user/syslib.h>
#include <nvmed/query.h>

void _start(void) {
  uprintf("NVFS: Start-up.\n");
  
  nvmed_ipc_init();

  uint64_t block_size = nvmed_get_block_size();
  uprintf("NVFS: Block Size: %d\n", block_size);
  
  sys_exit(0);
}
