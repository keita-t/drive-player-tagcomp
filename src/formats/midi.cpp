// SPDX-License-Identifier: Apache-2.0
#include "formats/midi.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "core/text.h"
#include "formats/formatreader.h"

namespace tagcomp {

namespace {

// A name of four characters and the size of the data.
constexpr std::uint64_t CHUNK_HEADER_SIZE = 8;

// Chunks looked at. The number of tracks has 16 bits. The specification asks to skip chunks of other kinds, which hardly any file has.
constexpr int MAX_CHUNKS = 65536;
constexpr int MAX_OTHER_CHUNKS = 64;

// The events of a file are all read, because its length is only known at the end of each track. Files are a few hundred KiB at
// most, but for some made to be as large as possible.
constexpr std::uint64_t MAX_EVENTS_SIZE = 32 * 1024 * 1024;

enum MetaEvent { Text = 0x01, Copyright = 0x02, TrackName = 0x03, EndOfTrack = 0x2F, Tempo = 0x51 };

/// A Standard MIDI File, by itself or inside another file.
///
/// It is a header and one or more tracks with events, whose times are counted in ticks since the event before. How long a tick is
/// depends on the tempo, which events of any track can change. The first track names the whole: its name is that of the piece.
class MidiFile {
public:
  MidiFile(Reader &in, std::uint64_t offset, std::uint64_t end, TagBlock &block) : in_(in), offset_(offset), end_(end), block_(block) {}

  std::optional<double> read()
  {
    // The format, the number of tracks, and how time is divided.
    constexpr std::uint64_t HEADER_SIZE = CHUNK_HEADER_SIZE + 6;
    const auto header = has(offset_, HEADER_SIZE) ? in_.read(offset_, HEADER_SIZE) : std::nullopt;
    if(!header || !ByteView(*header).contains("MThd"))
      return std::nullopt;
    const std::uint16_t division = ByteView(*header).be16(CHUNK_HEADER_SIZE + 4);
    std::uint64_t position = offset_ + CHUNK_HEADER_SIZE + ByteView(*header).be32(4);
    std::uint64_t eventsSize = 0;
    std::uint64_t length = 0;
    bool isWhole = true;
    bool isFirst = true;
    int others = 0;
    for(int i = 0; i < MAX_CHUNKS; ++i) {
      const auto chunk = has(position, CHUNK_HEADER_SIZE) ? in_.read(position, CHUNK_HEADER_SIZE) : std::nullopt;
      if(!chunk) {
        // The end of the file, unless the source has failed. Then there can be more tracks.
        isWhole = in_.isComplete();
        break;
      }
      position += CHUNK_HEADER_SIZE;
      const std::uint64_t size = std::min<std::uint64_t>(ByteView(*chunk).be32(4), end_ - position);
      if(ByteView(*chunk).contains("MTrk")) {
        eventsSize += size;
        const auto events = eventsSize <= MAX_EVENTS_SIZE ? in_.readOnce(position, static_cast<std::size_t>(size)) : std::nullopt;
        if(!events) {
          // The track that was left out could be the longest.
          isWhole = false;
          break;
        }
        length = std::max(length, readTrack(*events, isFirst));
        isFirst = false;
      }
      else if(++others > MAX_OTHER_CHUNKS) {
        isWhole = false;
        break;
      }
      position += size;
    }
    return isWhole ? milliseconds(length, division) : 0;
  }

private:
  /// Whether \p length bytes at \p position are a part of the file.
  bool has(std::uint64_t position, std::uint64_t length) const { return position <= end_ && length <= end_ - position; }

