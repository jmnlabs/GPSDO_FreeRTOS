/* setbak_test.cpp - build 72: the settings backup, EB and EL.
 *
 * EB prints the stored settings record as lines of hex and EL takes them
 * back; the tuner keeps them in a file between the two. The helpers and the
 * two branches of dispatch() are pulled out of gpsdo_cli.cpp by extract.py
 * and run here against a ring that is one array: what a board prints is fed
 * to a second board, and everything that must not be written is tried. */
#include "common.h"
#include <cctype>


/* ---- what the extracted code touches ---- */
#define SETTINGS_VER        6u
#define SETTINGS_V6_BYTES   376u
#define SETTINGS_MAX_BYTES  ((uint16_t)428)   /* build 72 with SVT / SVA */

static std::vector<std::string> g_out;              /* what the CLI printed */
static void cli_putln(const char *s) { g_out.push_back(s); }
static bool cli_ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return false;
    return *a == *b;
}

/* The ring: one record, or none. */
static std::vector<uint8_t> g_ring;
static int  g_writes = 0, g_recalls = 0;
static bool g_refuse = false;                       /* the store says no */
static uint16_t settings_export(uint8_t *buf, uint16_t max)
{
    if (max < SETTINGS_MAX_BYTES || g_ring.empty()) return 0;
    memset(buf, 0, SETTINGS_MAX_BYTES);
    memcpy(buf, g_ring.data(), g_ring.size());
    return (uint16_t)g_ring.size();
}
static bool settings_import(const uint8_t *buf, uint16_t n)
{
    if (g_refuse || n < SETTINGS_V6_BYTES || n > SETTINGS_MAX_BYTES || buf[0] != SETTINGS_VER) return false;
    g_ring.assign(buf, buf + n);
    g_writes++;
    return true;
}
static void cli_recall_apply(void) { g_recalls++; }

#include "setbak.inc"

/* ---- the test's side ---- */
static void cmd(const std::string &line)            /* as dispatch() splits it */
{
    std::string l = line;
    size_t sp = l.find(' ');
    std::string verb = l.substr(0, sp);
    std::string arg  = sp == std::string::npos ? "" : l.substr(sp + 1);
    std::vector<char> a(arg.begin(), arg.end()); a.push_back('\0');
    sb_dispatch(verb.c_str(), arg.empty() ? nullptr : a.data());
}
static std::vector<uint8_t> record(size_t n)
{
    std::vector<uint8_t> r(n);
    for (size_t i = 0; i < n; i++) r[i] = (uint8_t)(i * 37u + 11u);
    r[0] = SETTINGS_VER;
    return r;
}
static const std::string &last() { static std::string none; return g_out.empty() ? none : g_out.back(); }
/* A second board: empty ring, nothing in progress. */
static void new_board(void) { g_ring.clear(); g_out.clear(); g_writes = g_recalls = 0; g_refuse = false; s_sb_open = false; s_sb_have = 0; }

/* What the tuner does with an EB printout: the data lines back as EL, then END. */
static std::vector<std::string> as_el(const std::vector<std::string> &eb, std::string *end)
{
    std::vector<std::string> el;
    unsigned n = 0; unsigned long crc = 0;
    for (const auto &l : eb) {
        if (sscanf(l.c_str(), "EB: settings record, %u bytes, layout %*u, crc32 %lX", &n, &crc) == 2) continue;
        if (l.rfind("EB ", 0) == 0) el.push_back("EL " + l.substr(3));
    }
    char b[40]; snprintf(b, sizeof b, "EL END %04X %08lX", n, crc);
    *end = b;
    return el;
}

