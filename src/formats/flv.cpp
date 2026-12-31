// SPDX-License-Identifier: Apache-2.0
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

// "FLV", a version, flags and the size of this header.
constexpr std::uint64_t FILE_HEADER_SIZE = 9;
// A type, the size of the data, a time and the number of a stream.
constexpr std::uint64_t TAG_HEADER_SIZE = 11;
// Every tag is followed by its size.
constexpr std::uint64_t TAG_SIZE_SIZE = 4;

constexpr unsigned SCRIPT_DATA = 18;

// Tags looked at from the start: onMetaData is the first one a muxer writes.
constexpr int MAX_TAGS = 8;

/// The values of a script tag, in the Action Message Format 0. Only numbers and strings are of interest, everything else is
/// skipped by its own encoding.
class ScriptData {
public:
  struct Value {
    std::optional<double> number;
    std::optional<std::string> text;
  };
  using Properties = std::vector<std::pair<std::string, Value>>;

  explicit ScriptData(ByteView data) : data_(data) {}

  /// The properties of an \c onMetaData call: its name and then an array or an object. Nothing if this is another call.
  std::optional<Properties> metaData()
  {
    Value name;
    if(!value(0, &name) || name.text != "onMetaData")
      return std::nullopt;
    const std::uint8_t type = data_[position_];
    if(type != EcmaArray && type != Object)
      return std::nullopt;
    // An array states how many properties it has, which nobody relies on.
    position_ += type == EcmaArray ? 5 : 1;
    Properties found;
    properties(1, &found);
    return found;
  }

private:
  enum Type {
    Number = 0x00, Boolean = 0x01, String = 0x02, Object = 0x03, Null = 0x05, Undefined = 0x06, Reference = 0x07,
    EcmaArray = 0x08, ObjectEnd = 0x09, StrictArray = 0x0A, Date = 0x0B, LongString = 0x0C,
  };

  // How deep values can be nested. The index of the keyframes is an object with arrays.
  static constexpr int MAX_DEPTH = 8;

  /// Goes past the value at the current position and puts it into \p found, if that is given. Returns false if it is cut off, unknown or
  /// nested too deep: then it is not known either where the next one starts.
  bool value(int depth, Value *found)
  {
    if(depth > MAX_DEPTH || !data_.has(position_, 1))
      return false;
    const std::uint8_t type = data_[position_++];
    const std::size_t start = position_;
    switch(type) {
    case Number:
      if(!skip(8))
        return false;
      if(found)
        found->number = doubleOf(data_.be64(start));
      return true;
    case String:
    case LongString: {
      const std::size_t lengthSize = type == String ? 2 : 4;
      const auto length = static_cast<std::size_t>(data_.be(start, lengthSize));
      if(!skip(lengthSize) || !skip(length))
        return false;
      if(found)
        found->text = fromUtf8(data_.sub(start + lengthSize, length));
      return true;
    }
    case Object:
      return properties(depth + 1, nullptr);
    case EcmaArray:
      return skip(4) && properties(depth + 1, nullptr);
    case StrictArray: {
      if(!skip(4))
        return false;
      const std::uint32_t count = data_.be32(start);
      for(std::uint32_t i = 0; i < count; ++i) {
        if(!value(depth + 1, nullptr))
          return false;
      }
      return true;
    }
    case Null:
    case Undefined:
      return true;
    case Boolean:
      return skip(1);
    case Reference:
      return skip(2);
    case Date:
      return skip(10);
    default:
      return false;
    }
  }

  /// Reads names and values up to the end of an object and adds them to \p found, if that is given. Returns whether it got to the end;
  /// what was read before stays in \p found.
  bool properties(int depth, Properties *found)
  {
    while(data_.has(position_, 3)) {
      const std::size_t length = data_.be16(position_);
      if(length == 0 && data_[position_ + 2] == ObjectEnd)
        return skip(3);
      if(!data_.has(position_ + 2, length))
        return false;
      std::string name = found ? fromUtf8(data_.sub(position_ + 2, length)) : std::string();
      position_ += 2 + length;
      Value read;
      if(!value(depth, found ? &read : nullptr))
        return false;
      if(found)
        found->emplace_back(std::move(name), std::move(read));
    }
    return false;
  }

  bool skip(std::size_t size)
  {
    if(!data_.has(position_, size))
      return false;
    position_ += size;
    return true;
  }

  ByteView data_;
  std::size_t position_ = 0;
};

/// Flash Video.
///
/// A file is a list of tags with audio, video and script data. A muxer puts what it knows about the file into the first one, as the
/// properties of \c onMetaData. The format has no place for a picture.
class FlvReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    const auto header = in_.read(0, FILE_HEADER_SIZE);
    if(!header)
      return false;
    std::uint64_t position = ByteView(*header).be32(5) + TAG_SIZE_SIZE;
    for(int i = 0; i < MAX_TAGS; ++i) {
      const auto bytes = in_.read(position, TAG_HEADER_SIZE);
      if(!bytes)
        break;
      const ByteView tag(*bytes);
      const std::uint64_t size = tag.be(1, 3);
      // The bits above the type mark a tag that is encrypted.
      if((tag[0] & 0x1F) == SCRIPT_DATA) {
        if(const auto data = in_.readText(position + TAG_HEADER_SIZE, size)) {
          if(const auto properties = ScriptData(*data).metaData()) {
            take(*properties);
            break;
          }
        }
      }
      position += TAG_HEADER_SIZE + size + TAG_SIZE_SIZE;
    }
    return true;
  }

private:
  void take(const ScriptData::Properties &properties)
  {
    TagBlock block(tags_, TagForm::FlvMetadata);
    for(const auto &[name, value] : properties) {
      if(value.text)
        block.add(freeFormName(name), name, *value.text);
      // Seconds. A live stream states zero.
      else if(value.number && !duration() && equalsIgnoringCase(name, "duration"))
        setDuration(*value.number * 1000.0);
    }
  }
};

}  // namespace

std::unique_ptr<FormatReader> makeFlvReader(Reader &in)
{
  return std::make_unique<FlvReader>(in);
}

}  // namespace tagcomp
