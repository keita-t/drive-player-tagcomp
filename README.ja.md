# tagcomp

[![ビルド](https://github.com/keita-t/drive-player-tagcomp/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/keita-t/drive-player-tagcomp/actions/workflows/build.yml?query=branch%3Amain)
[![coverage](https://codecov.io/github/keita-t/drive-player-tagcomp/graph/badge.svg?branch=main)](https://app.codecov.io/github/keita-t/drive-player-tagcomp)
[![Release](https://img.shields.io/github/v/release/keita-t/drive-player-tagcomp)](https://github.com/keita-t/drive-player-tagcomp/releases/latest)
[![ライセンス](https://img.shields.io/github/license/keita-t/drive-player-tagcomp)](LICENSE)

[English](README.md) | 日本語

メディアファイルのタグ、画像、長さを読む C++17 のライブラリです。対応するライブラリが少ない形式を中心に対応します。標準ライブラリ以外には依存しません。
読み取り元は、ディスク上のファイル、メモリー上のデータのほか、自分で class を書けばどこにあるデータでも構いません。

```cpp
#include <iostream>
#include <tagcomp/tagcomp.h>

int main()
{
  auto file = tagcomp::MediaFile::open("concert.mkv");
  if(!file)
    return 1;  // 対応していない形式

  const tagcomp::Tags &tags = file->tags();
  std::cout << tags.text("TITLE") << " by " << tags.text("ARTIST") << '\n';
  if(const auto year = tags.year())
    std::cout << "from " << *year << '\n';
  if(const auto length = file->duration())
    std::cout << length->count() / 1000 << " seconds\n";
  if(const tagcomp::Picture *cover = file->cover()) {
    const std::vector<std::uint8_t> image = file->readPicture(*cover);
    std::cout << cover->mimeType << ", " << image.size() << " bytes\n";
  }
}
```

このライブラリは読み取り専用です。ファイルに書き込む関数はありません。

## 読み取る内容

| 形式 | タグ | 画像 | 長さ |
|---|---|---|---|
| Matroska、WebM | 各 level のタグ、segment の title と日付 | 添付画像 | segment の情報 |
| MP4、M4A、QuickTime、3GPP | iTunes の item list、QuickTime の metadata と user data、3GPP asset、ID3v2 | `covr`、ID3v2 | movie header（fragment 形式を除く） |
| WAV、RF64、BW64 | ID3v2、`INFO` list | ID3v2 | 音声データの大きさ |
| Wave64（W64） | ID3v2、`INFO` list、summary list | ID3v2 | 音声データの大きさ |
| AVI | `INFO` list | | 映像 stream |
| ASF（WMA、WMV） | Content Description、ファイルの属性 | `WM/Picture` | File Properties |
| Ogg（Theora、Ogg Media、Vorbis、Opus、FLAC、Speex） | 各 stream の Vorbis comment | `METADATA_BLOCK_PICTURE` | 各 stream の最後の page |
| Core Audio Format | information chunk | | packet table または音声データの大きさ |
| Flash Video | `onMetaData` | | `onMetaData` |
| RealMedia | content description | | file properties |
| OpenMG audio（OMA） | ID3v2 | ID3v2 | 音声データの大きさ |
| TAK | APEv2 | APEv2 | stream information |
| TwinVQ（VQF） | header の chunk | | 音声データの大きさ |
| Standard MIDI File | 最初の track の名前、著作権表示、text | | event と tempo の変化 |
| RIFF 形式の MIDI（RMI） | `INFO` list、中の MIDI ファイルのタグ | | 中の MIDI ファイルの長さ |
| VGM、VGZ | GD3 | | サンプル数 |
| GYM（header のあるもの） | header の文字列 | | event |

形式は、ファイル名ではなく先頭のバイト列で判定します。`tagcomp::detectFormat()` は、それ以上を読まずに形式だけを返します。VGZ だけは、
約 1 KiB（最大 4 KiB）を読みます。gzip で圧縮したファイルの中身は、伸長してみないと分からないためです。

ゲーム音楽では、ゲーム名が `ALBUM` になります。GD3 タグには、英語名と原語名の両方が入っています。`text()` は英語名を返し、英語名がなければ原語名を
返します。順に取り出せば、両方が得られます。

## タグ

`Tag` は、値の意味と出どころを表します。

| メンバー | 例 | 内容 |
|---|---|---|
| `name` | `ALBUMARTIST` | 値の意味。Vorbis comment と TagLib が使う名前です。ライブラリが意味を知らない値では空です |
| `value` | `Various Artists` | 常に UTF-8 で、空になりません |
| `form` | `TagForm::AsfAttributes` | タグの種類 |
| `nativeName` | `WM/AlbumArtist` | ファイルの中での名前 |
| `language` | `jpn` | ファイルが言語を示している場合の値 |
| `precedence` | `100` | 同じ名前の値の中での優先順位（小さいほど優先） |

`Tags` の使い方は二つあります。順に取り出せば、ライブラリが意味を知らないものも含めて、ファイルにあるすべてのタグが得られます。名前で引けば、使うべき値が
得られます。たとえば MP4 では、iTunes の item list と QuickTime の user data の両方に title がある場合があります。`text()`、`values()`、`number()`、
`year()` は、その中で優先される値を返します。名前の大文字と小文字は区別しません。

主な名前は `TITLE`、`ARTIST`、`ALBUM`、`ALBUMARTIST`、`GENRE`、`DATE`、`TRACKNUMBER`、`DISCNUMBER`、`COMPOSER`、`COMMENT`、`DESCRIPTION`、
`COPYRIGHT`、`LYRICS` です。ファイルの作成日時は `CREATIONTIME` で、作品の日付としては扱いません。書き手が名前を自由に決める形式では、ライブラリが知らない
名前も、大文字にしてそのまま残します。

## ディスク上にないファイル

HTTP のリソース、archive の中のファイル、content provider などから読むには、`Source` を継承します。

```cpp
class HttpSource final : public tagcomp::Source {
public:
  std::uint64_t size() override { return size_; }

  bool read(std::uint64_t offset, void *buffer, std::size_t length) override
  {
    return get(url_, "bytes=" + std::to_string(offset) + '-' + std::to_string(offset + length - 1), buffer, length);
  }
  // ...
};

HttpSource source(url);
auto file = tagcomp::MediaFile::open(source);
```

読み取り元は、開いたファイルより長く残しておきます。`open()` に `std::unique_ptr` で渡せば、ファイルの側が保持します。

遅い読み取り元を前提に作っています。

- 音声や映像のデータは読み飛ばします。
- 小さな読み取りは、`Options::readSize`（64 KiB）単位にまとめます。
- 同じバイトを 2 回要求しません。
- 画像は、求められたときに初めて探します。読んだ画像は保持しないので、`readPicture()` を呼ぶたびに読み直すことがあります。

一般的なファイルでは、読み取りは 1〜5 回です。ただし、MIDI と GYM は長さを知るために全体を読みます。VGZ は、たいてい末尾にあるタグの位置まで
読みます。読み取り元の側で打ち切ることもできます。`read()` が一度 false を返すと、以後は呼ばれません。このとき
`isComplete()` は false になり、それまでに見つかった内容はそのまま使えます。ただし、長さだけは正しくない場合があります。

## 壊れたファイル

壊れている構造と、`Options::maxTagSize` より大きいタグは無視し、残りを読みます。ファイル内の走査にはすべて上限があるので、空の構造が延々と続くファイルでも
早く終わります。変更のたびに、Clang の sanitizer を有効にした fuzzer を実行します。テストでも、途中で切れたファイルと書き換えたファイルで同じ条件を確認します。

Ogg のタグには大きさが記録されておらず、画像もタグの中に入っています。そのため Ogg では、`Options::maxTagSize` は「ファイルの先頭から読む量」になり、
収まらないものは無視します。既定の 1 MiB には、約 780 KB までの画像が収まります。値を大きくすれば、より大きな画像も読めます（4 MiB で約 3.1 MB まで）。
その分、大きな画像を持つファイルでは読む量が増えます。

## 対象外

- ファイルの一部を説明するタグ（Matroska の track や chapter のタグなど）
- sample rate など、音声と映像の属性
- fragment 形式の MP4 の長さ。ファイルに書かれている長さが、一部分だけのものである場合があるためです
- ID3v2 タグの、圧縮または暗号化された frame
- header のない GYM。タグがなく、ほかのファイルと区別もできないためです
- ファイルに記録のない code page の文字列。文字コードを定めていない形式では、UTF-8 として正しければ UTF-8、そうでなければ Latin-1 として読みます
- FLAC や MP3 など、上の container に入っていないファイル。これらは [TagLib](https://taglib.org) が読みます。タグの名前は TagLib の property 名に
  合わせてあるので、並べて使えます。tagcomp は TagLib の一部ではなく、TagLib のコードも含みません

## 使い方

CMake では、自分のビルドの一部にできます。

```cmake
include(FetchContent)
FetchContent_Declare(tagcomp GIT_REPOSITORY https://github.com/keita-t/drive-player-tagcomp GIT_TAG <tag または commit>)
FetchContent_MakeAvailable(tagcomp)
target_link_libraries(your-program PRIVATE tagcomp::tagcomp)
```

インストールしたライブラリは、`find_package(tagcomp)` または `pkg-config tagcomp` で見つかります。ビルド、テスト、インストールの手順は次のとおりです。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build
cmake --install build --prefix /usr/local
```

| オプション | 既定 | 内容 |
|---|---|---|
| `BUILD_SHARED_LIBS` | `OFF` | shared library にする |
| `TAGCOMP_BUILD_TOOLS` | 単独なら `ON` | コマンド `tagcomp` をビルドする |
| `TAGCOMP_BUILD_TESTS` | 単独なら `ON` | テストをビルドする。GoogleTest がなければダウンロードする |
| `TAGCOMP_BUILD_FUZZER` | `OFF` | fuzzer をビルドする。[`fuzz/CMakeLists.txt`](fuzz/CMakeLists.txt) を参照 |
| `TAGCOMP_INSTALL` | 単独なら `ON` | install の規則を作る |

「単独なら `ON`」は、ほかのビルドの一部になっている場合を除いて有効という意味です。テストは、Linux（GCC 9 以降と Clang）と Windows（Visual Studio）で
実行します。macOS でも、GitHub の runner に空きがあれば実行します。32 bit と 64 bit、両方の byte order の processor を含みます。Android は、すべての ABI で
ビルドできることを確認します。

コマンドは、ライブラリが見つけた内容と、そのために読んだ範囲を表示します。

```console
$ tagcomp --reads tests/data/sample.m4a
```

## ライセンス

[Apache License, version 2.0](LICENSE) です。もともとアプリ DrivePlayer のために書いたもので、リポジトリの名前はそこから
付けています。
