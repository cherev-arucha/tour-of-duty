/**
 * Tour of Duty - progression.sp (main plugin)
 * ------------------------------------------------------------------
 * A ranking & unlock progression system for Military Conflict: Vietnam.
 *
 * Copyright (C) 2026 cherev_arucha
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 * ------------------------------------------------------------------
 * Modules (all in this folder, included below):
 *   progression_catalog.inc    reads the catalog_*.txt data files
 *   progression_db.inc         SQLite persistence, keyed by SteamID64
 *   progression_enforce.inc    strips locked weapons at spawn
 *   progression_cosmetic.inc   blocks/reverts unearned cosmetics
 *   progression_tracking.inc   XP from score, challenge counters, levelling
 *   progression_menu.inc       the !rank menu
 *   progression_sheet.inc      the !sheet console dump
 *
 * Build:
 *   Compile this file with spcomp; the .inc files resolve automatically
 *   from the same folder. Copy the resulting progression.smx into
 *   addons/sourcemod/plugins/. The catalog_*.txt files must be present
 *   in addons/sourcemod/configs/vietnam_progression/ at load time.
 *
 * Admin commands (ROOT):
 *   sm_prog_me [player]                                - print stored progression
 *   sm_prog_setclasslevel <team> <class> <lvl> [player] - set a class level
 *   sm_prog_setchallenge <id> <progress> [player]      - set challenge progress
 *   sm_prog_wipe [player]                              - reset to defaults
 * ------------------------------------------------------------------
 */
#pragma semicolon 1
#pragma newdecls required

#include <sourcemod>
#include "progression_catalog.inc"
#include "progression_db.inc"
#include "progression_enforce.inc"
#include "progression_cosmetic.inc"
#include "progression_tracking.inc"
#include "progression_menu.inc"
#include "progression_sheet.inc"

#define AUTOSAVE_INTERVAL 120.0

public Plugin myinfo =
{
    name        = "Tour of Duty",
    author      = "cherev_arucha",
    description = "Tour of Duty - class progression, challenges and unlocks",
    version     = "1.1.0",
    url         = "https://github.com/cherev-arucha/tour-of-duty"
};

public void OnPluginStart()
{
    char err[256];
    if (!Catalog_Load(err, sizeof err))
        SetFailState("Catalog load failed: %s", err);
    if (!DB_Init(err, sizeof err))
        SetFailState("Database init failed: %s", err);

    // Late load: pick up anyone already connected.
    for (int i = 1; i <= MaxClients; i++)
        if (IsClientConnected(i) && !IsFakeClient(i) && IsClientAuthorized(i))
            DB_LoadClient(i);

    RegAdminCmd("sm_prog_me",            Cmd_Me,            ADMFLAG_GENERIC, "Print my stored progression");
    RegAdminCmd("sm_prog_setclasslevel", Cmd_SetClassLevel, ADMFLAG_ROOT,    "sm_prog_setclasslevel <team> <class> <level>");
    RegAdminCmd("sm_prog_setchallenge",  Cmd_SetChallenge,  ADMFLAG_ROOT,    "sm_prog_setchallenge <challengeId> <progress>");
    RegAdminCmd("sm_prog_wipe",          Cmd_Wipe,          ADMFLAG_ROOT,    "Reset my account progression to defaults");
    RegConsoleCmd("sm_prog_prestige",    Cmd_Prestige,                       "Prestige: relock all class levels (weapons reset), keep cosmetics");
    RegConsoleCmd("sm_rank",             Cmd_RankMenu,                       "Open the progression menu");
    RegConsoleCmd("sm_progression",      Cmd_RankMenu,                       "Open the progression menu");
    RegConsoleCmd("sm_prog_sheet",       Cmd_Sheet,                          "Print full progression sheet to console");
    RegConsoleCmd("sm_sheet",            Cmd_Sheet,                          "Print full progression sheet to console");

    CreateTimer(AUTOSAVE_INTERVAL, Timer_Autosave, _, TIMER_REPEAT | TIMER_FLAG_NO_MAPCHANGE);

    Enforce_Init();
    if (!Cosmetic_Init(err, sizeof err))
        SetFailState("Cosmetic map load failed: %s", err);
    if (!Tracking_Init(err, sizeof err))
        SetFailState("Tracking init failed: %s", err);

    // Late load: re-derive levels from stored XP for anyone already connected,
    // so a plugin reload applies the current XP curve immediately.
    for (int i = 1; i <= MaxClients; i++)
        if (IsClientInGame(i) && !IsFakeClient(i))
            Tracking_RecomputeLevels(i);

    // All convars are registered by now (enforce + cosmetic + tracking).
    // Generate/execute cfg/sourcemod/plugin_progression.cfg so settings
    // persist across restarts and can be tuned without recompiling.
    AutoExecConfig(true, "plugin_progression");
}

