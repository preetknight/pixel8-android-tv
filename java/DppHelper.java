import android.net.wifi.IDppCallback;
import android.os.Binder;
import android.os.Bundle;
import android.os.IBinder;

import java.lang.reflect.Method;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * Instant root Binder helper for Android Wi-Fi Easy Connect (DPP Enrollee Responder).
 * Unlike `cmd wifi start-dpp-enrollee-responder` (which buffers stdout behind a 10s latch),
 * this flushes the DPP bootstrap URI in ~100ms, streams live progress/success/failure events,
 * and immediately connects Pixel 8 to the received networkId on onSuccessConfigReceived().
 */
public class DppHelper {
    public static void main(String[] args) {
        String deviceInfo = (args != null && args.length > 0 && args[0] != null && !args[0].isEmpty())
                ? args[0] : "PixelTV";
        final CountDownLatch done = new CountDownLatch(1);

        try {
            Class<?> smClass = Class.forName("android.os.ServiceManager");
            IBinder wifiBinder = (IBinder) smClass.getMethod("getService", String.class).invoke(null, "wifi");
            if (wifiBinder == null) {
                System.out.println("ERROR=no_wifi_service");
                System.out.flush();
                System.exit(1);
                return;
            }

            Class<?> stubClass = Class.forName("android.net.wifi.IWifiManager$Stub");
            final Object wifiMgr = stubClass.getMethod("asInterface", IBinder.class).invoke(null, wifiBinder);
            final Class<?> iWifiClass = Class.forName("android.net.wifi.IWifiManager");

            final Method stopDpp = iWifiClass.getMethod("stopDppSession");
            final Method startDpp = iWifiClass.getMethod("startDppAsEnrolleeResponder",
                    IBinder.class, String.class, int.class, IDppCallback.class);

            Runtime.getRuntime().addShutdownHook(new Thread(() -> {
                try { stopDpp.invoke(wifiMgr); } catch (Throwable ignored) {}
            }));

            try { stopDpp.invoke(wifiMgr); } catch (Throwable ignored) {}

            IDppCallback.Stub cb = new IDppCallback.Stub() {
                @Override
                public void onBootstrapUriGenerated(String uri) {
                    System.out.println("URI=" + uri);
                    System.out.flush();
                }

                @Override
                public void onProgress(int status) {
                    System.out.println("PROGRESS=" + status);
                    System.out.flush();
                }

                @Override
                public void onSuccessConfigReceived(int newNetworkId) {
                    System.out.println("CONFIG=" + newNetworkId);
                    System.out.flush();
                    // Immediately enable & connect to the newly provisioned Wi-Fi network
                    try {
                        Method enableNet = iWifiClass.getMethod("enableNetwork", int.class, boolean.class, String.class);
                        enableNet.invoke(wifiMgr, newNetworkId, true, "com.android.shell");
                    } catch (Throwable ignored) {}
                    try {
                        Class<?> cfgClass = Class.forName("android.net.wifi.WifiConfiguration");
                        Class<?> alClass = Class.forName("android.net.wifi.IActionListener");
                        Method connect = iWifiClass.getMethod("connect",
                                cfgClass, int.class, alClass, String.class, Bundle.class);
                        connect.invoke(wifiMgr, null, newNetworkId, null, "com.android.shell", new Bundle());
                    } catch (Throwable ignored) {}
                    done.countDown();
                }

                @Override
                public void onSuccess(int status) {
                    System.out.println("SUCCESS=" + status);
                    System.out.flush();
                    done.countDown();
                }

                @Override
                public void onFailure(int code, String ssid, String channelList, int[] bandArray) {
                    System.out.println("FAILURE=" + code);
                    System.out.flush();
                    done.countDown();
                }
            };

            // Keep alive until caller closes stdin, callback finishes, or 5-minute safety timeout
            Thread stdinWatch = new Thread(() -> {
                try {
                    while (System.in.read() != -1) { /* wait for EOF */ }
                } catch (Throwable ignored) {}
                done.countDown();
            }, "StdinWatch");
            stdinWatch.setDaemon(true);
            stdinWatch.start();

            startDpp.invoke(wifiMgr, new Binder(), deviceInfo, 0, cb);
            done.await(300, TimeUnit.SECONDS);

            try { stopDpp.invoke(wifiMgr); } catch (Throwable ignored) {}
        } catch (Throwable t) {
            System.out.println("ERROR=" + t.getClass().getSimpleName() + ":" + t.getMessage());
            System.out.flush();
            System.exit(1);
        }
        System.exit(0);
    }
}
