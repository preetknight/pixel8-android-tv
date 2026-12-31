package com.preetknight.tvirsetup;

import android.content.Context;
import android.content.SharedPreferences;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileReader;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

/**
 * Matches connected HDMI TV EDID (3-letter VESA PNP manufacturer ID, 16-bit product code,
 * and 13-byte ASCII monitor name) to the exact Google TV Remote IR profile.
 *
 * Priority:
 *  1. User-learned per-TV memory (saved by exact PNP:PRODUCT key — remembers ANY unknown brand forever!)
 *  2. 60+ VESA PNP IDs & brand/ODM monitor-name keywords (covers major + UK/EU/India/China white-label TVs)
 *  3. Safe universal fallback (RESET_BT -> Pixel Bluetooth Volume) so volume buttons NEVER go dead on unheard-of TVs!
 */
public final class EdidTvMatcher {

    public static final String PREFS             = "tv_ir_setup_prefs";
    public static final String KEY_ACTIVE_ID     = "active_brand_id";
    public static final String KEY_PENDING_ID    = "pending_brand_id";
    public static final String KEY_AUTO_ENABLED  = "auto_edid_enabled";
    public static final String KEY_LAST_PNP      = "last_edid_pnp";
    public static final String KEY_LAST_PRODUCT  = "last_edid_product";
    public static final String KEY_LAST_NAME     = "last_edid_name";
    public static final String KEY_LAST_SOURCE   = "last_edid_source";
    private static final String PREFIX_TV_MAP    = "tv_map_";

    public static final class EdidInfo {
        public final String pnp;
        public final String product;
        public final String name;

        public EdidInfo(String pnp, String product, String name) {
            this.pnp = pnp != null ? pnp.trim().toUpperCase(Locale.US) : "";
            this.product = product != null ? product.trim().toUpperCase(Locale.US) : "";
            this.name = name != null ? name.trim() : "";
        }

        public boolean isValid() {
            return pnp.length() == 3 || !name.isEmpty();
        }

        public String tvKey() {
            if (pnp.length() == 3 && !product.isEmpty()) return pnp + ":" + product;
            if (pnp.length() == 3) return pnp + ":0000";
            if (!name.isEmpty()) return "NAME:" + name.toUpperCase(Locale.US);
            return "";
        }

        public String displayLabel() {
            if (!name.isEmpty() && pnp.length() == 3) return name + " (" + tvKey() + ")";
            if (!name.isEmpty()) return name;
            if (pnp.length() == 3) return "TV " + tvKey();
            return "No TV detected";
        }
    }

    public static final class MatchResult {
        public final IrEncoder.TvProfile profile;
        public final String source; // "SAVED", "EDID_PNP", "EDID_NAME", "UNKNOWN_BT"
        public final boolean isUnknownFallback;

        MatchResult(IrEncoder.TvProfile profile, String source, boolean isUnknownFallback) {
            this.profile = profile;
            this.source = source;
            this.isUnknownFallback = isUnknownFallback;
        }
    }

