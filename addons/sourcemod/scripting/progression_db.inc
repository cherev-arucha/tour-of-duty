/**
 * progression_db.inc
 * ------------------------------------------------------------------
 * Tour of Duty - a progression mod for Military Conflict: Vietnam
 * Player-data layer: persists per-account progression to SQLite and
 * caches it in memory for fast reads by enforcement / menus / XP.
 *
 * Storage: SourceMod's built-in "storage-local" SQLite database
 * (always present; no databases.cfg edit needed). Tables are prefixed
 * vietnam_ to avoid clashing with other plugins that share it.
 *
 * Design notes:
 *  - Keyed by SteamID64 (account-wide progression).
 *  - Class LEVEL is stored directly (not derived from XP) so this layer
 *    is independent of the XP curve base value, which is decided later.
 *  - Challenge progress stores only a counter; "unlocked" is computed
 *    elsewhere as counter >= catalog threshold (never stored, never desyncs).
 *  - Local SQLite: load/save use blocking queries. They touch a handful
 *    of PK-indexed rows, which is microseconds on a local file. If this
 *    ever moves to MySQL/remote, switch these to threaded db.Query.
 *
 * Public API (DB_ prefix):
 *   bool DB_Init(char[] err, int errlen)
 *   void DB_LoadClient(int client)          // call on auth
 *   void DB_SaveClient(int client)          // call on disconnect / autosave
 *   void DB_ClearClient(int client)         // free cache on disconnect
 *   void DB_Close()
 *   int  DB_GetOverallXP/Level/Prestige(int client)
 *   void DB_SetOverallLevel / DB_AddOverallXP / DB_SetPrestige(...)
 *   int  DB_GetClassLevel(int client, team, cls)
 *   int  DB_GetClassXP(int client, team, cls)
 *   void DB_SetClassLevel(int client, team, cls, int level)
 *   void DB_AddClassXP(int client, team, cls, int amount)
 *   int  DB_GetChallengeProgress(int client, challengeId)
 *   void DB_AddChallengeProgress(int client, challengeId, int amount)
 * ------------------------------------------------------------------
 */
#if defined _progression_db_included
 #endinput
#endif
#define _progression_db_included

#include <sourcemod>

#define DB_CONFIG   "storage-local"

static Database  g_db = null;
static char      g_sid[MAXPLAYERS + 1][20];      // SteamID64
static bool      g_loaded[MAXPLAYERS + 1];
static int       g_overXP[MAXPLAYERS + 1];
static int       g_overLvl[MAXPLAYERS + 1];
static int       g_prestige[MAXPLAYERS + 1];
static int       g_clsXP[MAXPLAYERS + 1][2][6];  // [team 0=US,1=VC][class 0..5]
static int       g_clsLvl[MAXPLAYERS + 1][2][6];
static StringMap g_chal[MAXPLAYERS + 1];         // challengeId -> progress

// ---- name/index helpers ----
stock int DB_TeamIndex(const char[] t)
{
    return StrEqual(t, "VC") ? 1 : 0;   // default US
}
stock void DB_TeamName(int i, char[] buf, int maxlen)
{
    strcopy(buf, maxlen, i == 1 ? "VC" : "US");
}
stock int DB_ClassIndex(const char[] c)
{
    if (StrEqual(c, "Assault"))  return 0;
    if (StrEqual(c, "Medic"))    return 1;
    if (StrEqual(c, "Engineer")) return 2;
    if (StrEqual(c, "Radioman")) return 3;
    if (StrEqual(c, "Gunner"))   return 4;
    if (StrEqual(c, "Sniper"))   return 5;
    return -1;
}
stock void DB_ClassName(int i, char[] buf, int maxlen)
{
    static const char n[6][10] = { "Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper" };
    if (i >= 0 && i < 6) strcopy(buf, maxlen, n[i]);
    else                 buf[0] = '\0';
}

// ------------------------------------------------------------------
stock bool DB_Init(char[] err, int errlen)
{
    g_db = SQLite_UseDatabase(DB_CONFIG, err, errlen);
    if (g_db == null)
        return false;

    SQL_FastQuery(g_db, "CREATE TABLE IF NOT EXISTS vietnam_players (steamid TEXT PRIMARY KEY, name TEXT, overall_xp INTEGER DEFAULT 0, overall_level INTEGER DEFAULT 1, prestige INTEGER DEFAULT 0, updated INTEGER DEFAULT 0)");

    SQL_FastQuery(g_db, "CREATE TABLE IF NOT EXISTS vietnam_class_progress (steamid TEXT, team TEXT, class TEXT, xp INTEGER DEFAULT 0, level INTEGER DEFAULT 1, PRIMARY KEY(steamid, team, class))");

    SQL_FastQuery(g_db, "CREATE TABLE IF NOT EXISTS vietnam_challenge_progress (steamid TEXT, challenge_id TEXT, progress INTEGER DEFAULT 0, PRIMARY KEY(steamid, challenge_id))");

    return true;
}

