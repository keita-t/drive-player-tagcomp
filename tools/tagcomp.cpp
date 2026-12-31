// SPDX-License-Identifier: Apache-2.0
//
// Prints what the library reads from files. It is an example of its use as well: everything here goes through the public headers.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <tagcomp/tagcomp.h>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <windows.h>
#endif

namespace {

constexpr std::string_view USAGE =
  "Usage: tagcomp [options] <file>...\n"
  "\n"
  "Prints the tags, the length and the pictures of media files.\n"
  "\n"
  "Options:\n"
  "  --json           print one JSON object per file and line\n"
  "  --cover <file>   write the cover of the last file to <file>\n"
  "  --no-pictures    do not look for pictures\n"
  "  --reads          also print which parts of the file were read\n"
  "  --version        print the version\n"
  "  --help           print this\n";

struct Arguments {
  bool json = false;
  bool pictures = true;
  bool reads = false;
  std::string cover;
  std::vector<std::string> files;
};

/// A file that remembers what is read of it. A source of your own for another place looks much the same.
class RecordingSource final : public tagcomp::Source {
public:
  explicit RecordingSource(const std::filesystem::path &path) : file_(path) {}

  std::uint64_t size() override { return file_.size(); }

  bool read(std::uint64_t offset, void *buffer, std::size_t length) override
  {
    reads.emplace_back(offset, length);
    return file_.read(offset, buffer, length);
  }

  bool isOpen() const { return file_.isOpen(); }

