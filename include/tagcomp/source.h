// SPDX-License-Identifier: LGPL-2.1-only
#ifndef TAGCOMP_SOURCE_H
#define TAGCOMP_SOURCE_H

#include <cstddef>
#include <cstdint>
#include <filesystem>

#include <tagcomp/export.h>

namespace tagcomp {

/// Random access to the bytes of a file, wherever they are.
///
/// Implement this to read files that are not on the local disk: a URL answered by range requests, an
/// entry of an archive, a content provider. The library asks for few and rather large ranges
/// (Options::readSize) and never for the same byte twice, so an implementation needs no cache. Images
/// are the exception, because they are not kept: each call of MediaFile::readPicture() can ask for the
/// same one again.
///
/// The library calls a source only from the thread that uses the MediaFile, and it catches nothing:
/// an exception thrown by read() reaches the caller of the MediaFile.
class TAGCOMP_EXPORT Source {
public:
  virtual ~Source();

  /// The number of bytes in the file. It must not change while the source is in use.
  virtual std::uint64_t size() = 0;

  /// Reads the \p length bytes at \p offset into \p buffer and returns whether it got all of them.
  /// The range always lies inside size().
  ///
  /// Returning false ends the reading: what the library has found by then is what it answers, and
  /// MediaFile::isComplete() becomes false. A source can use this to give up on a file whose bytes
  /// have become too expensive.
  virtual bool read(std::uint64_t offset, void *buffer, std::size_t length) = 0;

protected:
  Source() = default;
  Source(const Source &) = default;
  Source &operator=(const Source &) = default;
};

/// A file of the local file system.
class TAGCOMP_EXPORT FileSource final : public Source {
public:
  explicit FileSource(const std::filesystem::path &path);
  ~FileSource() override;

  FileSource(const FileSource &) = delete;
  FileSource &operator=(const FileSource &) = delete;

  /// Whether the file could be opened. A source that is not open has no bytes.
  bool isOpen() const;

  std::uint64_t size() override;
  bool read(std::uint64_t offset, void *buffer, std::size_t length) override;

private:
  std::uint64_t size_ = 0;
  // A file descriptor, or a HANDLE on Windows. Opening sets the size as well, so it comes second.
  std::intptr_t handle_;
};

/// Bytes in memory, which must outlive the source.
class TAGCOMP_EXPORT MemorySource final : public Source {
public:
  MemorySource(const void *data, std::size_t size);

  std::uint64_t size() override;
  bool read(std::uint64_t offset, void *buffer, std::size_t length) override;

private:
  const unsigned char *data_;
  std::size_t size_;
};

}  // namespace tagcomp

#endif
