/**
 * progression_enforce.inc
 * ------------------------------------------------------------------
 * Tour of Duty - a progression mod for Military Conflict: Vietnam
 * Weapon enforcement: one-shot check shortly after spawn. Any weapon in
 * the player's own class/team track whose required level exceeds their
 * current class level is removed. Runs ONCE per spawn, so battlefield /
 * corpse pickups (which happen later) are never touched.
 *
 * Correction policy: remove only (the locked weapon is destroyed; the
 * player keeps their other slots). No replacement is given.
 *
 * SAFETY: controlled by cvar sm_prog_enforce
 *     0 = off        (no scan)
 *     1 = dry-run    (log what WOULD be removed; remove nothing)  <-- default
 *     2 = enforce    (actually remove locked weapons + notify)
 *
 * The dry-run log prints the resolved team/class/level plus the raw
 * GetClientTeam() and class-index values, so the US=2/VC=3 and class-index
 * mappings can be verified against real spawns before arming.
 *
 * Wire-up (called from progression.sp):
 *   Enforce_Init();                          // in OnPluginStart
 *   Enforce_OnClientDisconnect(client);      // in OnClientDisconnect
 * Depends on: progression_catalog.inc, progression_db.inc
 * ------------------------------------------------------------------
 */
#if defined _progression_enforce_included
 #endinput
#endif
#define _progression_enforce_included

#include <sourcemod>
#include <sdktools>

#define ENFORCE_DELAY 0.5   // seconds after spawn before scanning (loadout settle)

static ConVar g_cvEnforce = null;
static ConVar g_cvSkipModes = null;           // game_mode values to skip weapon enforce in
static ConVar g_cvGameMode  = null;           // the game's own "game_mode" cvar
static int    g_class[MAXPLAYERS + 1];        // cached game class index, -1 = unknown
static bool   g_scanPending[MAXPLAYERS + 1];  // debounce: a scan timer is already queued

stock void Enforce_Init()
{
    g_cvEnforce = CreateConVar("sm_prog_enforce", "2",
        "Weapon lock enforcement: 0=off, 1=dry-run (log only), 2=enforce (remove)",
        FCVAR_NOTIFY, true, 0.0, true, 2.0);

    g_cvSkipModes = CreateConVar("sm_prog_enforce_skip_modes", "7,10",
        "Comma-separated game_mode values where weapon enforcement is skipped (7=GunGame, 10=GunGame Deathmatch)",
        FCVAR_NOTIFY);
    g_cvGameMode = FindConVar("game_mode");   // the game's own mode cvar

    for (int i = 1; i <= MaxClients; i++)
        g_class[i] = -1;

    HookEvent("player_class",   Enforce_OnPlayerClass);
    HookEvent("player_spawn",   Enforce_OnSpawn);   // standard event, fires every spawn
    HookEvent("player_spawned", Enforce_OnSpawn);   // mod event (restart); harmless if redundant
}

stock void Enforce_OnClientDisconnect(int client)
{
    g_class[client] = -1;
    g_scanPending[client] = false;
}

// Cache the player's chosen class index whenever it changes.
public void Enforce_OnPlayerClass(Event e, const char[] name, bool dontBroadcast)
{
    int client = GetClientOfUserId(e.GetInt("userid"));
    if (client > 0)
        g_class[client] = e.GetInt("playerclass");
}

// True if the current game_mode is one where weapon rosters don't apply
// (Gun Game etc.), so weapon enforcement should be skipped entirely.
static bool Enforce_ModeExempt()
{
    if (g_cvGameMode == null) g_cvGameMode = FindConVar("game_mode");
    if (g_cvGameMode == null || g_cvSkipModes == null) return false;
    int mode = g_cvGameMode.IntValue;
    char list[64], parts[16][8];
    g_cvSkipModes.GetString(list, sizeof list);
    int n = ExplodeString(list, ",", parts, sizeof parts, sizeof parts[]);
    for (int i = 0; i < n; i++)
    {
        TrimString(parts[i]);
        if (parts[i][0] != '\0' && StringToInt(parts[i]) == mode) return true;
    }
    return false;
}

public void Enforce_OnSpawn(Event e, const char[] name, bool dontBroadcast)
{
    if (g_cvEnforce == null || g_cvEnforce.IntValue == 0)
        return;
    if (Enforce_ModeExempt())   // Gun Game / GG Deathmatch: leave the mode's weapons alone
        return;
    int client = GetClientOfUserId(e.GetInt("userid"));
    if (client < 1 || !IsClientInGame(client) || IsFakeClient(client))
        return;
    if (g_scanPending[client])   // already queued by the other spawn event
        return;

    if (g_cvEnforce.IntValue == 1)
        PrintToServer("[enforce dryrun] spawn event '%s' for %N -> scan queued", name, client);

    g_scanPending[client] = true;
    // let the loadout weapons actually get created first
    CreateTimer(ENFORCE_DELAY, Enforce_Scan, GetClientUserId(client), TIMER_FLAG_NO_MAPCHANGE);
}

