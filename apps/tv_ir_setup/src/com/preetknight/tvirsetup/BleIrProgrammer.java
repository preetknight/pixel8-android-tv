package com.preetknight.tvirsetup;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothGatt;
import android.bluetooth.BluetoothGattCallback;
import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothProfile;
import android.bluetooth.BluetoothStatusCodes;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import java.util.ArrayDeque;
import java.util.Map;
import java.util.Queue;
import java.util.Set;
import java.util.UUID;

public final class BleIrProgrammer {

    private static final String TAG = "TvIrSetup";

    private static final UUID UUID_IR_SERVICE      = UUID.fromString("D343BFC0-5A21-4F05-BC7D-AF01F617B664");
    private static final UUID UUID_IR_PROG_CONTROL = UUID.fromString("D343BFC1-5A21-4F05-BC7D-AF01F617B664");
    private static final UUID UUID_IR_KEY_ID       = UUID.fromString("D343BFC2-5A21-4F05-BC7D-AF01F617B664");
    private static final UUID UUID_IR_CODE         = UUID.fromString("D343BFC3-5A21-4F05-BC7D-AF01F617B664");
    private static final UUID UUID_IR_SUPPRESS     = UUID.fromString("D343BFC4-5A21-4F05-BC7D-AF01F617B664");

    private static final UUID UUID_FMR_SERVICE     = UUID.fromString("18030001-5A21-4F05-BC7D-AF01F617B664");
    private static final UUID UUID_FMR_CHAR        = UUID.fromString("18030002-5A21-4F05-BC7D-AF01F617B664");
    private static final UUID UUID_CCCD            = UUID.fromString("00002902-0000-1000-8000-00805F9B34FB");

    public interface Callback {
        void onProgress(String message);
        void onComplete(boolean success, String message);
    }

    private static final class WriteOp {
        final BluetoothGattCharacteristic ch;
        final byte[] data;
        final String label;

        WriteOp(BluetoothGattCharacteristic ch, byte[] data, String label) {
            this.ch = ch;
            this.data = data;
            this.label = label;
        }
    }

    private final Context context;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private BluetoothGatt activeGatt;
    private Runnable timeoutRunnable;
    private boolean finished = false;

    public BleIrProgrammer(Context context) {
        this.context = context.getApplicationContext();
    }

    public BluetoothDevice findBondedRemote() {
        BluetoothManager bm = (BluetoothManager) context.getSystemService(Context.BLUETOOTH_SERVICE);
        if (bm == null) return null;
        BluetoothAdapter adapter = bm.getAdapter();
        if (adapter == null || !adapter.isEnabled()) return null;

        Set<BluetoothDevice> bonded;
        try {
            bonded = adapter.getBondedDevices();
        } catch (SecurityException e) {
            return null;
        }
        if (bonded == null) return null;

        BluetoothDevice fallback = null;
        for (BluetoothDevice d : bonded) {
            String name = "";
            try { name = d.getName() != null ? d.getName() : ""; } catch (SecurityException ignored) {}
            String lower = name.toLowerCase();
            if (lower.contains("google tv remote") || lower.contains("chromecast") || lower.contains("g10") || lower.contains("g20")) {
                return d;
            }
            if (lower.contains("remote") && fallback == null) {
                fallback = d;
            }
        }
        return fallback;
    }

    public void program(BluetoothDevice device, IrEncoder.TvProfile profile, Callback cb) {
        cancel();
        finished = false;
        postProgress(cb, "Connecting to " + safeName(device) + "...");

        timeoutRunnable = () -> {
            if (!finished) {
                finish(cb, false, "Timed out connecting to remote. Press any remote button and try again.");
            }
        };
        mainHandler.postDelayed(timeoutRunnable, 12000);

        final Queue<WriteOp> queue = new ArrayDeque<>();
        IrGattCallback gattCb = new IrGattCallback(this, queue, profile, cb);

        try {
            activeGatt = device.connectGatt(context, false, gattCb, BluetoothDevice.TRANSPORT_LE);
            if (activeGatt == null) {
                finish(cb, false, "Failed to open BLE GATT connection.");
            }
        } catch (SecurityException e) {
            finish(cb, false, "Bluetooth permission denied.");
        }
    }

