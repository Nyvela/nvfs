#ifndef NVFS_H
#define NVFS_H

#define NVFS_MAGIC 0x5346564E
#define NVFS_VERSION 1
#define NVFS_DEFAULT_FT_BLOCK_COUNT 63

#define NVFS_FLAG_ACTIVE (1u << 0)

#define NVFS_IO_FAILED -1
#define NVFS_NOT_FOUND 0

typedef struct nvfs_superblock {
  uint32_t magic;
  uint32_t version;
  uint64_t block_count;
  uint64_t block_size;
  uint64_t ft_starting_lba;
  uint64_t ft_block_count;
  uint64_t data_starting_lba;
} nvfs_superblock_t;

typedef struct nvfs_ft_entry {
  uint16_t id, flags;
  uint8_t filename[48];
  uint32_t size_in_bytes;
  uint32_t data_starting_lba;
  uint32_t data_block_count;
} nvfs_ft_entry_t;

#endif // NVFS_H
