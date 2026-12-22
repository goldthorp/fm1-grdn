/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* AMB-1 in fm1-base's host simulator (host/plat_host.c, which includes app.c and so this): AMB-1's checks for
 * "expect", its command, a reboot and the screen reader's dump.
 *
 * AMB-1's checks: playing frozen view piece pool dirty sixteenths ext pad_level bass_level chordroot chordN loopnotes
 * parN battery (fm1-base's own: store_writes clocks_out midi_out peak_db_max peak_db_min). Its commands: storev3 N
 * (the project as AMB-1 0.9 before the layer pages wrote it, format 3, the playing piece's Pad at N); battery N (the
 * battery read as N, plat.h's plat_battery: -1..4; "battery off" the simulator's own, full). */

static project_t piece_snapshot;
static int snapshot_piece;

static const int16_t *snapshot_par(const project_t *p, int i)
{
   return i == p->piece ? p->par : p->slot[i].par;
}

static uint16_t snapshot_pool(const project_t *p, int i)
{
   return i == p->piece ? p->pool : p->slot[i].pool;
}

static int snapshot_matches(int randomized)
{
   const int16_t *before = snapshot_par(&piece_snapshot, snapshot_piece);
   const int16_t *after = snapshot_par(&proj, snapshot_piece);
   int i, p;
   if (memcmp(piece_snapshot.piece_name[snapshot_piece], proj.piece_name[snapshot_piece], 16))
       return 0;
   for (p = 0; p < P_NPARAMS; p++) {
       const en_param_t *info = en_param_info(p);
       if (global_par(p))
           continue;
       if (after[p] < info->lo || after[p] > info->hi)
           return 0;
       if (randomized ? after[p] == before[p] : after[p] != before[p])
           return 0;
   }
   if (!randomized)
       return snapshot_pool(&proj, snapshot_piece) == snapshot_pool(&piece_snapshot, snapshot_piece);
   if (snapshot_pool(&proj, snapshot_piece) != EN_MODE_POOL[after[P_MODE]] ||
       proj.piece != piece_snapshot.piece || proj.par[P_TUNE] != piece_snapshot.par[P_TUNE] ||
       proj.par[P_MIDI] != piece_snapshot.par[P_MIDI])
       return 0;
   for (i = 0; i < NPIECES; i++) {
       if (i == snapshot_piece)
           continue;
       if (memcmp(snapshot_par(&proj, i), snapshot_par(&piece_snapshot, i), sizeof proj.par) ||
           snapshot_pool(&proj, i) != snapshot_pool(&piece_snapshot, i) ||
           memcmp(proj.piece_name[i], piece_snapshot.piece_name[i], 16))
           return 0;
   }
   return 1;
}

int app_expect(const char *what, int *got)
{
    int g;
    if (!strcmp(what, "snapshot_randomized"))
        g = snapshot_matches(1);
    else if (!strcmp(what, "snapshot_same"))
        g = snapshot_matches(0);
    else if (!strcmp(what, "playing"))
        g = en_playing;
    else if (!strcmp(what, "frozen"))
        g = en_frozen;
    else if (!strcmp(what, "view"))
        g = ui.view;
    else if (!strcmp(what, "touched"))
        g = ui.touched;
    else if (!strcmp(what, "touching"))
        g = plat_ms() < ui.touch_until;
    else if (!strcmp(what, "ui_mode"))
        g = ui.mode;
    else if (!strcmp(what, "overlay"))
        g = ui.overlay;
    else if (!strcmp(what, "more"))
        g = ui.more;
    else if (!strcmp(what, "more_sel"))
        g = ui.more_sel;
    else if (!strcmp(what, "name_cursor"))
        g = ui.name_cursor;
    else if (!strcmp(what, "param_sel"))
        g = ui.param_sel;
    else if (!strcmp(what, "screen_off"))
        g = ui.screen_off;
    else if (!strcmp(what, "screen_off_notice"))
        g = ui.screen_off_notice;
    else if (!strcmp(what, "panel_buttons"))
        g = (int)lit_btn;
    else if (!strcmp(what, "panel_keys"))
        g = (int)lit_keys;
    else if (!strcmp(what, "panel_dim_buttons"))
        g = (int)dim_btn;
    else if (!strcmp(what, "panel_dim_keys"))
        g = (int)dim_keys;
    else if (!strcmp(what, "lights_setting"))
        g = proj.leds;
    else if (!strcmp(what, "sleep_h"))
        g = ui.sleep_h;
    else if (!strcmp(what, "sleep_m"))
        g = ui.sleep_m;
    else if (!strcmp(what, "sleep_active"))
        g = ui.sleep_active;
    else if (!strncmp(what, "macro", 5))
        g = proj.macro[atoi(what + 5) & 3];
    else if (!strncmp(what, "piece_name_char", 15))
        g = (unsigned char)proj.piece_name[proj.piece][atoi(what + 15)];
    else if (!strcmp(what, "menu_led"))
        g = ui.mode == UI_CLASSIC || ui.overlay;
    else if (!strcmp(what, "piece"))
        g = proj.piece;
    else if (!strcmp(what, "pool"))               /* the scale, relative to the root (hex ok) */
        g = proj.pool;
    else if (!strcmp(what, "battery"))
        g = batt();
    else if (!strcmp(what, "dirty"))
        g = ui.dirty;
    else if (!strcmp(what, "garden"))
        g = 1;                                  /* the garden is the sole animation view */
    else if (!strcmp(what, "sixteenths"))
        g = (int)en_bars;
    else if (!strcmp(what, "ext"))
        g = en_ext;
    else if (!strcmp(what, "pad_level"))
        g = (int)(en_pad_level * 100.0f);
    else if (!strcmp(what, "bass_level"))
        g = (int)(en_bass_level * 100.0f);
    else if (!strcmp(what, "chordroot"))
        g = en_chord_root;
    else if (!strncmp(what, "chord", 5))          /* chordN: pad voice N's note */
        g = en_chord[atoi(what + 5) & 3];
    else if (!strcmp(what, "loopnotes")) {        /* the notes in all the loops */
        int l, i;
        g = 0;
        for (l = 0; l < EN_NLOOP; l++)
            for (i = 0; i < EN_LOOP_MAX; i++)
                g += en_loop_note[l][i] >= 0;
    } else if (!strncmp(what, "par", 3))          /* parN: parameter N (amb.h P_*) */
        g = proj.par[atoi(what + 3)];
    else
        return 0;
    *got = g;
    return 1;
}

int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b, (void)c, (void)d;
    if (!strcmp(cmd, "snapshotpiece")) {
        int i = atoi(a);
        if ((unsigned)i >= NPIECES)
            return 0;
        snapshot_piece = i;
        piece_snapshot = proj;
        return 1;
    }
    if (!strcmp(cmd, "battery")) {               /* battery N: plat_battery as N (-1..4), "battery off" its own */
        batt_host = (int8_t)(strcmp(a, "off") ? atoi(a) : -2);
        return 1;
    }
    if (!strcmp(cmd, "storev3")) {
        static project_v3_t o;
        int i, k;
        memset(&o, 0, sizeof o);
        o.magic = PROJ_MAGIC;
        o.format = 3u;
        for (k = 0; k < V3_NPARAMS; k++)
            o.par[k] = proj.par[k];
        o.par[P_PAD] = (int16_t)atoi(a);
        o.pool = proj.pool;
        o.leds = proj.leds;
        o.piece = proj.piece;
        for (i = 0; i < OLD_NPIECES; i++) {
            for (k = 0; k < V3_NPARAMS; k++)
                o.slot[i].par[k] = proj.slot[i].par[k];
            o.slot[i].pool = proj.slot[i].pool;
        }
        o.slot[proj.piece].par[P_PAD] = o.par[P_PAD];
        plat_store_save(OBJ_PROJ, &o, sizeof o);
        return 1;
    }
    if (!strcmp(cmd, "storev4")) {
        static project_v4_t old;
        memset(&old, 0, sizeof old);
        old.magic = PROJ_MAGIC;
        old.format = 4;
        memcpy(old.par, proj.par, sizeof old.par);
        old.pool = proj.pool;
        old.leds = proj.leds;
        old.piece = proj.piece;
        memcpy(old.slot, proj.slot, sizeof old.slot);
        old.par[P_PAD] = 34;
        old.slot[old.piece].par[P_PAD] = 34;
        return plat_store_save(OBJ_PROJ, &old, sizeof old) == 0;
    }
    if (!strcmp(cmd, "storev5") || !strcmp(cmd, "storelongname")) {
        static project_v5_t old;
        memset(&old, 0, sizeof old);
        old.magic = PROJ_MAGIC;
        old.format = 5;
        memcpy(old.par, proj.par, sizeof old.par);
        old.pool = proj.pool;
        old.leds = proj.leds;
        old.piece = proj.piece;
        memcpy(old.slot, proj.slot, sizeof old.slot);
        memcpy(old.macro, proj.macro, sizeof old.macro);
        memcpy(old.piece_name, proj.piece_name, sizeof old.piece_name);
        old.par[P_PAD] = 33;
        old.slot[old.piece].par[P_PAD] = 33;
        old.slot[1].par[P_PAD] = 27;
        old.macro[0] = P_TEMPO;
        memcpy(old.piece_name[old.piece], "TWELVE PLUS XYZ", 16);
        if (plat_store_save(OBJ_PROJ, &old, sizeof old) != 0)
            return 0;
        return 1;
    }
    if (!strcmp(cmd, "storev6names") || !strcmp(cmd, "storev7placeholder")) {
        static project_t old;
        int i;
        old = proj;
        if (!strcmp(cmd, "storev6names")) {
            old.format = 6;
            for (i = OLD_NPIECES; i < NPIECES; i++) {
                memset(old.piece_name[i], 0, sizeof old.piece_name[i]);
                memcpy(old.piece_name[i], "NEW1", 4);
                old.piece_name[i][3] = (char)('1' + i - OLD_NPIECES);
            }
            memcpy(old.piece_name[9], "MY NAME", 8);
            old.par[P_PAD] = old.slot[8].par[P_PAD] = 33;
        } else {
            memset(old.piece_name[8], 0, sizeof old.piece_name[8]);
            memcpy(old.piece_name[8], "NEW1", 4);
        }
        return plat_store_save(OBJ_PROJ, &old, sizeof old) == 0;
    }
    return 0;
}

void app_host_reboot(void) { memset(&proj, 0, sizeof proj); }

void app_speak_dump(void) { speak_dump(); }