    public void ringRemote(BluetoothDevice device, int durationSeconds, Callback cb) {
        cancel();
        finished = false;
        postProgress(cb, durationSeconds > 0 ? "Ringing " + safeName(device) + "..." : "Stopping remote ring...");

        timeoutRunnable = () -> {
            if (!finished) {
                finish(cb, false, "Timed out ringing remote. Make sure remote is in Bluetooth range.");
            }
        };
        mainHandler.postDelayed(timeoutRunnable, 10000);

        FmrGattCallback fmrCb = new FmrGattCallback(this, durationSeconds, cb);
        try {
            activeGatt = device.connectGatt(context, false, fmrCb, BluetoothDevice.TRANSPORT_LE);
            if (activeGatt == null) {
                finish(cb, false, "Failed to open BLE connection for Find My Remote.");
            }
        } catch (SecurityException e) {
            finish(cb, false, "Bluetooth permission denied.");
        }
    }

    private static final class FmrGattCallback extends BluetoothGattCallback {
        private final BleIrProgrammer owner;
        private final int durationSec;
        private final Callback cb;
        private BluetoothGattCharacteristic fmrChar;

        FmrGattCallback(BleIrProgrammer owner, int durationSec, Callback cb) {
            this.owner = owner;
            this.durationSec = durationSec;
            this.cb = cb;
        }

