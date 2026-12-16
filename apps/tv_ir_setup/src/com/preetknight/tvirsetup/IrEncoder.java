package com.preetknight.tvirsetup;

import java.io.ByteArrayOutputStream;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Generates exact Google/Telink IR-over-BLE (D343BFC3) binary payloads
 * for major TV brands (Power, Volume Up, Volume Down, Mute).
 *
 * Binary format verified against Google TV / G10 / G20 / Streamer remotes:
 *   Type 0x03 (Intro + Repeat, e.g. NEC):
 *     [0x03, 0x21 (33% duty), freq_100hz (u16 BE), intro_pairs (u16 BE), rep_pairs (u16 BE), timings (u16 BE cycles)...]
 *   Type 0x02 (Full-frame Repeat, e.g. Samsung NECx2, Sony SIRC, Philips RC5, Panasonic, RCA-38):
 *     [0x02, 0x21 (33% duty), freq_100hz (u16 BE), pairs (u16 BE), period_cycles (u16 BE), timings (u16 BE cycles)...]
 */
public final class IrEncoder {

    public static final short KEY_POWER    = 0x001A; // 26
    public static final short KEY_VOL_UP   = 0x0018; // 24
    public static final short KEY_VOL_DOWN = 0x0019; // 25
    public static final short KEY_MUTE     = 0x00A4; // 164

    public static final class TvProfile {
        public final String id;
        public final String name;
        public final String subtitle;
        public final boolean isReset;
        public final Map<Short, byte[]> codes;

        TvProfile(String id, String name, String subtitle, boolean isReset, Map<Short, byte[]> codes) {
            this.id = id;
            this.name = name;
            this.subtitle = subtitle;
            this.isReset = isReset;
            this.codes = codes;
        }
    }

    private static void putU16(ByteArrayOutputStream out, int v) {
        out.write((v >> 8) & 0xFF);
        out.write(v & 0xFF);
    }

    private static byte[] packType3(int freq100Hz, int[] introPairs, int[] repPairs) {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(0x03);
        out.write(0x21); // 33% duty cycle
        putU16(out, freq100Hz);
        putU16(out, introPairs.length / 2);
        putU16(out, repPairs.length / 2);
        for (int c : introPairs) putU16(out, c);
        for (int c : repPairs) putU16(out, c);
        return out.toByteArray();
    }

    private static byte[] packType2(int freq100Hz, int[] pairs, int totalPeriodCycles) {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(0x02);
        out.write(0x21); // 33% duty cycle
        putU16(out, freq100Hz);
        putU16(out, pairs.length / 2);
        putU16(out, totalPeriodCycles);
        for (int c : pairs) putU16(out, c);
        return out.toByteArray();
    }

    /**
     * Standard 32-bit NEC (38.0 kHz) with standard NEC repeat frame.
     * Byte-for-byte identical to Google TV Axel LG payload (0321017c00220002...).
     * Sends b0, b1, b2, b3 each LSB-first.
     */
    public static byte[] necBytes(int b0, int b1, int b2, int b3) {
        int[] intro = new int[34 * 2];
        int p = 0;
        // 9.0ms mark, 4.5ms space at 38kHz -> 343 (0x0157), 171 (0x00ab)
        intro[p++] = 0x0157;
        intro[p++] = 0x00AB;
        int[] bytes = { b0 & 0xFF, b1 & 0xFF, b2 & 0xFF, b3 & 0xFF };
        int sumCycles = 0x0157 + 0x00AB;
        for (int b : bytes) {
            for (int bit = 0; bit < 8; bit++) {
                intro[p++] = 0x0016; // 562us mark
                int sp = ((b >> bit) & 1) != 0 ? 0x0041 : 0x0016; // 1687us or 562us
                intro[p++] = sp;
                sumCycles += 0x0016 + sp;
            }
        }
        // Stop pulse + trailing gap to reach ~108ms (4104 cycles at 38kHz)
        intro[p++] = 0x0016;
        int gap = Math.max(1200, 4104 - (sumCycles + 0x0016));
        intro[p++] = gap;

        int[] rep = { 0x0157, 0x0056, 0x0016, 0x0E60 };
        return packType3(380, intro, rep);
    }