    private static final Map<String, String> PNP_MAP = new HashMap<>();
    static {
        // LG / Vizio / Haier / OnePlus (NEC 0x04)
        PNP_MAP.put("GSM", "LG");
        PNP_MAP.put("LGE", "LG");
        PNP_MAP.put("LGD", "LG");
        PNP_MAP.put("VIZ", "LG");
        PNP_MAP.put("HAI", "LG");
        PNP_MAP.put("HRE", "LG");
        PNP_MAP.put("ONP", "LG");
        PNP_MAP.put("OPL", "LG");

        // Samsung (NECx2 0x07)
        PNP_MAP.put("SAM", "SAMSUNG");
        PNP_MAP.put("SEC", "SAMSUNG");
        PNP_MAP.put("SEM", "SAMSUNG");

        // Sony / Sceptre (SIRC 12-bit)
        PNP_MAP.put("SNY", "SONY");
        PNP_MAP.put("SON", "SONY");
        PNP_MAP.put("SPT", "SONY");

        // UK / EU Vestel white-label OEM chassis (Bush, JVC UK, Finlux, Medion, Polaroid, Digihome, Techwood, Walker, Luxor)
        PNP_MAP.put("VES", "VESTEL_UK");
        PNP_MAP.put("VST", "VESTEL_UK");
        PNP_MAP.put("BUS", "VESTEL_UK");
        PNP_MAP.put("JVC", "VESTEL_UK");
        PNP_MAP.put("FNL", "VESTEL_UK");
        PNP_MAP.put("MED", "VESTEL_UK");
        PNP_MAP.put("DGH", "VESTEL_UK");
        PNP_MAP.put("TKN", "VESTEL_UK");
        PNP_MAP.put("TCW", "VESTEL_UK");
        PNP_MAP.put("LUX", "VESTEL_UK");
        PNP_MAP.put("WLK", "VESTEL_UK");

        // Hitachi / Alba / Logik (Vestel RC5 0x03)
        PNP_MAP.put("HIT", "HITACHI_UK");
        PNP_MAP.put("ALB", "HITACHI_UK");
        PNP_MAP.put("LOG", "HITACHI_UK");

        // Philips / TPV / Grundig / Beko
        PNP_MAP.put("PHL", "PHILIPS_RC6");
        PNP_MAP.put("PHS", "PHILIPS_RC6");
        PNP_MAP.put("TPV", "PHILIPS_RC6");
        PNP_MAP.put("GRD", "PHILIPS_RC5");
        PNP_MAP.put("BKO", "PHILIPS_RC5");

        // Hisense (VIDAA / Google TV)
        PNP_MAP.put("HEC", "HISENSE");
        PNP_MAP.put("HIS", "HISENSE");
        PNP_MAP.put("HSN", "HISENSE");

        // TCL / Thomson / iFFALCON / RCA
        PNP_MAP.put("TCL", "TCL_RCA");
        PNP_MAP.put("THM", "TCL_RCA");
        PNP_MAP.put("IFF", "TCL_RCA");
        PNP_MAP.put("RCA", "TCL_NEC");

        // Sharp / Blaupunkt / UMC Europe
        PNP_MAP.put("SHP", "SHARP_UMC");
        PNP_MAP.put("UMC", "SHARP_UMC");
        PNP_MAP.put("BLA", "SHARP_UMC");

        // Toshiba
        PNP_MAP.put("TSB", "TOSHIBA");
        PNP_MAP.put("TOS", "TOSHIBA");

        // Panasonic
        PNP_MAP.put("MEI", "PANASONIC");
        PNP_MAP.put("MAT", "PANASONIC");
        PNP_MAP.put("PAN", "PANASONIC");

        // Xiaomi / Mi / Redmi
        PNP_MAP.put("XMI", "XIAOMI");
        PNP_MAP.put("XIA", "XIAOMI");
        PNP_MAP.put("MII", "XIAOMI");
        PNP_MAP.put("RDM", "XIAOMI");

        // Insignia / Best Buy
        PNP_MAP.put("INS", "INSIGNIA");
        PNP_MAP.put("BBY", "INSIGNIA");
        PNP_MAP.put("NSI", "INSIGNIA");

        // Generic / Budget / China / Regional OEM Chassis
        PNP_MAP.put("AKA", "GENERIC_OEM_1");
        PNP_MAP.put("SNS", "GENERIC_OEM_1");
        PNP_MAP.put("ELM", "GENERIC_OEM_2");
        PNP_MAP.put("WST", "GENERIC_OEM_2");
        PNP_MAP.put("SKW", "GENERIC_OEM_3");
        PNP_MAP.put("SKY", "GENERIC_OEM_3");
        PNP_MAP.put("MTZ", "GENERIC_OEM_3");
        PNP_MAP.put("CCA", "GENERIC_OEM_3");
        PNP_MAP.put("CHG", "GENERIC_OEM_4");
        PNP_MAP.put("CHQ", "GENERIC_OEM_4");
        PNP_MAP.put("KNK", "GENERIC_OEM_4");
    }

