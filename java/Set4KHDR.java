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
                long pixels = (long) w * h;
                if (w == 3840 && h == 2160) pixels += 100_000_000L;
                long hzBonus;
                if (fps >= 59.80f && fps <= 59.97f) {
                    hzBonus = 20_000_000L; // 59.94Hz exact cinema cadence
                } else if (fps > 59.97f && fps <= 61.0f) {
                    hzBonus = 10_000_000L; // 60.00Hz fallback
                } else {
                    hzBonus = (long) (fps * 1000);
                }
                long score = pixels + hzBonus;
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

    public static void main(String[] args) {
        try {
            System.loadLibrary("android_servers");
            Class<?> dc = Class.forName("com.android.server.display.DisplayControl");
            Class<?> ibinderCls = Class.forName("android.os.IBinder");
            Class<?> sc = Class.forName("android.view.SurfaceControl");
            Class<?> specsCls = Class.forName("android.view.SurfaceControl$DesiredDisplayModeSpecs");

            Method getIds = dc.getDeclaredMethod("getPhysicalDisplayIds");
            long[] ids = (long[]) getIds.invoke(null);
            Method getToken = dc.getDeclaredMethod("getPhysicalDisplayToken", long.class);
            Method getSpecs = sc.getDeclaredMethod("getDesiredDisplayModeSpecs", ibinderCls);
            Method setSpecs = sc.getDeclaredMethod("setDesiredDisplayModeSpecs", ibinderCls, Array.newInstance(specsCls, 0).getClass());
            Method overrideHdr = dc.getDeclaredMethod("overrideHdrTypes", ibinderCls, int[].class);
            Method getDynInfo = sc.getDeclaredMethod("getDynamicDisplayInfo", long.class);

            int edidHdrMask = readEdidHdrMask();
            int[] hdrTypes = hdrTypesForMask(edidHdrMask);
            System.out.println("EDID HDR mask=" + edidHdrMask + " (PQ=" + ((edidHdrMask & 1) != 0) + ", HLG=" + ((edidHdrMask & 2) != 0) + ")");

            for (long id : ids) {
                if (id != INTERNAL_ID) {
                    Object token = getToken.invoke(null, id);
                    overrideHdr.invoke(null, token, hdrTypes);
                    Thread.sleep(1000);

                    Object dynInfo = getDynInfo.invoke(null, id);
                    int targetMode = (dynInfo != null) ? findBestModeId(dynInfo) : 0;

                    Object specs = getSpecs.invoke(null, token);
                    Field defaultModeField = specsCls.getDeclaredField("defaultMode");
                    Field tokenField = specsCls.getDeclaredField("displayToken");
                    Field allowGroupField = specsCls.getDeclaredField("allowGroupSwitching");
                    defaultModeField.setInt(specs, targetMode);
                    tokenField.set(specs, token);
                    allowGroupField.setBoolean(specs, false);

                    Object specsArray = Array.newInstance(specsCls, 1);
                    Array.set(specsArray, 0, specs);
                    Object res = setSpecs.invoke(null, token, specsArray);
                    System.out.println("setDesiredDisplayModeSpecs (mode " + targetMode + ") result: " + res);
                    Thread.sleep(1000);
                    System.out.println("After 1s specs: " + getSpecs.invoke(null, token));
                }
            }
        } catch (Throwable t) {
            t.printStackTrace(System.out);
        }
    }
}