public void OnClientPostAdminCheck(int client)
{
    DB_LoadClient(client);
    Tracking_RecomputeLevels(client);   // apply current XP curve to existing progress
}

public void OnClientDisconnect(int client)
{
    DB_SaveClient(client);
    DB_ClearClient(client);
    Enforce_OnClientDisconnect(client);
}

public void OnMapStart()
{
    Tracking_PrecacheSound();
}

public void OnMapEnd()
{
    for (int i = 1; i <= MaxClients; i++)
        if (IsClientInGame(i) && !IsFakeClient(i))
            DB_SaveClient(i);
}

public void OnPluginEnd()
{
    for (int i = 1; i <= MaxClients; i++)
        if (IsClientInGame(i) && !IsFakeClient(i))
            DB_SaveClient(i);
    DB_Close();
    Catalog_Free();
}

public Action Timer_Autosave(Handle timer)
{
    for (int i = 1; i <= MaxClients; i++)
        if (IsClientInGame(i) && !IsFakeClient(i))
            DB_SaveClient(i);
    return Plugin_Continue;
}

// In-game caller -> themselves. Server console -> the <player> named in arg `nameArg`.
static int ResolveSubject(int client, int nameArg)
{
    if (client >= 1 && IsClientInGame(client))
        return client;
    if (GetCmdArgs() < nameArg)
        return -1;
    char name[65];
    GetCmdArg(nameArg, name, sizeof name);
    return FindTarget(client, name, true, false);   // prints its own error on miss
}

// ------------------------------------------------------------------
public Action Cmd_Me(int client, int args)
{
    int subject = ResolveSubject(client, 1);
    if (subject < 1)
    {
        ReplyToCommand(client, "From server console: sm_prog_me <player>");
        return Plugin_Handled;
    }

    char who[64];
    GetClientName(subject, who, sizeof who);
    ReplyToCommand(client, "==== progression: %s ====", who);
    ReplyToCommand(client, "  Overall: level %d, xp %d, prestige %d",
        DB_GetOverallLevel(subject), DB_GetOverallXP(subject), DB_GetPrestige(subject));

    char teams[][]   = { "US", "VC" };
    char classes[][] = { "Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper" };
    for (int t = 0; t < sizeof(teams); t++)
        for (int c = 0; c < sizeof(classes); c++)
        {
            int lvl = DB_GetClassLevel(subject, teams[t], classes[c]);
            int max = Catalog_ClassMaxLevel(teams[t], classes[c]);
            ReplyToCommand(client, "  %s %-9s : level %d / %d", teams[t], classes[c], lvl, max);
        }
    return Plugin_Handled;
}

public Action Cmd_SetClassLevel(int client, int args)
{
    if (args < 3)
    {
        ReplyToCommand(client, "Usage: sm_prog_setclasslevel <US|VC> <class> <level> %s",
            (client < 1) ? "<player>" : "");
        return Plugin_Handled;
    }
    int subject = ResolveSubject(client, 4);
    if (subject < 1)
    {
        ReplyToCommand(client, "From server console: sm_prog_setclasslevel <US|VC> <class> <level> <player>");
        return Plugin_Handled;
    }

    char team[8], cls[24], lvlStr[8];
    GetCmdArg(1, team, sizeof team);
    GetCmdArg(2, cls,  sizeof cls);
    GetCmdArg(3, lvlStr, sizeof lvlStr);

    if (DB_ClassIndex(cls) < 0)
    {
        ReplyToCommand(client, "Unknown class '%s' (Assault/Medic/Engineer/Radioman/Gunner/Sniper).", cls);
        return Plugin_Handled;
    }
    int lvl = StringToInt(lvlStr);
    int max = Catalog_ClassMaxLevel(team, cls);
    if (lvl < 1) lvl = 1;
    if (max > 0 && lvl > max) lvl = max;

    DB_SetClassLevel(subject, team, cls, lvl);
    DB_SaveClient(subject);

    char who[64];
    GetClientName(subject, who, sizeof who);
    ReplyToCommand(client, "Set %s %s to class level %d (max %d) for %s.", team, cls, lvl, max, who);
    return Plugin_Handled;
}

