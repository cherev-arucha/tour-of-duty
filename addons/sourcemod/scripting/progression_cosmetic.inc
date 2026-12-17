/**
 * progression_cosmetic.inc
 * ------------------------------------------------------------------
 * Tour of Duty - a progression mod for Military Conflict: Vietnam
 * Wearable (cosmetic) challenge enforcement.
 *
 * Cosmetics are challenge-gated, not level-gated. Three types are chosen
 * via client concommands we can intercept at selection:
 *     set_hat "<model> <skin> <acc>"   set_glasses "<model> <idx>"
 *     set_facepaint "<idx>"
 * Camo has no command; it's the netprop m_PlayerSkinCamo, checked at spawn.
 *
 * A selection is translated to a catalog Item_ID via catalog_cosmetic_map.txt
 * (keys: hat|TEAM|model|skin, glasses|TEAM|model|idx, facepaint|TEAM|idx,
 *  camo|TEAM|idx). The Item_ID's challenge is then checked against the
 * player's stored progress; unearned selections are blocked (commands) or
 * reverted to a default (camo).
 *
 * cvar sm_prog_enforce_cosmetic: 0=off, 1=dry-run (log only), 2=enforce.
 * Default 1.  Depends on: progression_catalog.inc, progression_db.inc
 *
 * Wire-up (progression.sp): Cosmetic_Init();  in OnPluginStart.
 * ------------------------------------------------------------------
 */
#if defined _progression_cosmetic_included
 #endinput
#endif
#define _progression_cosmetic_included

#include <sourcemod>
#include <sdktools>

#define COS_DEFAULT_CAMO 0   // team base camo (green_us/green_vc), assumed always allowed

static ConVar    g_cvCos = null;
static StringMap g_cosMap = null;   // "type|TEAM|..." -> Item_ID
static float     g_cosNextMsg[MAXPLAYERS + 1][3];  // throttle: 0=hat 1=glasses 2=facepaint

stock bool Cosmetic_Init(char[] err, int errlen)
{
    char path[PLATFORM_MAX_PATH];
    BuildPath(Path_SM, path, sizeof path, "configs/vietnam_progression/catalog_cosmetic_map.txt");
    KeyValues kv = new KeyValues("cosmetic_map");
    if (!kv.ImportFromFile(path))
    {
        FormatEx(err, errlen, "Failed to load %s", path);
        delete kv;
        return false;
    }

    g_cosMap = new StringMap();
    kv.Rewind();
    if (kv.GotoFirstSubKey(false))   // false: iterate value keys (this file is flat key/value)
    {
        do
        {
            char key[128], item[64];
            kv.GetSectionName(key, sizeof key);
            kv.GetString(NULL_STRING, item, sizeof item);
            if (key[0] && item[0])
                g_cosMap.SetString(key, item);
        }
        while (kv.GotoNextKey(false));
    }
    delete kv;

    g_cvCos = CreateConVar("sm_prog_enforce_cosmetic", "2",
        "Cosmetic lock enforcement: 0=off, 1=dry-run (log only), 2=enforce",
        FCVAR_NOTIFY, true, 0.0, true, 2.0);

    AddCommandListener(Cosmetic_OnCmd, "set_hat");
    AddCommandListener(Cosmetic_OnCmd, "set_glasses");
    AddCommandListener(Cosmetic_OnCmd, "set_facepaint");
    HookEvent("player_spawn", Cosmetic_OnSpawn);
    return true;
}

static bool Cosmetic_TeamStr(int client, char[] buf, int maxlen)
{
    switch (GetClientTeam(client))
    {
        case 2: { strcopy(buf, maxlen, "US"); return true; }
        case 3: { strcopy(buf, maxlen, "VC"); return true; }
    }
    return false;
}

static void BaseNameLower(const char[] path, char[] out, int maxlen)
{
    int slash = -1;
    for (int i = 0; path[i] != '\0'; i++)
        if (path[i] == '\\' || path[i] == '/') slash = i;
    strcopy(out, maxlen, path[slash + 1]);
    for (int i = 0; out[i] != '\0'; i++)
        out[i] = CharToLower(out[i]);
}

// Returns true if the item is LOCKED for this client (fills challenge info for the message).
static bool Cosmetic_IsLocked(int client, const char[] item, WearableChallenge w)
{
    if (!Catalog_GetWearableByItem(item, w))
        return false;                 // not in challenge catalog -> not gated
    if (w.isDefault)
        return false;
    return DB_GetChallengeProgress(client, w.challengeId) < w.threshold;
}

