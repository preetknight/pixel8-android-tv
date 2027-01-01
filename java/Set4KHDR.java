import java.io.*;
import java.lang.reflect.*;

public class Set4KHDR {
    static final long INTERNAL_ID = 4619827078044484352L;

    /* Parse connected TV's real CTA-861.3 HDR Static Metadata block from DRM EDID:
     * returns bitmask: bit 0 = HDR10 PQ (EOTF bit 2), bit 1 = HLG (EOTF bit 3), 0 = SDR-only TV.
     */
    static int readEdidHdrMask() {
        try {
            File f = new File("/sys/class/drm/card0-DP-1/edid");
            if (!f.exists()) return 3;
            byte[] edid = new byte[512];
            int n;
            try (FileInputStream fis = new FileInputStream(f)) {
                n = fis.read(edid);
            }
            if (n < 128) return 3; // EDID not populated yet -> safe default
            int mask = 0;
            int blocks = n / 128;
            for (int blk = 1; blk < blocks; blk++) {
                int base = blk * 128;
                if ((edid[base] & 0xFF) != 0x02) continue; // CTA-861 Extension Block
                int dtdOff = edid[base + 2] & 0xFF;
                if (dtdOff < 4 || dtdOff > 127) dtdOff = 127;
                int pos = 4;
                while (pos < dtdOff) {
                    int hdr = edid[base + pos] & 0xFF;
                    int tag = (hdr >> 5) & 7;
                    int len = hdr & 0x1F;
                    if (pos + 1 + len > dtdOff) break;
                    if (tag == 7 && len >= 3 && (edid[base + pos + 1] & 0xFF) == 0x06) {
                        int eotf = edid[base + pos + 2] & 0xFF;
                        if ((eotf & 0x04) != 0) mask |= 1; // SMPTE ST 2084 (HDR10 PQ)
                        if ((eotf & 0x08) != 0) mask |= 2; // Hybrid Log-Gamma (HLG)
                    }
                    pos += 1 + len;
                }
            }
            return mask;
        } catch (Throwable t) {
            return 3;
        }
    }

    static int[] hdrTypesForMask(int mask) {
        // Advertise ONLY real Pixel 8 + TV EDID capabilities (never fake 1=DOLBY_VISION or 4=HDR10_PLUS,
        // otherwise players like Nuvio think the display supports Dolby Vision and fail to auto-fallback/strip DV!)
        if (mask == 3) return new int[]{2, 3}; // HDR10 + HLG TV
        if (mask == 1) return new int[]{2};    // HDR10-only TV
        if (mask == 2) return new int[]{3};    // HLG-only TV
        return new int[]{};                    // SDR-only TV (1080p/4K non-HDR -> automatic HDR->SDR tone-mapping!)
    }

    static int findAltModeId(Object dynInfo, int excludeId) {
        try {
            Field modesField = dynInfo.getClass().getDeclaredField("supportedDisplayModes");
            Object[] modes = (Object[]) modesField.get(dynInfo);
            if (modes == null || modes.length < 2) return -1;
            int fallback = -1;
            for (Object m : modes) {
                Class<?> mc = m.getClass();
                int id = mc.getDeclaredField("id").getInt(m);
                if (id == excludeId) continue;
                int w = mc.getDeclaredField("width").getInt(m);
                int h = mc.getDeclaredField("height").getInt(m);
                if (fallback < 0) fallback = id;
                if (w == 1920 && h == 1080) return id; // Force genuine DRM modeset (1080p -> 4K) so exynos-drmdp re-applies 10-bit bpc!
            }
            return fallback;
        } catch (Throwable t) {
            return -1;
        }
    }

    static int findBestModeId(Object dynInfo) {
        try {
            Field modesField = dynInfo.getClass().getDeclaredField("supportedDisplayModes");
            Object[] modes = (Object[]) modesField.get(dynInfo);
            if (modes == null || modes.length == 0) return 0;

            int bestId = 0;
            long bestScore = -1;
            for (Object m : modes) {
                Class<?> mc = m.getClass();
                int id = mc.getDeclaredField("id").getInt(m);
                int w = mc.getDeclaredField("width").getInt(m);
                int h = mc.getDeclaredField("height").getInt(m);
                float fps = 60.0f;
                try {
                    fps = mc.getDeclaredField("peakRefreshRate").getFloat(m);
                } catch (Throwable ignored) {
                    try { fps = mc.getDeclaredField("vsyncRate").getFloat(m); } catch (Throwable ignored2) {}
                }
                // Strict priority: smooth refresh (50-60Hz) > highest 16:9 resolution > 59.94Hz cinema tiebreaker
                long resPixels = (w == 4096 && h == 2160) ? (3840L * 2160L - 1L) : ((long) w * h);
                long smoothBonus = (fps >= 49.5f && fps <= 61.0f) ? 1_000_000_000_000L : 0L;
                long hzBonus;
                if (fps >= 59.80f && fps <= 59.97f) {
                    hzBonus = 5000L; // 59.94Hz exact cinema cadence
                } else if (fps > 59.97f && fps <= 61.0f) {
                    hzBonus = 4000L; // 60.00Hz fallback
                } else {
                    hzBonus = Math.min(3999L, (long) (fps * 10.0f));
                }
                long score = smoothBonus + (resPixels * 10_000L) + hzBonus;
                if (score > bestScore) {
                    bestScore = score;
                    bestId = id;
                }
            }
            return bestId;
        } catch (Throwable t) {
            return 0;
        }
    }

