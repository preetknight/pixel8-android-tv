import java.io.*;
import java.lang.reflect.*;
import java.util.*;

public class Keep4KHDR implements Runnable {
    static final long INTERNAL_ID = 4619827078044484352L;

    static int readEdidHdrMask() {
        try {
            File f = new File("/sys/class/drm/card0-DP-1/edid");
            if (!f.exists()) return 3;
            byte[] edid = new byte[512];
            int n;
            try (FileInputStream fis = new FileInputStream(f)) {
                n = fis.read(edid);
            }
            if (n < 128) return 3;
            int mask = 0;
            int blocks = n / 128;
            for (int blk = 1; blk < blocks; blk++) {
                int base = blk * 128;
                if ((edid[base] & 0xFF) != 0x02) continue;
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
                        if ((eotf & 0x04) != 0) mask |= 1;
                        if ((eotf & 0x08) != 0) mask |= 2;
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
        if (mask == 3) return new int[]{2, 3};
        if (mask == 1) return new int[]{2};
        if (mask == 2) return new int[]{3};
        return new int[]{};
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

    static void setInternalPower(Method getToken, Method setPower, int mode) {
        try {
            Object intToken = getToken.invoke(null, INTERNAL_ID);
            if (intToken != null) {
                setPower.invoke(null, intToken, mode);
            }
        } catch (Throwable ignored) {}
    }

    /* Android 17 can persist HDMI as "non-default" (disabled) for STRATEGY_MEDIA (0),
     * routing TV audio silently to the muted phone speaker. Clear that flag on TV connect
     * (does not override Bluetooth headphones/speakers, which still take priority when connected).
     */
    static void ensureHdmiAudioEnabled() {
        try {
            Class<?> sm = Class.forName("android.os.ServiceManager");
            Object binder = sm.getDeclaredMethod("getService", String.class).invoke(null, "audio");
            if (binder == null) return;
            Class<?> stub = Class.forName("android.media.IAudioService$Stub");
            Object svc = stub.getDeclaredMethod("asInterface", Class.forName("android.os.IBinder")).invoke(null, binder);
            if (svc == null) return;

            Class<?> adaCls = Class.forName("android.media.AudioDeviceAttributes");
            Class<?> adiCls = Class.forName("android.media.AudioDeviceInfo");
            int typeHdmi = adiCls.getField("TYPE_HDMI").getInt(null);
            int roleOut = adaCls.getField("ROLE_OUTPUT").getInt(null);

            Method getNd = svc.getClass().getMethod("getNonDefaultDevicesForStrategy", int.class);
            List<?> nd = (List<?>) getNd.invoke(svc, 0);
            if (nd == null || nd.isEmpty()) return;

            Method getType = adaCls.getMethod("getType");
            Method getRole = adaCls.getMethod("getRole");
            Method rem = svc.getClass().getMethod("removeDeviceAsNonDefaultForStrategy", int.class, adaCls);
            for (Object dev : nd) {
                if (((Integer) getType.invoke(dev)) == typeHdmi && ((Integer) getRole.invoke(dev)) == roleOut) {
                    int rc = (Integer) rem.invoke(svc, 0, dev);
                    System.out.println("Cleared HDMI from non-default audio strategy (rc=" + rc + ")");
                }
            }
        } catch (Throwable ignored) {}
    }

    static void touchFile(String path, String content) {
        try (FileOutputStream fos = new FileOutputStream(path)) {
            if (content != null) fos.write(content.getBytes());
        } catch (Throwable ignored) {}
    }

    static void deleteFile(String path) {
        try { new File(path).delete(); } catch (Throwable ignored) {}
    }

    /* Parse connected TV's VESA EDID Manufacturer PNP ID (bytes 8..9), Product Code (10..11),
     * and 13-byte Monitor Name (0xFC descriptor), persist to /data/local/tmp/.last_tv_edid,
     * and broadcast silently to TvRemoteIrSetup so Google TV Remote IR auto-matches ANY TV!
     */
    static void broadcastTvEdidAsync() {
        Thread t = new Thread(() -> {
            try {
                File f = new File("/sys/class/drm/card0-DP-1/edid");
                if (!f.exists()) return;
                byte[] edid = new byte[128];
                int n;
                try (FileInputStream fis = new FileInputStream(f)) {
                    n = fis.read(edid);
                }
                if (n < 128) return;
                // Validate EDID header 00 FF FF FF FF FF FF 00
                if ((edid[0] & 0xFF) != 0x00 || (edid[1] & 0xFF) != 0xFF || (edid[7] & 0xFF) != 0x00) return;

                int mfg = ((edid[8] & 0xFF) << 8) | (edid[9] & 0xFF);
                char c1 = (char) ('@' + ((mfg >> 10) & 0x1F));
                char c2 = (char) ('@' + ((mfg >> 5) & 0x1F));
                char c3 = (char) ('@' + (mfg & 0x1F));
                String pnp = "" + c1 + c2 + c3;
                int prod = (edid[10] & 0xFF) | ((edid[11] & 0xFF) << 8);
                String product = String.format("%04X", prod);

                String monitorName = "";
                for (int off = 54; off <= 108; off += 18) {
                    if (edid[off] == 0 && edid[off + 1] == 0 && edid[off + 2] == 0
                            && (edid[off + 3] & 0xFF) == 0xFC) {
                        StringBuilder sb = new StringBuilder();
                        for (int j = 5; j < 18; j++) {
                            int ch = edid[off + j] & 0xFF;
                            if (ch == 0x0A || ch == 0x00) break;
                            if (ch >= 0x20 && ch <= 0x7E) sb.append((char) ch);
                        }
                        monitorName = sb.toString().trim();
                        break;
                    }
                }

                // Write world-readable snapshot for MainActivity UI
                File out = new File("/data/local/tmp/.last_tv_edid");
                touchFile(out.getAbsolutePath(), pnp + "|" + product + "|" + monitorName + "\n");
                out.setReadable(true, false);

                System.out.println("EDID Auto-IR broadcast: pnp=" + pnp + " product=" + product + " name=" + monitorName);
                new ProcessBuilder(
                        "/system/bin/am", "broadcast",
                        "-n", "com.preetknight.tvirsetup/.AutoIrReceiver",
                        "-a", "com.preetknight.tvirsetup.AUTO_EDID",
                        "--es", "pnp", pnp,
                        "--es", "product", product,
                        "--es", "name", monitorName
                ).start().waitFor();
            } catch (Throwable ignored) {}
        }, "AutoIrEdid");
        t.setDaemon(true);
        t.start();
    }

    @Override
    public void run() {
        try {
            Process p = new ProcessBuilder("/system/bin/sh", "/data/adb/modules/dp_hdr10/play_splash.sh", "--hotplug")
                    .redirectErrorStream(true)
                    .redirectOutput(new File("/data/local/tmp/splash.log"))
                    .start();
            p.waitFor();
        } catch (Throwable ignored) {
            deleteFile("/dev/boot_splash_mute");
            deleteFile("/dev/boot_splash_active");
        }
    }

    static void launchHotplugSplash() {
        File script = new File("/data/adb/modules/dp_hdr10/play_splash.sh");
        File active = new File("/dev/boot_splash_active");
        if (!script.exists() || active.exists()) return;
        // Touch splash guards synchronously BEFORE spawning shell so auto_hdr & 03_android_tv pause with zero race
        touchFile("/dev/boot_splash_active", "hotplug\n");
        touchFile("/dev/boot_splash_mute", "1\n");
        Thread t = new Thread(new Keep4KHDR(), "HotplugSplash");
        t.setDaemon(true);
        t.start();
    }

    public static void main(String[] args) {
        try {
            System.loadLibrary("android_servers");
            Class<?> dc = Class.forName("com.android.server.display.DisplayControl");
            Class<?> ibinderCls = Class.forName("android.os.IBinder");
            Class<?> sc = Class.forName("android.view.SurfaceControl");
            Class<?> specsCls = Class.forName("android.view.SurfaceControl$DesiredDisplayModeSpecs");

            Method getIds = dc.getDeclaredMethod("getPhysicalDisplayIds");
            Method getToken = dc.getDeclaredMethod("getPhysicalDisplayToken", long.class);
            Method getSpecs = sc.getDeclaredMethod("getDesiredDisplayModeSpecs", ibinderCls);
            Method setSpecs = sc.getDeclaredMethod("setDesiredDisplayModeSpecs", ibinderCls, Array.newInstance(specsCls, 0).getClass());
            Method overrideHdr = dc.getDeclaredMethod("overrideHdrTypes", ibinderCls, int[].class);
            Method getDynInfo = sc.getDeclaredMethod("getDynamicDisplayInfo", long.class);
            Method setPower = sc.getDeclaredMethod("setDisplayPowerMode", ibinderCls, int.class);

            Field defaultModeField = specsCls.getDeclaredField("defaultMode");
            Field tokenField = specsCls.getDeclaredField("displayToken");
            Field allowGroupField = specsCls.getDeclaredField("allowGroupSwitching");

            boolean skipFirstHdr = (args != null && args.length > 0 && "--skip-first-hdr".equals(args[0]));
            long lastHandledId = -1;
            int lastInternalPower = -1;
            boolean wasDisconnected = false;
            int disconnectedTicks = 0;
            int dummyDisplayTicks = 0;
            int audioRecheckTicks = 0;
            boolean splashWasActive = new File("/dev/boot_splash_active").exists();

            while (true) {
                try {
                long[] ids = (long[]) getIds.invoke(null);
                boolean foundExternal = false;
                for (long id : ids) {
                    if (id != INTERNAL_ID) {
                        foundExternal = true;
                        Object token = getToken.invoke(null, id);
                        // LG OLED + VL605 briefly raises HPD ~2s before HDMI EDID is ready, creating a
                        // transient EDID-less dummy display (id == port number, e.g. 123). Defer hotplug
                        // splash up to ~4s until the real EDID display (64-bit stable ID) arrives so we
                        // never race the 2nd HPD pulse or cache a dead display's layerStack!
                        if (wasDisconnected && id < 10000L && dummyDisplayTicks < 8) {
                            dummyDisplayTicks++;
                            System.out.println("Deferring hotplug splash for transient EDID-less display " + id + " (tick " + dummyDisplayTicks + ")");
                            continue;
                        }
                        if (id >= 10000L) dummyDisplayTicks = 0;
                        if (id != lastHandledId) {
                            if (wasDisconnected) {
                                wasDisconnected = false;
                                disconnectedTicks = 0;
                                dummyDisplayTicks = 0;
                                System.out.println("External TV reconnected (display " + id + ") — triggering Google Pixel TV splash");
                                launchHotplugSplash();
                            }
                            if (skipFirstHdr) {
                                skipFirstHdr = false;
                                ensureHdmiAudioEnabled();
                                broadcastTvEdidAsync();
                                lastHandledId = id;
                                System.out.println("Initial boot display " + id + " already configured by Set4KHDR");
                            } else {
                                int edidHdrMask = readEdidHdrMask();
                                try {
                                    overrideHdr.invoke(null, token, hdrTypesForMask(edidHdrMask));
                                } catch (Throwable hdrErr) {
                                    System.out.println("overrideHdrTypes skipped on reconnect: " + hdrErr);
                                }
                                ensureHdmiAudioEnabled();
                                broadcastTvEdidAsync();
                                audioRecheckTicks = 3;
                                lastHandledId = id;
                                System.out.println("Applied EDID HDR mask=" + edidHdrMask + " on display " + id);
                                Thread.sleep(300);
                            }
                        } else if (audioRecheckTicks > 0) {
                            // Re-check HDMI non-default audio for a few seconds in case AudioDeviceBroker registers late
                            ensureHdmiAudioEnabled();
                            audioRecheckTicks--;
                        }
                        Object dynInfo = getDynInfo.invoke(null, id);
                        if (dynInfo != null) {
                            int targetMode = findBestModeId(dynInfo);
                            Field activeModeField = dynInfo.getClass().getDeclaredField("activeDisplayModeId");
                            int activeMode = activeModeField.getInt(dynInfo);
                            Object specs = getSpecs.invoke(null, token);
                            int curDefaultMode = defaultModeField.getInt(specs);
                            boolean curAllowGroup = allowGroupField.getBoolean(specs);
                            if (activeMode != targetMode || curDefaultMode != targetMode || curAllowGroup) {
                                Object specsArray = Array.newInstance(specsCls, 1);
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
                                setSpecs.invoke(null, token, specsArray);
                                System.out.println("Locked best mode " + targetMode + " (allowGroupSwitching=false) on display " + id);
                            }
                            touchFile("/dev/dp_mode_ready", id + "\n");
                        }
                    }
                }
                boolean splashNow = new File("/dev/boot_splash_active").exists();
                if (foundExternal) {
                    disconnectedTicks = 0;
                    // Power off built-in phone OLED panel while TV mirroring runs (also re-apply after wake/splash!)
                    if (lastInternalPower != 0 || (splashWasActive && !splashNow)) {
                        setInternalPower(getToken, setPower, 0);
                        lastInternalPower = 0;
                        System.out.println("Internal OLED powered OFF (external TV active)");
                    }
                } else {
                    lastHandledId = -1;
                    audioRecheckTicks = 0;
                    dummyDisplayTicks = 0;
                    deleteFile("/dev/dp_mode_ready");
                    disconnectedTicks++;
                    if (disconnectedTicks == 2) {
                        wasDisconnected = true; // Debounced (>= 1.0s) real disconnect
                        // Immediately pause any playing movie/media when TV turns off (saves position & stops background audio/HDR stream)
                        try {
                            new ProcessBuilder("/system/bin/input", "keyevent", "127").start();
                        } catch (Throwable ignored) {}
                    } else if (disconnectedTicks > 2) {
                        wasDisconnected = true;
                    }
                    // Safety: immediately wake internal phone OLED if HDMI is unplugged
                    if (lastInternalPower != 2) {
                        setInternalPower(getToken, setPower, 2);
                        lastInternalPower = 2;
                        System.out.println("Internal OLED powered ON (external TV disconnected)");
                    }
                }
                splashWasActive = splashNow;
                Thread.sleep((foundExternal && dummyDisplayTicks == 0) ? 1500 : 500);
                } catch (Throwable loopErr) {
                    loopErr.printStackTrace(System.out);
                    try { Thread.sleep(1500); } catch (Throwable ignored) {}
                }
            }
        } catch (Throwable t) {
            t.printStackTrace(System.out);
        }
    }
}