        @Override
        public void onConnectionStateChange(BluetoothGatt gatt, int status, int newState) {
            Log.i(TAG, "FMR onConnectionStateChange status=" + status + " newState=" + newState);
            if (owner.finished) {
                closeQuietly(gatt);
                return;
            }
            if (status != BluetoothGatt.GATT_SUCCESS) {
                owner.finish(cb, false, "Find My Remote connect failed (" + status + ").");
                return;
            }
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                try {
                    gatt.discoverServices();
                } catch (SecurityException e) {
                    owner.finish(cb, false, "Bluetooth permission missing.");
                }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                if (!owner.finished) {
                    owner.finish(cb, false, "Remote disconnected before ringing.");
                }
            }
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt gatt, int status) {
            Log.i(TAG, "FMR onServicesDiscovered status=" + status);
            if (owner.finished) return;
            if (status != BluetoothGatt.GATT_SUCCESS) {
                owner.finish(cb, false, "Service discovery failed (" + status + ").");
                return;
            }
            BluetoothGattService svc = gatt.getService(UUID_FMR_SERVICE);
            if (svc == null) {
                owner.finish(cb, false, "This remote does not support Find My Remote buzzer (18030001).");
                return;
            }
            fmrChar = svc.getCharacteristic(UUID_FMR_CHAR);
            if (fmrChar == null) {
                owner.finish(cb, false, "Find My Remote characteristic (18030002) not found.");
                return;
            }
            try {
                BluetoothGattDescriptor cccd = fmrChar.getDescriptor(UUID_CCCD);
                if (cccd != null) {
                    gatt.setCharacteristicNotification(fmrChar, true);
                    int r = gatt.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE);
                    if (r == BluetoothStatusCodes.SUCCESS) {
                        return; // continue in onDescriptorWrite
                    }
                }
                sendRingCommand(gatt);
            } catch (SecurityException e) {
                owner.finish(cb, false, "Bluetooth permission missing.");
            }
        }

        @Override
        public void onDescriptorWrite(BluetoothGatt gatt, BluetoothGattDescriptor descriptor, int status) {
            Log.i(TAG, "FMR onDescriptorWrite status=" + status);
            if (owner.finished) return;
            sendRingCommand(gatt);
        }

        private void sendRingCommand(BluetoothGatt gatt) {
            if (fmrChar == null) return;
            int sec = Math.max(0, Math.min(300, durationSec));
            // Google 18030002 FMR protocol encodes duration in 0.1s (100ms) units (0x012C = 300 = 30.0s)
            int ticks = sec * 10;
            byte[] payload = new byte[]{ 0x00, (byte) ((ticks >> 8) & 0xFF), (byte) (ticks & 0xFF) };
            Log.i(TAG, "FMR writing duration=" + sec + "s (ticks=" + ticks + ")");
            try {
                int r = gatt.writeCharacteristic(fmrChar, payload, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
                if (r != BluetoothStatusCodes.SUCCESS) {
                    owner.finish(cb, false, "Failed to send ring command (code " + r + ").");
                }
            } catch (SecurityException e) {
                owner.finish(cb, false, "Bluetooth permission missing.");
            }
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt gatt, BluetoothGattCharacteristic ch, int status) {
            Log.i(TAG, "FMR onCharacteristicWrite status=" + status);
            if (owner.finished) return;
            if (status == BluetoothGatt.GATT_SUCCESS) {
                String msg = durationSec > 0
                        ? "Remote is ringing (" + durationSec + "s)! Press any button on remote to stop."
                        : "Remote ring stopped.";
                owner.finish(cb, true, msg);
            } else {
                owner.finish(cb, false, "Remote rejected ring command (status " + status + ").");
            }
        }
    }

    private static final class IrGattCallback extends BluetoothGattCallback {
        private final BleIrProgrammer owner;
        private final Queue<WriteOp> queue;
        private final IrEncoder.TvProfile profile;
        private final Callback cb;
        private boolean servicesRequested = false;

        IrGattCallback(BleIrProgrammer owner, Queue<WriteOp> queue, IrEncoder.TvProfile profile, Callback cb) {
            this.owner = owner;
            this.queue = queue;
            this.profile = profile;
            this.cb = cb;
        }

        @Override
        public void onConnectionStateChange(BluetoothGatt gatt, int status, int newState) {
            Log.i(TAG, "onConnectionStateChange status=" + status + " newState=" + newState);
            if (owner.finished) {
                closeQuietly(gatt);
                return;
            }
            if (status != BluetoothGatt.GATT_SUCCESS) {
                owner.finish(cb, false, "BLE connection failed (status " + status + "). Try again.");
                return;
            }
            if (newState == BluetoothProfile.STATE_CONNECTED) {
                owner.postProgress(cb, "Connected! Negotiating BLE MTU...");
                try {
                    if (!gatt.requestMtu(512)) {
                        servicesRequested = true;
                        gatt.discoverServices();
                    }
                } catch (SecurityException e) {
                    owner.finish(cb, false, "Bluetooth permission missing.");
                }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                if (!owner.finished) {
                    owner.finish(cb, false, "Remote disconnected before programming finished.");
                }
            }
        }

        @Override
        public void onMtuChanged(BluetoothGatt gatt, int mtu, int status) {
            Log.i(TAG, "onMtuChanged mtu=" + mtu + " status=" + status);
            if (owner.finished || servicesRequested) return;
            servicesRequested = true;
            owner.postProgress(cb, "Discovering IR service (MTU " + mtu + ")...");
            try {
                gatt.discoverServices();
            } catch (SecurityException e) {
                owner.finish(cb, false, "Bluetooth permission missing.");
            }
        }

        @Override
        public void onServicesDiscovered(BluetoothGatt gatt, int status) {
            Log.i(TAG, "onServicesDiscovered status=" + status);
            if (owner.finished) return;
            if (status != BluetoothGatt.GATT_SUCCESS) {
                owner.finish(cb, false, "Service discovery failed (" + status + ").");
                return;
            }
            BluetoothGattService svc = gatt.getService(UUID_IR_SERVICE);
            if (svc == null) {
                owner.finish(cb, false, "Remote does not expose Google IR BLE service (D343BFC0).");
                return;
            }
            BluetoothGattCharacteristic chCtrl = svc.getCharacteristic(UUID_IR_PROG_CONTROL);
            BluetoothGattCharacteristic chKey  = svc.getCharacteristic(UUID_IR_KEY_ID);
            BluetoothGattCharacteristic chCode = svc.getCharacteristic(UUID_IR_CODE);
            BluetoothGattCharacteristic chSupp = svc.getCharacteristic(UUID_IR_SUPPRESS);

            if (chCtrl == null || chKey == null || chCode == null) {
                owner.finish(cb, false, "Missing required IR characteristics on remote.");
                return;
            }

            queue.clear();
            queue.add(new WriteOp(chCtrl, new byte[]{ 0x01 }, "Start IR programming"));

            for (Map.Entry<Short, byte[]> entry : profile.codes.entrySet()) {
                short keyId = entry.getKey();
                byte[] keyBytes = new byte[]{ (byte) ((keyId >> 8) & 0xFF), (byte) (keyId & 0xFF) };
                queue.add(new WriteOp(chKey, keyBytes, "Key " + keyLabel(keyId)));
                queue.add(new WriteOp(chCode, entry.getValue(), "IR code " + keyLabel(keyId) + " (" + entry.getValue().length + "B)"));
            }

            queue.add(new WriteOp(chCtrl, new byte[]{ 0x00 }, "Save to remote flash"));

            if (chSupp != null) {
                queue.add(new WriteOp(chSupp, new byte[0], "Enable IR buttons"));
            }

            owner.postProgress(cb, "Flashing " + profile.name + " to remote...");
            owner.sendNext(gatt, queue, profile, cb);
        }

        @Override
        public void onCharacteristicWrite(BluetoothGatt gatt, BluetoothGattCharacteristic ch, int status) {
            Log.i(TAG, "onCharacteristicWrite uuid=" + ch.getUuid() + " status=" + status);
            if (owner.finished) return;
            if (status != BluetoothGatt.GATT_SUCCESS) {
                owner.finish(cb, false, "Remote rejected write (" + ch.getUuid().toString().substring(0, 8) + ", status " + status + ").");
                return;
            }
            owner.sendNext(gatt, queue, profile, cb);
        }
    }

    private void sendNext(BluetoothGatt gatt, Queue<WriteOp> queue, IrEncoder.TvProfile profile, Callback cb) {
        WriteOp op = queue.poll();
        if (op == null) {
            String okMsg = profile.isReset
                    ? "IR codes cleared! Power, Volume & Mute are back on Bluetooth."
                    : profile.name + " saved to remote! Test Volume & Power buttons now.";
            finish(cb, true, okMsg);
            return;
        }
        Log.i(TAG, "Writing " + op.label + " len=" + op.data.length);
        try {
            int res = gatt.writeCharacteristic(op.ch, op.data, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT);
            if (res != BluetoothStatusCodes.SUCCESS) {
                finish(cb, false, "Failed to write " + op.label + " (code " + res + ").");
            }
        } catch (SecurityException e) {
            finish(cb, false, "Bluetooth permission denied while writing.");
        }
    }

    private void finish(Callback cb, boolean ok, String msg) {
        finished = true;
        if (timeoutRunnable != null) {
            mainHandler.removeCallbacks(timeoutRunnable);
            timeoutRunnable = null;
        }
        BluetoothGatt g = activeGatt;
        activeGatt = null;
        closeQuietly(g);
        mainHandler.post(() -> cb.onComplete(ok, msg));
    }

    public void cancel() {
        finished = true;
        if (timeoutRunnable != null) {
            mainHandler.removeCallbacks(timeoutRunnable);
            timeoutRunnable = null;
        }
        BluetoothGatt g = activeGatt;
        activeGatt = null;
        closeQuietly(g);
    }

    private static void closeQuietly(BluetoothGatt gatt) {
        if (gatt != null) {
            try { gatt.disconnect(); } catch (Exception ignored) {}
            try { gatt.close(); } catch (Exception ignored) {}
        }
    }

    private void postProgress(Callback cb, String msg) {
        mainHandler.post(() -> cb.onProgress(msg));
    }

    private static String safeName(BluetoothDevice d) {
        try {
            return d.getName() != null ? d.getName() : d.getAddress();
        } catch (SecurityException e) {
            return d.getAddress();
        }
    }

    private static String keyLabel(short k) {
        switch (k) {
            case IrEncoder.KEY_POWER:    return "Power";
            case IrEncoder.KEY_VOL_UP:   return "Vol+";
            case IrEncoder.KEY_VOL_DOWN: return "Vol-";
            case IrEncoder.KEY_MUTE:     return "Mute";
            default: return String.format("0x%04X", k & 0xFFFF);
        }
    }
}
