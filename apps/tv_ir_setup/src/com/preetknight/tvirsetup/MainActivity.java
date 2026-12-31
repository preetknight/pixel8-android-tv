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

    private static final int REQ_BT = 101;

    private BleIrProgrammer programmer;
    private TextView remoteInfoView;
    private TextView tvInfoView;
    private TextView statusBanner;
    private TextView autoToggleBtn;

    // Unknown TV Code Finder bar
    private LinearLayout finderBar;
    private TextView finderTitleView;
    private TextView finderNextBtn;
    private TextView finderSaveBtn;
    private TextView finderExitBtn;
    private boolean finderActive = false;
    private int finderIndex = 0;
    private List<IrEncoder.TvProfile> scanProfiles;

    private final Map<String, TextView> badgeViews = new HashMap<>();
    private List<IrEncoder.TvProfile> profiles;
    private EdidTvMatcher.EdidInfo currentEdid;
    private boolean busy = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        programmer = new BleIrProgrammer(this);
        profiles = IrEncoder.getProfiles();
        scanProfiles = IrEncoder.getScanProfiles();
        currentEdid = EdidTvMatcher.loadCurrentEdid(this);

        buildUi();
        ensurePermissionAndRefresh();

        if (getIntent() != null) {
            if (getIntent().getBooleanExtra("ring", false)) {
                statusBanner.postDelayed(() -> triggerRing(30), 300);
            } else if (getIntent().getBooleanExtra("stop_ring", false)) {
                statusBanner.postDelayed(() -> triggerRing(0), 300);
            } else if (getIntent().getBooleanExtra("auto_edid", false)) {
                statusBanner.postDelayed(this::runAutoMatch, 350);
            } else {
                String autoBrand = getIntent().getStringExtra("brand");
                if (autoBrand != null && !autoBrand.isEmpty()) {
                    IrEncoder.TvProfile p = IrEncoder.findById(autoBrand);
                    if (p != null) {
                        statusBanner.postDelayed(() -> applyProfile(p, true), 400);
                    }
                }
            }
        }
    }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()));
    }

    private TextView makeHeaderBtn(String label, int leftMarginDp, View.OnClickListener click) {
        TextView btn = new TextView(this);
        btn.setText(label);
        btn.setTextColor(Color.WHITE);
        btn.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        btn.setTypeface(Typeface.DEFAULT_BOLD);
        btn.setBackgroundResource(R.drawable.card_selector);
        btn.setPadding(dp(14), dp(9), dp(14), dp(9));
        btn.setFocusable(true);
        btn.setFocusableInTouchMode(true);
        btn.setClickable(true);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.setMargins(dp(leftMarginDp), 0, 0, 0);
        btn.setLayoutParams(lp);
        btn.setOnClickListener(click);
        return btn;
    }

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.parseColor("#0B0E14"));
        root.setPadding(dp(34), dp(22), dp(34), dp(20));

        // Header Row
        LinearLayout header = new LinearLayout(this);
        header.setOrientation(LinearLayout.HORIZONTAL);
        header.setGravity(Gravity.CENTER_VERTICAL);

        LinearLayout titleCol = new LinearLayout(this);
        titleCol.setOrientation(LinearLayout.VERTICAL);
        titleCol.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView title = new TextView(this);
        title.setText("TV Remote IR Setup");
        title.setTextColor(Color.WHITE);
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 23);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        titleCol.addView(title);

        remoteInfoView = new TextView(this);
        remoteInfoView.setText("Detecting Google TV Remote...");
        remoteInfoView.setTextColor(Color.parseColor("#94A3B8"));
        remoteInfoView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        remoteInfoView.setPadding(0, dp(2), 0, 0);
        titleCol.addView(remoteInfoView);

        tvInfoView = new TextView(this);
        tvInfoView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        tvInfoView.setPadding(0, dp(2), 0, 0);
        titleCol.addView(tvInfoView);
        header.addView(titleCol);

        TextView autoMatchBtn = makeHeaderBtn("Auto-Match TV", 8, v -> runAutoMatch());
        TextView finderBtn = makeHeaderBtn("Unknown TV Finder", 8, v -> startCodeFinder());
        autoToggleBtn = makeHeaderBtn("", 8, v -> toggleAutoEdid());
        TextView ringBtn = makeHeaderBtn("Ring Remote", 8, v -> triggerRing(30));
        refreshAutoToggleText();

        header.addView(autoMatchBtn);
        header.addView(finderBtn);
        header.addView(autoToggleBtn);
        header.addView(ringBtn);
        root.addView(header);

        // Status Banner
        statusBanner = new TextView(this);
        statusBanner.setText("Auto-EDID detects known TVs automatically. For unheard-of brands, press 'Unknown TV Finder' to scan 19 IR families in seconds!");
        statusBanner.setTextColor(Color.parseColor("#E2E8F0"));
        statusBanner.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12.5f);
        statusBanner.setPadding(dp(15), dp(10), dp(15), dp(10));
        setBannerStyle(statusBanner, "#162033", "#2563EB");
        LinearLayout.LayoutParams bannerLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        bannerLp.setMargins(0, dp(12), 0, dp(12));
        statusBanner.setLayoutParams(bannerLp);
        root.addView(statusBanner);

        // Interactive Unknown TV Code Finder Bar (hidden until activated)
        finderBar = new LinearLayout(this);
        finderBar.setOrientation(LinearLayout.HORIZONTAL);
        finderBar.setGravity(Gravity.CENTER_VERTICAL);
        finderBar.setPadding(dp(16), dp(12), dp(16), dp(12));
        setBannerStyle(finderBar, "#1E1B3A", "#8B5CF6");
        LinearLayout.LayoutParams fLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        fLp.setMargins(0, 0, 0, dp(12));
        finderBar.setLayoutParams(fLp);
        finderBar.setVisibility(View.GONE);

        finderTitleView = new TextView(this);
        finderTitleView.setTextColor(Color.WHITE);
        finderTitleView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13.5f);
        finderTitleView.setTypeface(Typeface.DEFAULT_BOLD);
        finderTitleView.setLayoutParams(new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        finderBar.addView(finderTitleView);

        finderSaveBtn = makeHeaderBtn("Works! Save for this TV", 8, v -> saveFinderCurrent());
        finderNextBtn = makeHeaderBtn("No, Try Next Code ->", 8, v -> tryNextFinderCode());
        finderExitBtn = makeHeaderBtn("Close", 8, v -> stopCodeFinder());
        finderBar.addView(finderSaveBtn);
        finderBar.addView(finderNextBtn);
        finderBar.addView(finderExitBtn);
        root.addView(finderBar);

        // Scrollable 2-Column TV Brand Grid
        ScrollView scroll = new ScrollView(this);
        scroll.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        scroll.setVerticalScrollBarEnabled(false);

        LinearLayout grid = new LinearLayout(this);
        grid.setOrientation(LinearLayout.VERTICAL);

        String activeId = getSharedPreferences(EdidTvMatcher.PREFS, MODE_PRIVATE)
                .getString(EdidTvMatcher.KEY_ACTIVE_ID, "");
        View firstCard = null;

        for (int i = 0; i < profiles.size(); i += 2) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            LinearLayout.LayoutParams rowLp = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rowLp.setMargins(0, 0, 0, dp(10));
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

        refreshTvInfo();
        if (firstCard != null) {
            firstCard.requestFocus();
        }
    }

    private void setBannerStyle(View v, String bgHex, String borderHex) {
        GradientDrawable gd = new GradientDrawable();
        gd.setColor(Color.parseColor(bgHex));
        gd.setCornerRadius(dp(10));
        gd.setStroke(dp(1), Color.parseColor(borderHex));
        v.setBackground(gd);
    }

    private View makeCard(IrEncoder.TvProfile profile, String activeId, boolean isLeft) {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.HORIZONTAL);
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setBackgroundResource(R.drawable.card_selector);
        card.setPadding(dp(16), dp(12), dp(16), dp(12));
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
        nameTv.setTextColor(profile.isReset ? Color.parseColor("#93C5FD") : Color.WHITE);
        nameTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        nameTv.setTypeface(Typeface.DEFAULT_BOLD);
        textCol.addView(nameTv);

        TextView subTv = new TextView(this);
        subTv.setText(profile.subtitle);
        subTv.setTextColor(Color.parseColor("#94A3B8"));
        subTv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        subTv.setPadding(0, dp(2), 0, 0);
        textCol.addView(subTv);
        card.addView(textCol);

        TextView badge = new TextView(this);
        badge.setText("ACTIVE");
        badge.setTextColor(Color.parseColor("#34D399"));
        badge.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        badge.setTypeface(Typeface.DEFAULT_BOLD);
        boolean isActive = profile.id.equalsIgnoreCase(activeId)
                || (profile.isReset && "RESET_BT".equalsIgnoreCase(activeId));
        badge.setVisibility(isActive ? View.VISIBLE : View.GONE);
        badgeViews.put(profile.id, badge);
        card.addView(badge);

        card.setOnClickListener(v -> applyProfile(profile, true));
        return card;
    }

    private void refreshAutoToggleText() {
        boolean on = EdidTvMatcher.isAutoEnabled(this);
        autoToggleBtn.setText(on ? "Auto-EDID: ON" : "Auto-EDID: OFF");
        autoToggleBtn.setTextColor(on ? Color.parseColor("#34D399") : Color.parseColor("#FCA5A5"));
    }

    private void toggleAutoEdid() {
        boolean next = !EdidTvMatcher.isAutoEnabled(this);
        EdidTvMatcher.setAutoEnabled(this, next);
        refreshAutoToggleText();
        setBanner(next
                ? "Auto-EDID ENABLED: Remote IR switches automatically whenever you plug into any TV."
                : "Auto-EDID DISABLED: Remote will keep your manually selected IR profile.",
                "#162033", "#2563EB");
    }

    private void refreshTvInfo() {
        currentEdid = EdidTvMatcher.loadCurrentEdid(this);
        if (!currentEdid.isValid()) {
            tvInfoView.setText("Connected TV EDID: Waiting for HDMI TV...");
            tvInfoView.setTextColor(Color.parseColor("#94A3B8"));
            return;
        }
        EdidTvMatcher.MatchResult m = EdidTvMatcher.match(this, currentEdid);
        if (m.isUnknownFallback) {
            tvInfoView.setText("Connected TV: " + currentEdid.displayLabel()
                    + "  •  Unknown Brand (Universal BT Volume; use Unknown TV Finder for IR)");
            tvInfoView.setTextColor(Color.parseColor("#FBBF24"));
        } else {
            String tag = "SAVED".equals(m.source) ? "Saved for this TV" : "Auto-Matched";
            tvInfoView.setText("Connected TV: " + currentEdid.displayLabel()
                    + "  •  " + tag + ": " + m.profile.name);
            tvInfoView.setTextColor(Color.parseColor("#60A5FA"));
        }
    }

    private void runAutoMatch() {
        refreshTvInfo();
        if (!currentEdid.isValid()) {
            setBanner("No HDMI TV EDID found right now. Connect to a TV and try again.", "#3B1519", "#EF4444");
            return;
        }
        EdidTvMatcher.MatchResult m = EdidTvMatcher.match(this, currentEdid);
        if (m.isUnknownFallback) {
            setBanner("Unknown TV (" + currentEdid.displayLabel() + ") — flashing Universal Bluetooth Volume. Press 'Unknown TV Finder' to scan TV IR codes!",
                    "#3B2A10", "#F59E0B");
        }
        applyProfile(m.profile, false);
    }

    private void startCodeFinder() {
        if (busy) return;
        finderActive = true;
        finderIndex = 0;
        finderBar.setVisibility(View.VISIBLE);
        flashFinderCode();
    }

    private void stopCodeFinder() {
        finderActive = false;
        finderBar.setVisibility(View.GONE);
    }

    private void tryNextFinderCode() {
        if (busy) return;
        finderIndex = (finderIndex + 1) % scanProfiles.size();
        flashFinderCode();
    }

    private void saveFinderCurrent() {
        if (busy || !finderActive) return;
        IrEncoder.TvProfile cur = scanProfiles.get(finderIndex);
        if (currentEdid != null && currentEdid.isValid()) {
            EdidTvMatcher.saveLearnedMapping(this, currentEdid, cur.id);
            refreshTvInfo();
            setBanner("✓ Saved '" + cur.name + "' permanently for " + currentEdid.displayLabel()
                    + "! Next time you plug into this TV, it will auto-flash instantly.", "#0F2E22", "#10B981");
        } else {
            setBanner("✓ Kept '" + cur.name + "' active on your remote.", "#0F2E22", "#10B981");
        }
        stopCodeFinder();
    }

    private void flashFinderCode() {
        IrEncoder.TvProfile p = scanProfiles.get(finderIndex);
        finderTitleView.setText("Code " + (finderIndex + 1) + "/" + scanProfiles.size()
                + ": " + p.name + "  — Press VOL+ on remote to test!");
        applyProfile(p, false);
        finderNextBtn.requestFocus();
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
        setBannerStyle(statusBanner, bgHex, borderHex);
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

    private void applyProfile(IrEncoder.TvProfile profile, boolean rememberForCurrentTv) {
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
        setBanner("Flashing " + profile.name + " to remote...", "#1E293B", "#60A5FA");
        programmer.program(remote, profile, new UiCallback(this, profile, rememberForCurrentTv));
    }

    private static final class UiCallback implements BleIrProgrammer.Callback {
        private final MainActivity act;
        private final IrEncoder.TvProfile profile;
        private final boolean rememberForCurrentTv;

        UiCallback(MainActivity act, IrEncoder.TvProfile profile, boolean rememberForCurrentTv) {
            this.act = act;
            this.profile = profile;
            this.rememberForCurrentTv = rememberForCurrentTv;
        }

        @Override
        public void onProgress(String message) {
            act.setBanner(message, "#1E293B", "#60A5FA");
        }

        @Override
        public void onComplete(boolean success, String message) {
            act.busy = false;
            if (success) {
                SharedPreferences prefs = act.getSharedPreferences(EdidTvMatcher.PREFS, MODE_PRIVATE);
                String savedActive = profile.isReset ? "RESET_BT" : profile.id;
                prefs.edit()
                        .putString(EdidTvMatcher.KEY_ACTIVE_ID, savedActive)
                        .remove(EdidTvMatcher.KEY_PENDING_ID)
                        .apply();

                if (rememberForCurrentTv && act.currentEdid != null && act.currentEdid.isValid()) {
                    EdidTvMatcher.saveLearnedMapping(act, act.currentEdid, savedActive);
                    act.refreshTvInfo();
                }

                for (Map.Entry<String, TextView> e : act.badgeViews.entrySet()) {
                    e.getValue().setVisibility(e.getKey().equalsIgnoreCase(savedActive)
                            ? View.VISIBLE : View.GONE);
                }
                String extra = (rememberForCurrentTv && act.currentEdid != null && act.currentEdid.isValid())
                        ? " (Remembered for " + act.currentEdid.displayLabel() + ")"
                        : "";
                act.setBanner("✓ " + message + extra, "#0F2E22", "#10B981");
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
