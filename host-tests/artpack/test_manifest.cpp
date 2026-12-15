// host-tests/artpack: the art list Reading Quest and PET download from
// (src/apps_local/art/ArtManifest.cpp).
#include <cstdio>
#include <cstring>
#include <string>

#include "ArtManifest.h"

static int checks = 0, failed = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    ++checks;                                                     \
    if (!(cond)) {                                                \
      ++failed;                                                   \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                             \
  } while (0)

static bool parseText(const std::string& text, artpack::Manifest& m, char* error = nullptr, size_t n = 0) {
  char local[80];
  return artpack::parse(text.data(), text.size(), m, error ? error : local, error ? n : sizeof(local));
}

int main() {
  static artpack::Manifest m;

  // A good list, with a comment, a blank line and CRLF endings.
  const std::string good =
      "# CrossRetro art, release art-2\r\n"
      "quest graphics.bin 1234567 0A1B2C3D\r\n"
      "\r\n"
      "quest text-en.bin 117000 deadbeef\n"
      "pet graphics.bin 2048 00000001\n";
  CHECK(parseText(good, m));
  CHECK(m.count == 3);
  CHECK(std::strcmp(m.files[0].pack, "quest") == 0);
  CHECK(std::strcmp(m.files[0].name, "graphics.bin") == 0);
  CHECK(m.files[0].bytes == 1234567u);
  CHECK(m.files[0].crc32 == 0x0A1B2C3Du);
  CHECK(m.files[1].crc32 == 0xDEADBEEFu);
  CHECK(artpack::fileCount(m, "quest") == 2);
  CHECK(artpack::fileCount(m, "pet") == 1);
  CHECK(artpack::totalBytes(m, "quest") == 1234567u + 117000u);
  char asset[80];
  CHECK(artpack::assetName(m.files[2], asset, sizeof(asset)) && std::strcmp(asset, "pet-graphics.bin") == 0);
  CHECK(!artpack::assetName(m.files[2], asset, 8));

  // Archives: a name ending in ".zip" is unpacked, anything else is kept.
  {
    artpack::File zip{}, plain{}, bare{}, upper{};
    std::strcpy(zip.name, "quest.zip");
    std::strcpy(plain.name, "graphics.bin");
    std::strcpy(bare.name, ".zip");
    std::strcpy(upper.name, "quest.ZIP");
    CHECK(artpack::isArchive(zip));
    CHECK(!artpack::isArchive(plain));
    CHECK(!artpack::isArchive(bare));
    CHECK(!artpack::isArchive(upper));
    // Zip entries must be plain names: the unpacker refuses anything with a folder.
    CHECK(!artpack::safeName("sub/file.bin"));
    CHECK(!artpack::safeName("../file.bin"));
    CHECK(!artpack::safeName("..\\file.bin"));
    CHECK(artpack::safeName("lang_en.txt"));
  }
  {
    static artpack::Manifest z;
    CHECK(parseText("quest quest.zip 34000000 0a1b2c3d\npet pet.zip 10000000 00000001\n", z));
    CHECK(z.count == 2 && artpack::fileCount(z, "quest") == 1 && artpack::isArchive(z.files[0]));
    char asset[64];
    CHECK(artpack::assetName(z.files[1], asset, sizeof(asset)) && std::strcmp(asset, "pet-pet.zip") == 0);
  }

  // Folders are fixed in the firmware, never read from the list.
  CHECK(std::strcmp(artpack::folderFor("quest"), "/apps/reading-adventure-v2/") == 0);
  CHECK(std::strcmp(artpack::folderFor("pet"), "/apps/pet-v2/") == 0);
  CHECK(artpack::folderFor("gameboy") == nullptr);
  CHECK(artpack::folderFor(nullptr) == nullptr);

  // Names that could leave the folder, or are odd, are refused.
  CHECK(artpack::safeName("graphics.bin"));
  CHECK(artpack::safeName("bestiary-outfits_2.json"));
  CHECK(!artpack::safeName("../graphics.bin"));
  CHECK(!artpack::safeName("a/b.bin"));
  CHECK(!artpack::safeName("a\\b.bin"));
  CHECK(!artpack::safeName(".hidden"));
  CHECK(!artpack::safeName(""));
  CHECK(!artpack::safeName("a:b"));
  CHECK(!artpack::safeName(std::string(artpack::kMaxName, 'a').c_str()));

  // Each bad line fails the whole list, and says which line.
  char error[80];
  CHECK(!parseText("quest ../x.bin 10 00000000\n", m, error, sizeof(error)));
  CHECK(std::strstr(error, "line 1") != nullptr);
  CHECK(!parseText("# ok\nzelda x.bin 10 00000000\n", m, error, sizeof(error)));
  CHECK(std::strstr(error, "line 2") != nullptr);
  CHECK(!parseText("quest x.bin 0 00000000\n", m));                            // empty file
  CHECK(!parseText("quest x.bin -5 00000000\n", m));                           // not a number
  CHECK(!parseText("quest x.bin 4294967296 00000000\n", m));                   // over 32 bits
  CHECK(!parseText("quest x.bin 10 0000000\n", m));                            // 7 hex digits
  CHECK(!parseText("quest x.bin 10 0000000g\n", m));                           // not hex
  CHECK(!parseText("quest x.bin 10\n", m));                                    // missing crc
  CHECK(!parseText("quest x.bin 10 00000000 extra\n", m));                     // extra word
  CHECK(!parseText("quest x.bin 10 00000000\nquest x.bin 10 00000000\n", m));  // twice
  CHECK(parseText("quest x.bin 10 00000000\npet x.bin 10 00000000\n", m));     // same name, two packs
  CHECK(parseText("", m) && m.count == 0);
  CHECK(parseText("# only a comment", m) && m.count == 0);

  std::string many;
  for (int i = 0; i <= artpack::kMaxFiles; ++i) many += "pet f" + std::to_string(i) + ".bin 1 00000000\n";
  CHECK(!parseText(many, m));
  std::string big(artpack::kMaxListBytes + 1, '#');
  CHECK(!parseText(big, m));

  // CRC-32 matches zlib's (python3 -c "import zlib;print(hex(zlib.crc32(b'123456789')))").
  const char* nine = "123456789";
  CHECK(artpack::crc32(0, reinterpret_cast<const uint8_t*>(nine), 9) == 0xCBF43926u);
  const uint32_t half = artpack::crc32(0, reinterpret_cast<const uint8_t*>(nine), 4);
  CHECK(artpack::crc32(half, reinterpret_cast<const uint8_t*>(nine) + 4, 5) == 0xCBF43926u);
  CHECK(artpack::crc32(0, nullptr, 0) == 0);

  char size[24];
  artpack::formatBytes(29360128, size, sizeof(size));
  CHECK(std::strcmp(size, "28.0 MB") == 0);
  artpack::formatBytes(1500, size, sizeof(size));
  CHECK(std::strcmp(size, "2 KB") == 0);

  std::printf("%d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