public Action Cmd_SetChallenge(int client, int args)
{
    if (args < 2)
    {
        ReplyToCommand(client, "Usage: sm_prog_setchallenge <challengeId> <progress> %s",
            (client < 1) ? "<player>" : "");
        return Plugin_Handled;
    }
    int subject = ResolveSubject(client, 3);
    if (subject < 1)
    {
        ReplyToCommand(client, "From server console: sm_prog_setchallenge <challengeId> <progress> <player>");
        return Plugin_Handled;
    }
    char cid[16], pStr[12];
    GetCmdArg(1, cid, sizeof cid);
    GetCmdArg(2, pStr, sizeof pStr);
    int val = StringToInt(pStr);
    DB_SetChallengeProgress(subject, cid, val);
    DB_SaveClient(subject);

    char who[64];
    GetClientName(subject, who, sizeof who);
    ReplyToCommand(client, "Set challenge %s to %d for %s.", cid, val, who);
    return Plugin_Handled;
}

public Action Cmd_Wipe(int client, int args)
{
    int subject = ResolveSubject(client, 1);
    if (subject < 1)
    {
        ReplyToCommand(client, "From server console: sm_prog_wipe <player>");
        return Plugin_Handled;
    }
    DB_WipeClient(subject);
    char who[64];
    GetClientName(subject, who, sizeof who);
    ReplyToCommand(client, "Progression reset to defaults for %s.", who);
    return Plugin_Handled;
}

// Shared prestige action: reset class tracks (ours) + native overall rank (game).
// subject must be a valid, in-game, non-fake client. Returns new prestige number.
int Prestige_Do(int subject)
{
    int p = DB_PrestigeClient(subject);
    ClientCommand(subject, "cc_user_reset_rank");   // resets game's real global rank + score
    Tracking_ResetScoreBaseline(subject);           // score zeroes; avoid a spurious delta

    char who[64];
    GetClientName(subject, who, sizeof who);
    PrintToChat(subject, "\x04[Progression]\x01 You are now \x04Prestige %d\x01! Class levels and overall rank reset - weapons relock on your next spawn. Cosmetics kept.", p);
    PrintToServer("[prestige] %s -> prestige %d (class tracks + native rank reset)", who, p);
    return p;
}

public Action Cmd_Sheet(int client, int args)
{
    if (client <= 0)
        for (int i = 1; i <= MaxClients; i++)
            if (IsClientInGame(i) && !IsFakeClient(i)) { client = i; break; }
    if (client < 1 || !IsClientInGame(client))
    {
        ReplyToCommand(client, "The progression sheet is in-game only; use !sheet in chat.");
        return Plugin_Handled;
    }
    Sheet_Print(client);
    return Plugin_Handled;
}

public Action Cmd_RankMenu(int client, int args)
{
    // Host/console commands can arrive as client 0 (listen host, or a locally
    // hosted server that reports as dedicated). Open for the local host player.
    if (client <= 0)
    {
        for (int i = 1; i <= MaxClients; i++)
            if (IsClientInGame(i) && !IsFakeClient(i)) { client = i; break; }
    }
    if (client < 1 || !IsClientInGame(client))
    {
        PrintToServer("[Progression] menu command: caller id %d, no in-game player to open for.", client);
        ReplyToCommand(client, "The progression menu is in-game only; use !rank in chat.");
        return Plugin_Handled;
    }
    Menu_Open(client);
    return Plugin_Handled;
}

public Action Cmd_Prestige(int client, int args)
{
    int subject = ResolveSubject(client, 1);
    if (subject < 1)
    {
        ReplyToCommand(client, "In-game player required. From server console: sm_prog_prestige <player>");
        return Plugin_Handled;
    }
    if (IsFakeClient(subject)) { ReplyToCommand(client, "Bots can't prestige."); return Plugin_Handled; }

    int p = Prestige_Do(subject);
    char who[64];
    GetClientName(subject, who, sizeof who);
    ReplyToCommand(client, "%s is now Prestige %d - class levels + overall rank reset, cosmetics kept.", who, p);
    return Plugin_Handled;
}