    static int readLe16(byte[] b, int o) {
        return (b[o] & 0xFF) | ((b[o + 1] & 0xFF) << 8);
    }

    static int readLe32(byte[] b, int o) {
        return (b[o] & 0xFF) | ((b[o + 1] & 0xFF) << 8)
                | ((b[o + 2] & 0xFF) << 16) | ((b[o + 3] & 0xFF) << 24);
    }

    static void playWav(String path) throws Throwable {
        File f = new File(path);
        if (!f.exists() || f.length() < 44) {
            System.out.println("playWav: missing/invalid WAV " + path);
            return;
        }
        byte[] wav = new byte[(int) f.length()];
        try (FileInputStream fis = new FileInputStream(f)) {
            int got = 0;
            while (got < wav.length) {
                int r = fis.read(wav, got, wav.length - got);
                if (r < 0) break;
                got += r;
            }
        }
        if (wav[0] != 'R' || wav[1] != 'I' || wav[2] != 'F' || wav[3] != 'F'
                || wav[8] != 'W' || wav[9] != 'A' || wav[10] != 'V' || wav[11] != 'E') {
            System.out.println("playWav: not a RIFF/WAVE file");
            return;
        }
        int channels = 2;
        int sampleRate = 48000;
        int dataOff = -1;
        int dataLen = 0;
        int pos = 12;
        while (pos + 8 <= wav.length) {
            int sz = readLe32(wav, pos + 4);
            if (sz < 0 || pos + 8 + sz > wav.length) break;
            if (wav[pos] == 'f' && wav[pos + 1] == 'm' && wav[pos + 2] == 't' && wav[pos + 3] == ' ' && sz >= 16) {
                channels = readLe16(wav, pos + 10);
                sampleRate = readLe32(wav, pos + 12);
            } else if (wav[pos] == 'd' && wav[pos + 1] == 'a' && wav[pos + 2] == 't' && wav[pos + 3] == 'a') {
                dataOff = pos + 8;
                dataLen = sz;
                break;
            }
            pos += 8 + sz + (sz & 1);
        }
        if (dataOff < 0 || dataLen <= 0) {
            System.out.println("playWav: no data chunk");
            return;
        }

        int channelMask = (channels == 1) ? 4 : 12; // CHANNEL_OUT_MONO : CHANNEL_OUT_STEREO
        int encoding = 2; // ENCODING_PCM_16BIT

        Class<?> aaCls = Class.forName("android.media.AudioAttributes");
        Class<?> aaBuilderCls = Class.forName("android.media.AudioAttributes$Builder");
        Object aaBuilder = aaBuilderCls.getConstructor().newInstance();
        aaBuilderCls.getMethod("setUsage", int.class).invoke(aaBuilder, 1);       // USAGE_MEDIA -> routes to HDMI
        aaBuilderCls.getMethod("setContentType", int.class).invoke(aaBuilder, 4); // CONTENT_TYPE_SONIFICATION
        Object aa = aaBuilderCls.getMethod("build").invoke(aaBuilder);

        Class<?> afCls = Class.forName("android.media.AudioFormat");
        Class<?> afBuilderCls = Class.forName("android.media.AudioFormat$Builder");
        Object afBuilder = afBuilderCls.getConstructor().newInstance();
        afBuilderCls.getMethod("setEncoding", int.class).invoke(afBuilder, encoding);
        afBuilderCls.getMethod("setSampleRate", int.class).invoke(afBuilder, sampleRate);
        afBuilderCls.getMethod("setChannelMask", int.class).invoke(afBuilder, channelMask);
        Object af = afBuilderCls.getMethod("build").invoke(afBuilder);

        Class<?> atCls = Class.forName("android.media.AudioTrack");
        int minBuf = (Integer) atCls.getMethod("getMinBufferSize", int.class, int.class, int.class)
                .invoke(null, sampleRate, channelMask, encoding);
        int bufSize = Math.max(minBuf * 2, 16384);

        Class<?> atBuilderCls = Class.forName("android.media.AudioTrack$Builder");
        Object atBuilder = atBuilderCls.getConstructor().newInstance();
        atBuilderCls.getMethod("setAudioAttributes", aaCls).invoke(atBuilder, aa);
        atBuilderCls.getMethod("setAudioFormat", afCls).invoke(atBuilder, af);
        atBuilderCls.getMethod("setBufferSizeInBytes", int.class).invoke(atBuilder, bufSize);
        atBuilderCls.getMethod("setTransferMode", int.class).invoke(atBuilder, 1); // MODE_STREAM
        Object track = atBuilderCls.getMethod("build").invoke(atBuilder);

        Method writeMethod = atCls.getMethod("write", byte[].class, int.class, int.class);
        atCls.getMethod("play").invoke(track);

        // Pre-roll 300ms digital silence so HDMI audio receiver wakes smoothly without clipping note 1
        int frameBytes = channels * 2;
        int preBytes = ((sampleRate * 300) / 1000) * frameBytes;
        byte[] silence = new byte[4096];
        for (int rem = preBytes; rem > 0; ) {
            int chunk = Math.min(rem, silence.length);
            writeMethod.invoke(track, silence, 0, chunk);
            rem -= chunk;
        }
        // Stream the chime PCM payload
        int written = 0;
        while (written < dataLen) {
            int chunk = Math.min(4096, dataLen - written);
            int res = (Integer) writeMethod.invoke(track, wav, dataOff + written, chunk);
            if (res <= 0) break;
            written += res;
        }
        // Trailing 200ms silence so AudioFlinger drains the stereo reverb tail cleanly
        int tailBytes = ((sampleRate * 200) / 1000) * frameBytes;
        for (int rem = tailBytes; rem > 0; ) {
            int chunk = Math.min(rem, silence.length);
            writeMethod.invoke(track, silence, 0, chunk);
            rem -= chunk;
        }
        atCls.getMethod("stop").invoke(track);
        atCls.getMethod("release").invoke(track);
        System.out.println("playWav: played " + written + " PCM bytes (" + sampleRate + "Hz " + channels + "ch)");
    }