    public static byte[] nec8(int addr8, int cmd8) {
        return necBytes(addr8, (~addr8) & 0xFF, cmd8, (~cmd8) & 0xFF);
    }

    public static byte[] nec16(int addrLo, int addrHi, int cmd8) {
        return necBytes(addrLo, addrHi, cmd8, (~cmd8) & 0xFF);
    }

    /**
     * Samsung NECx2 (38.0 kHz): 4.5ms mark, 4.5ms space, 32-bit addrLo, addrHi, cmd, ~cmd (LSB-first).
     * Repeats the full frame every ~108ms (4104 cycles).
     */
    public static byte[] samsung(int addr, int cmd) {
        int[] frame = new int[34 * 2];
        int p = 0;
        frame[p++] = 0x00AB; // 4.5ms
        frame[p++] = 0x00AB; // 4.5ms
        int[] bytes = { addr & 0xFF, addr & 0xFF, cmd & 0xFF, (~cmd) & 0xFF };
        int sum = 0x00AB + 0x00AB;
        for (int b : bytes) {
            for (int bit = 0; bit < 8; bit++) {
                frame[p++] = 0x0016;
                int sp = ((b >> bit) & 1) != 0 ? 0x0041 : 0x0016;
                frame[p++] = sp;
                sum += 0x0016 + sp;
            }
        }
        frame[p++] = 0x0016;
        int gap = Math.max(1400, 4104 - (sum + 0x0016));
        frame[p++] = gap;
        return packType2(380, frame, 4104);
    }

    /**
     * Sony SIRC 12-bit (40.0 kHz, 1 cycle = 25us):
     * 2400us/600us header, 7-bit cmd LSB-first + 5-bit addr LSB-first, 45ms frame period (1800 cycles).
     */
    public static byte[] sony12(int addr5, int cmd7) {
        int[] frame = new int[13 * 2];
        int p = 0;
        frame[p++] = 96; // 2400us
        frame[p++] = 24; // 600us
        int sum = 120;
        int data = (cmd7 & 0x7F) | ((addr5 & 0x1F) << 7);
        for (int bit = 0; bit < 12; bit++) {
            int mk = ((data >> bit) & 1) != 0 ? 48 : 24; // 1200us or 600us
            frame[p++] = mk;
            int sp = (bit == 11) ? Math.max(600, 1800 - (sum + mk)) : 24;
            frame[p++] = sp;
            sum += mk + sp;
        }
        return packType2(400, frame, 1800);
    }

    /**
     * Philips RC5 (36.0 kHz, 1 cycle = 27.78us, half-bit = 889us = 32 cycles).
     * 14 bits MSB-first: S1=1, S2=1 (or inverted bit6 of cmd), T=0, 5-bit addr, 6-bit cmd.
     * Encoded into clean mark/space cycle pairs.
     */
    public static byte[] philipsRc5(int addr5, int cmd6) {
        int bits = (1 << 13) | (1 << 12) | (0 << 11) | ((addr5 & 0x1F) << 6) | (cmd6 & 0x3F);
        // Manchester: bit 1 = space(32) then mark(32); bit 0 = mark(32) then space(32)
        // Skip initial leading space of S1 so frame starts with mark!
        List<Integer> seq = new ArrayList<>();
        boolean curMark = true;
        int curLen = 0;
        for (int i = 13; i >= 0; i--) {
            int b = (bits >> i) & 1;
            boolean firstMark = (b == 0);
            boolean secondMark = (b == 1);
            if (!(i == 13 && !firstMark)) {
                if (firstMark == curMark) {
                    curLen += 32;
                } else {
                    seq.add(curLen);
                    curMark = firstMark;
                    curLen = 32;
                }
            }
            if (secondMark == curMark) {
                curLen += 32;
            } else {
                seq.add(curLen);
                curMark = secondMark;
                curLen = 32;
            }
        }
        if (curMark) {
            seq.add(curLen);
            seq.add(3200); // trailing space (~89ms)
        } else {
            seq.add(curLen + 3200);
        }
        int[] frame = new int[seq.size()];
        int sum = 0;
        for (int i = 0; i < seq.size(); i++) {
            frame[i] = seq.get(i);
            sum += frame[i];
        }
        return packType2(360, frame, sum);
    }

