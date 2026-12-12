/* fwcheck_test.cpp - build 72: the flash check at boot.
 *
 * The pure part of gpsdo_build.cpp is lifted out by extract.py: the CRC that
 * reads the reference word as erased, the word recorded for a CRC, and the
 * verdict from the word as read. Here it runs against an image in an array,
 * through what a board goes through: an upload (the word erased), the first
 * boot (the word recorded), later boots, a bit flipped in the program or in
 * the word itself, and an upload of another image. */
#include "common.h"
#include <vector>

typedef enum { FW_CHECK_OK = 0, FW_CHECK_RECORDED, FW_CHECK_FAILED, FW_CHECK_NOT_DONE } fw_check_t;
#include "fwcheck.inc"

/* The plain CRC-32 (zlib's), bitwise, as the reference. */
static uint32_t crc_ref(const uint8_t *p, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) { c ^= p[i]; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
    return ~c;
}

/* One boot, as fw_flash_check() runs it: CRC with the word read as erased,
 * the verdict, and on the first boot the word written - by programming, which
 * can only clear bits, as flash does. */
static fw_check_t boot(std::vector<uint8_t> &img, uint32_t at, uint32_t *crc_out)
{
    const uint32_t crc = fw_crc_skip(img.data(), (uint32_t)img.size(), at);
    uint32_t word; memcpy(&word, &img[at], 4);
    const fw_check_t d = fw_check_decide(word, crc);
    if (d == FW_CHECK_RECORDED) { uint32_t w = fw_ref_word(crc) & word; memcpy(&img[at], &w, 4); }
    if (crc_out) *crc_out = crc;
    return d;
}

static std::vector<uint8_t> image(size_t n, uint32_t at, unsigned seed)
{
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; i++) { seed = seed * 1103515245u + 12345u; v[i] = (uint8_t)(seed >> 16); }
    memset(&v[at], 0xFF, 4);                     /* the word, as in the file */
    return v;
}

int main()
{
    /* ---- the CRC ---- */
    CHECK(fw_crc_skip((const uint8_t *)"123456789", 9, 9) == 0xCBF43926u, "the nibble CRC is the standard CRC-32 (check value CBF43926)");
    { std::vector<uint8_t> v = image(332184, 200000, 7);
      const uint32_t file = crc_ref(v.data(), v.size());
      CHECK(fw_crc_skip(v.data(), (uint32_t)v.size(), 200000) == file, "with the word read as erased, the CRC is the plain CRC-32 of the image as uploaded");
      v[200001] = 0x12;
      CHECK(fw_crc_skip(v.data(), (uint32_t)v.size(), 200000) == file, "...and stays so whatever the word holds");
      CHECK(fw_crc_skip(v.data(), (uint32_t)v.size(), (uint32_t)v.size()) != file, "with no word to skip, a changed word changes the CRC");
      std::vector<uint8_t> w = image(4096, 0, 3); uint32_t c0 = crc_ref(w.data(), w.size()); w[0] = 0;
      CHECK(fw_crc_skip(w.data(), 4096, 0) == c0, "a word at offset 0 is read as erased");
      std::vector<uint8_t> e = image(4096, 4092, 3); uint32_t c1 = crc_ref(e.data(), e.size()); e[4095] = 0;
      CHECK(fw_crc_skip(e.data(), 4096, 4092) == c1, "...and so is one in the last four bytes"); }

    /* ---- the life of a board ---- */
    const uint32_t AT = 123456;
    std::vector<uint8_t> img = image(332184, AT, 1);
    uint32_t c1 = 0, c2 = 0, c3 = 0;
    CHECK(boot(img, AT, &c1) == FW_CHECK_RECORDED, "first boot after an upload: the CRC is recorded");
    uint32_t word; memcpy(&word, &img[AT], 4);
    CHECK(word == c1, "...into the word itself");
    CHECK(boot(img, AT, &c2) == FW_CHECK_OK && c2 == c1, "the next boot finds the same CRC: OK");
    CHECK(boot(img, AT, nullptr) == FW_CHECK_OK, "...and the one after");

    std::vector<uint8_t> bad = img; bad[5000] ^= 0x10;
    CHECK(boot(bad, AT, &c3) == FW_CHECK_FAILED && c3 != c1, "one bit flipped in the program: FAILED");
    bad = img; bad[332183] ^= 0x01;
    CHECK(boot(bad, AT, nullptr) == FW_CHECK_FAILED, "...in its last byte: FAILED");
    bad = img; memset(&bad[100000], 0xFF, 16384);
    CHECK(boot(bad, AT, nullptr) == FW_CHECK_FAILED, "a sector's worth erased: FAILED");
    bad = img; bad[AT + 2] ^= 0x04;
    CHECK(boot(bad, AT, nullptr) == FW_CHECK_FAILED, "one bit flipped in the recorded word: FAILED");

    /* an upload: the sector is erased and the new image written - word erased */
    std::vector<uint8_t> next = image(332000, 99999 & ~3u, 2);
    CHECK(boot(next, 99999 & ~3u, nullptr) == FW_CHECK_RECORDED, "another image uploaded: recorded again, not FAILED");
    CHECK(boot(next, 99999 & ~3u, nullptr) == FW_CHECK_OK, "...and checked from then on");
    std::vector<uint8_t> same = image(332184, AT, 1);
    CHECK(boot(same, AT, nullptr) == FW_CHECK_RECORDED && boot(same, AT, nullptr) == FW_CHECK_OK, "the same image uploaded again: recorded, then OK");

    /* the one CRC that cannot be stored as itself */
    CHECK(fw_ref_word(0xFFFFFFFFu) == 0u && fw_ref_word(0x1234u) == 0x1234u, "a CRC of FFFFFFFF is recorded as 0, any other as itself");
    CHECK(fw_check_decide(0u, 0xFFFFFFFFu) == FW_CHECK_OK, "...and found again as OK");
    CHECK(fw_check_decide(0xFFFFFFFFu, 0xFFFFFFFFu) == FW_CHECK_RECORDED, "an erased word is always a first boot, never OK");
    CHECK(fw_check_decide(0x1234u, 0x1235u) == FW_CHECK_FAILED, "a different word is FAILED");

    printf("fwcheck: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
