import java.lang.reflect.*;

public class Keep4KHDR {
    static final long INTERNAL_ID = 4619827078044484352L;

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
                // Prefer 3840x2160, and 59.94Hz (exact 2.5x of 23.976fps movies) over 60.00Hz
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

    static void setInternalPower(Method getToken, Method setPower, int mode) {
        try {
            Object intToken = getToken.invoke(null, INTERNAL_ID);
            if (intToken != null) {
                setPower.invoke(null, intToken, mode);
            }
        } catch (Throwable ignored) {}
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

            long lastHandledId = -1;
            int lastInternalPower = -1;
            while (true) {
                long[] ids = (long[]) getIds.invoke(null);
                boolean foundExternal = false;
                for (long id : ids) {
                    if (id != INTERNAL_ID) {
                        foundExternal = true;
                        Object token = getToken.invoke(null, id);
                        if (id != lastHandledId) {
                            overrideHdr.invoke(null, token, new int[]{1, 2, 3, 4});
                            lastHandledId = id;
                            Thread.sleep(500);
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
                                defaultModeField.setInt(specs, targetMode);
                                tokenField.set(specs, token);
                                allowGroupField.setBoolean(specs, false);
                                Object specsArray = Array.newInstance(specsCls, 1);
                                Array.set(specsArray, 0, specs);
                                setSpecs.invoke(null, token, specsArray);
                                System.out.println("Locked best mode " + targetMode + " (allowGroupSwitching=false) on display " + id);
                            }
                        }
                    }
                }
                if (foundExternal) {
                    // Power off built-in phone OLED panel while TV mirroring runs (zero GPU waste, zero burn-in)
                    if (lastInternalPower != 0) {
                        setInternalPower(getToken, setPower, 0);
                        lastInternalPower = 0;
                        System.out.println("Internal OLED powered OFF (external TV active)");
                    }
                } else {
                    lastHandledId = -1;
                    // Safety: immediately wake internal phone OLED if HDMI is unplugged
                    if (lastInternalPower != 2) {
                        setInternalPower(getToken, setPower, 2);
                        lastInternalPower = 2;
                        System.out.println("Internal OLED powered ON (external TV disconnected)");
                    }
                }
                Thread.sleep(5000);
            }
        } catch (Throwable t) {
            t.printStackTrace(System.out);
        }
    }
}