    /**
     * Panasonic Kaseikyo 48-bit (36.7 kHz -> 367, 1 cycle = 27.25us).
     * Bytes: 0x02, 0x20, 0x80, 0x00, cmd, (0x80 ^ 0x00 ^ cmd) each LSB-first.
     */
    public static byte[] panasonic(int cmd) {
        int b0 = 0x02, b1 = 0x20, b2 = 0x80, b3 = 0x00, b4 = cmd & 0xFF, b5 = b2 ^ b3 ^ b4;
        int[] bytes = { b0, b1, b2, b3, b4, b5 };
        int[] frame = new int[50 * 2];
        int p = 0;
        frame[p++] = 128; // 3488us
        frame[p++] = 64;  // 1744us
        int sum = 192;
        for (int b : bytes) {
            for (int bit = 0; bit < 8; bit++) {
                frame[p++] = 16; // 436us
                int sp = ((b >> bit) & 1) != 0 ? 48 : 16;
                frame[p++] = sp;
                sum += 16 + sp;
            }
        }
        frame[p++] = 16;
        frame[p++] = 2740; // ~74.6ms gap
        sum += 2756;
        return packType2(367, frame, sum);
    }

    /**
     * RCA-38 (38.7 kHz -> 387, used by TCL/RCA TVs):
     * 4ms mark, 4ms space; 24 bits MSB-first: 4-bit addr, 8-bit cmd, ~4-bit addr, ~8-bit cmd.
     */
    public static byte[] rca38(int addr4, int cmd8) {
        int data24 = ((addr4 & 0xF) << 20)
                | ((cmd8 & 0xFF) << 12)
                | (((~addr4) & 0xF) << 8)
                | ((~cmd8) & 0xFF);
        int[] frame = new int[26 * 2];
        int p = 0;
        frame[p++] = 155; // 4000us
        frame[p++] = 155; // 4000us
        int sum = 310;
        for (int bit = 23; bit >= 0; bit--) {
            frame[p++] = 19; // 500us
            int sp = ((data24 >> bit) & 1) != 0 ? 77 : 39; // 2000us or 1000us
            frame[p++] = sp;
            sum += 19 + sp;
        }
        frame[p++] = 19;
        frame[p++] = 310; // 8ms gap
        sum += 329;
        return packType2(387, frame, sum);
    }

    private static Map<Short, byte[]> map4(byte[] pwr, byte[] volUp, byte[] volDn, byte[] mute) {
        Map<Short, byte[]> m = new LinkedHashMap<>();
        m.put(KEY_POWER, pwr);
        m.put(KEY_VOL_UP, volUp);
        m.put(KEY_VOL_DOWN, volDn);
        m.put(KEY_MUTE, mute);
        return m;
    }

