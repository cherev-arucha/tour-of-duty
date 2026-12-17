/**
 * progression_catalog.inc
 * ------------------------------------------------------------------
 * Tour of Duty - a progression mod for Military Conflict: Vietnam
 * Catalog-loading layer: reads the generated KeyValues catalogs at
 * startup and builds the in-memory structures every other module
 * (enforcement, menus, challenge tracking) queries.
 *
 * Source of truth = the CSVs. build_catalog.py converts them to:
 *   configs/vietnam_progression/catalog_progression.txt
 *   configs/vietnam_progression/catalog_wearables.txt
 *   configs/vietnam_progression/catalog_defaults.txt
 * (place the three generated .txt files in that folder under addons/sourcemod/configs)
 *
 * Public API (all functions prefixed Catalog_):
 *   bool Catalog_Load(char[] err, int errlen)
 *   int  Catalog_WeaponRequiredLevel(team, cls, token)  -> 0 default, >=2 gated, -1 not in track
 *   int  Catalog_ClassMaxLevel(team, cls)
 *   int  Catalog_TrackSize(team, cls)
 *   bool Catalog_GetEntry(team, cls, index, CatalogEntry e)   // index 1..TrackSize
 *   int  Catalog_WearableCount()
 *   bool Catalog_GetWearableByIndex(int i, WearableChallenge w)   // i 0..count-1
 *   bool Catalog_GetWearableByItem(item_id, WearableChallenge w)
 *   bool Catalog_GetDefaults(team, cls, LoadoutDefaults d)
 * ------------------------------------------------------------------
 */

#if defined _progression_catalog_included
 #endinput
#endif
#define _progression_catalog_included

#include <sourcemod>

#define CAT_DIR        "configs/vietnam_progression"
#define MAX_TEAM        8
#define MAX_CLASSNAME   32
#define MAX_DISPLAY     64
#define MAX_WEAPONSTR   256
#define MAX_TOKEN       64

enum struct CatalogEntry
{
    int  level;                       // class level required (1 = default tier)
    bool isDefault;
    char display[MAX_DISPLAY];
    char weapons[MAX_WEAPONSTR];      // raw ';'-joined token list
}

enum struct WearableChallenge
{
    char item[MAX_TOKEN];
    char display[MAX_DISPLAY];
    char category[32];
    char team[MAX_TEAM];              // "US", "VC", or "US & VC"
    bool isDefault;
    char stat[32];                    // Kills / Headshots / Assists / Double Kills
    char scopeType[16];               // Group / Team / Family / Slot / None
    char scopeValue[48];
    int  threshold;
    char challengeId[8];
}

enum struct LoadoutDefaults
{
    char primary[MAX_DISPLAY];
    char secondary[MAX_DISPLAY];
    char melee[MAX_DISPLAY];
    char grenade[MAX_DISPLAY];
    char smoke[MAX_DISPLAY];
    char equipment[MAX_DISPLAY];
    char launcher[MAX_DISPLAY];
}

// --- in-memory stores (built once at load) ---
static KeyValues g_kvProg   = null;   // kept for ordered iteration
static KeyValues g_kvDef    = null;
static StringMap g_smUnlock = null;   // "team/cls/token" -> required level (0 = default)
static StringMap g_smMax    = null;   // "team/cls"       -> class max level
static StringMap g_smTrackN = null;   // "team/cls"       -> entry count
static ArrayList g_alWear   = null;   // list of WearableChallenge
static StringMap g_smWearIx = null;   // item_id -> index into g_alWear

