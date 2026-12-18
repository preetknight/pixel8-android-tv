import java.lang.reflect.*;

public class Set4KHDR {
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

            for (long id : ids) {
                if (id != INTERNAL_ID) {
                    Object token = getToken.invoke(null, id);
                    overrideHdr.invoke(null, token, new int[]{1, 2, 3, 4});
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
