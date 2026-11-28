// Win32 events and files for the renderer: vkd3d signals fences through events, the shader and pipeline
// caches are plain files.
#include <windows.h>

#include <cerrno>
#include <chrono>
#include <ctime>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <string>
#include <type_traits>

#include <fcntl.h>
#include <sys/stat.h>

namespace {

thread_local DWORD g_error = 0;

struct Handle {
    enum class Kind { Event, File } kind;
    explicit Handle(Kind k) : kind(k) {}
    virtual ~Handle() = default;
};

struct Event final : Handle {
    Event(bool manual, bool set) : Handle(Kind::Event), manual(manual), set(set) {}
    std::mutex m;
    std::condition_variable cv;
    bool manual, set;
};

struct File final : Handle {
    explicit File(int fd) : Handle(Kind::File), fd(fd) {}
    ~File() override { close(fd); }
    int fd;
};

template <typename T>
T* As(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return nullptr;
    auto* p = static_cast<Handle*>(h);
    return p->kind == (std::is_same_v<T, Event> ? Handle::Kind::Event : Handle::Kind::File) ? static_cast<T*>(p)
                                                                                              : nullptr;
}

// Windows' codes for what the caches log
DWORD FromErrno(int e) {
    switch (e) {
    case ENOENT: return 2;
    case EACCES: return 5;
    case EEXIST: return 80;
    default: return 31;
    }
}

std::string Narrow(const wchar_t* w) {
    std::string s;
    for (; *w; w++) {
        uint32_t c = uint32_t(*w);
        if (c < 0x80) s += char(c);
        else if (c < 0x800) s += {char(0xC0 | c >> 6), char(0x80 | (c & 0x3F))};
        else s += {char(0xE0 | c >> 12), char(0x80 | (c >> 6 & 0x3F)), char(0x80 | (c & 0x3F))};
    }
    return s;
}

}  // namespace

HANDLE CreateEventW(SECURITY_ATTRIBUTES*, BOOL manual_reset, BOOL initial, const wchar_t*) {
    return new Event(manual_reset, initial);
}

BOOL SetEvent(HANDLE h) {
    Event* e = As<Event>(h);
    if (!e) return FALSE;
    {
        std::lock_guard lock(e->m);
        e->set = true;
    }
    if (e->manual) e->cv.notify_all();
    else e->cv.notify_one();
    return TRUE;
}

BOOL ResetEvent(HANDLE h) {
    Event* e = As<Event>(h);
    if (!e) return FALSE;
    std::lock_guard lock(e->m);
    e->set = false;
    return TRUE;
}

DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
    Event* e = As<Event>(h);
    if (!e) return WAIT_FAILED;
    std::unique_lock lock(e->m);
    auto ready = [&] { return e->set; };
    if (ms == INFINITE) e->cv.wait(lock, ready);
    else if (!e->cv.wait_for(lock, std::chrono::milliseconds(ms), ready)) return WAIT_TIMEOUT;
    if (!e->manual) e->set = false;
    return WAIT_OBJECT_0;
}

BOOL CloseHandle(HANDLE h) {
    if (!h || h == INVALID_HANDLE_VALUE) return FALSE;
    delete static_cast<Handle*>(h);
    return TRUE;
}

HANDLE CreateFileW(const char* path, DWORD access, DWORD, SECURITY_ATTRIBUTES*, DWORD disposition, DWORD,
                   HANDLE) {
    int flags = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
    if (disposition == OPEN_ALWAYS) flags |= O_CREAT;
    else if (disposition == CREATE_ALWAYS) flags |= O_CREAT | O_TRUNC;
    int fd = open(path, flags, 0666);
    if (fd < 0) {
        g_error = FromErrno(errno);
        return INVALID_HANDLE_VALUE;
    }
    return new File(fd);
}

HANDLE CreateFileW(const wchar_t* path, DWORD access, DWORD share, SECURITY_ATTRIBUTES* sa, DWORD disposition,
                   DWORD attributes, HANDLE t) {
    return CreateFileW(Narrow(path).c_str(), access, share, sa, disposition, attributes, t);
}

BOOL MoveFileExW(const char* from, const char* to, DWORD) {
    if (std::rename(from, to) == 0) return TRUE;
    g_error = FromErrno(errno);
    return FALSE;
}

BOOL DeleteFileW(const char* path) { return unlink(path) == 0; }

FILE* _wfopen(const char* path, const wchar_t* mode) { return std::fopen(path, Narrow(mode).c_str()); }

BOOL ReadFile(HANDLE h, void* data, DWORD size, DWORD* done, OVERLAPPED* at) {
    File* f = As<File>(h);
    if (!f) return FALSE;
    ssize_t n = at ? pread(f->fd, data, size, off_t(uint64_t(at->OffsetHigh) << 32 | at->Offset))
                   : read(f->fd, data, size);
    if (n < 0) {
        g_error = FromErrno(errno);
        return FALSE;
    }
    if (done) *done = DWORD(n);
    return TRUE;
}

BOOL WriteFile(HANDLE h, const void* data, DWORD size, DWORD* done, OVERLAPPED* at) {
    File* f = As<File>(h);
    if (!f) return FALSE;
    ssize_t n;
    if (!at) n = write(f->fd, data, size);
    else if (at->Offset == 0xFFFFFFFF && at->OffsetHigh == 0xFFFFFFFF) {
        // Windows' "append": the title is the cache's only writer, so seeking to the end is enough
        off_t end = lseek(f->fd, 0, SEEK_END);
        n = end < 0 ? -1 : pwrite(f->fd, data, size, end);
    } else {
        n = pwrite(f->fd, data, size, off_t(uint64_t(at->OffsetHigh) << 32 | at->Offset));
    }
    if (n < 0) {
        g_error = FromErrno(errno);
        return FALSE;
    }
    if (done) *done = DWORD(n);
    return TRUE;
}

BOOL GetFileSizeEx(HANDLE h, LARGE_INTEGER* size) {
    File* f = As<File>(h);
    struct stat st;
    if (!f || fstat(f->fd, &st) != 0) return FALSE;
    size->QuadPart = st.st_size;
    return TRUE;
}

BOOL SetFilePointerEx(HANDLE h, LARGE_INTEGER to, LARGE_INTEGER* now, DWORD method) {
    File* f = As<File>(h);
    if (!f) return FALSE;
    off_t at = lseek(f->fd, off_t(to.QuadPart), method == FILE_END ? SEEK_END : method == FILE_CURRENT ? SEEK_CUR : SEEK_SET);
    if (at < 0) return FALSE;
    if (now) now->QuadPart = at;
    return TRUE;
}

BOOL SetEndOfFile(HANDLE h) {
    File* f = As<File>(h);
    if (!f) return FALSE;
    off_t at = lseek(f->fd, 0, SEEK_CUR);
    return at >= 0 && ftruncate(f->fd, at) == 0;
}

DWORD GetLastError() { return g_error; }

void GetLocalTime(SYSTEMTIME* t) {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    *t = {WORD(tm.tm_year + 1900), WORD(tm.tm_mon + 1), WORD(tm.tm_wday), WORD(tm.tm_mday),
          WORD(tm.tm_hour), WORD(tm.tm_min), WORD(tm.tm_sec), 0};
}
