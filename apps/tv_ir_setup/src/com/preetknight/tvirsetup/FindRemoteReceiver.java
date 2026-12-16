package com.preetknight.tvirsetup;

import android.bluetooth.BluetoothDevice;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.util.Log;

/**
 * Allows triggering Find My Remote buzzer silently in the background
 * (e.g. from http://<pixel-ip>:8765 on a phone browser) without interrupting video playback.
 */
public class FindRemoteReceiver extends BroadcastReceiver {

    private static final String TAG = "TvIrSetup";

    @Override
    public void onReceive(Context context, Intent intent) {
        if (intent == null) return;
        String action = intent.getAction();
        int seconds = "com.preetknight.tvirsetup.STOP_RING".equals(action)
                ? 0
                : intent.getIntExtra("seconds", 30);

        PendingResult pending = goAsync();
        BleIrProgrammer prog = new BleIrProgrammer(context);
        BluetoothDevice remote = prog.findBondedRemote();
        if (remote == null) {
            Log.w(TAG, "FMR broadcast: no paired remote found");
            pending.finish();
            return;
        }
        prog.ringRemote(remote, seconds, new BgCallback(pending));
    }

    private static final class BgCallback implements BleIrProgrammer.Callback {
        private final PendingResult pending;

        BgCallback(PendingResult pending) {
            this.pending = pending;
        }

        @Override
        public void onProgress(String message) {
            Log.i(TAG, "FMR bg: " + message);
        }

        @Override
        public void onComplete(boolean success, String message) {
            Log.i(TAG, "FMR bg done ok=" + success + " msg=" + message);
            pending.finish();
        }
    }
}
