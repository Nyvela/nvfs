#include <nyvela/user/syslib.h>
#include <nvmed/query.h>

#include "../include/nvfs.h"

uint64_t block_size, block_count;

uint64_t iob_phys_ffb, iob_virt_ffb; // I/O Buffer Physical/Virt (address) for Find Free Blocks
uint64_t iob_phys_af, iob_virt_af; // I/O Buffer Physical/Virt (address) for Alloc File
uint64_t iob_phys_ff, iob_virt_ff; // I/O Buffer Physical/Virt (address) for Find File
uint64_t iob_phys_general, iob_virt_general; // I/O Buffer Physical/Virt (address) for General Use

nvfs_superblock_t superblock;

int64_t fs_find_file(const char* filename) {
  uint64_t entries_per_block = block_size / sizeof(nvfs_ft_entry_t);

  for (uint64_t i = 0; i < superblock.ft_block_count; i++) {
    if (!nvmed_read_block(iob_phys_ff, iob_virt_ff, superblock.ft_starting_lba + i)) {
      uprintf("NVFS: Failed to read File Table with offset of %d blocks.", i);
      return NVFS_IO_FAILED;
    }

    for (uint64_t j = 0; j < entries_per_block; j++) {
      nvfs_ft_entry_t entry = ((nvfs_ft_entry_t*)iob_virt_ff)[j];

      if (!entry.id)
        continue;

      if (ustrcmp((const char *)entry.filename, filename) == 0) {
        return entry.id;
      }
    }
  }

  return 0;
}

uint64_t fs_find_free_blocks_contiguous(uint32_t n) {
  uint64_t start_lba = superblock.data_starting_lba;
  uint64_t entries_per_block = block_size / sizeof(nvfs_ft_entry_t);

  if (n == 0)
    return 0;

  while (start_lba < block_count && n <= block_count - start_lba) {
    uint64_t end_lba = start_lba + n;
    bool overlap = false;

    for (uint64_t i = 0; i < superblock.ft_block_count; i++) {
      if (!nvmed_read_block(iob_phys_ffb, iob_virt_ffb, superblock.ft_starting_lba + i)) {
        uprintf("NVFS: Failed to read File Table with offset of %d blocks.", i);
        return false;
      }

      for (uint64_t j = 0; j < entries_per_block; j++) {
        nvfs_ft_entry_t entry = ((nvfs_ft_entry_t*)iob_virt_ffb)[j];

        if (!(entry.flags & NVFS_FLAG_ACTIVE))
          continue;

        if (entry.data_block_count == 0)
          continue;

        uint64_t file_start = entry.data_starting_lba;
        uint64_t file_end = file_start + entry.data_block_count;

        if (start_lba < file_end && end_lba > file_start) {
          start_lba = file_end;
          overlap = true;
          break;
        }
      }

      if (overlap)
        break;
    }

    if (!overlap)
      return start_lba;
  }

  return 0;
}

bool fs_alloc_file(const char *filename, uint32_t blocks) {
  if (blocks > 8) {
    return false;
  }

  if (fs_find_file(filename)) {
    uprintf("NVFS: File '%s' already exists.", filename);
    return false;
  }

  uint64_t entries_per_block = block_size / sizeof(nvfs_ft_entry_t);
  
  uint64_t filename_len = ustrlen(filename);

  if (filename_len > 48) {
    return false;
  }

  for (uint64_t i = 0; i < superblock.ft_block_count; i++) {
    if (!nvmed_read_block(iob_phys_af, iob_virt_af, superblock.ft_starting_lba + i)) {
      uprintf("NVFS: Failed to read File Table with offset of %d blocks.", i);
      return false;
    }

    for (uint64_t j = 0; j < entries_per_block; j++) {
      nvfs_ft_entry_t *entry = &((nvfs_ft_entry_t*)iob_virt_af)[j];

      if (entry->id) 
        continue;

      entry->id = i * entries_per_block + j + 1;
      entry->size_in_bytes = 0;
      entry->flags = NVFS_FLAG_ACTIVE;
      
      umemcpy(entry->filename, filename, filename_len + 1);

      entry->data_starting_lba = fs_find_free_blocks_contiguous(blocks);

      if (!entry->data_starting_lba) {
        uprintf("NVFS: Failed to create file. (Out-Of-Space)");
        return false;
      }

      entry->data_block_count = blocks;
      
      if (!nvmed_write_block(iob_phys_af, iob_virt_af, superblock.ft_starting_lba + i)) {
        uprintf("NVFS: Failed to update File Table at offset of %d blocks.", i);
        return false;
      }

      return true;
    }
  }

  return false;
}