    public static List<TvProfile> getProfiles() {
        List<TvProfile> list = new ArrayList<>();

        // 1. LG TV (OLED G/C/B, QNED, NanoCell, WebOS)
        list.add(new TvProfile("LG", "LG TV", "OLED / QNED / WebOS (NEC 0x04)", false,
                map4(nec8(0x04, 0x08), nec8(0x04, 0x02), nec8(0x04, 0x03), nec8(0x04, 0x09))));

        // 2. Samsung TV (All QLED / OLED / Crystal UHD / Tizen)
        list.add(new TvProfile("SAMSUNG", "Samsung TV", "QLED / OLED / Tizen (NECx2 0x07)", false,
                map4(samsung(0x07, 0x02), samsung(0x07, 0x07), samsung(0x07, 0x0B), samsung(0x07, 0x0F))));

        // 3. Sony Bravia TV (All Sony TVs)
        list.add(new TvProfile("SONY", "Sony Bravia", "All Sony TVs (SIRC 12-bit 40kHz)", false,
                map4(sony12(1, 0x15), sony12(1, 0x12), sony12(1, 0x13), sony12(1, 0x14))));

        // 4. TCL TV (Code 1 — RCA-38, most TCL Google/Android/Roku TVs)
        list.add(new TvProfile("TCL_RCA", "TCL TV (Code 1)", "Most TCL / iFFALCON TVs (RCA-38)", false,
                map4(rca38(0x0F, 0x2A), rca38(0x0F, 0x2F), rca38(0x0F, 0x2E), rca38(0x0F, 0x3F))));

        // 5. TCL TV (Code 2 — Extended NEC 0xC7EA)
        list.add(new TvProfile("TCL_NEC", "TCL TV (Code 2)", "Alternate TCL Models (NEC 0xC7EA)", false,
                map4(nec16(0xC7, 0xEA, 0xE8), nec16(0xC7, 0xEA, 0xF0), nec16(0xC7, 0xEA, 0xEF), nec16(0xC7, 0xEA, 0xDF))));

        // 6. Hisense TV (Code 1 — VIDAA / Google TV, NEC 0x04BF)
        list.add(new TvProfile("HISENSE_1", "Hisense TV (Code 1)", "Modern VIDAA / Google TV (0x04BF)", false,
                map4(nec16(0x04, 0xBF, 0x0D), nec16(0x04, 0xBF, 0x44), nec16(0x04, 0xBF, 0x43), nec16(0x04, 0xBF, 0x0E))));

        // 7. Hisense / Vizio / OnePlus (Code 2 — NEC 0x04)
        list.add(new TvProfile("VIZIO_HISENSE", "Vizio / Hisense (Code 2)", "Vizio & Alternate Hisense/OnePlus", false,
                map4(nec8(0x04, 0x08), nec8(0x04, 0x02), nec8(0x04, 0x03), nec8(0x04, 0x09))));

        // 8. Philips TV (RC5 36kHz)
        list.add(new TvProfile("PHILIPS", "Philips TV", "All Philips TVs (RC5 36kHz)", false,
                map4(philipsRc5(0, 0x0C), philipsRc5(0, 0x10), philipsRc5(0, 0x11), philipsRc5(0, 0x0D))));

        // 9. Panasonic TV (Kaseikyo 48-bit)
        list.add(new TvProfile("PANASONIC", "Panasonic TV", "All Panasonic TVs (Kaseikyo 48-bit)", false,
                map4(panasonic(0x3D), panasonic(0x20), panasonic(0x21), panasonic(0x32))));

        // 10. Toshiba TV (Classic NEC 0x40)
        list.add(new TvProfile("TOSHIBA", "Toshiba TV", "Toshiba / Fire TV (NEC 0x40)", false,
                map4(nec8(0x40, 0x12), nec8(0x40, 0x1A), nec8(0x40, 0x1E), nec8(0x40, 0x10))));

        // 11. Xiaomi / Mi / Redmi TV (NEC 0x86 / 0x04)
        list.add(new TvProfile("XIAOMI", "Xiaomi / Mi / Redmi TV", "Mi TV IR Profile (NEC 0x86)", false,
                map4(nec8(0x86, 0x0A), nec8(0x86, 0x0E), nec8(0x86, 0x0F), nec8(0x86, 0xA1))));

        // 12. Reset to Bluetooth (Clears all IR codes in remote flash)
        list.add(new TvProfile("RESET_BT", "Reset to Bluetooth", "Clear IR codes -> Pixel BT Volume/Power", true,
                new LinkedHashMap<>()));

        return list;
    }
}
