#include "guest_memory.h"

#include <ps5platform/shm.h>

#include <cstring>
#include <deque>
#include <vector>

#include "core/log.h"

namespace ps5mem {

namespace {

constexpr uint32_t kGuestPage = 0x1000;
constexpr uint32_t kBlock = 0x10000;  // direct memory's unit, and the guest's allocation granularity
constexpr size_t kPoolChunk = 32u << 20;

uint8_t* g_base = nullptr;
uint32_t g_phys_lo[2], g_phys_size;

struct Block {
    int32_t slice = -1;  // index into g_slices, -1 unbacked
    uint16_t pages = 0;  // which of the 16 guest pages are committed
};
std::vector<Block> g_blocks(0x10000);

struct Slice {
    const ps5_shm* shm;
    size_t offset;
};
std::deque<ps5_shm> g_pools;  // a deque: slices point into it
std::vector<Slice> g_slices;
std::vector<int32_t> g_free;

bool InPhysical(uint32_t va) {
    for (uint32_t lo : g_phys_lo)
        if (va >= lo && va - lo < g_phys_size) return true;
    return false;
}

int32_t TakeSlice() {
    if (g_free.empty()) {
        ps5_shm shm{};
        if (ps5_shm_create(kPoolChunk, &shm)) return -1;
        g_pools.push_back(shm);
        for (size_t off = kPoolChunk; off; off -= kBlock) {
            g_slices.push_back({&g_pools.back(), off - kBlock});
            g_free.push_back(int32_t(g_slices.size() - 1));
        }
    }
    int32_t s = g_free.back();
    g_free.pop_back();
    return s;
}

}  // namespace

uint8_t* Reserve(uint64_t size, uint32_t contiguous, uint32_t write_combine, uint32_t physical) {
    void* base = nullptr;
    if (ps5_vrange_reserve(size, reinterpret_cast<void*>(0x100000000ull), kBlock, &base)) {
        LOGE("memory: no room for a %llu byte guest range", (unsigned long long)size);
        return nullptr;
    }
    auto* b = static_cast<uint8_t*>(base);
    static ps5_shm ram;
    if (ps5_shm_create(physical, &ram)) {
        LOGE("memory: physical memory object failed");
        return nullptr;
    }
    for (uint32_t at : {contiguous, write_combine}) {
        void* view = nullptr;
        if (ps5_shm_map(&ram, 0, physical, b + at, PS5_SHM_READ | PS5_SHM_WRITE, PS5_SHM_FIXED, &view) ||
            view != b + at) {
            LOGE("memory: physical view at %08X failed", at);
            return nullptr;
        }
    }
    // direct memory comes back from the kernel as it was left: the guest expects zeroes
    std::memset(b + contiguous, 0, physical);
    g_base = b;
    g_phys_lo[0] = contiguous;
    g_phys_lo[1] = write_combine;
    g_phys_size = physical;
    return b;
}

bool Commit(uint32_t va, uint32_t size) {
    uint64_t end = uint64_t(va) + size;
    for (uint64_t p = va & ~(kGuestPage - 1); p < end; p += kGuestPage) {
        if (InPhysical(uint32_t(p))) continue;
        Block& blk = g_blocks[p / kBlock];
        if (blk.slice < 0) {
            int32_t s = TakeSlice();
            if (s < 0) return false;
            uint8_t* at = g_base + (p & ~uint64_t(kBlock - 1));
            void* view = nullptr;
            if (ps5_shm_map(g_slices[s].shm, g_slices[s].offset, kBlock, at, PS5_SHM_READ | PS5_SHM_WRITE,
                            PS5_SHM_FIXED, &view) || view != at) {
                g_free.push_back(s);
                return false;
            }
            std::memset(at, 0, kBlock);
            blk.slice = s;
        }
        blk.pages |= uint16_t(1u << ((p / kGuestPage) & 15));
    }
    return true;
}

void Decommit(uint32_t va, uint32_t size) {
    uint64_t end = uint64_t(va) + size;
    for (uint64_t p = va & ~(kGuestPage - 1); p < end; p += kGuestPage) {
        Block& blk = g_blocks[p / kBlock];
        uint16_t bit = uint16_t(1u << ((p / kGuestPage) & 15));
        if (blk.slice < 0 || !(blk.pages & bit)) continue;
        blk.pages &= uint16_t(~bit);
        if (blk.pages) {
            // the rest of the block stays mapped, so this page has to read as fresh on its next commit
            std::memset(g_base + p, 0, kGuestPage);
            continue;
        }
        ps5_shm_unmap(g_base + (p & ~uint64_t(kBlock - 1)), kBlock, PS5_SHM_KEEP_RESERVED);
        g_free.push_back(blk.slice);
        blk.slice = -1;
    }
}

}  // namespace ps5mem
