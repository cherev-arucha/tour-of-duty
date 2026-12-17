/**
 * progression_tracking.inc
 * ------------------------------------------------------------------
 * Tour of Duty - the "earning" side.
 * Hooks player_death and turns kills/headshots/assists/multikills into
 * class XP (-> class levels -> weapon unlocks) and challenge progress
 * (-> cosmetic unlocks).
 *
 * Weapon -> scope classification uses catalog_weapon_attrs.txt (short
 * weapon name -> "Slot|Group|Family"), with fallbacks: binoculars_* =>
 * Airstrike; projectile field (crossbow_bolt, xm148...) falls back to the
 * attacker's active weapon; worldspawn/props => unknown (no weapon scope).
 *
 * XP curve (gentle exponential): Cost(n) = base * growth^(n-1).
 *   cvars: sm_prog_xp_base (Cost lvl1->2), sm_prog_xp_growth (e.g. 1.0109)
 *   per-action: sm_prog_xp_kill / _assist / _headshot / _multikill
 *   sm_prog_multikill_window (seconds), sm_prog_track (0/1), sm_prog_track_debug
 * All persist via the plugin_progression.cfg AutoExecConfig.
 *
 * Bots are ignored (no SteamID persistence). Depends on: progression_catalog,
 * progression_db, progression_enforce (Enforce_GetIdentity).
 * Wire-up: Tracking_Init(err,sz) in OnPluginStart (after Enforce_Init).
 * ------------------------------------------------------------------
 */
#if defined _progression_tracking_included
 #endinput
#endif
#define _progression_tracking_included

#include <sourcemod>
#include <sdktools>

static ConVar g_cvTrack, g_cvTrackDbg;
static ConVar g_cvXpBase, g_cvXpGrowth, g_cvWindow;
static ConVar g_cvScoreMul, g_cvScorePoll;
static ConVar g_cvNotify;                    // 0=chat, 1=center screen, 2=top-center HUD
static ConVar g_cvSound;                     // sound played on level-up ("" = none)
static Handle g_hudSync = null;              // for flicker-free HUD messages

static StringMap g_wepAttr = null;      // short weapon name -> "Slot|Group|Family"

// parallel challenge tables (gated wearables only)
static ArrayList g_chId, g_chStat, g_chScT, g_chScV, g_chDisp, g_chThr;

static float g_lastKill[MAXPLAYERS + 1];

// score-based XP polling state
static int   g_scoreBase[MAXPLAYERS + 1];   // last-banked m_iScore per client
static bool  g_scoreSeen[MAXPLAYERS + 1];    // baseline established this life/connection
static int   g_mgrEnt = -1;                  // cached vietnam_player_manager entity

