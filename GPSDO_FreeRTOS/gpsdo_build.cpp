/*
 * gpsdo_build.cpp — CRC-32 of the running flash image. See the header for why
 * the compile timestamp alone was not enough.
 *
 * Part of GPSDO v1.10.77rt
 */
#include "gpsdo_build.h"
#include "stm32f4xx_hal.h"     /* the flash check writes one word (build 72) */

/* Linker script symbols. The STM32 core's ldscript places the initialisers for
 * .data immediately after .text/.rodata in flash, so
 *
 *     image = [ image_start .. _sidata + (_edata - _sdata) )
 *
 * is the whole programmed region, exactly. Declared WEAK on purpose: if a
 * toolchain names them differently the references resolve to zero, the bounds
 * check below fails, and the firmware reports "no image identity" instead of
 * refusing to link. */
extern uint32_t _sidata __attribute__((weak));
extern uint32_t _sdata  __attribute__((weak));
extern uint32_t _edata  __attribute__((weak));

/* The vector table sits at the start of the image. ST's startup file names it
 * g_pfnVectors; if that is absent, fall back to the F4 flash base, which is
 * where a BlackPill without a bootloader puts it. */
extern uint32_t g_pfnVectors __attribute__((weak));

#define FLASH_ORIGIN   0x08000000UL
#define FLASH_MAX      (512UL * 1024UL)      /* F411CE has 512 K */

static uint32_t s_crc;
static uint32_t s_len;
static bool     s_done;
static bool     s_ref_in;     /* the reference word lies inside the image */

/* THE REFERENCE WORD of the flash check (build 72; see gpsdo_build.h). Erased
 * in the uploaded file; written once, on the first boot after the upload.
 * volatile: it is read from flash every time, never folded to its initial
 * value. Its own section, so nothing is merged with it; ".rodata." so the
 * linker script puts it in flash with the other constants. */
__attribute__((used, aligned(4), section(".rodata.gpsdo_flash_ref")))
static const volatile uint32_t s_flash_ref = 0xFFFFFFFFUL;

/* Sector 7 is the settings ring; nothing here is ever written at or above it. */
#define FW_RING_BASE   0x08060000UL

/* Nibble table for the reflected CRC-32, poly 0xEDB88320. 64 bytes of flash,
 * four bits per step. */
/* -- fw_crc_skip() to fw_check_decide(): pure, lifted out for fwcheck_test -- */
static const uint32_t CRC_NIB[16] = {
    0x00000000UL, 0x1DB71064UL, 0x3B6E20C8UL, 0x26D930ACUL,
    0x76DC4190UL, 0x6B6B51F4UL, 0x4DB26158UL, 0x5005713CUL,
    0xEDB88320UL, 0xF00F9344UL, 0xD6D6A3E8UL, 0xCB61B38CUL,
    0x9B64C2B0UL, 0x86D3D2D4UL, 0xA00AE278UL, 0xBDBDF21CUL
};

/* CRC-32 of n bytes at p, with the 4 bytes at offset skip read as 0xFF, as the
 * reference word is in the file that was uploaded. skip == n: none. */
static uint32_t fw_crc_skip(const uint8_t *p, uint32_t n, uint32_t skip)
{
    uint32_t c = 0xFFFFFFFFUL;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t b = ((uint32_t)(i - skip) < 4u) ? (uint8_t)0xFF : p[i];
        c = CRC_NIB[(c ^ b) & 0x0F] ^ (c >> 4);
        c = CRC_NIB[(c ^ (b >> 4)) & 0x0F] ^ (c >> 4);
    }
    return c ^ 0xFFFFFFFFUL;
}

/* The word recorded for a CRC: the CRC, except that 0xFFFFFFFF - which would
 * read as erased - is recorded as 0. */
static uint32_t fw_ref_word(uint32_t crc)
{
    return (crc == 0xFFFFFFFFUL) ? 0UL : crc;
}

/* The verdict from the word as read and the CRC as computed. */
static fw_check_t fw_check_decide(uint32_t word, uint32_t crc)
{
    if (word == 0xFFFFFFFFUL) return FW_CHECK_RECORDED;     /* erased: just uploaded */
    return (word == fw_ref_word(crc)) ? FW_CHECK_OK : FW_CHECK_FAILED;
}
/* -- end of the pure part -- */

