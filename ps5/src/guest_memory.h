#pragma once
#include <cstdint>

// The 4 GB guest space on the console. kernel/memory.cpp keeps the books, this only backs pages.
// No file-backed mmap or memfd for a title here: the 64 MB of physical memory is one direct-memory
// object mapped at both of its windows, everything else comes from pooled 64 KB slices.
namespace ps5mem {

uint8_t* Reserve(uint64_t size, uint32_t contiguous, uint32_t write_combine, uint32_t physical);
// guest page granularity (4 KB) in, 64 KB blocks underneath; the caller holds the memory lock
bool Commit(uint32_t va, uint32_t size);
void Decommit(uint32_t va, uint32_t size);

}  // namespace ps5mem