// ------------------------------------------------------------------
stock bool Catalog_Load(char[] err, int errlen)
{
    Catalog_Free();

    char path[PLATFORM_MAX_PATH];

    // ---- progression ----
    BuildPath(Path_SM, path, sizeof path, "%s/catalog_progression.txt", CAT_DIR);
    g_kvProg = new KeyValues("progression");
    if (!g_kvProg.ImportFromFile(path))
    {
        FormatEx(err, errlen, "Failed to load %s", path);
        Catalog_Free();
        return false;
    }

    g_smUnlock = new StringMap();
    g_smMax    = new StringMap();
    g_smTrackN = new StringMap();

    // Navigate by the known team/class names (JumpToKey) and scan the entry
    // subkeys one level deep. This avoids deep nested GotoFirstSubKey chains,
    // which proved unreliable for the 4-deep progression tree.
    char teams[][]   = { "US", "VC" };
    char classes[][] = { "Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper" };

    // Detect whether import left a wrapper "progression" node as a child
    // (some KeyValues import paths nest the file root instead of stripping it).
    bool wrapped = false;
    g_kvProg.Rewind();
    if (g_kvProg.JumpToKey("progression"))
        wrapped = true;

    for (int ti = 0; ti < sizeof(teams); ti++)
    {
        for (int ci = 0; ci < sizeof(classes); ci++)
        {
            g_kvProg.Rewind();
            if (wrapped) g_kvProg.JumpToKey("progression");
            if (!g_kvProg.JumpToKey(teams[ti]))   continue;
            if (!g_kvProg.JumpToKey(classes[ci])) continue;

            int maxLevel = 0, count = 0;

            if (g_kvProg.GotoFirstSubKey())   // iterate entry ranks (1..N)
            {
                do
                {
                    count++;
                    int level  = g_kvProg.GetNum("level");
                    bool isDef = g_kvProg.GetNum("default") != 0;
                    if (level > maxLevel) maxLevel = level;

                    char weapons[MAX_WEAPONSTR];
                    g_kvProg.GetString("weapons", weapons, sizeof weapons);

                    // split ';' and register each token's required level
                    int store = isDef ? 0 : level;
                    char tokens[16][MAX_TOKEN];
                    int n = ExplodeString(weapons, ";", tokens, sizeof tokens, sizeof tokens[]);
                    for (int i = 0; i < n; i++)
                    {
                        TrimString(tokens[i]);
                        if (tokens[i][0] == '\0') continue;
                        char key[128];
                        FormatEx(key, sizeof key, "%s/%s/%s", teams[ti], classes[ci], tokens[i]);
                        g_smUnlock.SetValue(key, store);
                    }
                }
                while (g_kvProg.GotoNextKey());
            }

            char tckey[64];
            FormatEx(tckey, sizeof tckey, "%s/%s", teams[ti], classes[ci]);
            g_smMax.SetValue(tckey, maxLevel);
            g_smTrackN.SetValue(tckey, count);
        }
    }

    // ---- wearables ----
    BuildPath(Path_SM, path, sizeof path, "%s/catalog_wearables.txt", CAT_DIR);
    KeyValues kvW = new KeyValues("wearables");
    if (!kvW.ImportFromFile(path))
    {
        FormatEx(err, errlen, "Failed to load %s", path);
        delete kvW;
        Catalog_Free();
        return false;
    }

    g_alWear   = new ArrayList(sizeof(WearableChallenge));
    g_smWearIx = new StringMap();

    kvW.Rewind();
    if (kvW.GotoFirstSubKey())
    {
        do
        {
            WearableChallenge w;
            kvW.GetSectionName(w.challengeId, sizeof w.challengeId);
            kvW.GetString("item",     w.item,      sizeof w.item);
            kvW.GetString("display",  w.display,   sizeof w.display);
            kvW.GetString("category", w.category,  sizeof w.category);
            kvW.GetString("team",     w.team,      sizeof w.team);
            w.isDefault = kvW.GetNum("default") != 0;
            if (!w.isDefault)
            {
                kvW.GetString("stat",        w.stat,       sizeof w.stat);
                kvW.GetString("scope_type",  w.scopeType,  sizeof w.scopeType);
                kvW.GetString("scope_value", w.scopeValue, sizeof w.scopeValue);
                w.threshold = kvW.GetNum("threshold");
            }
            int ix = g_alWear.PushArray(w);
            g_smWearIx.SetValue(w.item, ix);
        }
        while (kvW.GotoNextKey());
        kvW.GoBack();
    }
    delete kvW;

    // ---- defaults (kept as KV for direct lookup) ----
    BuildPath(Path_SM, path, sizeof path, "%s/catalog_defaults.txt", CAT_DIR);
    g_kvDef = new KeyValues("defaults");
    if (!g_kvDef.ImportFromFile(path))
    {
        FormatEx(err, errlen, "Failed to load %s", path);
        Catalog_Free();
        return false;
    }

    return true;
}