stock bool Tracking_Init(char[] err, int errlen)
{
    char path[PLATFORM_MAX_PATH];

    // ---- weapon attributes ----
    BuildPath(Path_SM, path, sizeof path, "configs/vietnam_progression/catalog_weapon_attrs.txt");
    KeyValues wk = new KeyValues("weapon_attrs");
    if (!wk.ImportFromFile(path))
    {
        FormatEx(err, errlen, "Failed to load %s", path);
        delete wk;
        return false;
    }
    g_wepAttr = new StringMap();
    wk.Rewind();
    if (wk.GotoFirstSubKey(false))
    {
        do {
            char k[64], v[96];
            wk.GetSectionName(k, sizeof k);
            wk.GetString(NULL_STRING, v, sizeof v);
            if (k[0] && v[0]) g_wepAttr.SetString(k, v);
        } while (wk.GotoNextKey(false));
    }
    delete wk;

    // ---- challenge table (reuse the wearables catalog) ----
    BuildPath(Path_SM, path, sizeof path, "configs/vietnam_progression/catalog_wearables.txt");
    KeyValues ck = new KeyValues("wearables");
    if (!ck.ImportFromFile(path))
    {
        FormatEx(err, errlen, "Failed to load %s", path);
        delete ck;
        return false;
    }
    g_chId   = new ArrayList(ByteCountToCells(16));
    g_chStat = new ArrayList(ByteCountToCells(20));
    g_chScT  = new ArrayList(ByteCountToCells(12));
    g_chScV  = new ArrayList(ByteCountToCells(40));
    g_chDisp = new ArrayList(ByteCountToCells(48));
    g_chThr  = new ArrayList();
    ck.Rewind();
    if (ck.GotoFirstSubKey())   // sections = challenge IDs
    {
        do {
            char cid[16], def[4], stat[20], sct[12], scv[40], disp[48];
            ck.GetSectionName(cid, sizeof cid);
            ck.GetString("default", def, sizeof def, "0");
            if (StrEqual(def, "1")) continue;          // default wearable, no challenge
            ck.GetString("stat", stat, sizeof stat, "");
            if (stat[0] == '\0') continue;
            ck.GetString("scope_type",  sct,  sizeof sct,  "None");
            ck.GetString("scope_value", scv,  sizeof scv,  "");
            ck.GetString("display",     disp, sizeof disp, "");
            int thr = ck.GetNum("threshold", 0);
            if (thr <= 0) continue;
            g_chId.PushString(cid); g_chStat.PushString(stat);
            g_chScT.PushString(sct); g_chScV.PushString(scv);
            g_chDisp.PushString(disp); g_chThr.Push(thr);
        } while (ck.GotoNextKey());
    }
    delete ck;

    g_cvTrack     = CreateConVar("sm_prog_track",            "1",      "XP/challenge tracking: 0=off, 1=on", FCVAR_NOTIFY, true, 0.0, true, 1.0);
    g_cvTrackDbg  = CreateConVar("sm_prog_track_debug",      "0",      "Log each XP/challenge gain to server console", FCVAR_NOTIFY, true, 0.0, true, 1.0);
    g_cvXpBase    = CreateConVar("sm_prog_xp_base",          "3000",   "XP cost of level 1->2 (curve base)", FCVAR_NOTIFY, true, 1.0);
    g_cvXpGrowth  = CreateConVar("sm_prog_xp_growth",        "1.0249", "Per-level XP growth factor (1.0249 = 3.25x cost at lvl 49->50 vs lvl 1->2)", FCVAR_NOTIFY, true, 1.0);
    g_cvWindow    = CreateConVar("sm_prog_multikill_window", "1.5",    "Seconds between kills to count as a Double Kill (challenge)", FCVAR_NOTIFY, true, 0.1);
    g_cvScoreMul  = CreateConVar("sm_prog_xp_scoremul",      "1.0",    "Class XP awarded per 1 point of in-game score", FCVAR_NOTIFY, true, 0.0);
    g_cvScorePoll = CreateConVar("sm_prog_score_poll",       "2.0",    "Seconds between score polls (reload plugin to change)", FCVAR_NOTIFY, true, 0.5);
    g_cvNotify    = CreateConVar("sm_prog_notify",           "2",      "Level-up/challenge popups: 0=chat, 1=center screen, 2=top-center HUD", FCVAR_NOTIFY, true, 0.0, true, 2.0);
    g_cvSound     = CreateConVar("sm_prog_notify_sound",     "ui/vietnam_panorama/mcv_mp_rankup_tonal.wav", "Sound played to the player on level-up / challenge complete (empty = none).", FCVAR_NOTIFY);

    g_hudSync = CreateHudSynchronizer();

    HookEvent("player_death", Track_OnDeath);
    HookEventEx("begin_new_match", Track_OnMatchEvent);   // re-baseline score at match start
    for (int c = 1; c <= MaxClients; c++) { g_scoreSeen[c] = false; g_scoreBase[c] = 0; }
    CreateTimer(g_cvScorePoll.FloatValue, Track_PollTimer, _, TIMER_REPEAT);
    PrintToServer("[track] initialized: %d challenges, %d weapon defs, tracking=%d (XP from game score)",
        g_chId.Length, g_wepAttr.Size, g_cvTrack.IntValue);
    return true;
}

// ---- XP curve ----
// Weapon type (Group) for a progression token like "weapon_m16a1" -> "Assault Rifle".
bool Tracking_WeaponGroup(const char[] token, char[] out, int maxlen)
{
    if (g_wepAttr == null || token[0] == '\0') return false;
    char key[64];
    if (StrContains(token, "weapon_") == 0) strcopy(key, sizeof key, token[7]);
    else                                    strcopy(key, sizeof key, token);
    char val[96];
    if (!g_wepAttr.GetString(key, val, sizeof val)) return false;
    char parts[3][48];
    int n = ExplodeString(val, "|", parts, sizeof parts, sizeof parts[]);
    if (n >= 2 && parts[1][0] != '\0') { strcopy(out, maxlen, parts[1]); return true; }
    return false;
}

// Public wrapper so other modules (menu) can show "XP to next level".
int Tracking_XPForLevel(int level)
{
    return RoundToNearest(Track_CumXP(level));
}

