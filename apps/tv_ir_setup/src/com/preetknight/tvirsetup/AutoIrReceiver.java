package com.preetknight.tvirsetup;

import android.bluetooth.BluetoothDevice;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.widget.Toast;

/**
 * Headless background receiver for Automatic EDID -> Google TV Remote IR switching.
 *
 * Actions:
 *  - com.preetknight.tvirsetup.AUTO_EDID  (extras: pnp, product, name, [force])
 *  - com.preetknight.tvirsetup.SET_BRAND  (extra: brand)
 *  - android.bluetooth.device.action.ACL_CONNECTED (flushes pending IR update if remote was asleep on TV plug-in!)
 */
public class AutoIrReceiver extends BroadcastReceiver {

    private static final String TAG = "TvIrAuto";
    public static final String ACTION_AUTO_EDID = "com.preetknight.tvirsetup.AUTO_EDID";
    public static final String ACTION_SET_BRAND = "com.preetknight.tvirsetup.SET_BRAND";

    @Override
    public void onReceive(Context context, Intent intent) {
        if (intent == null || intent.getAction() == null) return;
        final String action = intent.getAction();
        final Context appCtx = context.getApplicationContext();
        final SharedPreferences prefs = appCtx.getSharedPreferences(EdidTvMatcher.PREFS, Context.MODE_PRIVATE);

        if (BluetoothDevice.ACTION_ACL_CONNECTED.equals(action)) {
            String pendingId = prefs.getString(EdidTvMatcher.KEY_PENDING_ID, "");
            if (pendingId == null || pendingId.isEmpty()) return;
            BluetoothDevice dev = intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE);
            String dname = "";
            try { if (dev != null && dev.getName() != null) dname = dev.getName().toLowerCase(); } catch (SecurityException ignored) {}
            if (!dname.contains("remote") && !dname.contains("chromecast") && !dname.contains("google tv")) {
                return;
            }
            IrEncoder.TvProfile profile = IrEncoder.findById(pendingId);
            if (profile == null) {
                prefs.edit().remove(EdidTvMatcher.KEY_PENDING_ID).apply();
                return;
            }
            Log.i(TAG, "Remote woke up (" + dname + "), flashing pending IR profile: " + profile.id);
            PendingResult pr = goAsync();
            flashWithRetry(appCtx, profile, false, "Remote synced: " + profile.name, pr, true);
            return;
        }

        if (ACTION_SET_BRAND.equals(action)) {
            String brand = intent.getStringExtra("brand");
            IrEncoder.TvProfile profile = IrEncoder.findById(brand);
            if (profile == null) {
                Log.w(TAG, "SET_BRAND unknown profile: " + brand);
                return;
            }
            PendingResult pr = goAsync();
            flashWithRetry(appCtx, profile, false, "TV Remote IR: " + profile.name, pr, false);
            return;
        }

        if (ACTION_AUTO_EDID.equals(action)) {
            String pnp = intent.getStringExtra("pnp");
            String product = intent.getStringExtra("product");
            String name = intent.getStringExtra("name");
            boolean force = intent.getBooleanExtra("force", false);

            EdidTvMatcher.EdidInfo edid = new EdidTvMatcher.EdidInfo(pnp, product, name);
            if (!edid.isValid()) {
                Log.w(TAG, "AUTO_EDID ignored: empty/invalid EDID");
                return;
            }

            EdidTvMatcher.MatchResult match = EdidTvMatcher.match(appCtx, edid);
            EdidTvMatcher.saveLastEdid(appCtx, edid, match.source);

            if (!force && !EdidTvMatcher.isAutoEnabled(appCtx)) {
                Log.i(TAG, "AUTO_EDID disabled by user (detected " + edid.displayLabel() + ")");
                return;
            }

            IrEncoder.TvProfile target = match.profile;
            String currentActive = prefs.getString(EdidTvMatcher.KEY_ACTIVE_ID, "");
            boolean alreadyMatches = target.isReset
                    ? ("RESET_BT".equals(currentActive) || currentActive.isEmpty())
                    : target.id.equalsIgnoreCase(currentActive);

            if (!force && alreadyMatches) {
                prefs.edit().remove(EdidTvMatcher.KEY_PENDING_ID).apply();
                Log.i(TAG, "AUTO_EDID already active (" + target.id + ") for " + edid.displayLabel() + " — skipped BLE write");
                return;
            }

            String toastMsg = match.isUnknownFallback
                    ? "Unknown TV (" + edid.displayLabel() + ") — Volume set to Bluetooth. Open TV Remote IR to scan IR codes."
                    : "TV Remote IR auto-set: " + target.name + " (" + edid.pnp + ")";

            Log.i(TAG, "AUTO_EDID matched " + edid.displayLabel() + " -> " + target.id + " (" + match.source + ")");
            PendingResult pr = goAsync();
            flashWithRetry(appCtx, target, match.isUnknownFallback, toastMsg, pr, false);
        }
    }

    private static void flashWithRetry(
            Context appCtx,
            IrEncoder.TvProfile profile,
            boolean isUnknownFallback,
            String toastMsg,
            PendingResult pr,
            boolean delayStart) {

        Handler main = new Handler(Looper.getMainLooper());
        Runnable attempt1 = () -> runAttempt(appCtx, profile, isUnknownFallback, toastMsg, pr, 1);
        if (delayStart) {
            main.postDelayed(attempt1, 800);
        } else {
            attempt1.run();
        }
    }

    private static void runAttempt(
            Context appCtx,
            IrEncoder.TvProfile profile,
            boolean isUnknownFallback,
            String toastMsg,
            PendingResult pr,
            int attempt) {

        SharedPreferences prefs = appCtx.getSharedPreferences(EdidTvMatcher.PREFS, Context.MODE_PRIVATE);
        BleIrProgrammer prog = new BleIrProgrammer(appCtx);
        BluetoothDevice remote = prog.findBondedRemote();
        if (remote == null) {
            Log.w(TAG, "No paired Google TV Remote found — saving pending=" + profile.id);
            prefs.edit().putString(EdidTvMatcher.KEY_PENDING_ID, profile.id).apply();
            pr.finish();
            return;
        }

        prog.program(remote, profile, new BleIrProgrammer.Callback() {
            @Override
            public void onProgress(String message) {
                Log.i(TAG, "[try " + attempt + "] " + message);
            }

            @Override
            public void onComplete(boolean success, String message) {
                if (success) {
                    prefs.edit()
                            .putString(EdidTvMatcher.KEY_ACTIVE_ID, profile.isReset ? "RESET_BT" : profile.id)
                            .remove(EdidTvMatcher.KEY_PENDING_ID)
                            .apply();
                    Log.i(TAG, "Auto-IR SUCCESS (" + profile.id + "): " + message);
                    if (toastMsg != null && !toastMsg.isEmpty()) {
                        Toast.makeText(appCtx, toastMsg, isUnknownFallback ? Toast.LENGTH_LONG : Toast.LENGTH_SHORT).show();
                    }
                    pr.finish();
                } else if (attempt < 2) {
                    Log.w(TAG, "Auto-IR attempt 1 failed (" + message + "), retrying in 3.5s...");
                    new Handler(Looper.getMainLooper()).postDelayed(
                            () -> runAttempt(appCtx, profile, isUnknownFallback, toastMsg, pr, attempt + 1),
                            3500);
                } else {
                    Log.w(TAG, "Auto-IR failed after 2 tries (" + message + ") — queued pending=" + profile.id + " for next remote wake");
                    prefs.edit().putString(EdidTvMatcher.KEY_PENDING_ID, profile.id).apply();
                    pr.finish();
                }
            }
        });
    }
}
