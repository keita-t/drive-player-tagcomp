// SPDX-License-Identifier: LGPL-2.1-only

// Files can be larger than 2 GiB on systems with 32 bits as well. This has to be said before the first header. Android has functions
// of their own for them instead.
#if !defined(_WIN32) && !defined(__ANDROID__) && !defined(_FILE_OFFSET_BITS)
#  define _FILE_OFFSET_BITS 64
#endif

#include <tagcomp/source.h>

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <cerrno>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <unistd.h>
#endif

namespace tagcomp {

namespace {

// One system call transfers at most this much; the largest count some systems accept is just below 2 GiB.
constexpr std::size_t MAX_TRANSFER = 1U << 30;

#ifdef _WIN32

HANDLE handleOf(std::intptr_t handle)
{
  return reinterpret_cast<HANDLE>(handle);
}

const std::intptr_t CLOSED = reinterpret_cast<std::intptr_t>(INVALID_HANDLE_VALUE);

std::intptr_t openForReading(const std::filesystem::path &path, std::uint64_t &size)
{
  const HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
  LARGE_INTEGER length;
  if(handle == INVALID_HANDLE_VALUE)
    return CLOSED;
  if(!GetFileSizeEx(handle, &length)) {
    CloseHandle(handle);
    return CLOSED;
  }
  size = static_cast<std::uint64_t>(length.QuadPart);
  return reinterpret_cast<std::intptr_t>(handle);
}

void closeFile(std::intptr_t handle)
{
  CloseHandle(handleOf(handle));
}

/// Reads up to \p length bytes at \p offset and returns how many it got; 0 at the end or on an error.
std::size_t readSome(std::intptr_t handle, std::uint64_t offset, void *buffer, std::size_t length)
{
  OVERLAPPED at = {};
  at.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
  at.OffsetHigh = static_cast<DWORD>(offset >> 32);
  DWORD count = 0;
  return ReadFile(handleOf(handle), buffer, static_cast<DWORD>(length), &count, &at) ? count : 0;
}

#else

constexpr std::intptr_t CLOSED = -1;

std::intptr_t openForReading(const std::filesystem::path &path, std::uint64_t &size)
{
#  ifdef __ANDROID__
  // off_t has 32 bits in 32-bit Android processes.
  using Status = struct stat64;
  const auto status = [](int descriptor, Status *result) { return fstat64(descriptor, result); };
#  else
  using Status = struct stat;
  const auto status = [](int descriptor, Status *result) { return fstat(descriptor, result); };
#  endif
  // Without O_NONBLOCK, opening a pipe would wait for somebody to write to it.
  const int descriptor = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if(descriptor < 0)
    return CLOSED;
  Status result;
  if(status(descriptor, &result) != 0 || !S_ISREG(result.st_mode)) {
    ::close(descriptor);
    return CLOSED;
  }
  size = static_cast<std::uint64_t>(result.st_size);
  return descriptor;
}

void closeFile(std::intptr_t handle)
{
  ::close(static_cast<int>(handle));
}

/// Reads up to \p length bytes at \p offset and returns how many it got; 0 at the end or on an error.
std::size_t readSome(std::intptr_t handle, std::uint64_t offset, void *buffer, std::size_t length)
{
  ssize_t count;
  do {
#  ifdef __ANDROID__
    count = pread64(static_cast<int>(handle), buffer, length, static_cast<off64_t>(offset));
#  else
    count = pread(static_cast<int>(handle), buffer, length, static_cast<off_t>(offset));
#  endif
  } while(count < 0 && errno == EINTR);
  return count > 0 ? static_cast<std::size_t>(count) : 0;
}

#endif

}  // namespace

Source::~Source() = default;

FileSource::FileSource(const std::filesystem::path &path) :
  handle_(openForReading(path, size_))
{
}

FileSource::~FileSource()
{
  if(isOpen())
    closeFile(handle_);
}

bool FileSource::isOpen() const
{
  return handle_ != CLOSED;
}

std::uint64_t FileSource::size()
{
  return size_;
}

bool FileSource::read(std::uint64_t offset, void *buffer, std::size_t length)
{
  if(!isOpen())
    return false;
  auto *target = static_cast<unsigned char *>(buffer);
  while(length > 0) {
    const std::size_t count = readSome(handle_, offset, target, std::min(length, MAX_TRANSFER));
    if(count == 0)
      return false;
    offset += count;
    target += count;
    length -= count;
  }
  return true;
}

MemorySource::MemorySource(const void *data, std::size_t size) :
  data_(static_cast<const unsigned char *>(data)),
  size_(size)
{
}

std::uint64_t MemorySource::size()
{
  return size_;
}

bool MemorySource::read(std::uint64_t offset, void *buffer, std::size_t length)
{
  if(offset > size_ || length > size_ - offset)
    return false;
  if(length > 0)
    std::memcpy(buffer, data_ + offset, length);
  return true;
}

}  // namespace tagcomp