bool setup_nvfs() {
  superblock.magic = NVFS_MAGIC;
  superblock.version = NVFS_VERSION;
  superblock.block_count = block_count;
  superblock.block_size = block_size;
  superblock.ft_starting_lba = 1;
  superblock.ft_block_count = NVFS_DEFAULT_FT_BLOCK_COUNT;
  superblock.data_starting_lba = 64;

  *(nvfs_superblock_t*)iob_virt_general = superblock;

  if (!nvmed_write_block(iob_phys_general, iob_virt_general, 0)) {
    uprintf("NVFS: Failed to create superblock. (Write Error)\n");
    return false;
  }

  umemset(&iob_virt_general, 0, block_size);

  for (uint64_t i = 0; i < NVFS_DEFAULT_FT_BLOCK_COUNT; i++) {
    if (!nvmed_write_block(iob_phys_general, iob_virt_general, i + 1)) {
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
  
  iob_phys_general = 0;
  iob_virt_general = sys_dma_alloc_page(&iob_phys_general);

  if (!iob_virt_general) {
    uprintf("NVFS: Failed to allocate buffer for general disk I/O.\n");
    sys_exit(1);
  }

  iob_phys_ff = 0;
  iob_virt_ff = sys_dma_alloc_page(&iob_phys_ff);

  if (!iob_virt_ff) {
    uprintf("NVFS: Failed to allocate buffer for Find File.\n");
    sys_exit(1);
  }

  iob_phys_af = 0;
  iob_virt_af = sys_dma_alloc_page(&iob_phys_af);
  
  if (!iob_virt_af) {
    uprintf("NVFS: Failed to allocate buffer for Alloc File.\n");
    sys_exit(1);
  }

  iob_phys_ffb = 0;
  iob_virt_ffb = sys_dma_alloc_page(&iob_phys_ffb);
  
  if (!iob_virt_ffb) {
    uprintf("NVFS: Failed to allocate buffer for Find Free Blocks.\n");
    sys_exit(1);
  }

  if (!nvmed_read_block(iob_phys_general, iob_virt_general, 0)) {
    uprintf("NVFS: Failed to read superblock.\n");
    sys_dma_free_page((void*)iob_virt_general);
    sys_exit(1);
  }
  
  superblock = *(nvfs_superblock_t*)iob_virt_general;

  if (superblock.magic == NVFS_MAGIC) {
    uprintf("NVFS: NVFS formatted disk found.\n");

    if (superblock.version != NVFS_VERSION) {
      uprintf("NVFS: Unsupported NVFS version, exiting...\n");
      sys_exit(1);
    }
  } else if (is_block_empty((void*)iob_virt_general)) {
    uprintf("NVFS: Empty superblock found, formatting...\n");
    
    if (!setup_nvfs()) {
      sys_dma_free_page((void*)iob_virt_general);
      sys_exit(1);
    }

    uprintf("NVFS: Formatted disk.\n");
  } else {
    uprintf("NVFS: Non-empty disk with no NVFS signature found, exiting...\n");
    sys_exit(1);
  }
  
  fs_alloc_file("my_cool_nvfs_file.txt", 8);

  sys_exit(0);
}