  std::vector<std::pair<std::uint64_t, std::size_t>> reads;

private:
  tagcomp::FileSource file_;
};

/// The arguments are UTF-8 on every system.
std::filesystem::path pathOf(const std::string &utf8)
{
#ifdef __cpp_char8_t
  return std::u8string(utf8.begin(), utf8.end());
#else
  return std::filesystem::u8path(utf8);
#endif
}

std::string jsonString(std::string_view text)
{
  std::string out = "\"";
  for(const char c : text) {
    if(c == '"' || c == '\\') {
      out += '\\';
      out += c;
    }
    else if(static_cast<unsigned char>(c) < 0x20) {
      char escaped[8];
      std::snprintf(escaped, sizeof escaped, "\\u%04x", static_cast<unsigned>(c));
      out += escaped;
    }
    else {
      out += c;
    }
  }
  return out + '"';
}

std::string field(std::string_view name, std::string_view value)
{
  return ',' + jsonString(name) + ':' + jsonString(value);
}

std::string toJson(const std::string &path, tagcomp::MediaFile *media, const Arguments &arguments, const RecordingSource &source)
{
  std::string out = "{\"file\":" + jsonString(path);
  if(!media) {
    out += ",\"format\":null";
  }
  else {
    out += field("format", nameOf(media->format()));
    if(const auto duration = media->duration())
      out += ",\"durationMs\":" + std::to_string(duration->count());
    out += ",\"tags\":[";
    std::string separator;
    for(const tagcomp::Tag &tag : media->tags()) {
      out += separator + "{\"name\":" + jsonString(tag.name) + field("value", tag.value) + field("form", nameOf(tag.form)) +
             field("nativeName", tag.nativeName);
      if(!tag.language.empty())
        out += field("language", tag.language);
      out += '}';
      separator = ",";
    }
    out += ']';
    if(const auto year = media->tags().year())
      out += ",\"year\":" + std::to_string(*year);
    if(arguments.pictures) {
      out += ",\"pictures\":[";
      separator.clear();
      const std::vector<tagcomp::Picture> &pictures = media->pictures();
      const tagcomp::Picture *const cover = media->cover();
      for(const tagcomp::Picture &picture : pictures) {
        out += separator + "{\"type\":" + std::to_string(static_cast<int>(picture.type)) + field("mimeType", picture.mimeType) +
               field("description", picture.description) + field("fileName", picture.fileName) +
               ",\"size\":" + std::to_string(picture.size) + ",\"isCover\":" + (&picture == cover ? "true" : "false") + '}';
        separator = ",";
      }
      out += ']';
    }
    out += std::string(",\"isComplete\":") + (media->isComplete() ? "true" : "false");
  }
  if(arguments.reads) {
    out += ",\"reads\":[";
    std::string separator;
    for(const auto &[offset, length] : source.reads) {
      out += separator + '[' + std::to_string(offset) + ',' + std::to_string(length) + ']';
      separator = ",";
    }
    out += ']';
  }
  return out + '}';
}

void printText(const std::string &path, tagcomp::MediaFile *media, const Arguments &arguments, const RecordingSource &source)
{
  std::cout << path << '\n';
  if(!media) {
    std::cout << "  not a file this library reads\n";
  }
  else {
    std::cout << "  Format: " << nameOf(media->format()) << '\n';
    if(const auto duration = media->duration()) {
      const auto milliseconds = duration->count();
      char text[64];
      std::snprintf(text, sizeof text, "%lld:%02lld:%02lld.%03lld", static_cast<long long>(milliseconds / 3600000),
                    static_cast<long long>(milliseconds / 60000 % 60), static_cast<long long>(milliseconds / 1000 % 60),
                    static_cast<long long>(milliseconds % 1000));
      std::cout << "  Length: " << text << '\n';
    }
    for(const tagcomp::Tag &tag : media->tags()) {
      std::cout << "  " << (tag.name.empty() ? "(" + tag.nativeName + ")" : tag.name) << ": " << tag.value << "  ["
                << nameOf(tag.form) << ", " << tag.nativeName << (tag.language.empty() ? "" : ", " + tag.language) << "]\n";
    }
    if(arguments.pictures) {
      for(const tagcomp::Picture &picture : media->pictures()) {
        std::cout << "  Picture: " << (picture.mimeType.empty() ? "unknown type" : picture.mimeType) << ", " << picture.size
                  << " bytes" << (picture.type == tagcomp::PictureType::FrontCover ? ", front cover" : "")
                  << (picture.fileName.empty() ? "" : ", " + picture.fileName) << '\n';
      }
    }
  }
  if(arguments.reads) {
    for(const auto &[offset, length] : source.reads)
      std::cout << "  Read " << length << " bytes at " << offset << '\n';
  }
}

/// Writes the cover of \p media, which was read from \p path, to \p target. Says why if it cannot.
bool writeCover(tagcomp::MediaFile *media, const std::string &path, const std::string &target)
{
  const tagcomp::Picture *cover = media ? media->cover() : nullptr;
  if(!cover) {
    std::cerr << "tagcomp: no cover to write in " << path << '\n';
    return false;
  }
  const std::vector<std::uint8_t> image = media->readPicture(*cover);
  if(image.empty()) {
    std::cerr << "tagcomp: cannot read the cover of " << path << '\n';
    return false;
  }
  // Opening the target empties it, so that comes after everything that can fail before.
  std::ofstream out(pathOf(target), std::ios::binary);
  out.write(reinterpret_cast<const char *>(image.data()), static_cast<std::streamsize>(image.size()));
  // A full disk can show only when the buffer is written.
  out.close();
  if(!out) {
    std::cerr << "tagcomp: cannot write " << target << '\n';
    return false;
  }
  return true;
}

/// Whether both paths lead to the same file, which can have several names. A file that is not there is not the same as another.
bool isSameFile(const std::string &a, const std::string &b)
{
  std::error_code error;
  return std::filesystem::equivalent(pathOf(a), pathOf(b), error);
}

int run(const std::vector<std::string> &words)
{
  Arguments arguments;
  for(std::size_t i = 0; i < words.size(); ++i) {
    const std::string &word = words[i];
    if(word == "--json")
      arguments.json = true;
    else if(word == "--no-pictures")
      arguments.pictures = false;
    else if(word == "--reads")
      arguments.reads = true;
    else if(word == "--cover" && i + 1 < words.size())
      arguments.cover = words[++i];
    else if(word == "--version") {
      std::cout << "tagcomp " << TAGCOMP_VERSION_STRING << '\n';
      return EXIT_SUCCESS;
    }
    else if(word == "--help") {
      std::cout << USAGE;
      return EXIT_SUCCESS;
    }
    else if(word.rfind("--", 0) == 0) {
      std::cerr << "tagcomp: unknown option or missing value: " << word << '\n' << USAGE;
      return EXIT_FAILURE;
    }
    else
      arguments.files.push_back(word);
  }
  if(arguments.files.empty()) {
    std::cerr << USAGE;
    return EXIT_FAILURE;
  }
  for(const std::string &path : arguments.files) {
    if(!arguments.cover.empty() && isSameFile(path, arguments.cover)) {
      std::cerr << "tagcomp: the cover would replace " << path << '\n';
      return EXIT_FAILURE;
    }
  }

  bool succeeded = true;
  for(const std::string &path : arguments.files) {
    RecordingSource source(pathOf(path));
    if(!source.isOpen()) {
      std::cerr << "tagcomp: cannot open " << path << '\n';
      succeeded = false;
      continue;
    }
    auto opened = tagcomp::MediaFile::open(source);
    tagcomp::MediaFile *const media = opened ? &*opened : nullptr;
    if(arguments.json)
      std::cout << toJson(path, media, arguments, source) << '\n';
    else
      printText(path, media, arguments, source);
    if(!media)
      succeeded = false;
    if(!arguments.cover.empty() && &path == &arguments.files.back() && !writeCover(media, path, arguments.cover))
      succeeded = false;
  }
  return succeeded ? EXIT_SUCCESS : EXIT_FAILURE;
}

}  // namespace

#ifdef _WIN32

int wmain(int count, wchar_t **words)
{
  std::vector<std::string> arguments;
  for(int i = 1; i < count; ++i) {
    const auto utf8 = std::filesystem::path(words[i]).u8string();
    arguments.emplace_back(utf8.begin(), utf8.end());
  }
  // A console shows UTF-8 only when it is told to.
  const UINT codePage = GetConsoleOutputCP();
  SetConsoleOutputCP(CP_UTF8);
  const int status = run(arguments);
  std::cout.flush();
  SetConsoleOutputCP(codePage);
  return status;
}

#else

int main(int count, char **words)
{
  return run(std::vector<std::string>(words + 1, words + count));
}

#endif