// team index -> catalog team string (assumption: US=2, VC=3; verified via dry-run log)
static bool Enforce_TeamStr(int client, char[] buf, int maxlen)
{
    switch (GetClientTeam(client))
    {
        case 2: { strcopy(buf, maxlen, "US"); return true; }
        case 3: { strcopy(buf, maxlen, "VC"); return true; }
    }
    return false;
}

// game class index -> catalog class string (order from vietnam_loadout.txt)
static bool Enforce_ClassStr(int client, char[] buf, int maxlen)
{
    switch (g_class[client])
    {
        case 0: strcopy(buf, maxlen, "Assault");
        case 1: strcopy(buf, maxlen, "Medic");
        case 2: strcopy(buf, maxlen, "Gunner");
        case 3: strcopy(buf, maxlen, "Sniper");
        case 4: strcopy(buf, maxlen, "Engineer");
        case 5: strcopy(buf, maxlen, "Radioman");
        default: return false;
    }
    return true;
}

// Public: resolve a client's current team + class strings (used by tracking).
// Returns false if either is unknown (e.g. class not yet chosen this life).
stock bool Enforce_GetIdentity(int client, char[] team, int tlen, char[] cls, int clen)
{
    if (client < 1 || client > MaxClients || !IsClientInGame(client))
        return false;
    return Enforce_TeamStr(client, team, tlen) && Enforce_ClassStr(client, cls, clen);
}

// Base items the game issues to every player unconditionally (not real
// loadout picks), so they must never be enforced even if the catalog lists
// them as a high-level "novelty" unlock. Extend this if others surface.
static bool Enforce_AlwaysAllowed(const char[] cn)
{
    return StrEqual(cn, "weapon_fists");
}

public Action Enforce_Scan(Handle timer, any userid)
{
    int client = GetClientOfUserId(userid);
    if (client >= 1)
        g_scanPending[client] = false;
    if (client < 1 || !IsClientInGame(client) || !IsPlayerAlive(client))
        return Plugin_Stop;

    int mode = g_cvEnforce.IntValue;
    if (mode == 0)
        return Plugin_Stop;

    char team[8], cls[24];
    bool haveTeam  = Enforce_TeamStr(client, team, sizeof team);
    bool haveClass = Enforce_ClassStr(client, cls, sizeof cls);

    if (mode == 1)  // dry-run header: shows the raw values for mapping verification
        PrintToServer("[enforce dryrun] %N: teamRaw=%d(%s) classRaw=%d(%s)",
            client, GetClientTeam(client), haveTeam ? team : "?",
            g_class[client], haveClass ? cls : "?");

    if (!haveTeam || !haveClass)
        return Plugin_Stop;   // fail-safe: never remove when we can't resolve identity

    int level = DB_GetClassLevel(client, team, cls);

    int n = GetEntPropArraySize(client, Prop_Send, "m_hMyWeapons");
    for (int i = 0; i < n; i++)
    {
        int wep = GetEntPropEnt(client, Prop_Send, "m_hMyWeapons", i);
        if (wep <= 0 || !IsValidEntity(wep))
            continue;

        char cn[64];
        GetEntityClassname(wep, cn, sizeof cn);
        for (int k = 0; cn[k] != '\0'; k++)   // normalize case to match catalog tokens
            cn[k] = CharToLower(cn[k]);

        if (Enforce_AlwaysAllowed(cn))
            continue;

        int req = Catalog_WeaponRequiredLevel(team, cls, cn);
        // req: 0 = default (allowed), -1 = not in this track (pickup/unknown -> allowed),
        //      >0 = required class level.
        if (req > 0 && req > level)
        {
            if (mode == 1)
            {
                PrintToServer("[enforce dryrun]   would REMOVE %s (needs L%d, at L%d)", cn, req, level);
            }
            else // mode == 2: enforce
            {
                RemovePlayerItem(client, wep);
                if (IsValidEntity(wep))
                    AcceptEntityInput(wep, "Kill");
                PrintToChat(client, "\x04[Progression]\x01 %s is locked - reach class level %d to use it.", cn, req);
            }
        }
    }
    return Plugin_Stop;
}
