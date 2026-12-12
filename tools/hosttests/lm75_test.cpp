/* lm75_test.cpp - build 68's LM75 read, as pulled out of gpsdo_tasks.cpp.
 *
 * A scripted bus: the bytes a part would send, and the failures a bus can
 * have. The decoding is the point - the left-justified two's complement every
 * LM75-family part uses, whatever its resolution - and so are the order of
 * the two bytes and the checks that keep something else at the address from
 * passing for a thermometer: a zero low nibble, and -55..125 C. */
#include "common.h"

#define GPSDO_LM75_ADDR 0x48
struct TwoWire {
    int addr = -1, req_addr = -1; std::vector<uint8_t> sent, rx; size_t rd = 0;
    int tx_err = 0, give = 2;
    void beginTransmission(uint8_t a) { addr = a; sent.clear(); }
    size_t write(uint8_t b) { sent.push_back(b); return 1; }
    uint8_t endTransmission() { return (uint8_t)tx_err; }
    uint8_t requestFrom(uint8_t a, uint8_t n) { req_addr = a; rd = 0; return (uint8_t)(give < n ? give : n); }
    int read() { return rd < rx.size() ? rx[rd++] : -1; }
};
static TwoWire Wire;

#include "lm75.inc"

static void bytes(uint8_t msb, uint8_t lsb, bool want_ok, float want)
{
    Wire = TwoWire(); Wire.rx = {msb, lsb};
    float c = -999.0f;
    bool ok = lm75_read(&c);
    CHECK(ok == want_ok && (!ok || fabsf(c - want) < 1e-6f),
          "%02X %02X -> %s %.4f (wanted %s %.4f)", msb, lsb, ok ? "ok" : "fail", c,
          want_ok ? "ok" : "fail", want);
    CHECK(Wire.addr == GPSDO_LM75_ADDR && Wire.req_addr == GPSDO_LM75_ADDR &&
          Wire.sent.size() == 1 && Wire.sent[0] == 0x00, "pointer 0 at 0x48");
}

int main()
{
    bytes(0x19, 0x00, true,  25.0f);      /* LM75, 9 bits                  */
    bytes(0x19, 0x80, true,  25.5f);
    bytes(0x19, 0x20, true,  25.125f);    /* LM75A/PCT2075, 11 bits        */
    bytes(0x19, 0x10, true,  25.0625f);   /* TMP1075, 12 bits              */
    bytes(0x00, 0x80, true,   0.5f);
    bytes(0xFF, 0x80, true,  -0.5f);      /* two's complement              */
    bytes(0xE7, 0x00, true, -25.0f);
    bytes(0xC9, 0x00, true, -55.0f);      /* the parts' floor              */
    bytes(0x7D, 0x00, true, 125.0f);      /* and ceiling                   */
    bytes(0x7F, 0xF0, false,   0.0f);     /* past it: not a temperature    */
    bytes(0x80, 0x00, false,   0.0f);
    bytes(0x01, 0x80, true,   1.5f);      /* MSB first: swapped, this fails */
    /* the low nibble is zero on every part (12 bits at most) - so a register
     * that is not a temperature is told apart: */
    bytes(0x39, 0x9F, false,   0.0f);     /* an INA219's power-up config, 57.6 "C" */
    bytes(0x19, 0x01, false,   0.0f);
    bytes(0x19, 0x08, false,   0.0f);
    { Wire = TwoWire(); Wire.rx = {0x19, 0x00}; Wire.tx_err = 2; float c;
      CHECK(!lm75_read(&c), "no ACK: failed"); }
    { Wire = TwoWire(); Wire.rx = {0x19, 0x00}; Wire.give = 1; float c;
      CHECK(!lm75_read(&c), "one byte back: failed"); }
    printf("lm75: %d/%d\n", g_pass, g_pass + g_fail);
    return g_fail ? 1 : 0;
}
