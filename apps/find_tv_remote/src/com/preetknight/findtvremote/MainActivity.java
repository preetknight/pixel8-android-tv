package com.preetknight.findtvremote;

import android.app.Activity;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import java.util.Enumeration;

/**
 * Companion phone app to ring the Google TV Streamer Remote paired to Pixel 8 Android TV
 * on ANY Wi-Fi network (auto-discovers Pixel 8 via UDP broadcast port 8766 + pixel8tv.local mDNS).
 */
public class MainActivity extends Activity {

    private static final String PREFS = "find_tv_remote_prefs";
    private static final String KEY_LAST_IP = "last_ip";
    private static final int DISC_PORT = 8766;
    private static final int HTTP_PORT = 8765;

    private final Handler ui = new Handler(Looper.getMainLooper());
    private TextView deviceBadge;
    private TextView statusText;
    private EditText ipInput;
    private String discoveredHost = "";

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        buildUi();
        startDiscovery();
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private GradientDrawable roundBg(String fillHex, String strokeHex, int radiusDp) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(Color.parseColor(fillHex));
        gd.setCornerRadius(dp(radiusDp));
        if (strokeHex != null) gd.setStroke(dp(1), Color.parseColor(strokeHex));
        return gd;
    }

    private void buildUi() {
        LinearLayout outer = new LinearLayout(this);
        outer.setOrientation(LinearLayout.VERTICAL);
        outer.setGravity(Gravity.CENTER);
        outer.setBackgroundColor(Color.parseColor("#0B0E14"));
        outer.setPadding(dp(24), dp(32), dp(24), dp(32));

        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setGravity(Gravity.CENTER_HORIZONTAL);
        card.setBackground(roundBg("#161C2A", "#2B354B", 22));
        card.setPadding(dp(24), dp(28), dp(24), dp(28));
        card.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView title = new TextView(this);
        title.setText("Find TV Remote");
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        card.addView(title);

        deviceBadge = new TextView(this);
        deviceBadge.setText("Searching Wi-Fi for Pixel 8 TV...");
        deviceBadge.setTextColor(Color.parseColor("#60A5FA"));
        deviceBadge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        deviceBadge.setPadding(0, dp(6), 0, dp(22));
        card.addView(deviceBadge);

        Button ringBtn = new Button(this);
        ringBtn.setText("Ring Remote (30s)");
        ringBtn.setAllCaps(false);
        ringBtn.setTextColor(Color.WHITE);
        ringBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17);
        ringBtn.setTypeface(Typeface.DEFAULT_BOLD);
        ringBtn.setBackground(roundBg("#2563EB", null, 14));
        ringBtn.setPadding(dp(16), dp(16), dp(16), dp(16));
        LinearLayout.LayoutParams btnLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        btnLp.setMargins(0, 0, 0, dp(12));
        ringBtn.setLayoutParams(btnLp);
        ringBtn.setOnClickListener(v -> sendCommand("ring"));
        card.addView(ringBtn);

        Button stopBtn = new Button(this);
        stopBtn.setText("Stop Ringing");
        stopBtn.setAllCaps(false);
        stopBtn.setTextColor(Color.parseColor("#E2E8F0"));
        stopBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        stopBtn.setTypeface(Typeface.DEFAULT_BOLD);
        stopBtn.setBackground(roundBg("#272F42", "#3B4761", 14));
        stopBtn.setPadding(dp(16), dp(14), dp(16), dp(14));
        stopBtn.setLayoutParams(btnLp);
        stopBtn.setOnClickListener(v -> sendCommand("stop"));
        card.addView(stopBtn);

        statusText = new TextView(this);
        statusText.setText("Works automatically on any Wi-Fi network.");
        statusText.setTextColor(Color.parseColor("#94A3B8"));
        statusText.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        statusText.setGravity(Gravity.CENTER);
        statusText.setPadding(0, dp(6), 0, dp(18));
        card.addView(statusText);

        // Discovery Row (Manual IP fallback + Rescan button)
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        row.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        ipInput = new EditText(this);
        ipInput.setHint("Auto IP (or enter IP)");
        ipInput.setHintTextColor(Color.parseColor("#64748B"));
        ipInput.setTextColor(Color.WHITE);
        ipInput.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        ipInput.setSingleLine(true);
        ipInput.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        ipInput.setBackground(roundBg("#0F1420", "#2B354B", 10));
        ipInput.setPadding(dp(12), dp(10), dp(12), dp(10));
        String saved = getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_LAST_IP, "");
        if (!saved.isEmpty()) ipInput.setText(saved);
        LinearLayout.LayoutParams ipLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        ipLp.setMargins(0, 0, dp(8), 0);
        ipInput.setLayoutParams(ipLp);
        row.addView(ipInput);

        Button scanBtn = new Button(this);
        scanBtn.setText("Scan");
        scanBtn.setAllCaps(false);
        scanBtn.setTextColor(Color.WHITE);
        scanBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        scanBtn.setBackground(roundBg("#1E293B", "#3B4761", 10));
        scanBtn.setPadding(dp(14), dp(10), dp(14), dp(10));
        scanBtn.setOnClickListener(v -> startDiscovery());
        row.addView(scanBtn);

        card.addView(row);
        outer.addView(card);
        setContentView(outer);
    }

    private void startDiscovery() {
        deviceBadge.setText("Searching Wi-Fi for Pixel 8 TV...");
        deviceBadge.setTextColor(Color.parseColor("#60A5FA"));
        new Thread(new DiscoverTask(this)).start();
    }

    private void sendCommand(String cmd) {
        String host = ipInput.getText().toString().trim();
        if (host.isEmpty()) host = discoveredHost;
        if (host.isEmpty()) {
            statusText.setText("Scanning for Pixel 8 TV first...");
            statusText.setTextColor(Color.parseColor("#60A5FA"));
            new Thread(new DiscoverAndRunTask(this, cmd)).start();
            return;
        }
        statusText.setText("ring".equals(cmd) ? "Ringing remote..." : "Stopping ring...");
        statusText.setTextColor(Color.parseColor("#60A5FA"));
        new Thread(new HttpTask(this, host, cmd)).start();
    }

    private static String discoverPixelIp() {
        // 1. Fast UDP broadcast discovery on port 8766 (works on ANY Wi-Fi / hotspot)
        DatagramSocket sock = null;
        try {
            sock = new DatagramSocket();
            sock.setBroadcast(true);
            sock.setSoTimeout(1200);
            byte[] ping = "FMR_PING".getBytes(StandardCharsets.UTF_8);

            // Send to global broadcast
            try {
                sock.send(new DatagramPacket(ping, ping.length, InetAddress.getByName("255.255.255.255"), DISC_PORT));
            } catch (Exception ignored) {}

            // Also send to each active interface's subnet broadcast (handles strict routers/hotspots)
            try {
                Enumeration<NetworkInterface> ifaces = NetworkInterface.getNetworkInterfaces();
                while (ifaces != null && ifaces.hasMoreElements()) {
                    NetworkInterface nif = ifaces.nextElement();
                    if (nif.isLoopback() || !nif.isUp()) continue;
                    for (InterfaceAddress ia : nif.getInterfaceAddresses()) {
                        InetAddress bcast = ia.getBroadcast();
                        if (bcast != null) {
                            try {
                                sock.send(new DatagramPacket(ping, ping.length, bcast, DISC_PORT));
                            } catch (Exception ignored) {}
                        }
                    }
                }
            } catch (Exception ignored) {}

            byte[] buf = new byte[128];
            DatagramPacket resp = new DatagramPacket(buf, buf.length);
            sock.receive(resp);
            String msg = new String(resp.getData(), 0, resp.getLength(), StandardCharsets.UTF_8);
            if (msg.startsWith("FMR_PONG")) {
                return resp.getAddress().getHostAddress();
            }
        } catch (Exception ignored) {
        } finally {
            if (sock != null) sock.close();
        }

        // 2. Fallback: mDNS pixel8tv.local
        try {
            InetAddress addr = InetAddress.getByName("pixel8tv.local");
            if (addr != null && addr.getHostAddress() != null) {
                return addr.getHostAddress();
            }
        } catch (Exception ignored) {}
        return null;
    }

    private static String callHttp(String host, String cmd) {
        HttpURLConnection conn = null;
        try {
            URL url = new URL("http://" + host + ":" + HTTP_PORT + "/cgi-bin/" + cmd);
            conn = (HttpURLConnection) url.openConnection();
            conn.setConnectTimeout(4000);
            conn.setReadTimeout(6000);
            conn.setRequestMethod("GET");
            int code = conn.getResponseCode();
            if (code == 200) {
                BufferedReader br = new BufferedReader(new InputStreamReader(conn.getInputStream()));
                String line = br.readLine();
                br.close();
                return line != null ? line : "Done!";
            }
            return "ERR:HTTP " + code;
        } catch (Exception e) {
            return "ERR:" + e.getMessage();
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    private void onDiscovered(String ip) {
        if (ip != null && !ip.isEmpty()) {
            discoveredHost = ip;
            ipInput.setText(ip);
            SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
            prefs.edit().putString(KEY_LAST_IP, ip).apply();
            deviceBadge.setText("Connected: Pixel 8 TV (" + ip + ")");
            deviceBadge.setTextColor(Color.parseColor("#34D399"));
        } else {
            String fallback = ipInput.getText().toString().trim();
            if (!fallback.isEmpty()) {
                deviceBadge.setText("Using saved IP: " + fallback + " (tap Scan on same Wi-Fi)");
                deviceBadge.setTextColor(Color.parseColor("#FBBF24"));
            } else {
                deviceBadge.setText("Pixel 8 TV not found — connect phone to same Wi-Fi & tap Scan");
                deviceBadge.setTextColor(Color.parseColor("#F87171"));
            }
        }
    }

    private static final class DiscoverTask implements Runnable {
        private final MainActivity act;
        DiscoverTask(MainActivity act) { this.act = act; }
        @Override public void run() {
            final String ip = discoverPixelIp();
            act.ui.post(() -> act.onDiscovered(ip));
        }
    }

    private static final class DiscoverAndRunTask implements Runnable {
        private final MainActivity act;
        private final String cmd;
        DiscoverAndRunTask(MainActivity act, String cmd) { this.act = act; this.cmd = cmd; }
        @Override public void run() {
            final String ip = discoverPixelIp();
            act.ui.post(() -> act.onDiscovered(ip));
            if (ip == null) {
                act.ui.post(() -> {
                    act.statusText.setText("Could not find Pixel 8 TV on this Wi-Fi.");
                    act.statusText.setTextColor(Color.parseColor("#F87171"));
                });
                return;
            }
            final String res = callHttp(ip, cmd);
            act.ui.post(() -> act.showResult(res));
        }
    }

    private static final class HttpTask implements Runnable {
        private final MainActivity act;
        private final String host;
        private final String cmd;
        HttpTask(MainActivity act, String host, String cmd) { this.act = act; this.host = host; this.cmd = cmd; }
        @Override public void run() {
            String res = callHttp(host, cmd);
            if (res.startsWith("ERR:")) {
                // IP may have changed on a new Wi-Fi — auto-rediscover and retry once!
                String newIp = discoverPixelIp();
                if (newIp != null && !newIp.equals(host)) {
                    act.ui.post(() -> act.onDiscovered(newIp));
                    res = callHttp(newIp, cmd);
                }
            }
            final String finalRes = res;
            act.ui.post(() -> act.showResult(finalRes));
        }
    }

    private void showResult(String res) {
        if (res.startsWith("ERR:")) {
            statusText.setText("Connection failed — check phone is on same Wi-Fi (" + res.substring(4) + ")");
            statusText.setTextColor(Color.parseColor("#F87171"));
        } else {
            statusText.setText("✓ " + res);
            statusText.setTextColor(Color.parseColor("#34D399"));
        }
    }
}