// Re-derive every class level from stored XP under the current curve. Only ever
// raises a level (never lowers), so it's safe to run on load after a curve change.
void Tracking_RecomputeLevels(int client)
{
    static const char teams[][]   = { "US", "VC" };
    static const char classes[][] = { "Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper" };
    bool changed = false;
    for (int t = 0; t < sizeof(teams); t++)
        for (int c = 0; c < sizeof(classes); c++)
        {
            int max = Catalog_ClassMaxLevel(teams[t], classes[c]);
            if (max < 1) max = 1;
            int xp  = DB_GetClassXP(client, teams[t], classes[c]);
            int cur = DB_GetClassLevel(client, teams[t], classes[c]);
            int nl  = Track_LevelFromXP(xp, max);
            if (nl > cur) { DB_SetClassLevel(client, teams[t], classes[c], nl); changed = true; }
        }
    if (changed) DB_SaveClient(client);
}

static float Track_CumXP(int level)   // total XP to be AT this level (from lvl 1)
{
    if (level <= 1) return 0.0;
    float b = g_cvXpBase.FloatValue;
    float g = g_cvXpGrowth.FloatValue;
    if (g <= 1.0) return b * float(level - 1);
    return b * (Pow(g, float(level - 1)) - 1.0) / (g - 1.0);
}
static int Track_LevelFromXP(int xp, int maxLevel)
{
    int L = 1;
    while (L < maxLevel && Track_CumXP(L + 1) <= float(xp)) L++;
    return L;
}

static bool Track_IsRealPlayer(int c)
{
    return c >= 1 && c <= MaxClients && IsClientInGame(c) && !IsFakeClient(c);
}

// Resolve a kill's weapon into scope attributes.
// Returns true if a known weapon (fills slot/group/family); airstrike out-param
// is set for binoculars kills regardless of return.
static bool Track_ResolveWeapon(const char[] wfield, const char[] activeWep,
                                bool &airstrike, char[] slot, int sl, char[] grp, int gl, char[] fam, int fl)
{
    airstrike = false;
    slot[0] = grp[0] = fam[0] = '\0';
    if (StrContains(wfield, "binoculars") == 0)
    {
        airstrike = true;
        return false;
    }

    char val[96];
    bool got = g_wepAttr.GetString(wfield, val, sizeof val);
    if (!got)
    {
        char tmp[64];
        // field minus weapon_ prefix
        if (StrContains(wfield, "weapon_") == 0) { strcopy(tmp, sizeof tmp, wfield[7]); got = g_wepAttr.GetString(tmp, val, sizeof val); }
        if (!got && activeWep[0])
        {
            if (StrContains(activeWep, "weapon_") == 0)
                strcopy(tmp, sizeof tmp, activeWep[7]);
            else
                strcopy(tmp, sizeof tmp, activeWep);
            got = g_wepAttr.GetString(tmp, val, sizeof val);
        }
    }
    if (!got) return false;

    // val = "Slot|Group|Family"
    char parts[3][48];
    ExplodeString(val, "|", parts, sizeof parts, sizeof parts[]);
    strcopy(slot, sl, parts[0]);
    strcopy(grp,  gl, parts[1]);
    strcopy(fam,  fl, parts[2]);
    return true;
}

static bool Track_ScopeMatches(const char[] scT, const char[] scV, const char[] team,
                               bool known, const char[] slot, const char[] grp, const char[] fam, bool airstrike)
{
    if (StrEqual(scT, "None"))
    {
        if (StrEqual(scV, "Airstrike")) return airstrike;
        return false;                       // Hipfire: not yet detectable
    }
    if (StrEqual(scT, "Team")) return StrEqual(team, scV);
    if (!known) return false;               // weapon scopes need a known weapon
    if (StrEqual(scT, "Group"))  return StrEqual(grp, scV);
    if (StrEqual(scT, "Family")) return StrEqual(fam, scV);
    if (StrEqual(scT, "Slot"))   return StrEqual(slot, scV);
    return false;
}

// On-screen milestone popup. Style chosen by sm_prog_notify:
//   0 = chat (safe fallback)   1 = center screen   2 = top-center HUD (colored)
// HUD/center rendering depends on the client; if 2 shows nothing in this build,
// set sm_prog_notify 1 or 0.
static void Track_Notify(int client, int r, int g, int b, const char[] msg)
{
    switch (g_cvNotify.IntValue)
    {
        case 1:
        {
            PrintCenterText(client, "%s", msg);
        }
        case 2:
        {
            SetHudTextParams(-1.0, 0.15, 4.0, r, g, b, 255, 0, 0.0, 0.3, 0.5);
            if (g_hudSync != null) ShowSyncHudText(client, g_hudSync, "%s", msg);
            else                   ShowHudText(client, -1, "%s", msg);
        }
        default:
        {
            PrintToChat(client, "\x04[Progression]\x01 %s", msg);
        }
    }
}