  /// Reads the events of a track and returns the time of the last one in ticks.
  std::uint64_t readTrack(ByteView events, bool isFirst)
  {
    std::uint64_t time = 0;
    std::size_t position = 0;
    std::uint8_t channelStatus = 0;
    // A number of up to four bytes, 7 bits each.
    const auto number = [&]() -> std::optional<std::uint32_t> {
      std::uint32_t value = 0;
      for(int i = 0; i < 4; ++i) {
        if(!events.has(position, 1))
          return std::nullopt;
        const std::uint8_t byte = events[position++];
        value = value << 7 | (byte & 0x7F);
        if(!(byte & 0x80))
          return value;
      }
      return std::nullopt;
    };
    while(events.has(position, 1)) {
      const auto delta = number();
      if(!delta)
        break;
      time += *delta;
      // An event without a status has that of the last one on a channel. A text or a system message in between should
      // end that, but files that go on regardless are played as they are meant.
      std::uint8_t status = channelStatus;
      if(events[position] & 0x80)
        status = events[position++];
      if(status == 0xFF) {
        const std::uint8_t type = events[position++];
        const auto length = number();
        if(!length || !events.has(position, *length))
          break;
        const ByteView data = events.sub(position, *length);
        position += *length;
        if(type == EndOfTrack)
          break;
        if(type == Tempo && data.size() == 3)
          tempos_.emplace_back(time, static_cast<std::uint32_t>(data.be(0, 3)));
        else if(isFirst && (type == TrackName || type == Copyright || type == Text) && in_.takeText(data.size()))
          readText(type, data);
      }
      else if(status == 0xF0 || status == 0xF7) {
        const auto length = number();
        if(!length)
          break;
        position += std::min<std::size_t>(*length, events.size() - position);
      }
      else if(status >= 0x80 && status < 0xF0) {
        channelStatus = status;
        // Changing the programme and the pressure on a channel take one byte, the others two.
        position += status >= 0xC0 && status < 0xE0 ? 1 : 2;
      }
      else {
        break;
      }
    }
    return time;
  }

  /// The specification asks for ASCII. Files have text in the code page of whoever made them, and in UTF-8.
  void readText(std::uint8_t type, ByteView data)
  {
    if(type == TrackName)
      block_.add("TITLE", "Sequence/Track Name", fromUtf8OrLatin1(data));
    else if(type == Copyright)
      block_.add("COPYRIGHT", "Copyright Notice", fromUtf8OrLatin1(data));
    else
      block_.add("COMMENT", "Text Event", fromUtf8OrLatin1(data));
  }

  /// The time of \p ticks, which are a fraction of a quarter note or, for a file made for film, of a picture.
  double milliseconds(std::uint64_t ticks, std::uint16_t division)
  {
    if(division & 0x8000) {
      // The rate is stored as a negative number, of which -29 means 29.97.
      const int stated = 256 - (division >> 8);
      const double pictures = stated == 29 ? 30000.0 / 1001.0 : stated;
      const int ticksPerPicture = division & 0xFF;
      return ticksPerPicture > 0 ? static_cast<double>(ticks) * 1000.0 / (pictures * ticksPerPicture) : 0;
    }
    if(division == 0)
      return 0;
    std::stable_sort(tempos_.begin(), tempos_.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    // Microseconds per quarter note: 120 of them a minute until the first change.
    double tempo = 500000;
    double microseconds = 0;
    std::uint64_t time = 0;
    for(const auto &[changed, next] : tempos_) {
      if(changed >= ticks)
        break;
      microseconds += static_cast<double>(changed - time) * tempo / division;
      time = changed;
      tempo = next;
    }
    return (microseconds + static_cast<double>(ticks - time) * tempo / division) / 1000.0;
  }

  Reader &in_;
  const std::uint64_t offset_;
  const std::uint64_t end_;
  TagBlock &block_;
  // The changes of the tempo: when, and to how many microseconds per quarter note.
  std::vector<std::pair<std::uint64_t, std::uint32_t>> tempos_;
};

class MidiReader final : public FormatReader {
public:
  using FormatReader::FormatReader;

  bool read() override
  {
    TagBlock block(tags_, TagForm::MidiEvents);
    const auto length = readMidi(in_, 0, in_.size(), block);
    if(length)
      setDuration(*length);
    return length.has_value();
  }
};

}  // namespace

std::optional<double> readMidi(Reader &in, std::uint64_t offset, std::uint64_t end, TagBlock &block)
{
  return MidiFile(in, offset, end, block).read();
}

std::unique_ptr<FormatReader> makeMidiReader(Reader &in)
{
  return std::make_unique<MidiReader>(in);
}

}  // namespace tagcomp