stock void Catalog_Free()
{
    delete g_kvProg;
    delete g_kvDef;
    delete g_smUnlock;
    delete g_smMax;
    delete g_smTrackN;
    delete g_alWear;
    delete g_smWearIx;
}

// ------------------------------------------------------------------
// Enforcement fast path.
// Returns: 0 if default (always allowed), >=2 required class level,
//          -1 if the token is not part of this class/team track at all.
stock int Catalog_WeaponRequiredLevel(const char[] team, const char[] cls, const char[] token)
{
    if (g_smUnlock == null) return -1;
    char key[128];
    FormatEx(key, sizeof key, "%s/%s/%s", team, cls, token);
    int level;
    if (!g_smUnlock.GetValue(key, level)) return -1;
    return level;
}

stock int Catalog_ClassMaxLevel(const char[] team, const char[] cls)
{
    if (g_smMax == null) return 0;
    char key[64];
    FormatEx(key, sizeof key, "%s/%s", team, cls);
    int v;
    return g_smMax.GetValue(key, v) ? v : 0;
}

stock int Catalog_TrackSize(const char[] team, const char[] cls)
{
    if (g_smTrackN == null) return 0;
    char key[64];
    FormatEx(key, sizeof key, "%s/%s", team, cls);
    int v;
    return g_smTrackN.GetValue(key, v) ? v : 0;
}

// index is 1-based (matches the catalog's numeric keys).
stock bool Catalog_GetEntry(const char[] team, const char[] cls, int index, CatalogEntry e)
{
    if (g_kvProg == null) return false;
    g_kvProg.Rewind();
    if (!g_kvProg.JumpToKey(team))  return false;
    if (!g_kvProg.JumpToKey(cls))   return false;
    char idx[12];
    IntToString(index, idx, sizeof idx);
    if (!g_kvProg.JumpToKey(idx))   return false;

    e.level     = g_kvProg.GetNum("level");
    e.isDefault = g_kvProg.GetNum("default") != 0;
    g_kvProg.GetString("display", e.display, sizeof e.display);
    g_kvProg.GetString("weapons", e.weapons, sizeof e.weapons);
    return true;
}

stock int Catalog_WearableCount()
{
    return (g_alWear == null) ? 0 : g_alWear.Length;
}

// First non-default weapon display name that unlocks at exactly `level` on this
// track. Returns true and fills `out` if one exists, else false.
stock bool Catalog_UnlockAtLevel(const char[] team, const char[] cls, int level, char[] out, int maxlen)
{
    int n = Catalog_TrackSize(team, cls);
    CatalogEntry e;
    for (int i = 1; i <= n; i++)
    {
        if (!Catalog_GetEntry(team, cls, i, e)) continue;
        if (e.isDefault || e.level != level)    continue;
        strcopy(out, maxlen, e.display);
        return true;
    }
    return false;
}

stock bool Catalog_GetWearableByIndex(int i, WearableChallenge w)
{
    if (g_alWear == null || i < 0 || i >= g_alWear.Length) return false;
    g_alWear.GetArray(i, w);
    return true;
}

stock bool Catalog_GetWearableByItem(const char[] item_id, WearableChallenge w)
{
    if (g_smWearIx == null) return false;
    int ix;
    if (!g_smWearIx.GetValue(item_id, ix)) return false;
    g_alWear.GetArray(ix, w);
    return true;
}

stock bool Catalog_GetDefaults(const char[] team, const char[] cls, LoadoutDefaults d)
{
    if (g_kvDef == null) return false;
    g_kvDef.Rewind();
    if (!g_kvDef.JumpToKey(team)) return false;
    if (!g_kvDef.JumpToKey(cls))  return false;
    g_kvDef.GetString("primary",   d.primary,   sizeof d.primary);
    g_kvDef.GetString("secondary", d.secondary, sizeof d.secondary);
    g_kvDef.GetString("melee",     d.melee,     sizeof d.melee);
    g_kvDef.GetString("grenade",   d.grenade,   sizeof d.grenade);
    g_kvDef.GetString("smoke",     d.smoke,     sizeof d.smoke);
    g_kvDef.GetString("equipment", d.equipment, sizeof d.equipment);
    g_kvDef.GetString("launcher",  d.launcher,  sizeof d.launcher);
    return true;
}
