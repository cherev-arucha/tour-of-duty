/**
 * progression_sheet.inc
 * ---------------------------------------------------------------------------
 * Tour of Duty - a progression mod for Military Conflict: Vietnam
 * Sheet_Print(client): dumps the player's entire progression to their game
 * console (~) as a compact, scrollable, monospace sheet. Chosen over a menu or
 * HTML panel because the console has no length limit, scrolls natively, and
 * aligns columns. Triggered by sm_prog_sheet / sm_sheet ( !sheet ).
 *
 * Sections: class defaults, every unlock per class, every challenge, prestige.
 * Weapons are annotated with their type, e.g. "M16A1 (Assault Rifle)".
 *
 * Depends on: Catalog_* (catalog), DB_* (db), Tracking_WeaponGroup (tracking).
 * ---------------------------------------------------------------------------
 */

static const char g_shTeams[][]   = { "US", "VC" };
static const char g_shClasses[][] = { "Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper" };
static const char g_shCatV[][]    = { "Hat",  "Camouflage", "Glasses", "Facepaint" };
static const char g_shCatL[][]    = { "HATS", "CAMO",       "GLASSES", "FACEPAINT" };

// "M16A1 (Assault Rifle)" — display name plus the type of its first weapon token.
static void Sheet_EntryLabel(CatalogEntry e, char[] out, int maxlen)
{
    char first[64];
    strcopy(first, sizeof first, e.weapons);        // weapons is ';'-joined; take the first
    int semi = FindCharInString(first, ';');
    if (semi > 0) first[semi] = '\0';

    char grp[48];
    if (first[0] != '\0' && Tracking_WeaponGroup(first, grp, sizeof grp))
        Format(out, maxlen, "%s (%s)", e.display, grp);
    else
        Format(out, maxlen, "%s", e.display);
}

void Sheet_Print(int client)
{
    if (client < 1 || !IsClientInGame(client)) return;

    char name[MAX_NAME_LENGTH];
    GetClientName(client, name, sizeof name);

    PrintToConsole(client, " ");
    PrintToConsole(client, "===== PROGRESSION  -  %s  (Prestige %d) =====", name, DB_GetPrestige(client));

    // ---- CLASS DEFAULTS ----
    PrintToConsole(client, " ");
    PrintToConsole(client, "-- CLASS DEFAULTS (Lvl 1 loadout) --");
    for (int t = 0; t < sizeof(g_shTeams); t++)
        for (int c = 0; c < sizeof(g_shClasses); c++)
        {
            char line[1024];
            Format(line, sizeof line, "%s %-9s: ", g_shTeams[t], g_shClasses[c]);
            int cnt = 0, n = Catalog_TrackSize(g_shTeams[t], g_shClasses[c]);
            CatalogEntry e;
            char lbl[160];
            for (int i = 1; i <= n; i++)
            {
                if (!Catalog_GetEntry(g_shTeams[t], g_shClasses[c], i, e)) continue;
                if (!e.isDefault) continue;
                Sheet_EntryLabel(e, lbl, sizeof lbl);
                if (cnt > 0) StrCat(line, sizeof line, ", ");
                StrCat(line, sizeof line, lbl);
                cnt++;
            }
            if (cnt == 0) StrCat(line, sizeof line, "(none)");
            PrintToConsole(client, "%s", line);
        }

    // ---- UNLOCKS ----
    PrintToConsole(client, " ");
    PrintToConsole(client, "-- UNLOCKS  ([x] = earned) --");
    for (int t = 0; t < sizeof(g_shTeams); t++)
        for (int c = 0; c < sizeof(g_shClasses); c++)
        {
            int lvl = DB_GetClassLevel(client, g_shTeams[t], g_shClasses[c]);
            int max = Catalog_ClassMaxLevel(g_shTeams[t], g_shClasses[c]);
            PrintToConsole(client, " ");
            PrintToConsole(client, "%s %s  (Lvl %d/%d):", g_shTeams[t], g_shClasses[c], lvl, max);

            char line[512];
            line[0] = '\0';
            int n = Catalog_TrackSize(g_shTeams[t], g_shClasses[c]);
            CatalogEntry e;
            char lbl[160], tok[200];
            for (int i = 1; i <= n; i++)
            {
                if (!Catalog_GetEntry(g_shTeams[t], g_shClasses[c], i, e)) continue;
                if (e.isDefault) continue;
                Sheet_EntryLabel(e, lbl, sizeof lbl);
                Format(tok, sizeof tok, "  [%s]L%d %s", (lvl >= e.level) ? "x" : " ", e.level, lbl);
                if (line[0] != '\0' && strlen(line) + strlen(tok) > 108)
                {
                    PrintToConsole(client, "%s", line);
                    line[0] = '\0';
                }
                StrCat(line, sizeof line, tok);
            }
            if (line[0] != '\0') PrintToConsole(client, "%s", line);
        }

    // ---- CHALLENGES ----
    PrintToConsole(client, " ");
    PrintToConsole(client, "-- CHALLENGES  (item | requirement | progress) --");
    int wc = Catalog_WearableCount();
    for (int k = 0; k < sizeof(g_shCatV); k++)
    {
        PrintToConsole(client, " ");
        PrintToConsole(client, "%s:", g_shCatL[k]);
        int shown = 0;
        WearableChallenge w;
        for (int i = 0; i < wc; i++)
        {
            if (!Catalog_GetWearableByIndex(i, w)) continue;
            if (w.isDefault || w.threshold <= 0)   continue;
            if (!StrEqual(w.category, g_shCatV[k])) continue;

            int prog = DB_GetChallengeProgress(client, w.challengeId);
            if (prog > w.threshold) prog = w.threshold;

            char req[64];
            if (w.scopeValue[0] != '\0') Format(req, sizeof req, "%s %s", w.stat, w.scopeValue);
            else                          Format(req, sizeof req, "%s", w.stat);

            PrintToConsole(client, "  %-30s | %-20s | %d/%d%s",
                w.display, req, prog, w.threshold, (prog >= w.threshold) ? "  DONE" : "");
            shown++;
        }
        if (shown == 0) PrintToConsole(client, "  (none)");
    }

    // ---- STATUS ----
    PrintToConsole(client, " ");
    PrintToConsole(client, "-- STATUS --");
    PrintToConsole(client, "Prestige level: %d", DB_GetPrestige(client));
    PrintToConsole(client, "===================================================");

    PrintToChat(client, "\x04[Progression]\x01 Full sheet printed to your console - open it with ~");
}