// Play the configured notify sound to one player (level-up / challenge complete).
// Uses the client's own "play" command: no precache needed, and it plays the file
// exactly like typing `play <path>` in console (which you can verify by hand).
static void Track_PlaySound(int client)
{
    char snd[128];
    g_cvSound.GetString(snd, sizeof snd);
    if (snd[0] == '\0' || !IsClientInGame(client) || IsFakeClient(client)) return;
    ClientCommand(client, "play %s", snd);
}

// Precache the configured sound at map start (reliable networking of the sound).
void Tracking_PrecacheSound()
{
    char snd[128];
    g_cvSound.GetString(snd, sizeof snd);
    if (snd[0] != '\0') PrecacheSound(snd);
}

static void Track_MatchChallenges(int client, const char[] stat, const char[] team,
                                  bool known, bool airstrike, const char[] slot, const char[] grp, const char[] fam)
{
    bool dbg = g_cvTrackDbg.BoolValue;
    int n = g_chId.Length;
    for (int i = 0; i < n; i++)
    {
        char cstat[20];
        g_chStat.GetString(i, cstat, sizeof cstat);
        if (!StrEqual(cstat, stat)) continue;

        char scT[12], scV[40];
        g_chScT.GetString(i, scT, sizeof scT);
        g_chScV.GetString(i, scV, sizeof scV);
        if (!Track_ScopeMatches(scT, scV, team, known, slot, grp, fam, airstrike)) continue;

        char cid[16];
        g_chId.GetString(i, cid, sizeof cid);
        int thr = g_chThr.Get(i);
        int cur = DB_GetChallengeProgress(client, cid);
        if (cur >= thr) continue;           // already complete

        int np = cur + 1;
        DB_SetChallengeProgress(client, cid, np);

        char disp[48];
        g_chDisp.GetString(i, disp, sizeof disp);
        if (dbg)
            PrintToServer("[track] %N challenge %s '%s' (%s %s) %d/%d", client, cid, disp, stat, scV, np, thr);

        if (np >= thr)
        {
            char nmsg[96];
            Format(nmsg, sizeof nmsg, "Challenge Complete!  %s unlocked", disp);
            Track_Notify(client, 120, 200, 255, nmsg);   // light blue
            Track_PlaySound(client);
            DB_SaveClient(client);
        }
    }
}

static void Track_AwardXP(int client, const char[] team, const char[] cls, int amount, const char[] reason)
{
    if (amount <= 0) return;
    int oldXp = DB_GetClassXP(client, team, cls);
    DB_AddClassXP(client, team, cls, amount);
    int newXp = oldXp + amount;

    int maxL = Catalog_ClassMaxLevel(team, cls);
    if (maxL < 1) maxL = 1;
    int oldL = DB_GetClassLevel(client, team, cls);
    int newL = Track_LevelFromXP(newXp, maxL);

    if (g_cvTrackDbg.BoolValue)
        PrintToServer("[track] %N +%d xp (%s) -> %s %s xp=%d lvl=%d", client, amount, reason, team, cls, newXp, newL);

    if (newL > oldL)
    {
        DB_SetClassLevel(client, team, cls, newL);

        char wep[MAX_DISPLAY], nmsg[128];
        if (Catalog_UnlockAtLevel(team, cls, newL, wep, sizeof wep))
            Format(nmsg, sizeof nmsg, "%s %s - Level %d - %s Unlocked", team, cls, newL, wep);
        else
            Format(nmsg, sizeof nmsg, "%s %s - Level %d", team, cls, newL);

        int r, g, b;                                  // US = blue, VC = red
        if (StrEqual(team, "US")) { r = 80;  g = 150; b = 255; }
        else                      { r = 255; g = 70;  b = 70;  }
        Track_Notify(client, r, g, b, nmsg);
        Track_PlaySound(client);

        DB_SaveClient(client);
    }
}

// ---- score-based XP polling ----
static int Track_Mgr()
{
    if (g_mgrEnt > 0 && IsValidEntity(g_mgrEnt))
    {
        char c[40];
        GetEntityClassname(g_mgrEnt, c, sizeof c);
        if (StrEqual(c, "vietnam_player_manager")) return g_mgrEnt;
    }
    g_mgrEnt = FindEntityByClassname(-1, "vietnam_player_manager");
    return g_mgrEnt;
}