    private static final String[][] NAME_KEYWORDS = {
        { "LG ",          "LG" },
        { "LG TV",        "LG" },
        { "WEBOS",        "LG" },
        { "VIZIO",        "LG" },
        { "HAIER",        "LG" },
        { "ONEPLUS",      "LG" },
        { "SAMSUNG",      "SAMSUNG" },
        { "SONY",         "SONY" },
        { "BRAVIA",       "SONY" },
        { "SCEPTRE",      "SONY" },
        { "BUSH",         "VESTEL_UK" },
        { "VESTEL",       "VESTEL_UK" },
        { "FINLUX",       "VESTEL_UK" },
        { "JVC",          "VESTEL_UK" },
        { "MEDION",       "VESTEL_UK" },
        { "DIGIHOME",     "VESTEL_UK" },
        { "TECHWOOD",     "VESTEL_UK" },
        { "TELEFUNKEN",   "VESTEL_UK" },
        { "POLAROID",     "VESTEL_UK" },
        { "LUXOR",        "VESTEL_UK" },
        { "WALKER",       "VESTEL_UK" },
        { "CELCUS",       "VESTEL_UK" },
        { "BAIRD",        "VESTEL_UK" },
        { "GOODMANS",     "VESTEL_UK" },
        { "HITACHI",      "HITACHI_UK" },
        { "ALBA",         "HITACHI_UK" },
        { "LOGIK",        "HITACHI_UK" },
        { "PHILIPS",      "PHILIPS_RC6" },
        { "GRUNDIG",      "PHILIPS_RC5" },
        { "BEKO",         "PHILIPS_RC5" },
        { "HISENSE",      "HISENSE" },
        { "VIDAA",        "HISENSE" },
        { "TCL",          "TCL_RCA" },
        { "THOMSON",      "TCL_RCA" },
        { "IFFALCON",     "TCL_RCA" },
        { "RCA",          "TCL_NEC" },
        { "SHARP",        "SHARP_UMC" },
        { "AQUOS",        "SHARP_UMC" },
        { "BLAUPUNKT",    "SHARP_UMC" },
        { "ELECTRIQ",     "SHARP_UMC" },
        { "TOSHIBA",      "TOSHIBA" },
        { "REGZA",        "TOSHIBA" },
        { "PANASONIC",    "PANASONIC" },
        { "VIERA",        "PANASONIC" },
        { "XIAOMI",       "XIAOMI" },
        { "MI TV",        "XIAOMI" },
        { "REDMI",        "XIAOMI" },
        { "INSIGNIA",     "INSIGNIA" },
        { "AKAI",         "GENERIC_OEM_1" },
        { "CELLO",        "GENERIC_OEM_1" },
        { "SANSUI",       "GENERIC_OEM_1" },
        { "ELEMENT",      "GENERIC_OEM_2" },
        { "WESTINGHOUSE", "GENERIC_OEM_2" },
        { "SKYWORTH",     "GENERIC_OEM_3" },
        { "METZ",         "GENERIC_OEM_3" },
        { "COOCAA",       "GENERIC_OEM_3" },
        { "KODAK",        "GENERIC_OEM_3" },
        { "CHANGHONG",    "GENERIC_OEM_4" },
        { "CHIQ",         "GENERIC_OEM_4" },
        { "KONKA",        "GENERIC_OEM_4" },
        { "CROMA",        "GENERIC_OEM_4" },
        { "ONIDA",        "GENERIC_OEM_4" },
        { "BPL",          "GENERIC_OEM_4" },
        { "VU TV",        "GENERIC_OEM_4" },
    };

    public static MatchResult match(Context ctx, EdidInfo edid) {
        SharedPreferences prefs = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE);

