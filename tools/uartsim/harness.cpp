/* Host harness for the real rx_talks() from gpsdo_gps.cpp (build 72; before
 * it, nmea_sentence_ok()). Reads a byte stream on stdin and prints what the
 * firmware makes of it: 0 nothing, 1 a whole NMEA sentence, 2 a whole UBX
 * frame - the first of them. */
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <vector>
static std::vector<uint8_t> g_rx;
static size_t g_pos = 0;
static uint32_t g_ms = 0;
struct FakeSerial {
    int available() { return (int)(g_rx.size() - g_pos); }
    int read()      { return g_pos < g_rx.size() ? (int)g_rx[g_pos++] : -1; }
} Serial1;
static uint32_t millis() { return g_ms; }
static void gps_wait(uint32_t ms) { g_ms += ms; }
#include "extracted.inc"
int main() {
    int c;
    while ((c = getchar()) != EOF) g_rx.push_back((uint8_t)c);
    printf("%d\n", (int)rx_talks(1100));
    return 0;
}
