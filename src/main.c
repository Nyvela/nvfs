#include <nyvela/user/syslib.h>
#include <nvmed/query.h>

#include "../include/nvfs.h"

uint64_t block_size, block_count;

uint64_t io_buffer_phys, io_buffer_virt;
nvfs_superblock_t superblock;

bool setup_nvfs() {
  superblock.magic = NVFS_MAGIC;
  superblock.version = NVFS_VERSION;
  superblock.block_count = block_count;
  superblock.block_size = block_size;
  superblock.ft_starting_lba = 1;
  superblock.ft_block_count = NVFS_DEFAULT_FT_BLOCK_COUNT;
  superblock.data_starting_lba = 64;

  *(nvfs_superblock_t*)io_buffer_virt = superblock;

  if (!nvmed_write_block(io_buffer_phys, io_buffer_virt, 0)) {
    uprintf("NVFS: Failed to create superblock. (Write Error)\n");
    return false;
  }

  umemset(&io_buffer_virt, 0, block_size);

  for (uint64_t i = 0; i < NVFS_DEFAULT_FT_BLOCK_COUNT; i++) {
    if (!nvmed_write_block(io_buffer_phys, io_buffer_virt, i + 1)) {
      uprintf("NVFS: Failed to create File Table. (Write Error)\n");
      return false;
    }
  }

  return true;
}

bool is_block_empty(const uint64_t* block) {
  for (uint64_t i = 0; i < (block_size / sizeof(*block)); i++) {
    if (block[i] != 0) return false;
  }

  return true;
}

void _start(void) {
  malloc_init();
  nvmed_ipc_init();

  uprintf("NVFS: Start-up.\n");  

  block_size = nvmed_get_block_size();
  uprintf("NVFS: Block Size: %d\n", block_size);

  block_count = nvmed_get_block_count();
  uprintf("NVFS: Block Count: %d\n", block_count);
  
  io_buffer_phys = 0;
  io_buffer_virt = sys_dma_alloc_page(&io_buffer_phys);

  if (!io_buffer_virt) {
    uprintf("NVFS: Failed to allocate buffer for reading from disk.\n");
    sys_exit(1);
  }

  if (!nvmed_read_block(io_buffer_phys, io_buffer_virt, 0)) {
    uprintf("NVFS: Failed to read superblock.\n");
    sys_dma_free_page((void*)io_buffer_virt);
    sys_exit(1);
  }
  
  superblock = *(nvfs_superblock_t*)io_buffer_virt;

  if (superblock.magic == NVFS_MAGIC) {
    uprintf("NVFS: NVFS formatted disk found.\n");

    if (superblock.version != NVFS_VERSION) {
      uprintf("NVFS: Unsupported NVFS version, exiting...\n");
      sys_exit(1);
    }
  } else if (is_block_empty((void*)io_buffer_virt)) {
    uprintf("NVFS: Empty superblock found, formatting...\n");
    
    if (!setup_nvfs()) {
      sys_dma_free_page((void*)io_buffer_virt);
      sys_exit(1);
    }

    uprintf("NVFS: Formatted disk.\n");
  } else {
    uprintf("NVFS: Non-empty disk with no NVFS signature found, exiting...\n");
    sys_exit(1);
  }

  sys_exit(0);
}