        // 1. Learned per-TV memory (works for ANY previously scanned unknown brand!)
        String key = edid != null ? edid.tvKey() : "";
        if (!key.isEmpty()) {
            String savedId = prefs.getString(PREFIX_TV_MAP + key, "");
            IrEncoder.TvProfile saved = IrEncoder.findById(savedId);
            if (saved != null) {
                return new MatchResult(saved, "SAVED", false);
            }
        }

        // 2. Match by Monitor Name keywords first (catches rebranded OEM panels like Bush/JVC/Kodak/Sharp!)
        if (edid != null && !edid.name.isEmpty()) {
            String upper = edid.name.toUpperCase(Locale.US);
            for (String[] kw : NAME_KEYWORDS) {
                if (upper.contains(kw[0])) {
                    IrEncoder.TvProfile p = IrEncoder.findById(kw[1]);
                    if (p != null) return new MatchResult(p, "EDID_NAME", false);
                }
            }
        }

        // 3. Match by 3-letter VESA PNP Manufacturer ID
        if (edid != null && edid.pnp.length() == 3) {
            String byPnp = PNP_MAP.get(edid.pnp);
            IrEncoder.TvProfile p = IrEncoder.findById(byPnp);
            if (p != null) return new MatchResult(p, "EDID_PNP", false);
        }

        // 4. Truly unknown / unheard-of TV -> switch remote to Universal Bluetooth Volume (RESET_BT)
        //    so Volume Up/Down/Mute work immediately out of the box, never stuck on another TV's IR code!
        IrEncoder.TvProfile bt = IrEncoder.findById("RESET_BT");
        return new MatchResult(bt, "UNKNOWN_BT", true);
    }

    public static void saveLearnedMapping(Context ctx, EdidInfo edid, String profileId) {
        if (edid == null || !edid.isValid() || profileId == null || profileId.isEmpty()) return;
        String key = edid.tvKey();
        if (key.isEmpty()) return;
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit()
                .putString(PREFIX_TV_MAP + key, profileId)
                .apply();
    }

    public static void saveLastEdid(Context ctx, EdidInfo edid, String source) {
        if (edid == null) return;
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit()
                .putString(KEY_LAST_PNP, edid.pnp)
                .putString(KEY_LAST_PRODUCT, edid.product)
                .putString(KEY_LAST_NAME, edid.name)
                .putString(KEY_LAST_SOURCE, source != null ? source : "")
                .apply();
    }

    public static EdidInfo loadCurrentEdid(Context ctx) {
        // Prefer fresh file written by Keep4KHDR on connect, fall back to SharedPreferences
        File f = new File("/data/local/tmp/.last_tv_edid");
        if (f.exists() && f.canRead()) {
            try (BufferedReader br = new BufferedReader(new FileReader(f))) {
                String line = br.readLine();
                if (line != null && !line.trim().isEmpty()) {
                    String[] parts = line.split("\\|", -1);
                    String pnp = parts.length > 0 ? parts[0] : "";
                    String prod = parts.length > 1 ? parts[1] : "";
                    String name = parts.length > 2 ? parts[2] : "";
                    EdidInfo info = new EdidInfo(pnp, prod, name);
                    if (info.isValid()) return info;
                }
            } catch (Exception ignored) {}
        }
        SharedPreferences prefs = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        return new EdidInfo(
                prefs.getString(KEY_LAST_PNP, ""),
                prefs.getString(KEY_LAST_PRODUCT, ""),
                prefs.getString(KEY_LAST_NAME, ""));
    }

    public static boolean isAutoEnabled(Context ctx) {
        return ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .getBoolean(KEY_AUTO_ENABLED, true);
    }

    public static void setAutoEnabled(Context ctx, boolean enabled) {
        ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                .edit()
                .putBoolean(KEY_AUTO_ENABLED, enabled)
                .apply();
    }
}
