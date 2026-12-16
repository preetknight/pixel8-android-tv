package com.preetknight.tvirsetup;

import android.Manifest;
import android.app.Activity;
import android.bluetooth.BluetoothDevice;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.HashMap;
import java.util.List;
import java.util.Map;

public class MainActivity extends Activity {

    private static final String PREFS = "tv_ir_setup_prefs";
    private static final String KEY_ACTIVE_ID = "active_brand_id";
    private static final int REQ_BT = 101;

    private BleIrProgrammer programmer;
    private TextView remoteInfoView;
    private TextView statusBanner;
    private final Map<String, TextView> badgeViews = new HashMap<>();
    private List<IrEncoder.TvProfile> profiles;
    private boolean busy = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        programmer = new BleIrProgrammer(this);
        profiles = IrEncoder.getProfiles();

        buildUi();
        ensurePermissionAndRefresh();

        // Optional ADB/Intent triggers: --es brand LG, --ez ring true, --ez stop_ring true
        if (getIntent() != null) {
            if (getIntent().getBooleanExtra("ring", false)) {
                statusBanner.postDelayed(() -> triggerRing(30), 300);
            } else if (getIntent().getBooleanExtra("stop_ring", false)) {
                statusBanner.postDelayed(() -> triggerRing(0), 300);
            } else {
                String autoBrand = getIntent().getStringExtra("brand");
                if (autoBrand != null && !autoBrand.isEmpty()) {
                    for (IrEncoder.TvProfile p : profiles) {
                        if (p.id.equalsIgnoreCase(autoBrand)) {
                            statusBanner.postDelayed(() -> applyProfile(p), 400);
                            break;
                        }
                    }
                }
            }
        }
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.parseColor("#0B0E14"));
        root.setPadding(dp(36), dp(24), dp(36), dp(24));

        // Header Row
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);

        LinearLayout titleCol = new LinearLayout(this);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams titleLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        titleCol.setLayoutParams(titleLp);

        TextView title = new TextView(this);
        title.setText("TV Remote IR Setup");
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 24);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        titleCol.addView(title);

        remoteInfoView = new TextView(this);
        remoteInfoView.setText("Detecting Google TV Remote...");
        remoteInfoView.setTextColor(Color.parseColor("#94A3B8"));
        remoteInfoView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        remoteInfoView.setPadding(0, dp(3), 0, 0);
        titleCol.addView(remoteInfoView);
        header.addView(titleCol);

        TextView ringBtn = new TextView(this);
        ringBtn.setText("Ring Remote");
        ringBtn.setTextColor(Color.WHITE);
        ringBtn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        ringBtn.setTypeface(Typeface.DEFAULT_BOLD);
        ringBtn.setBackgroundResource(R.drawable.card_selector);
        ringBtn.setPadding(dp(18), dp(10), dp(18), dp(10));
        ringBtn.setFocusable(true);
        ringBtn.setFocusableInTouchMode(true);
        ringBtn.setClickable(true);
        ringBtn.setOnClickListener(v -> triggerRing(30));
        header.addView(ringBtn);

        root.addView(header);

        // Status Banner
        statusBanner = new TextView(this);
        statusBanner.setText("Select your TV brand below and press OK to flash IR codes to your remote.");
        statusBanner.setTextColor(Color.parseColor("#E2E8F0"));
        statusBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        statusBanner.setPadding(dp(16), dp(11), dp(16), dp(11));
        GradientDrawable bannerBg = new GradientDrawable();
        bannerBg.setColor(Color.parseColor("#162033"));
        bannerBg.setCornerRadius(dp(10));
        bannerBg.setStroke(dp(1), Color.parseColor("#2563EB"));
        statusBanner.setBackground(bannerBg);
        LinearLayout.LayoutParams bannerLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        bannerLp.setMargins(0, dp(14), 0, dp(16));
        statusBanner.setLayoutParams(bannerLp);
        root.addView(statusBanner);

        // Scrollable 2-Column TV Brand Grid
        ScrollView scroll = new ScrollView(this);
        scroll.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        scroll.setVerticalScrollBarEnabled(false);

        LinearLayout grid = new LinearLayout(this);
        grid.setOrientation(LinearLayout.VERTICAL);

        String activeId = getSharedPreferences(PREFS, MODE_PRIVATE).getString(KEY_ACTIVE_ID, "");
        View firstCard = null;

        for (int i = 0; i < profiles.size(); i += 2) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            LinearLayout.LayoutParams rowLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rowLp.setMargins(0, 0, 0, dp(12));
            row.setLayoutParams(rowLp);

            View left = makeCard(profiles.get(i), activeId, true);
            if (firstCard == null) firstCard = left;
            row.addView(left);

            if (i + 1 < profiles.size()) {
                row.addView(makeCard(profiles.get(i + 1), activeId, false));
            } else {
                View spacer = new View(this);
                spacer.setLayoutParams(new LinearLayout.LayoutParams(0, 1, 1f));
                row.addView(spacer);
            }
            grid.addView(row);
        }

        scroll.addView(grid);
        root.addView(scroll);
        setContentView(root);

        if (firstCard != null) {
            firstCard.requestFocus();
        }
    }

    private View makeCard(IrEncoder.TvProfile profile, String activeId, boolean isLeft) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.HORIZONTAL);
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setBackgroundResource(R.drawable.card_selector);
        card.setPadding(dp(18), dp(14), dp(18), dp(14));
        card.setFocusable(true);
        card.setFocusableInTouchMode(true);
        card.setClickable(true);

        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        lp.setMargins(isLeft ? 0 : dp(6), 0, isLeft ? dp(6) : 0, 0);
        card.setLayoutParams(lp);

        LinearLayout textCol = new LinearLayout(this);
        textCol.setOrientation(LinearLayout.VERTICAL);
        textCol.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView nameTv = new TextView(this);
        nameTv.setText(profile.name);
        nameTv.setTextColor(profile.isReset ? Color.parseColor("#FCA5A5") : Color.WHITE);
        nameTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        nameTv.setTypeface(Typeface.DEFAULT_BOLD);
        textCol.addView(nameTv);

        TextView subTv = new TextView(this);
        subTv.setText(profile.subtitle);
        subTv.setTextColor(Color.parseColor("#94A3B8"));
        subTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11.5f);
        subTv.setPadding(0, dp(2), 0, 0);
        textCol.addView(subTv);
        card.addView(textCol);

        TextView badge = new TextView(this);
        badge.setText("ACTIVE");
        badge.setTextColor(Color.parseColor("#34D399"));
        badge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        badge.setTypeface(Typeface.DEFAULT_BOLD);
        badge.setVisibility(profile.id.equals(activeId) ? View.VISIBLE : View.GONE);
        badgeViews.put(profile.id, badge);
        card.addView(badge);

        card.setOnClickListener(v -> applyProfile(profile));
        return card;
    }

    private void ensurePermissionAndRefresh() {
        if (checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{ Manifest.permission.BLUETOOTH_CONNECT }, REQ_BT);
            return;
        }
        refreshRemoteInfo();
    }

    @Override
    public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        refreshRemoteInfo();
    }

    private void refreshRemoteInfo() {
        BluetoothDevice remote = programmer.findBondedRemote();
        if (remote == null) {
            remoteInfoView.setText("No paired Google TV Remote found — pair your remote in Bluetooth settings first.");
            remoteInfoView.setTextColor(Color.parseColor("#F87171"));
        } else {
            String name = "Google TV Remote";
            try { if (remote.getName() != null) name = remote.getName(); } catch (SecurityException ignored) {}
            remoteInfoView.setText("Paired Remote: " + name + " (" + remote.getAddress() + ")  •  BLE IR Ready");
            remoteInfoView.setTextColor(Color.parseColor("#34D399"));
        }
    }

    private void setBanner(String msg, String bgHex, String borderHex) {
        statusBanner.setText(msg);
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(Color.parseColor(bgHex));
        gd.setCornerRadius(dp(10));
        gd.setStroke(dp(1), Color.parseColor(borderHex));
        statusBanner.setBackground(gd);
    }

    private void triggerRing(int seconds) {
        if (busy) return;
        if (checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
            ensurePermissionAndRefresh();
            return;
        }
        BluetoothDevice remote = programmer.findBondedRemote();
        if (remote == null) {
            setBanner("No paired Google TV Remote found.", "#3B1519", "#EF4444");
            return;
        }
        busy = true;
        setBanner(seconds > 0 ? "Sending Find My Remote ring..." : "Stopping remote ring...", "#1E293B", "#60A5FA");
        programmer.ringRemote(remote, seconds, new RingCallback(this));
    }

    private static final class RingCallback implements BleIrProgrammer.Callback {
        private final MainActivity act;

        RingCallback(MainActivity act) {
            this.act = act;
        }

        @Override
        public void onProgress(String message) {
            act.setBanner(message, "#1E293B", "#60A5FA");
        }

        @Override
        public void onComplete(boolean success, String message) {
            act.busy = false;
            act.setBanner((success ? "✓ " : "✗ ") + message,
                    success ? "#0F2E22" : "#3B1519",
                    success ? "#10B981" : "#EF4444");
        }
    }

    private void applyProfile(IrEncoder.TvProfile profile) {
        if (busy) return;
        if (checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
            ensurePermissionAndRefresh();
            return;
        }
        BluetoothDevice remote = programmer.findBondedRemote();
        if (remote == null) {
            setBanner("No paired Google TV Remote found. Pair it in Bluetooth settings first.", "#3B1519", "#EF4444");
            return;
        }

        busy = true;
        setBanner("Programming " + profile.name + "...", "#1E293B", "#60A5FA");

        programmer.program(remote, profile, new UiCallback(this, profile));
    }

    private static final class UiCallback implements BleIrProgrammer.Callback {
        private final MainActivity act;
        private final IrEncoder.TvProfile profile;

        UiCallback(MainActivity act, IrEncoder.TvProfile profile) {
            this.act = act;
            this.profile = profile;
        }

        @Override
        public void onProgress(String message) {
            act.setBanner(message, "#1E293B", "#60A5FA");
        }

        @Override
        public void onComplete(boolean success, String message) {
            act.busy = false;
            if (success) {
                SharedPreferences prefs = act.getSharedPreferences(PREFS, MODE_PRIVATE);
                prefs.edit().putString(KEY_ACTIVE_ID, profile.isReset ? "" : profile.id).apply();
                for (Map.Entry<String, TextView> e : act.badgeViews.entrySet()) {
                    e.getValue().setVisibility(!profile.isReset && e.getKey().equals(profile.id)
                            ? View.VISIBLE : View.GONE);
                }
                act.setBanner("✓ " + message, "#0F2E22", "#10B981");
            } else {
                act.setBanner("✗ " + message, "#3B1519", "#EF4444");
            }
        }
    }

    @Override
    protected void onDestroy() {
        if (programmer != null) programmer.cancel();
        super.onDestroy();
    }
}