static void fw_measure(void)
{
    if (s_done) return;
    s_done = true;
    s_crc  = 0;
    s_len  = 0;

    /* Weak and undefined resolves to address zero; the compiler is required to
     * keep the test for a weak symbol, which is the whole reason they are weak
     * rather than declared normally. */
    if (&_sidata == 0 || &_sdata == 0 || &_edata == 0) return;

    uint32_t start = (&g_pfnVectors != 0) ? (uint32_t)&g_pfnVectors
                                          : FLASH_ORIGIN;
    uint32_t data_len = (uint32_t)&_edata - (uint32_t)&_sdata;
    uint32_t end      = (uint32_t)&_sidata + data_len;

    /* Sanity, because a wrong answer here is worse than no answer: the region
     * has to lie inside flash, run forwards, and be a plausible size for this
     * firmware. Below 4 K means the symbols meant something else. */
    if (end <= start) return;
    if (start < FLASH_ORIGIN || start >= FLASH_ORIGIN + FLASH_MAX) return;
    if (end > FLASH_ORIGIN + FLASH_MAX) return;
    if ((end - start) < 4096UL) return;

    s_len = end - start;

    /* The reference word is skipped (read as erased) if it is where it must
     * be: inside the image, on a word boundary. If a toolchain put it anywhere
     * else, the CRC is the plain one and the check reports itself not done. */
    const uintptr_t ref = (uintptr_t)&s_flash_ref;
    s_ref_in = (ref & 3u) == 0 && ref >= start && ref + 4u <= end;
    const uint32_t skip = s_ref_in ? (uint32_t)(ref - start) : s_len;

    s_crc = fw_crc_skip((const uint8_t *)start, s_len, skip);
}

/* Write the reference word: the one word this firmware writes outside sector
 * 7, once per upload. Refuses any address that is not a word inside flash and
 * below the ring. */
static bool fw_program_word(uintptr_t a, uint32_t v)
{
    if ((a & 3u) || a < FLASH_ORIGIN || a + 4u > FW_RING_BASE) return false;
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGSERR);
    const HAL_StatusTypeDef st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, a, v);
    HAL_FLASH_Lock();
#if defined(FLASH_ACR_DCEN) && defined(__HAL_FLASH_DATA_CACHE_RESET)
    /* The word was read (erased) just before it was written, so the flash
     * data cache may still hold the old value: flush it before reading back. */
    if (FLASH->ACR & FLASH_ACR_DCEN) {
        __HAL_FLASH_DATA_CACHE_DISABLE();
        __HAL_FLASH_DATA_CACHE_RESET();
        __HAL_FLASH_DATA_CACHE_ENABLE();
    }
#endif
    return st == HAL_OK && *(const volatile uint32_t *)a == v;
}

char g_fw_stamp[FW_STAMP_MAX] = { 0 };   /* the sketch fills it at boot */

uint32_t fw_image_crc32(void) { fw_measure(); return s_crc; }
uint32_t fw_image_bytes(void) { fw_measure(); return s_len; }

fw_check_t fw_flash_check(uint32_t *crc_now, uint32_t *crc_recorded, const char **why)
{
    fw_measure();
    *crc_now = s_crc;
    *crc_recorded = 0;
    *why = "";
    if (s_len == 0) {
        *why = "the image bounds are unknown (linker symbols absent)";
        return FW_CHECK_NOT_DONE;
    }
    if (!s_ref_in) {
        *why = "the reference word is not inside the image";
        return FW_CHECK_NOT_DONE;
    }
    const uint32_t word = s_flash_ref;
    const fw_check_t d = fw_check_decide(word, s_crc);
    if (d != FW_CHECK_RECORDED) {
        *crc_recorded = word;
        return d;
    }
    const uint32_t w = fw_ref_word(s_crc);
    if (!fw_program_word((uintptr_t)&s_flash_ref, w)) {
        *why = "the reference could not be written (flash write refused)";
        return FW_CHECK_NOT_DONE;
    }
    *crc_recorded = w;
    return FW_CHECK_RECORDED;
}