int main()
{
    /* ---- the helpers ---- */
    CHECK(sb_crc32((const uint8_t *)"123456789", 9) == 0xCBF43926UL, "crc32 of the standard check string is CBF43926");
    { uint32_t v = 0; const char *r = nullptr;
      CHECK(sb_hex_u32("01A4 1a2B3c4D", &r, &v) && v == 0x1A4u && strcmp(r, "1a2B3c4D") == 0, "a hex number, then the rest");
      CHECK(sb_hex_u32("ffffffff", nullptr, &v) && v == 0xFFFFFFFFu, "eight digits, either case");
      CHECK(!sb_hex_u32("123456789", nullptr, &v), "nine digits are refused");
      CHECK(!sb_hex_u32("", nullptr, &v) && !sb_hex_u32("12G4", nullptr, &v) && !sb_hex_u32("END", nullptr, &v),
            "nothing, a stray letter and END are not numbers"); }
    { uint8_t b[4]; uint16_t n = 0;
      CHECK(sb_hex_bytes("00ff7F80", b, 4, &n) && n == 4 && b[0] == 0 && b[1] == 0xFF && b[2] == 0x7F && b[3] == 0x80, "hex pairs to bytes");
      CHECK(!sb_hex_bytes("00ff7", b, 4, &n), "an odd digit is refused");
      CHECK(!sb_hex_bytes("00 ff", b, 4, &n), "a space inside is refused");
      CHECK(!sb_hex_bytes("0011223344", b, 4, &n), "a byte too many is refused");
      CHECK(!sb_hex_bytes("", b, 4, &n), "an empty line is refused"); }

    /* ---- EB ---- */
    new_board();
    cmd("EB");
    CHECK(g_out.size() == 1 && last().find("no settings record") != std::string::npos, "EB on an empty ring says there is nothing to back up");

    new_board();
    g_ring = record(428);
    cmd("EB");
    std::vector<std::string> eb = g_out;
    CHECK(eb.size() == 20 && eb.front().rfind("EB: settings record, 428 bytes, layout 6, crc32 ", 0) == 0 && eb.back() == "EB: end",
          "EB: a header, 18 lines of 24 bytes, an end (%d lines)", (int)eb.size());
    { bool fit = true; std::string end;
      for (const auto &l : as_el(eb, &end)) if (l.size() > 63) fit = false;
      CHECK(fit && end.size() <= 63, "every line fits the 63 characters of the command buffer when it comes back as EL"); }
    CHECK(eb[1].rfind("EB 0000 06", 0) == 0 && eb[18].rfind("EB 0198 ", 0) == 0 && eb[18].size() == 8 + 2 * 20,
          "offsets in hex; the last line holds the 20 bytes left");

    /* ---- out of one board, into another ---- */
    { std::string end; std::vector<std::string> el = as_el(eb, &end);
      const std::vector<uint8_t> want = record(428);
      new_board();
      bool acks = true; unsigned next = 0;
      for (const auto &l : el) {
          cmd(l);
          next += (unsigned)(l.size() - 8) / 2;
          char a[24]; snprintf(a, sizeof a, "EL: %04X ok", next);
          if (last() != a) acks = false;
      }
      CHECK(acks, "each line is answered with the offset the next must carry");
      CHECK(g_writes == 0, "nothing is written before END");
      cmd(end);
      CHECK(g_writes == 1 && g_ring == want, "END with the right length and crc writes the record, byte for byte");
      CHECK(g_recalls == 1 && last().rfind("EL: restored 428 bytes", 0) == 0, "...and it is recalled, once (%s)", last().c_str());
      cmd(end);
      CHECK(g_writes == 1 && last().find("error") != std::string::npos, "a second END writes nothing");

      /* lower case, as a hand might type it */
      new_board();
      for (auto l : el) { for (auto &c : l) c = (char)tolower((unsigned char)c); cmd(l); }
      { std::string e = end; for (auto &c : e) c = (char)tolower((unsigned char)c); cmd(e); }
      CHECK(g_writes == 1 && g_ring == want, "lower case is taken too");

      /* ---- what must write nothing ---- */
      new_board();
      cmd(el[0]); cmd(el[2]);
      CHECK(last().find("out of order") != std::string::npos, "a line out of order is an error");
      cmd(el[1]); CHECK(last().find("error") != std::string::npos, "...and the record has to start again");
      cmd(end);   CHECK(g_writes == 0, "...END after it writes nothing");

      new_board();
      for (const auto &l : el) cmd(l);
      { std::string bad = end; bad[bad.size() - 1] = (bad[bad.size() - 1] == '0') ? '1' : '0'; cmd(bad); }
      CHECK(g_writes == 0 && last().find("does not match") != std::string::npos, "a wrong crc writes nothing");

      new_board();
      for (size_t i = 0; i + 1 < el.size(); i++) cmd(el[i]);        /* one line short */
      cmd(end);
      CHECK(g_writes == 0 && last().find("does not match") != std::string::npos, "a missing line writes nothing");

      new_board();
      { std::string l = el[5]; l[20] = 'G'; for (size_t i = 0; i < 5; i++) cmd(el[i]); cmd(l); }
      CHECK(last().find("not hex") != std::string::npos, "a letter that is not hex is an error");
      cmd(end); CHECK(g_writes == 0, "...and END after it writes nothing");

      new_board();
      for (const auto &l : el) cmd(l);
      cmd("EL 01AC 00");                                          /* byte 429 */
      CHECK(last().find("longer than") != std::string::npos, "a byte past the record is an error");
      cmd(end); CHECK(g_writes == 0, "...and nothing is written");

      new_board();
      cmd(end);
      CHECK(g_writes == 0 && last().find("error") != std::string::npos, "END with no data is an error");

      new_board();
      g_refuse = true;
      for (const auto &l : el) cmd(l);
      cmd(end);
      CHECK(g_recalls == 0 && last().find("nothing changed") != std::string::npos, "a record the store refuses is not recalled");

      /* EB in the middle of a restore: one buffer, so the restore is over */
      new_board();
      g_ring = record(400);
      cmd(el[0]); cmd(el[1]); cmd("EB"); cmd(el[2]);
      CHECK(last().find("out of order") != std::string::npos && g_ring.size() == 400, "an EB in the middle abandons the restore"); }

    /* ---- a record from an older build: shorter ---- */
    new_board();
    g_ring = record(376);
    cmd("EB");
    { std::vector<std::string> old = g_out; std::string end; std::vector<std::string> el = as_el(old, &end);
      CHECK(old.front().find("376 bytes") != std::string::npos && old.size() == 2 + 16, "EB prints a 376-byte record as it is stored");
      new_board();
      for (const auto &l : el) cmd(l);
      cmd(end);
      CHECK(g_writes == 1 && g_ring == record(376), "...and it restores"); }

    /* ...and one from build 72 before SVT / SVA: 420 bytes */
    new_board();
    g_ring = record(420);
    cmd("EB");
    { std::vector<std::string> old = g_out; std::string end; std::vector<std::string> el = as_el(old, &end);
      CHECK(old.front().find("420 bytes") != std::string::npos && old.size() == 2 + 18, "EB prints a 420-byte record as it is stored");
      new_board();
      for (const auto &l : el) cmd(l);
      cmd(end);
      CHECK(g_writes == 1 && g_ring == record(420), "...and it restores"); }

    /* a record too short to be one */
    new_board();
    { std::vector<uint8_t> r = record(48); char l[80]; std::string h;
      static const char HX[] = "0123456789ABCDEF";
      for (int k = 0; k < 2; k++) { h.clear(); for (int i = 0; i < 24; i++) { h += HX[r[k*24+i] >> 4]; h += HX[r[k*24+i] & 15]; }
          snprintf(l, sizeof l, "EL %04X %s", k * 24, h.c_str()); cmd(l); }
      snprintf(l, sizeof l, "EL END %04X %08lX", 48u, (unsigned long)sb_crc32(r.data(), 48)); cmd(l);
      CHECK(g_writes == 0 && g_recalls == 0 && last().find("nothing changed") != std::string::npos, "48 bytes with a good crc are not a settings record"); }

    printf("setbak: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
