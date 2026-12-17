/**
 * progression_menu.inc
 * ---------------------------------------------------------------------------
 * Tour of Duty - a progression mod for Military Conflict: Vietnam
 * Player-facing menu (!rank / !progression). Structure:
 *
 *   Root
 *     - My Status .............. prestige + current class level/XP
 *     - Class Progression ...... pick 1 of 12 tracks -> weapon unlocks by level
 *     - Challenges ............. pick a reward category -> challenges + progress
 *     - Prestige ............... Yes/No confirmation -> Prestige_Do()
 *
 * IMPORTANT: this is the first feature that depends on the game client actually
 * rendering SourceMod's menu panel. If the root menu doesn't appear in-game, the
 * data logic here is all reusable behind a chat-based fallback instead.
 *
 * Depends on: DB_* (db), Catalog_* (catalog), Enforce_GetIdentity (enforce),
 *             Tracking_XPForLevel (tracking), Prestige_Do (main).
 * ---------------------------------------------------------------------------
 */

// Per-client browse state (which track / which category is being viewed).
static char g_mTeam[MAXPLAYERS + 1][8];
static char g_mClass[MAXPLAYERS + 1][24];
static char g_mCat[MAXPLAYERS + 1][32];

static const char g_menuTeams[][]   = { "US", "VC" };
static const char g_menuClasses[][] = { "Assault", "Medic", "Engineer", "Radioman", "Gunner", "Sniper" };

// Reward categories shown in the Challenges section (raw catalog value -> label).
static const char g_catValue[][] = { "Hat", "Camouflage", "Glasses", "Facepaint" };
static const char g_catLabel[][] = { "Hats", "Camo",       "Glasses", "Facepaint" };

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------
void Menu_Open(int client)
{
    Menu_Root(client);
}