stock void DB_Close()
{
    for (int i = 1; i <= MaxClients; i++)
        DB_ClearClient(i);
    delete g_db;
}

// ------------------------------------------------------------------
stock void DB_LoadClient(int client)
{
    if (g_db == null) return;
    if (client < 1 || client > MaxClients) return;
    if (IsFakeClient(client)) return;
    if (!GetClientAuthId(client, AuthId_SteamID64, g_sid[client], sizeof(g_sid[])))
    {
        g_sid[client][0] = '\0';
        return;
    }

    // reset cache to defaults
    g_overXP[client]   = 0;
    g_overLvl[client]  = 1;
    g_prestige[client] = 0;
    for (int t = 0; t < 2; t++)
        for (int c = 0; c < 6; c++)
        {
            g_clsXP[client][t][c]  = 0;
            g_clsLvl[client][t][c] = 1;
        }
    delete g_chal[client];
    g_chal[client] = new StringMap();

    char q[256];
    DBResultSet rs;

    Format(q, sizeof q, "SELECT overall_xp, overall_level, prestige FROM vietnam_players WHERE steamid='%s'", g_sid[client]);
    rs = SQL_Query(g_db, q);
    if (rs != null)
    {
        if (rs.FetchRow())
        {
            g_overXP[client]   = rs.FetchInt(0);
            g_overLvl[client]  = rs.FetchInt(1);
            g_prestige[client] = rs.FetchInt(2);
        }
        delete rs;
    }

    Format(q, sizeof q, "SELECT team, class, xp, level FROM vietnam_class_progress WHERE steamid='%s'", g_sid[client]);
    rs = SQL_Query(g_db, q);
    if (rs != null)
    {
        while (rs.FetchRow())
        {
            char tm[8], cl[24];
            rs.FetchString(0, tm, sizeof tm);
            rs.FetchString(1, cl, sizeof cl);
            int ti = DB_TeamIndex(tm);
            int ci = DB_ClassIndex(cl);
            if (ci >= 0)
            {
                g_clsXP[client][ti][ci]  = rs.FetchInt(2);
                g_clsLvl[client][ti][ci] = rs.FetchInt(3);
            }
        }
        delete rs;
    }

    Format(q, sizeof q, "SELECT challenge_id, progress FROM vietnam_challenge_progress WHERE steamid='%s'", g_sid[client]);
    rs = SQL_Query(g_db, q);
    if (rs != null)
    {
        while (rs.FetchRow())
        {
            char cid[16];
            rs.FetchString(0, cid, sizeof cid);
            g_chal[client].SetValue(cid, rs.FetchInt(1));
        }
        delete rs;
    }

    g_loaded[client] = true;
}

stock void DB_SaveClient(int client)
{
    if (g_db == null || !g_loaded[client] || g_sid[client][0] == '\0')
        return;

    char name[64], safeName[130], q[512];
    if (IsClientInGame(client)) GetClientName(client, name, sizeof name);
    else                        name[0] = '\0';
    SQL_EscapeString(g_db, name, safeName, sizeof safeName);

    Format(q, sizeof q, "INSERT OR REPLACE INTO vietnam_players (steamid, name, overall_xp, overall_level, prestige, updated) VALUES ('%s','%s',%d,%d,%d,%d)", g_sid[client], safeName, g_overXP[client], g_overLvl[client], g_prestige[client], GetTime());
    SQL_FastQuery(g_db, q);

    for (int t = 0; t < 2; t++)
        for (int c = 0; c < 6; c++)
        {
            char tm[8], cl[24];
            DB_TeamName(t, tm, sizeof tm);
            DB_ClassName(c, cl, sizeof cl);
            Format(q, sizeof q, "INSERT OR REPLACE INTO vietnam_class_progress (steamid, team, class, xp, level) VALUES ('%s','%s','%s',%d,%d)", g_sid[client], tm, cl, g_clsXP[client][t][c], g_clsLvl[client][t][c]);
            SQL_FastQuery(g_db, q);
        }

    if (g_chal[client] != null)
    {
        StringMapSnapshot snap = g_chal[client].Snapshot();
        for (int i = 0; i < snap.Length; i++)
        {
            char cid[16];
            snap.GetKey(i, cid, sizeof cid);
            int p;
            g_chal[client].GetValue(cid, p);
            if (p > 0)
            {
                Format(q, sizeof q, "INSERT OR REPLACE INTO vietnam_challenge_progress (steamid, challenge_id, progress) VALUES ('%s','%s',%d)", g_sid[client], cid, p);
                SQL_FastQuery(g_db, q);
            }
        }
        delete snap;
    }
}