public Action Cosmetic_OnCmd(int client, const char[] command, int argc)
{
    if (g_cvCos == null || g_cvCos.IntValue == 0)
        return Plugin_Continue;
    if (client < 1 || !IsClientInGame(client))
        return Plugin_Continue;

    char team[8];
    if (!Cosmetic_TeamStr(client, team, sizeof team))
        return Plugin_Continue;

    char key[128];
    int slot;
    if (StrEqual(command, "set_facepaint"))
    {
        char idx[8];
        GetCmdArg(1, idx, sizeof idx);
        FormatEx(key, sizeof key, "facepaint|%s|%s", team, idx);
        slot = 2;
    }
    else if (StrEqual(command, "set_glasses"))
    {
        char model[128], base[64], idx[8];
        GetCmdArg(1, model, sizeof model);
        GetCmdArg(2, idx, sizeof idx);
        BaseNameLower(model, base, sizeof base);
        FormatEx(key, sizeof key, "glasses|%s|%s|%s", team, base, idx);
        slot = 1;
    }
    else // set_hat
    {
        char model[128], base[64], skin[8];
        GetCmdArg(1, model, sizeof model);
        GetCmdArg(2, skin, sizeof skin);
        BaseNameLower(model, base, sizeof base);
        FormatEx(key, sizeof key, "hat|%s|%s|%s", team, base, skin);
        slot = 0;
    }

    char item[64];
    if (!g_cosMap.GetString(key, item, sizeof item))
        return Plugin_Continue;       // unknown selection -> allow (fail-safe)

    WearableChallenge w;
    if (!Cosmetic_IsLocked(client, item, w))
        return Plugin_Continue;

    if (g_cvCos.IntValue == 1)
    {
        PrintToServer("[cosmetic dryrun] %N: would BLOCK '%s' (%s) key=%s challenge=%s (need %s %d, have %d)",
            client, item, w.display, key, w.challengeId, w.stat, w.threshold,
            DB_GetChallengeProgress(client, w.challengeId));
        return Plugin_Continue;
    }

    char scope[48];
    if (w.scopeType[0] != '\0' && !StrEqual(w.scopeType, "None"))
        strcopy(scope, sizeof scope, w.scopeValue);
    else
        scope[0] = '\0';

    float now = GetGameTime();
    if (now >= g_cosNextMsg[client][slot])
    {
        PrintToChat(client, "\x04[Progression]\x01 %s is locked - %s %d %s to unlock.",
            w.display, w.stat, w.threshold, scope);
        g_cosNextMsg[client][slot] = now + 5.0;   // at most one notice per slot / 5s
    }
    return Plugin_Handled;            // block the selection (every time, silently after first)
}

// Camo: no command; read the netprop at spawn and revert if locked.
public void Cosmetic_OnSpawn(Event e, const char[] name, bool dontBroadcast)
{
    if (g_cvCos == null || g_cvCos.IntValue == 0)
        return;
    int client = GetClientOfUserId(e.GetInt("userid"));
    if (client < 1 || IsFakeClient(client))
        return;
    g_cosNextMsg[client][0] = 0.0;
    g_cosNextMsg[client][1] = 0.0;
    g_cosNextMsg[client][2] = 0.0;
    CreateTimer(0.5, Cosmetic_CamoTimer, GetClientUserId(client), TIMER_FLAG_NO_MAPCHANGE);
}

public Action Cosmetic_CamoTimer(Handle timer, any userid)
{
    int client = GetClientOfUserId(userid);
    if (client < 1 || !IsClientInGame(client) || !IsPlayerAlive(client))
        return Plugin_Stop;
    if (!HasEntProp(client, Prop_Send, "m_PlayerSkinCamo"))
        return Plugin_Stop;

    char team[8];
    if (!Cosmetic_TeamStr(client, team, sizeof team))
        return Plugin_Stop;

    int camo = GetEntProp(client, Prop_Send, "m_PlayerSkinCamo");
    char key[64], item[64];
    FormatEx(key, sizeof key, "camo|%s|%d", team, camo);
    if (!g_cosMap.GetString(key, item, sizeof item))
        return Plugin_Stop;

    WearableChallenge w;
    if (!Cosmetic_IsLocked(client, item, w))
        return Plugin_Stop;

    if (g_cvCos.IntValue == 1)
    {
        PrintToServer("[cosmetic dryrun] %N: would REVERT camo '%s' (%s) idx=%d challenge=%s (need %s %d, have %d)",
            client, item, w.display, camo, w.challengeId, w.stat, w.threshold,
            DB_GetChallengeProgress(client, w.challengeId));
        return Plugin_Stop;
    }

    SetEntProp(client, Prop_Send, "m_PlayerSkinCamo", COS_DEFAULT_CAMO);
    PrintToChat(client, "\x04[Progression]\x01 camo %s is locked - reverted to default.", w.display);
    return Plugin_Stop;
}