public void Track_OnMatchEvent(Event e, const char[] name, bool dontBroadcast)
{
    // Match start: re-baseline everyone so the score->0 reset isn't mistaken for XP.
    for (int c = 1; c <= MaxClients; c++) g_scoreSeen[c] = false;
}

// Called from prestige: the native rank reset also zeroes the player's score,
// so drop their baseline to avoid a spurious delta on the next poll.
void Tracking_ResetScoreBaseline(int client)
{
    if (client >= 1 && client <= MaxClients) g_scoreSeen[client] = false;
}

public Action Track_PollTimer(Handle timer)
{
    if (!g_cvTrack.BoolValue) return Plugin_Continue;

    int mgr = Track_Mgr();
    if (mgr <= 0 || !HasEntProp(mgr, Prop_Send, "m_iScore")) return Plugin_Continue;

    float mul = g_cvScoreMul.FloatValue;

    for (int c = 1; c <= MaxClients; c++)
    {
        if (!Track_IsRealPlayer(c)) { g_scoreSeen[c] = false; continue; }

        int cur = GetEntProp(mgr, Prop_Send, "m_iScore", 4, c);

        // first sight -> set the baseline, don't bank
        if (!g_scoreSeen[c]) { g_scoreBase[c] = cur; g_scoreSeen[c] = true; continue; }

        int delta = cur - g_scoreBase[c];
        g_scoreBase[c] = cur;                 // always advance baseline
        if (delta <= 0) continue;             // reset (match/map) or no change

        char team[8], cls[24];
        if (!Enforce_GetIdentity(c, team, sizeof team, cls, sizeof cls)) continue;

        int amount = RoundToNearest(float(delta) * mul);
        Track_AwardXP(c, team, cls, amount, "score");
    }
    return Plugin_Continue;
}

public void Track_OnDeath(Event e, const char[] name, bool dontBroadcast)
{
    if (!g_cvTrack.BoolValue) return;

    int victim   = GetClientOfUserId(e.GetInt("userid"));
    int attacker = GetClientOfUserId(e.GetInt("attacker"));
    int assister = GetClientOfUserId(e.GetInt("assister"));
    bool headshot = e.GetBool("headshot");
    char wfield[64];
    e.GetString("weapon", wfield, sizeof wfield);

    int vteam = (victim >= 1 && victim <= MaxClients && IsClientInGame(victim)) ? GetClientTeam(victim) : -1;

    // ---- attacker: kill / headshot / multikill ----
    if (Track_IsRealPlayer(attacker) && attacker != victim && GetClientTeam(attacker) != vteam && vteam != -1)
    {
        char team[8], cls[24];
        if (Enforce_GetIdentity(attacker, team, sizeof team, cls, sizeof cls))
        {
            char active[64] = "";
            int wep = GetEntPropEnt(attacker, Prop_Send, "m_hActiveWeapon");
            if (wep > 0) GetEntityClassname(wep, active, sizeof active);

            bool airstrike;
            char slot[24], grp[32], fam[48];
            bool known = Track_ResolveWeapon(wfield, active, airstrike, slot, sizeof slot, grp, sizeof grp, fam, sizeof fam);

            float now = GetGameTime();
            bool multi = (g_lastKill[attacker] > 0.0) && (now - g_lastKill[attacker] <= g_cvWindow.FloatValue);
            g_lastKill[attacker] = now;

            // XP now comes from the game-score poller; player_death only drives challenges.
            Track_MatchChallenges(attacker, "Kills", team, known, airstrike, slot, grp, fam);
            if (headshot) Track_MatchChallenges(attacker, "Headshots",    team, known, airstrike, slot, grp, fam);
            if (multi)    Track_MatchChallenges(attacker, "Double Kills", team, known, airstrike, slot, grp, fam);
        }
    }

    // ---- assister ----
    if (Track_IsRealPlayer(assister) && assister != victim && assister != attacker && GetClientTeam(assister) != vteam && vteam != -1)
    {
        char team[8], cls[24];
        if (Enforce_GetIdentity(assister, team, sizeof team, cls, sizeof cls))
        {
            char active[64] = "";
            int wep = GetEntPropEnt(assister, Prop_Send, "m_hActiveWeapon");
            if (wep > 0) GetEntityClassname(wep, active, sizeof active);
            bool airstrike;
            char slot[24], grp[32], fam[48];
            bool known = Track_ResolveWeapon(active, active, airstrike, slot, sizeof slot, grp, sizeof grp, fam, sizeof fam);
            Track_MatchChallenges(assister, "Assists", team, known, airstrike, slot, grp, fam);
        }
    }
}