stock void DB_ClearClient(int client)
{
    g_loaded[client] = false;
    g_sid[client][0] = '\0';
    delete g_chal[client];
    g_chal[client] = null;
}

// Wipe this account's stored + cached progression back to defaults.
stock void DB_WipeClient(int client)
{
    if (g_db == null || g_sid[client][0] == '\0') return;
    char q[192];
    Format(q, sizeof q, "DELETE FROM vietnam_players WHERE steamid='%s'", g_sid[client]);
    SQL_FastQuery(g_db, q);
    Format(q, sizeof q, "DELETE FROM vietnam_class_progress WHERE steamid='%s'", g_sid[client]);
    SQL_FastQuery(g_db, q);
    Format(q, sizeof q, "DELETE FROM vietnam_challenge_progress WHERE steamid='%s'", g_sid[client]);
    SQL_FastQuery(g_db, q);
    DB_LoadClient(client);   // reloads -> all defaults
}

// Prestige: relock everything class-related (levels->1, xp->0) while KEEPING
// cosmetics/challenge progress, and bump the prestige counter. Returns new count.
stock int DB_PrestigeClient(int client)
{
    if (!g_loaded[client] || g_sid[client][0] == '\0') return g_prestige[client];
    for (int t = 0; t < 2; t++)
        for (int c = 0; c < 6; c++)
        {
            g_clsXP[client][t][c]  = 0;
            g_clsLvl[client][t][c] = 1;
        }
    g_prestige[client]++;
    DB_SaveClient(client);      // persists reset classes + new prestige; challenges untouched
    return g_prestige[client];
}

// ------------------------------------------------------------------
// Accessors (cache reads/writes; persistence happens on save)
stock int  DB_GetOverallXP(int client)      { return g_overXP[client]; }
stock int  DB_GetOverallLevel(int client)   { return g_overLvl[client]; }
stock int  DB_GetPrestige(int client)       { return g_prestige[client]; }
stock void DB_SetOverallLevel(int client, int lvl) { g_overLvl[client] = lvl; }
stock void DB_AddOverallXP(int client, int amount) { g_overXP[client] += amount; }
stock void DB_SetPrestige(int client, int p)       { g_prestige[client] = p; }

stock int DB_GetClassLevel(int client, const char[] team, const char[] cls)
{
    int c = DB_ClassIndex(cls);
    if (c < 0) return 1;
    return g_clsLvl[client][DB_TeamIndex(team)][c];
}
stock int DB_GetClassXP(int client, const char[] team, const char[] cls)
{
    int c = DB_ClassIndex(cls);
    if (c < 0) return 0;
    return g_clsXP[client][DB_TeamIndex(team)][c];
}
stock void DB_SetClassLevel(int client, const char[] team, const char[] cls, int level)
{
    int c = DB_ClassIndex(cls);
    if (c < 0) return;
    g_clsLvl[client][DB_TeamIndex(team)][c] = level;
}
stock void DB_AddClassXP(int client, const char[] team, const char[] cls, int amount)
{
    int c = DB_ClassIndex(cls);
    if (c < 0) return;
    g_clsXP[client][DB_TeamIndex(team)][c] += amount;
}

stock int DB_GetChallengeProgress(int client, const char[] challengeId)
{
    int p;
    if (g_chal[client] != null && g_chal[client].GetValue(challengeId, p))
        return p;
    return 0;
}
stock void DB_AddChallengeProgress(int client, const char[] challengeId, int amount)
{
    if (g_chal[client] == null) g_chal[client] = new StringMap();
    g_chal[client].SetValue(challengeId, DB_GetChallengeProgress(client, challengeId) + amount);
}

stock void DB_SetChallengeProgress(int client, const char[] challengeId, int value)
{
    if (g_chal[client] == null) g_chal[client] = new StringMap();
    g_chal[client].SetValue(challengeId, value);
}
