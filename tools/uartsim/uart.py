"""Does a '$' survive a baud mismatch? A real UART receiver model, not a guess.

The passive sweep in detect_nmea_baud() declares a baud rate as soon as ONE
0x24 byte arrives. The question this answers is whether NMEA transmitted at
9600 and received at 38400 - Dave's exact case, and the first candidate the
sweep tries - can produce a 0x24 out of framing garbage.
"""
import random

def tx_bits(data: bytes, oversample: int, idle_before=20, idle_after=20):
    """8N1 line level, `oversample` samples per bit. 1 = idle/stop, 0 = start."""
    s = [1] * (idle_before * oversample)
    for byte in data:
        s += [0] * oversample                       # start
        for i in range(8):                          # LSB first
            s += [(byte >> i) & 1] * oversample
        s += [1] * oversample                       # stop
    s += [1] * (idle_after * oversample)
    return s

def rx_uart(level, samples_per_rx_bit, keep_fe=False):
    """Standard receiver: hunt for a falling edge, then sample each bit centre.
    Returns the bytes it believes it received - framing errors dropped, or with
    keep_fe kept, as the STM32 core does (its HAL reads the byte in before it
    reports the error)."""
    out = []
    i = 0
    n = len(level)
    half = samples_per_rx_bit // 2
    while True:
        # hunt for start edge: line low
        while i < n and level[i] == 1:
            i += 1
        if i >= n:
            return out
        # sample middle of the start bit; if it is not still low, false start
        c = i + half
        if c >= n:
            return out
        if level[c] != 0:
            i = c
            continue
        val = 0
        ok = True
        for b in range(8):
            c += samples_per_rx_bit
            if c >= n:
                return out
            val |= (level[c] & 1) << b
        c += samples_per_rx_bit                    # stop bit
        if c >= n or level[c] != 1:
            ok = False                             # framing error
        if ok or keep_fe:
            out.append(val)
        i = c + 1                                  # resume hunting after the stop

def nmea_burst(n_sent=6, seed=1):
    """One second of a chatty module: GGA RMC GSA GSV GLL VTG, checksummed."""
    rng = random.Random(seed)
    bodies = [
        "GPGGA,123519.00,5207.0380,N,02112.4572,E,1,08,0.9,545.4,M,46.9,M,,",
        "GPRMC,123519.00,A,5207.0380,N,02112.4572,E,0.03,309.62,250826,,,A",
        "GPGSA,A,3,04,05,,09,12,,,24,,,,,2.5,1.3,2.1",
        "GPGSV,3,1,11,03,03,111,00,04,15,270,32,06,01,010,12,13,06,292,00",
        "GPGLL,5207.0380,N,02112.4572,E,123519.00,A,A",
        "GPVTG,309.62,T,,M,0.03,N,0.06,K,A",
    ]
    out = b""
    for b in bodies[:n_sent]:
        cs = 0
        for ch in b:
            cs ^= ord(ch)
        out += ("$" + b + "*%02X\r\n" % cs).encode()
    return out

def nmea_valid(buf):
    """A complete NMEA sentence with a correct checksum, anywhere in buf.
    This is what a '$' alone does not prove."""
    i = 0
    n = len(buf)
    while i < n:
        if buf[i] != 0x24:            # '$'
            i += 1
            continue
        j = i + 1
        cs = 0
        while j < n and buf[j] != 0x2A and buf[j] != 0x24 and j - i < 84:
            cs ^= buf[j]
            j += 1
        if j + 2 < n and buf[j] == 0x2A:      # '*'
            try:
                want = int(bytes(buf[j+1:j+3]).decode('ascii'), 16)
            except Exception:
                i += 1
                continue
            if want == cs:
                return True
        i += 1
    return False

def ubx_frame(cls, id_, payload: bytes) -> bytes:
    """A UBX frame, sync to checksum."""
    body = bytes([cls, id_, len(payload) & 0xFF, len(payload) >> 8]) + payload
    a = b = 0
    for x in body:
        a = (a + x) & 0xFF
        b = (b + a) & 0xFF
    return b"\xb5\x62" + body + bytes([a, b])

def ubx_answer(rate, seed=1):
    """What a receiver sends after the probe's CFG-PRT poll: CFG-PRT (UART1 at
    `rate`, UBX+NMEA), ACK-ACK - and a TIM-TP of its own with random time
    fields in front of them. No position in any of it."""
    rng = random.Random(seed)
    prt = bytearray(20)
    prt[0] = 1                                     # port 1
    prt[4:8] = (0x08D0).to_bytes(4, "little")      # 8N1
    prt[8:12] = rate.to_bytes(4, "little")
    prt[12] = prt[14] = 0x03                       # in / out: UBX + NMEA
    tp = bytes(rng.randrange(256) for _ in range(16))
    return ubx_frame(0x0D, 0x01, tp) + ubx_frame(0x06, 0x00, bytes(prt)) + ubx_frame(0x05, 0x01, b"\x06\x00")