// ---------------------------------------------------------------------------
// Root
// ---------------------------------------------------------------------------
static void Menu_Root(int client)
{
    Menu m = new Menu(MenuH_Root);
    m.SetTitle("Progression - %N\nPrestige %d", client, DB_GetPrestige(client));
    m.AddItem("status",     "My Status");
    m.AddItem("nextunlock", "Next Unlock (all classes)");
    m.AddItem("closest",    "Closest Challenges");
    m.AddItem("classes",    "Class Progression");
    m.AddItem("challenges", "Challenges");
    m.AddItem("prestige",   "Prestige...");
    m.ExitButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

public int MenuH_Root(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Select)
    {
        char info[16];
        menu.GetItem(item, info, sizeof info);
        if      (StrEqual(info, "status"))     Menu_Status(client);
        else if (StrEqual(info, "nextunlock")) Menu_NextUnlock(client);
        else if (StrEqual(info, "closest"))    Menu_Closest(client);
        else if (StrEqual(info, "classes"))    Menu_ClassList(client);
        else if (StrEqual(info, "challenges")) Menu_CatList(client);
        else if (StrEqual(info, "prestige"))   Menu_PrestigeConfirm(client);
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// My Status
// ---------------------------------------------------------------------------
static void Menu_Status(int client)
{
    Menu m = new Menu(MenuH_ToRoot);
    m.SetTitle("My Status - %N", client);

    char line[160];
    Format(line, sizeof line, "Prestige: %d", DB_GetPrestige(client));
    m.AddItem("", line, ITEMDRAW_DISABLED);

    char team[8], cls[24];
    if (Enforce_GetIdentity(client, team, sizeof team, cls, sizeof cls))
    {
        int lvl = DB_GetClassLevel(client, team, cls);
        int max = Catalog_ClassMaxLevel(team, cls);
        int xp  = DB_GetClassXP(client, team, cls);
        if (lvl < max)
        {
            int need = Tracking_XPForLevel(lvl + 1);
            Format(line, sizeof line, "Playing: %s %s - Lvl %d/%d  (%d/%d XP)", team, cls, lvl, max, xp, need);
        }
        else
        {
            Format(line, sizeof line, "Playing: %s %s - Lvl %d/%d  (MAX)", team, cls, lvl, max);
        }
        m.AddItem("", line, ITEMDRAW_DISABLED);
    }
    else
    {
        m.AddItem("", "Playing: join a team & class to earn XP", ITEMDRAW_DISABLED);
    }

    m.AddItem("", "Overall rank: see the in-game rank display", ITEMDRAW_DISABLED);
    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

// ---------------------------------------------------------------------------
// Next Unlock (all 12 classes): next weapon + XP required to reach it
// ---------------------------------------------------------------------------
static void Menu_NextUnlock(int client)
{
    Menu m = new Menu(MenuH_ToRoot);
    m.SetTitle("Next Unlock by class:");

    char disp[144], name[MAX_DISPLAY];
    CatalogEntry e;
    for (int t = 0; t < sizeof(g_menuTeams); t++)
        for (int c = 0; c < sizeof(g_menuClasses); c++)
        {
            int lvl = DB_GetClassLevel(client, g_menuTeams[t], g_menuClasses[c]);
            int max = Catalog_ClassMaxLevel(g_menuTeams[t], g_menuClasses[c]);
            if (lvl >= max)
            {
                Format(disp, sizeof disp, "%s %s: MAX (Lvl %d)", g_menuTeams[t], g_menuClasses[c], lvl);
                m.AddItem("", disp, ITEMDRAW_DISABLED);
                continue;
            }

            // lowest entry level strictly above the player's current level
            int nextLvl = 0;
            name[0] = '\0';
            int n = Catalog_TrackSize(g_menuTeams[t], g_menuClasses[c]);
            for (int i = 1; i <= n; i++)
            {
                if (!Catalog_GetEntry(g_menuTeams[t], g_menuClasses[c], i, e)) continue;
                if (e.level <= lvl) continue;
                if (nextLvl == 0 || e.level < nextLvl) { nextLvl = e.level; strcopy(name, sizeof name, e.display); }
            }

            if (nextLvl == 0)
                Format(disp, sizeof disp, "%s %s: Lvl %d/%d (no further unlocks)", g_menuTeams[t], g_menuClasses[c], lvl, max);
            else
            {
                int need = Tracking_XPForLevel(nextLvl) - DB_GetClassXP(client, g_menuTeams[t], g_menuClasses[c]);
                if (need < 0) need = 0;
                Format(disp, sizeof disp, "%s %s L%d -> %s @L%d (%d XP)", g_menuTeams[t], g_menuClasses[c], lvl, name, nextLvl, need);
            }
            m.AddItem("", disp, ITEMDRAW_DISABLED);
        }

    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

// ---------------------------------------------------------------------------
// Closest Challenges: the 5 in-progress challenges nearest to completion
// ---------------------------------------------------------------------------
static void Menu_Closest(int client)
{
    #define MAXCH 128
    int   wIdx[MAXCH];
    float ratio[MAXCH];
    int   remain[MAXCH];
    bool  used[MAXCH];
    int   ne = 0;

    int cnt = Catalog_WearableCount();
    WearableChallenge w;
    for (int i = 0; i < cnt && ne < MAXCH; i++)
    {
        if (!Catalog_GetWearableByIndex(i, w)) continue;
        if (w.isDefault || w.threshold <= 0)   continue;
        int prog = DB_GetChallengeProgress(client, w.challengeId);
        if (prog >= w.threshold) continue;     // already earned
        wIdx[ne]   = i;
        ratio[ne]  = float(prog) / float(w.threshold);
        remain[ne] = w.threshold - prog;
        ne++;
    }

    Menu m = new Menu(MenuH_ToRoot);
    m.SetTitle("Closest Challenges (top 5):");

    int shown = 0;
    for (int pick = 0; pick < 5 && pick < ne; pick++)
    {
        int best = -1;
        for (int j = 0; j < ne; j++)
        {
            if (used[j]) continue;
            if (best < 0) { best = j; continue; }
            if (ratio[j] > ratio[best] || (ratio[j] == ratio[best] && remain[j] < remain[best])) best = j;
        }
        if (best < 0) break;
        used[best] = true;

        Catalog_GetWearableByIndex(wIdx[best], w);
        int prog = DB_GetChallengeProgress(client, w.challengeId);
        char req[80];
        if (w.scopeValue[0] != '\0') Format(req, sizeof req, "%s %s", w.stat, w.scopeValue);
        else                          Format(req, sizeof req, "%s", w.stat);
        char disp[144];
        Format(disp, sizeof disp, "%s - %s %d/%d", w.display, req, prog, w.threshold);
        m.AddItem("", disp, ITEMDRAW_DISABLED);
        shown++;
    }
    if (shown == 0)
        m.AddItem("", "(all challenges complete, or none started)", ITEMDRAW_DISABLED);

    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
    #undef MAXCH
}

// ---------------------------------------------------------------------------
// Class Progression: track picker
// ---------------------------------------------------------------------------
static void Menu_ClassList(int client)
{
    Menu m = new Menu(MenuH_ClassList);
    m.SetTitle("Class Progression\nPick a track:");

    char info[32], disp[80];
    for (int t = 0; t < sizeof(g_menuTeams); t++)
        for (int c = 0; c < sizeof(g_menuClasses); c++)
        {
            int lvl = DB_GetClassLevel(client, g_menuTeams[t], g_menuClasses[c]);
            int max = Catalog_ClassMaxLevel(g_menuTeams[t], g_menuClasses[c]);
            Format(info, sizeof info, "%s/%s", g_menuTeams[t], g_menuClasses[c]);
            Format(disp, sizeof disp, "%s %s - Lvl %d/%d", g_menuTeams[t], g_menuClasses[c], lvl, max);
            m.AddItem(info, disp);
        }

    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

public int MenuH_ClassList(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Select)
    {
        char info[32];
        menu.GetItem(item, info, sizeof info);
        int slash = FindCharInString(info, '/');
        if (slash > 0)
        {
            strcopy(g_mTeam[client], sizeof g_mTeam[], info);
            g_mTeam[client][slash] = '\0';
            strcopy(g_mClass[client], sizeof g_mClass[], info[slash + 1]);
            Menu_LevelDetail(client);
        }
    }
    else if (action == MenuAction_Cancel)
    {
        if (item == MenuCancel_ExitBack) Menu_Root(client);
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Class Progression: weapon unlocks by level for the chosen track
// ---------------------------------------------------------------------------
static void Menu_LevelDetail(int client)
{
    char team[8], cls[24];
    strcopy(team, sizeof team, g_mTeam[client]);
    strcopy(cls,  sizeof cls,  g_mClass[client]);

    int lvl = DB_GetClassLevel(client, team, cls);
    int max = Catalog_ClassMaxLevel(team, cls);

    Menu m = new Menu(MenuH_ToClassList);
    m.SetTitle("%s %s - Lvl %d/%d\nWeapons by level ([x] = available):", team, cls, lvl, max);

    int shown = 0;
    int n = Catalog_TrackSize(team, cls);
    CatalogEntry e;
    char disp[96];
    for (int i = 1; i <= n; i++)
    {
        if (!Catalog_GetEntry(team, cls, i, e)) continue;
        bool have = lvl >= e.level;
        Format(disp, sizeof disp, "%s L%d  %s", have ? "[x]" : "[ ]", e.level, e.display);
        m.AddItem("", disp, ITEMDRAW_DISABLED);
        shown++;
    }
    if (shown == 0)
        m.AddItem("", "(no weapons listed for this track)", ITEMDRAW_DISABLED);

    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

// ---------------------------------------------------------------------------
// Challenges: category picker
// ---------------------------------------------------------------------------
static void Menu_CatList(int client)
{
    Menu m = new Menu(MenuH_CatList);
    m.SetTitle("Challenges\nPick a reward type:");

    for (int k = 0; k < sizeof(g_catValue); k++)
    {
        int total = 0, done = 0;
        Menu_CountCategory(client, g_catValue[k], total, done);
        if (total == 0) continue;                  // hide empty categories
        char disp[64];
        Format(disp, sizeof disp, "%s  (%d/%d)", g_catLabel[k], done, total);
        m.AddItem(g_catValue[k], disp);
    }

    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

public int MenuH_CatList(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Select)
    {
        char info[32];
        menu.GetItem(item, info, sizeof info);
        strcopy(g_mCat[client], sizeof g_mCat[], info);
        Menu_ChalList(client);
    }
    else if (action == MenuAction_Cancel)
    {
        if (item == MenuCancel_ExitBack) Menu_Root(client);
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Challenges: list for the chosen category
// ---------------------------------------------------------------------------
static void Menu_ChalList(int client)
{
    char cat[32];
    strcopy(cat, sizeof cat, g_mCat[client]);

    // resolve a friendly label for the title
    char label[32];
    strcopy(label, sizeof label, cat);
    for (int k = 0; k < sizeof(g_catValue); k++)
        if (StrEqual(g_catValue[k], cat)) { strcopy(label, sizeof label, g_catLabel[k]); break; }

    Menu m = new Menu(MenuH_ToCatList);
    m.SetTitle("%s challenges ([x] = done):", label);

    int shown = 0;
    int cnt = Catalog_WearableCount();
    WearableChallenge w;
    char req[80], disp[144];
    for (int i = 0; i < cnt; i++)
    {
        if (!Catalog_GetWearableByIndex(i, w)) continue;
        if (w.isDefault || w.threshold <= 0)     continue;
        if (!StrEqual(w.category, cat))          continue;

        int prog = DB_GetChallengeProgress(client, w.challengeId);
        if (prog > w.threshold) prog = w.threshold;
        bool done = prog >= w.threshold;

        if (w.scopeValue[0] != '\0')
            Format(req, sizeof req, "%s %s", w.stat, w.scopeValue);
        else
            Format(req, sizeof req, "%s", w.stat);

        Format(disp, sizeof disp, "%s %s - %s %d/%d", done ? "[x]" : "[ ]", w.display, req, prog, w.threshold);
        m.AddItem("", disp, ITEMDRAW_DISABLED);
        shown++;
    }
    if (shown == 0)
        m.AddItem("", "(no challenges in this category)", ITEMDRAW_DISABLED);

    m.ExitBackButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

// Count challenges (and completed ones) in a category for the picker labels.
static void Menu_CountCategory(int client, const char[] cat, int &total, int &done)
{
    total = 0; done = 0;
    int cnt = Catalog_WearableCount();
    WearableChallenge w;
    for (int i = 0; i < cnt; i++)
    {
        if (!Catalog_GetWearableByIndex(i, w)) continue;
        if (w.isDefault || w.threshold <= 0)     continue;
        if (!StrEqual(w.category, cat))          continue;
        total++;
        if (DB_GetChallengeProgress(client, w.challengeId) >= w.threshold) done++;
    }
}

// ---------------------------------------------------------------------------
// Prestige: confirmation
// ---------------------------------------------------------------------------
static void Menu_PrestigeConfirm(int client)
{
    int p = DB_GetPrestige(client);
    Menu m = new Menu(MenuH_Prestige);
    m.SetTitle("Prestige %d -> %d ?\nResets ALL class ranks AND your in-game overall rank.\nCosmetics are kept. This cannot be undone.", p, p + 1);
    m.AddItem("yes", "YES - prestige now");
    m.AddItem("no",  "No, go back");
    m.ExitButton = true;
    m.Display(client, MENU_TIME_FOREVER);
}

public int MenuH_Prestige(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Select)
    {
        char info[8];
        menu.GetItem(item, info, sizeof info);
        if (StrEqual(info, "yes"))
        {
            if (IsClientInGame(client) && !IsFakeClient(client))
                Prestige_Do(client);
        }
        else
        {
            Menu_Root(client);
        }
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Shared "go back" handlers for info-only screens
// ---------------------------------------------------------------------------
public int MenuH_ToRoot(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Cancel)
    {
        if (item == MenuCancel_ExitBack) Menu_Root(client);
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}

public int MenuH_ToClassList(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Cancel)
    {
        if (item == MenuCancel_ExitBack) Menu_ClassList(client);
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}

public int MenuH_ToCatList(Menu menu, MenuAction action, int client, int item)
{
    if (action == MenuAction_Cancel)
    {
        if (item == MenuCancel_ExitBack) Menu_CatList(client);
    }
    else if (action == MenuAction_End)
    {
        delete menu;
    }
    return 0;
}