    public static void main(String[] args) {
        try {
            if (args != null && args.length >= 2 && "--play-wav".equals(args[0])) {
                playWav(args[1]);
                System.exit(0);
            }

            System.loadLibrary("android_servers");
            Class<?> dc = Class.forName("com.android.server.display.DisplayControl");
            Class<?> ibinderCls = Class.forName("android.os.IBinder");
            Class<?> sc = Class.forName("android.view.SurfaceControl");
            Class<?> specsCls = Class.forName("android.view.SurfaceControl$DesiredDisplayModeSpecs");

            Method getIds = dc.getDeclaredMethod("getPhysicalDisplayIds");
            long[] ids = (long[]) getIds.invoke(null);
            Method getToken = dc.getDeclaredMethod("getPhysicalDisplayToken", long.class);

            if (args != null && args.length >= 2 && "--restore-ls".equals(args[0])) {
                int targetStack = Integer.parseInt(args[1]);
                Class<?> txCls = Class.forName("android.view.SurfaceControl$Transaction");
                Method setStack = txCls.getMethod("setDisplayLayerStack", ibinderCls, int.class);
                Method apply = txCls.getMethod("apply");
                for (long id : ids) {
                    if (id != INTERNAL_ID) {
                        Object token = getToken.invoke(null, id);
                        Object tx = txCls.getConstructor().newInstance();
                        setStack.invoke(tx, token, targetStack);
                        apply.invoke(tx);
                        System.out.println("Restored layerStack=" + targetStack + " on display " + id);
                    }
                }
                return;
            }

            if (args != null && args.length >= 1 && "--refresh-cm".equals(args[0])) {
                Method setCM = sc.getDeclaredMethod("setActiveColorMode", ibinderCls, int.class);
                for (long id : ids) {
                    if (id != INTERNAL_ID) {
                        Object token = getToken.invoke(null, id);
                        setCM.invoke(null, token, 9);
                        Thread.sleep(150);
                        setCM.invoke(null, token, 7);
                        System.out.println("Refreshed ExternalDisplay colorMode (9 -> 7) on display " + id);
                    }
                }
                return;
            }

            Method getSpecs = sc.getDeclaredMethod("getDesiredDisplayModeSpecs", ibinderCls);
            Method setSpecs = sc.getDeclaredMethod("setDesiredDisplayModeSpecs", ibinderCls, Array.newInstance(specsCls, 0).getClass());
            Method overrideHdr = dc.getDeclaredMethod("overrideHdrTypes", ibinderCls, int[].class);
            Method getDynInfo = sc.getDeclaredMethod("getDynamicDisplayInfo", long.class);

            if (args != null && args.length >= 1 && "--bounce-10b".equals(args[0])) {
                Field defaultModeField = specsCls.getDeclaredField("defaultMode");
                Field tokenField = specsCls.getDeclaredField("displayToken");
                Field allowGroupField = specsCls.getDeclaredField("allowGroupSwitching");
                for (long id : ids) {
                    if (id != INTERNAL_ID) {
                        Object token = getToken.invoke(null, id);
                        Object dynInfo = getDynInfo.invoke(null, id);
                        int targetMode = (dynInfo != null) ? findBestModeId(dynInfo) : 0;
                        int altMode = (dynInfo != null) ? findAltModeId(dynInfo, targetMode) : -1;
                        if (altMode >= 0) {
                            Object specs = getSpecs.invoke(null, token);
                            Object specsArray = Array.newInstance(specsCls, 1);
                            defaultModeField.setInt(specs, altMode);
                            tokenField.set(specs, token);
                            allowGroupField.setBoolean(specs, true);
                            Array.set(specsArray, 0, specs);
                            Object r1 = setSpecs.invoke(null, token, specsArray);
                            System.out.println("bounce-10b step1 (mode " + altMode + ") result: " + r1);
                            Thread.sleep(550);
                            specs = getSpecs.invoke(null, token);
                            defaultModeField.setInt(specs, targetMode);
                            tokenField.set(specs, token);
                            allowGroupField.setBoolean(specs, true);
                            Array.set(specsArray, 0, specs);
                            setSpecs.invoke(null, token, specsArray);
                            Thread.sleep(150);
                            specs = getSpecs.invoke(null, token);
                            defaultModeField.setInt(specs, targetMode);
                            tokenField.set(specs, token);
                            allowGroupField.setBoolean(specs, false);
                            Array.set(specsArray, 0, specs);
                            Object r2 = setSpecs.invoke(null, token, specsArray);
                            System.out.println("bounce-10b step2 (mode " + targetMode + ") result: " + r2);
                        }
                    }
                }
                return;
            }

            int edidHdrMask = readEdidHdrMask();
            int[] hdrTypes = hdrTypesForMask(edidHdrMask);
            System.out.println("EDID HDR mask=" + edidHdrMask + " (PQ=" + ((edidHdrMask & 1) != 0) + ", HLG=" + ((edidHdrMask & 2) != 0) + ")");

            for (long id : ids) {
                if (id != INTERNAL_ID) {
                    Object token = getToken.invoke(null, id);
                    overrideHdr.invoke(null, token, hdrTypes);
                    Thread.sleep(300);

                    Object dynInfo = getDynInfo.invoke(null, id);
                    int targetMode = (dynInfo != null) ? findBestModeId(dynInfo) : 0;
                    int activeMode = -1;
                    if (dynInfo != null) {
                        try { activeMode = dynInfo.getClass().getDeclaredField("activeDisplayModeId").getInt(dynInfo); } catch (Throwable ignored) {}
                    }

                    Object specs = getSpecs.invoke(null, token);
                    Field defaultModeField = specsCls.getDeclaredField("defaultMode");
                    Field tokenField = specsCls.getDeclaredField("displayToken");
                    Field allowGroupField = specsCls.getDeclaredField("allowGroupSwitching");
                    Object specsArray = Array.newInstance(specsCls, 1);

                    // If switching across resolution/refresh groups (e.g. 1080p -> 4K@59.94Hz), briefly allow group switching
                    if (activeMode != targetMode) {
                        defaultModeField.setInt(specs, targetMode);
                        tokenField.set(specs, token);
                        allowGroupField.setBoolean(specs, true);
                        Array.set(specsArray, 0, specs);
                        setSpecs.invoke(null, token, specsArray);
                        Thread.sleep(150);
                        specs = getSpecs.invoke(null, token);
                    }

                    defaultModeField.setInt(specs, targetMode);
                    tokenField.set(specs, token);
                    allowGroupField.setBoolean(specs, false);
                    Array.set(specsArray, 0, specs);
                    Object res = setSpecs.invoke(null, token, specsArray);
                    System.out.println("setDesiredDisplayModeSpecs (mode " + targetMode + ") result: " + res);
                }
            }
        } catch (Throwable t) {
            t.printStackTrace(System.out);
        }
    }
}
