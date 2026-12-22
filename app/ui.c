/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* AMB-1 UI: the panel and the screen. Part of the unity build (after gfx.c and project.c); the host
 * simulator includes it too.
 *
 *   keys           the scale: each key adds or removes its note from the pool (the root stays)
 *   PLAY           the garden grows / rests        ARP   the next chord, now
 *   REC            FREEZE: the chord holds, the reverb rings on    OCT- / OCT+   the bells' octave
 *   ENV            the pad's colour: Rhodes / Voices (lit: Voices), kept with the piece
 *   SELECT tempo   ALGORITHM mode (loads a pool)   PRESETS the piece (Root is on the Setup page)
 *   HOME ENV ARP LFO SEQ FX GLO   the pages
 *   SEL            Default: controls overlay; GLO + SEL: switch UI mode
 *   KNOB 1-4       the page's four values
 *   SAVE           saves (it also saves by itself a few seconds after a change, while resting);
 *                  held 1.5 s: the piece back to its recipe */
#include "fastmath.h"

/* the pages, one a layer (a button each); SELECT steps through them in this order */
enum { V_GARDEN, V_PAD, V_BELLS, V_BASS, V_PULSE, V_SPACE, V_SETUP, NVIEWS };
enum { UI_CLASSIC, UI_DEFAULT };
static const char *const VIEW_NAME[NVIEWS] = {"Main", "Pad", "Bells", "Bass", "Pulse", "Space", "Setup"};
static const uint8_t VIEW_BTN[NVIEWS] = {B_HOME, B_ENV, B_ARP, B_LFO, B_SEQ, B_FX, B_GLO};
/* the four knobs of each page: a parameter, or one of these; and what the knob is called there */
enum { K_LEDS = 100, K_CPU, K_NONE };
static const uint8_t VIEW_KNOB[NVIEWS][4] = {
    {P_TEMPO, P_EVOLVE, P_MOTION, P_DRIFT},
    {P_PAD, P_SWELL, P_BRIGHT, P_PADTONE},
    {P_BELLS, P_DENSITY, P_BTONE, P_BOCT},
    {P_BASS, P_BASSOCT, P_GLIDE, P_FIFTH},
    {P_PULSE, P_HITS, P_SWING, P_HATS},
    {P_ECHO, P_ETIME, P_REVERB, P_SIZE},
    {P_ROOT, P_TUNE, P_MIDI, K_LEDS},
};
static const uint8_t ART_KNOB[4] = {P_PAD, P_BELLS, P_BASS, P_PULSE};
static const char *const ART_KNOB_LABEL[4] = {"Pad", "Bells", "Bass", "Pulse"};
static const char *const KNOB_LABEL[NVIEWS][4] = {
    {"Tempo", "Evolve", "Motion", "Drift"},
    {"Level", "Swell", "Bright", "Colour"},
    {"Level", "Density", "Tone", "Octave"},
    {"Level", "Octave", "Glide", "Fifth"},
    {"Level", "Hits", "Swing", "Hats"},
    {"Echo", "Echo time", "Reverb", "Size"},
    {"Root", "Tune", "MIDI out", "Lights"},
};

enum {
    MORE_NONE, MORE_LIST, MORE_GUIDE_LIST, MORE_GUIDE_DETAIL, MORE_SLEEP, MORE_MACRO_LIST,
    MORE_MACRO_PARAM, MORE_PIECES, MORE_PIECE_ACTION, MORE_PIECE_NAME
};
static const char *const MORE_LABEL[5] = {"Guide", "Sleep Timer", "Lights Out", "Macros", "Pieces"};
static const char *const GUIDE_TEXT[NVIEWS][10] = {
    {"Tempo 30-120. Hold HOME + SELECT", "to change tempo.",
     "Evolve: how restless the garden.", "Motion: tide and wandering.",
     "Drift: chord time 20 s-5 min.", "EDIT moves the chord now.", 0},
    {"Level: pad volume.", "Swell: voice breath length.",
     "Bright: filter and Rhodes brightness.", "With Voices, it moves oo to eh.",
     "Colour: Rhodes or Voices.", 0},
    {"Level: bells volume.", "Density: notes in each loop.",
     "Tone: round to metallic clang.", "Octave: up to two either way.",
     "OCT- / OCT+ do the same.", 0},
    {"Level: bass volume.", "Octave: down, home or up.",
     "Glide: quick step to over a second.", "Fifth: how often it leans on the fifth.", 0},
    {"Level: pulse volume.", "Hits: number of beats.",
     "Swing: straight to heavy lilt.", "Hats: dark/long to bright/crisp.", 0},
    {"Echo: short tape echo.", "Echo time: 160 ms to about 5.6 s.",
     "Reverb: plate amount.", "Size: the plate's room.", 0},
    {"Root: the scale's tonic.", "Tune: cents from concert pitch.",
     "MIDI out: output on or off.", "Lights: keys and button glow.", 0},
};
static const uint8_t GUIDE_N[NVIEWS] = {6, 5, 5, 4, 4, 4, 4};
static const char NAME_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
#define GUIDE_LINE_MAX 38

#define K_BG RGB(8, 20, 28)
#define K_LINE RGB(68, 96, 91)
#define K_DIM RGB(205, 210, 189)
#define K_TEXT RGB(246, 239, 205)
#define K_ACC RGB(246, 202, 111)
#define K_PAD RGB(116, 171, 90)
#define K_PAD_T RGB(69, 112, 62)
#define K_LOW RGB(246, 143, 125)

static struct {
    uint8_t view;
    uint32_t btn, keys, btn_used;
    uint32_t enc_t[NE];
    uint8_t enc_run[NE];               /* detents in the current quick run, per knob (accel) */
    uint32_t down_t[NB];               /* when each button went down */
    uint32_t turn_t;                   /* the last knob turn */
    uint8_t help;                      /* a button's card is up: the button + 1 */
    uint8_t mode;                       /* UI_CLASSIC or UI_DEFAULT */
    uint8_t overlay;                    /* Default mode's controls are open */
    uint8_t reset_done;                /* SAVE held: the piece went back to its recipe this hold */
    uint32_t pixel_started;            /* starts the independent sunrise/sunset cycle */
    uint8_t dirty;                     /* the project changed since the last save */
    uint32_t act_t, saved_t;
    char msg[2][24];
    uint32_t msg_until;
    int8_t touched;                    /* the knob turned last (0..3), shown bright for a moment */
    uint32_t touch_until;
    uint32_t frame;
    uint8_t more, more_sel, guide_view, guide_scroll, guide_hold, guide_overlay;
    uint8_t macro_sel, param_sel, piece_sel, piece_action, name_cursor;
    uint8_t sleep_h, sleep_m, sleep_active, screen_off, screen_off_notice;
    uint32_t sleep_until;
    char name_edit[16];
} ui;

static void say(const char *a, const char *b);

static int save_current(void)
{
    if (project_save() != 0)
        return -1;
    ui.dirty = 0;
    return 0;
}

/* the screen reader (announce.c; speak() below): a message went to it this frame, so speak() leaves what it
 * changed be; and the transport as last said (PLAY says its own: the engine takes it a block later) */
static uint8_t sp_said;
static struct {
    uint8_t playing;
    uint32_t play_t;                   /* when PLAY (or the start) set it: the engine catches up within ms */
} sp_tp;
static void sp_piece(void);
static void msg_text(const char *a, const char *b, char *t)   /* the message as a reader gets it: "a b" */
{
    uint32_t i, k = 0;
    for (i = 0; i < 23u && a && a[i]; i++)
        t[k++] = a[i];
    if (b && b[0])
        t[k++] = ' ';
    for (i = 0; i < 23u && b && b[i]; i++)
        t[k++] = b[i];
    while (k && t[k - 1] == '.')               /* "UPDATE MODE IN 3..": the dots are for the eye */
        k--;
    t[k] = 0;
}
/* a message for a moment in the header; flags: how a screen reader gets it (0: the caller tells it) */
static void say_as(const char *a, const char *b, uint32_t flags)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1300u;
    if (flags && ann_on()) {
        msg_text(a, b, t);
        ann_say(t, 0, flags);
        sp_said = 1;
    }
}
static void say(const char *a, const char *b) { say_as(a, b, ANN_NOW); }
/* something did not happen: a screen reader says it whole (what follows does not cut it off) */
static void warn(const char *a, const char *b) { say_as(a, b, ANN_NOW | ANN_KEEP); }
void ui_say(const char *a, const char *b) { say(a, b); }

static void itoa_u(uint32_t v, char *b)
{
    char t[12];
    int n = 0;
    do {
        t[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void mark_dirty(void) { ui.dirty = 1; }
int ui_dirty(void) { return ui.dirty != 0; }

static int art_knob(int i)
{
    return i >= 0 && i < 4 && proj.macro[i] < P_NPARAMS ? proj.macro[i] : ART_KNOB[i];
}

static void piece_title(const char *s, char *b)
{
    int word = 1;
    while (*s) {
        char c = *s++;
        if (c == ' ') {
            *b++ = ' ';
            word = 1;
        } else if (c >= 'A' && c <= 'Z') {
            *b++ = (char)(word ? c : c + ('a' - 'A'));
            word = 0;
        } else {
            *b++ = c;
            word = 0;
        }
    }
    *b = 0;
}

static int name_char_index(char c)
{
    int i;
    for (i = 0; NAME_CHARS[i]; i++)
        if (NAME_CHARS[i] == c)
            return i;
    return 0;
}

static int macro_param_available(int p, int current)
{
    int i;
    if (p < 0 || p >= P_NPARAMS)
        return 0;
    for (i = 0; i < 4; i++)
        if (i != current && proj.macro[i] == p)
            return 0;
    return 1;
}

static int macro_param_step(int p, int dir, int current)
{
    int i;
    for (i = 0; i < P_NPARAMS; i++) {
        p = (p + dir + P_NPARAMS) % P_NPARAMS;
        if (macro_param_available(p, current))
            return p;
    }
    return p;
}

static int pool_count(uint32_t p)
{
    int n = 0, i;
    for (i = 0; i < 12; i++)
        n += (int)(p >> i & 1u);
    return n;
}
static uint32_t pool_abs(void)                 /* the pool as absolute pitch classes */
{
    uint32_t p = proj.pool, r = (uint32_t)proj.par[P_ROOT];
    return ((p << r) | (p >> (12u - r))) & 0xFFFu;
}
static const char *mode_name(void)
{
    return proj.pool == EN_MODE_POOL[proj.par[P_MODE]] ? EN_MODE_NAME[proj.par[P_MODE]] : "Custom";
}

/* ------------------------------------------------------------ values --- */
static int knob_get(int k)
{
    if (k < P_NPARAMS)
        return proj.par[k];
    if (k == K_LEDS)
        return proj.leds;
    if (k == K_CPU)
        return (int)plat_cpu_pct();
    return 0;
}
static void knob_range(int k, int *lo, int *hi)
{
    if (k < P_NPARAMS) {
        *lo = en_param_info(k)->lo;
        *hi = en_param_info(k)->hi;
    } else {
        *lo = 0;
        *hi = k == K_LEDS ? 2 : k == K_CPU ? 100 : 0;
    }
}
static const char *knob_name(int k)
{
    if (k < P_NPARAMS)
        return en_param_info(k)->name;
    return k == K_LEDS ? "Lights" : k == K_CPU ? "CPU" : "";
}
static void knob_text(int k, char *b)
{
    int v = knob_get(k);
    if (k < P_NPARAMS) {
        en_param_text(k, v, b);
    } else if (k == K_LEDS) {                    /* On: the keys, and the unlit buttons glow; Keys: no glow */
        const char *n = v == 2 ? "KEYS" : v ? "On" : "Off";
        while ((*b++ = *n++))
            ;
    } else if (k == K_CPU) {
        itoa_u((uint32_t)v, b);
        while (*b)
            b++;
        *b++ = '%';
        *b = 0;
    } else {
        b[0] = 0;
    }
}

static void knob_set(int k, int v)
{
    int lo, hi;
    if (k == K_CPU || k == K_NONE)
        return;
    knob_range(k, &lo, &hi);
    v = v < lo ? lo : v > hi ? hi : v;
    if (v == knob_get(k))
        return;
    if (k < P_NPARAMS) {
        proj.par[k] = (int16_t)v;
        en_set(k, v);
    } else if (k == K_LEDS) {
        proj.leds = (uint8_t)v;
    }
    mark_dirty();
}

/* knob acceleration by speed (X0X's): a few clicks are one step each however quick, so small
 * corrections stay exact; a longer quick turn speeds up to 8 a detent, so half a turn sweeps 0-100.
 * Small ranges never accelerate. */
static uint8_t accel_off;              /* the host simulator's "spin": exact steps */
static int32_t accel(int role, int32_t s, int range)
{
    uint32_t now = plat_ms(), dt = now - ui.enc_t[role], a = (uint32_t)(s < 0 ? -s : s), m;
    ui.enc_t[role] = now;
    if (!a)
        return s;
    if (a > 1)
        dt /= a;                                      /* per detent */
    ui.enc_run[role] = (uint8_t)(dt < 60u ? (ui.enc_run[role] + a > 255u ? 255u : ui.enc_run[role] + a) : a);
    if (range <= 24 || accel_off || ui.enc_run[role] < 4u)
        return s;
    m = dt < 12u ? 8u : dt < 25u ? 5u : dt < 45u ? 3u : 1u;
    if (range < 100 && m > 3u)
        m = 3u;
    return s * (int32_t)m;
}

static void turn(int role, int k, int32_t e)
{
    int lo, hi;
    if (!e || k == K_NONE || k == K_CPU)
        return;
    knob_range(k, &lo, &hi);
    knob_set(k, knob_get(k) + accel(role, e, hi - lo));
}

/* ------------------------------------------------------------- the pool --- */
static void toggle_note(int pc)                 /* a key: its note in or out of the scale */
{
    int rel = (pc - proj.par[P_ROOT] + 12) % 12;
    uint32_t p = proj.pool ^ (1u << rel);
    if (rel == 0) {
        warn("THE ROOT STAYS", "(SETUP)");
        return;
    }
    if (pool_count(p) < 3) {
        warn("3 NOTES", "AT LEAST");
        return;
    }
    proj.pool = (uint16_t)p;
    en_pool(p);
    say(p >> rel & 1u ? "ADDED" : "REMOVED", EN_NOTE_NAME[pc]);
    mark_dirty();
}

static void set_mode(int m)
{
    m = (m % EN_NMODES + EN_NMODES) % EN_NMODES;
    proj.par[P_MODE] = (int16_t)m;
    proj.pool = EN_MODE_POOL[m];
    en_set(P_MODE, m);
    en_pool(proj.pool);
    say("MODE", EN_MODE_NAME[m]);
    mark_dirty();
}

static void set_piece(int i)                    /* the piece playing kept as it is; piece i as it was left */
{
    project_piece(i);
    project_apply();
    en_seed(plat_ms());
    en_regrow();
    say_as("PIECE", piece_name(proj.piece), 0);
    sp_piece();                                  /* a screen reader: the piece with its key and tempo */
    mark_dirty();
}

/* ------------------------------------------------------------ buttons --- */
static void set_view(int v)
{
    ui.view = (uint8_t)v;
    ui.touched = -1;
}

static void toggle_ui_mode(void)
{
    ui.mode = ui.mode == UI_DEFAULT ? UI_CLASSIC : UI_DEFAULT;
    ui.overlay = 0;
    ui.more = 0;
    ui.guide_hold = 0;
    ui.help = 0;
    say(ui.mode == UI_DEFAULT ? "DEFAULT" : "CLASSIC", "MODE");
}

static void more_back(void)
{
    switch (ui.more) {
    case MORE_GUIDE_DETAIL:
        ui.more = MORE_GUIDE_LIST;
        break;
    case MORE_MACRO_PARAM:
        ui.more = MORE_MACRO_LIST;
        break;
    case MORE_PIECE_ACTION:
        ui.more = MORE_PIECES;
        break;
    case MORE_PIECES:
        ui.more_sel = 4;
        ui.more = MORE_LIST;
        break;
    case MORE_PIECE_NAME:
        ui.more = MORE_PIECE_ACTION;
        break;
    case MORE_LIST:
        ui.more = MORE_NONE;
        ui.overlay = 1;
        break;
    default:
        ui.more = MORE_LIST;
        break;
    }
}

static void more_name_begin(void)
{
    const char *n = piece_name(ui.piece_sel);
    int i;
    for (i = 0; i < PIECE_NAME_MAX && n[i]; i++)
        ui.name_edit[i] = n[i];
    while (i < PIECE_NAME_MAX)
        ui.name_edit[i++] = ' ';
    while (i < 16)
        ui.name_edit[i++] = 0;
    ui.name_cursor = 0;
    ui.more = MORE_PIECE_NAME;
}

static void more_select(void)
{
    switch (ui.more) {
    case MORE_LIST:
        if (ui.more_sel == 0)
            ui.more = MORE_GUIDE_LIST;
        else if (ui.more_sel == 1)
            ui.more = MORE_SLEEP;
        else if (ui.more_sel == 2) {
            ui.screen_off = 1;
            ui.screen_off_notice = 0;
            ui.more = MORE_NONE;
            ui.overlay = 0;
        } else if (ui.more_sel == 3) {
            ui.macro_sel = 0;
            ui.more_sel = 0;
            ui.more = MORE_MACRO_LIST;
        } else {
            ui.piece_sel = proj.piece;
            ui.more_sel = proj.piece;
            ui.more = MORE_PIECES;
        }
        break;
    case MORE_GUIDE_LIST:
        ui.guide_view = ui.more_sel;
        ui.guide_scroll = 0;
        ui.more = MORE_GUIDE_DETAIL;
        break;
    case MORE_GUIDE_DETAIL:
        ui.more = MORE_GUIDE_LIST;
        break;
    case MORE_SLEEP:
        if (ui.sleep_h || ui.sleep_m) {
            ui.sleep_until = plat_ms() + (uint32_t)ui.sleep_h * 3600000u +
                (uint32_t)ui.sleep_m * 60000u;
            ui.sleep_active = 1;
            ui.more = MORE_NONE;
            ui.overlay = 0;
            say("SLEEP TIMER", "STARTED");
        } else
            warn("SET A TIME", "FIRST");
        break;
    case MORE_MACRO_LIST:
        ui.macro_sel = ui.more_sel;
        ui.param_sel = (uint8_t)proj.macro[ui.macro_sel];
        ui.more = MORE_MACRO_PARAM;
        break;
    case MORE_MACRO_PARAM:
        if (macro_param_available(ui.param_sel, ui.macro_sel)) {
            proj.macro[ui.macro_sel] = (uint8_t)ui.param_sel;
            mark_dirty();
            ui.more = MORE_MACRO_LIST;
            say("MACRO", en_param_info(ui.param_sel)->name);
        }
        break;
    case MORE_PIECES:
        ui.piece_sel = ui.more_sel;
        ui.piece_action = 0;
        ui.more = MORE_PIECE_ACTION;
        break;
    case MORE_PIECE_ACTION:
        if (ui.piece_action == 0)
            more_name_begin();
        else {
            if (ui.piece_action == 1)
                project_piece_randomize(ui.piece_sel);
            else
                project_piece_reset_slot(ui.piece_sel);
            if (ui.piece_sel == proj.piece) {
                project_apply();
                en_regrow();
            }
            mark_dirty();
            say(ui.piece_action == 1 ? "RANDOMIZED" : "RESET", piece_name(ui.piece_sel));
        }
        break;
    case MORE_PIECE_NAME:
        {
            int i, end = PIECE_NAME_MAX;
            while (end > 0 && ui.name_edit[end - 1] == ' ')
                end--;
            if (!end) {
                warn("NAME REQUIRED", 0);
                break;
            }
            for (i = 0; i < end; i++)
                proj.piece_name[ui.piece_sel][i] = ui.name_edit[i];
            while (i < (int)sizeof proj.piece_name[ui.piece_sel])
                proj.piece_name[ui.piece_sel][i++] = 0;
            mark_dirty();
            ui.more = MORE_PIECE_ACTION;
            say("PIECE NAME", piece_name(ui.piece_sel));
        }
        break;
    default:
        break;
    }
}

static void button(int b)
{
    int v;
    if (ui.more) {
        if (b == B_GLO) {
            ui.more = MORE_NONE;
            ui.guide_hold = 0;
            ui.mode = UI_DEFAULT;
            ui.overlay = 0;
            say("MENU", "CLOSED");
            return;
        }
        if (ui.guide_hold && (b == B_HOME || b == B_SEL || b == B_EDIT))
            return;
        if (b == B_EDIT || b == B_HOME) {
            more_back();
            return;
        }
        if (b == B_SEL) {
            more_select();
            return;
        }
        if (b == B_SAVE) {
            if (save_current() == 0)
                say("SAVED", 0);
            else
                warn("NOT SAVED", "FLASH ERROR");
            return;
        }
        return;
    }
    for (v = 0; v < NVIEWS; v++)                 /* a page's button: its page */
        if (VIEW_BTN[v] == b) {
            if (ui.mode == UI_DEFAULT && ui.overlay && v == ui.view) {
                ui.overlay = 0;
                say("MENU", "CLOSED");
                return;
            }
            set_view(v);
            if (ui.mode == UI_DEFAULT)
                ui.overlay = 1;
            return;
        }
    switch (b) {
    case B_EDIT:
        if (ui.mode == UI_DEFAULT && ui.overlay) {
            ui.more = MORE_LIST;
            ui.more_sel = 0;
            ui.overlay = 0;
            return;
        }
        en_next();
        say("NEXT CHORD", en_playing ? "ON THE BAR" : 0);
        break;
    case B_PLAY:
        sp_tp.playing = !en_playing;
        sp_tp.play_t = plat_ms();
        if (en_playing) {
            en_play(0);
            say("RESTING", 0);
        } else {
            en_seed(plat_ms());
            en_play(1);
            say("GROWING", 0);
        }
        break;
    case B_REC:
        say("FREEZE", en_frozen ? "OFF" : "ON");
        en_freeze(!en_frozen);                   /* the engine takes it at its next block */
        break;
    case B_OCTDN: case B_OCTUP:
        knob_set(P_BOCT, proj.par[P_BOCT] + (b == B_OCTUP ? 1 : -1));
        {
            char t[8];
            en_param_text(P_BOCT, proj.par[P_BOCT], t);
            say("BELL OCTAVE", t);
        }
        break;
    case B_SAVE:
        if (save_current() == 0) {
            say("SAVED", 0);
        } else {
            warn("NOT SAVED", "FLASH ERROR");
        }
        break;
    case B_SEL:
        if (ui.mode == UI_DEFAULT) {
            ui.overlay = !ui.overlay;
            say(ui.overlay ? "CONTROLS" : "MENU", ui.overlay ? "OPEN" : "CLOSED");
        }
        break;
    default: break;
    }
}

/* MIDI in (USB and the TRS jack): channel 1 notes add or remove their note from the scale; clock and
 * start / stop drive the grid */
static void midi_in(void)
{
    uint32_t pkt;
    while (plat_midi_in(&pkt, 0)) {
        uint32_t st = (pkt >> 8) & 0xFFu, n = (pkt >> 16) & 0x7Fu, v = pkt >> 24;
        if (st == 0xF8u || st == 0xFAu || st == 0xFBu || st == 0xFCu)
            en_clock(st == 0xF8u ? EN_CLK_TICK : st == 0xFAu ? EN_CLK_START : st == 0xFBu ? EN_CLK_CONTINUE : EN_CLK_STOP);
        else if (st == 0x90u && v)
            toggle_note((int)(n % 12u));
    }
}

/* HELP CARDS (X0X's): hold one button alone for HELP_HOLD and a card says what it does. A key, a
 * turn or another button puts it away; letting go after its card does nothing else. PLAY acts on
 * its press. */
#define HELP_HOLD 900u
#define RESET_HOLD 1500u
static void help_tick(uint32_t btn, uint32_t keys)
{
    uint32_t now = plat_ms();
    int i;
    if (ui.help) {
        uint32_t m = 1u << (ui.help - 1);
        if (btn != m || keys || (int32_t)(ui.turn_t - ui.down_t[ui.help - 1]) > 0)
            ui.help = 0;
        return;
    }
    if (!btn || (btn & (btn - 1u)) || keys)
        return;
    for (i = 0; i < NB; i++)
        if (btn == 1u << i && i != B_PLAY && !(ui.btn_used & btn) && now - ui.down_t[i] >= HELP_HOLD &&
            (int32_t)(ui.turn_t - ui.down_t[i]) <= 0) {
            if (i == B_EDIT && !ui.more) {
                ui.guide_view = ui.view;
                ui.guide_scroll = 0;
                ui.more = MORE_GUIDE_DETAIL;
                ui.guide_hold = 1;
                ui.guide_overlay = ui.overlay;
                ui.overlay = 0;
                ui.btn_used |= btn;
                return;
            }
            ui.help = (uint8_t)(i + 1);
            ui.btn_used |= btn;                  /* its release now does nothing */
        }
}

static int guide_line_at(int wanted, char *out)
{
    int source;
    for (source = 0; source < GUIDE_N[ui.guide_view]; source++) {
        const char *s = GUIDE_TEXT[ui.guide_view][source];
        int start = 0, len = 0;
        while (s[len])
            len++;
        while (start < len) {
            int end = start + GUIDE_LINE_MAX;
            if (end > len)
                end = len;
            else {
                while (end > start && s[end] != ' ')
                    end--;
                if (end == start)
                    end = start + GUIDE_LINE_MAX;
            }
            while (end > start && s[end - 1] == ' ')
                end--;
            if (!wanted) {
                int k = 0, i;
                for (i = start; i < end; i++)
                    out[k++] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
                out[k] = 0;
                return 1;
            }
            wanted--;
            start = end;
            while (start < len && s[start] == ' ')
                start++;
        }
    }
    return 0;
}

static int guide_line_count(void)
{
    char line[48];
    int n = 0;
    while (guide_line_at(n, line))
        n++;
    return n;
}

static void more_scroll(int32_t e)
{
    int n = 0, v, steps = e > 0 ? (int)e : -(int)e, j;
    if (!steps)
        return;
    switch (ui.more) {
    case MORE_LIST: n = 5; break;
    case MORE_GUIDE_LIST: n = NVIEWS; break;
    case MORE_GUIDE_DETAIL:
        v = (int)ui.guide_scroll + (e > 0 ? steps : -steps);
        if (v < 0)
            v = 0;
        if (v >= guide_line_count())
            v = guide_line_count() - 1;
        ui.guide_scroll = (uint8_t)v;
        return;
    case MORE_MACRO_LIST: n = 4; break;
    case MORE_MACRO_PARAM:
        for (j = 0; j < steps; j++)
            ui.param_sel = (uint8_t)macro_param_step(ui.param_sel, e > 0 ? 1 : -1, ui.macro_sel);
        return;
    case MORE_PIECES: n = NPIECES; break;
    case MORE_PIECE_ACTION:
        v = (int)ui.piece_action + (e > 0 ? steps : -steps);
        v %= 3;
        ui.piece_action = (uint8_t)(v < 0 ? v + 3 : v);
        return;
    case MORE_PIECE_NAME:
        v = (int)ui.name_cursor + (e > 0 ? steps : -steps);
        v %= PIECE_NAME_MAX;
        ui.name_cursor = (uint8_t)(v < 0 ? v + PIECE_NAME_MAX : v);
        return;
    default: return;
    }
    v = (int)ui.more_sel + (e > 0 ? steps : -steps);
    ui.more_sel = (uint8_t)((v + n) % n);
}

static void more_name_char(int knob, int32_t e)
{
    int n = (int)(sizeof NAME_CHARS - 1), d = knob == 0 ? 1 : knob == 1 ? 3 : knob == 2 ? 10 : 20;
    int idx = name_char_index(ui.name_edit[ui.name_cursor]);
    idx = (idx + (int)e * d) % n;
    if (idx < 0)
        idx += n;
    ui.name_edit[ui.name_cursor] = NAME_CHARS[idx];
}

static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), ch, i;
    int32_t e;
    if (ui.screen_off) {
        uint32_t changed = btn ^ ui.btn, key_changed = keys ^ ui.keys;
        ui.btn = btn;
        ui.keys = keys;
        if ((changed & btn & (1u << B_SEL))) {
            ui.screen_off = 0;
            ui.screen_off_notice = 0;
            ui.btn_used |= 1u << B_SEL;
        } else if ((changed & btn) || (key_changed & keys))
            ui.screen_off_notice = 1;
        for (i = 0; i < NE; i++)
            if (plat_enc((int)i) != 0)
                ui.screen_off_notice = 1;
        midi_in();
        ui.act_t = plat_ms();
        return;
    }
    ch = btn ^ ui.btn;
    ui.btn = btn;
    if (ui.guide_hold && !(btn & (1u << B_EDIT))) {
        ui.guide_hold = 0;
        ui.more = MORE_NONE;
        ui.overlay = ui.guide_overlay;
    }
    for (i = 0; i < NB; i++) {
        uint32_t m = 1u << i;
        if (!(ch & m))
            continue;
        if (btn & m) {
            ui.btn_used &= ~m;
            ui.down_t[i] = plat_ms();
            if (i == B_SEL && (btn & (1u << B_GLO))) {
                toggle_ui_mode();
                ui.btn_used |= m | (1u << B_GLO);
                continue;
            }
            if (i == B_SAVE)
                ui.reset_done = 0;
            if (i == B_PLAY)                   /* transport on the press */
                button((int)i);
        } else if (!(ui.btn_used & m) && i != B_PLAY) {
            button((int)i);
        }
    }
    ch = keys ^ ui.keys;
    ui.keys = keys;
    for (i = 0; i < NKEYS; i++)
        if ((ch & keys) >> i & 1u)
            toggle_note((int)((5u + i) % 12u));  /* key 0 is F3 */
    if (btn || keys || ch)
        ui.act_t = plat_ms();
    midi_in();
    if ((e = plat_enc(EN_SELECT)) != 0) {        /* SELECT: pages, or HOME + tempo */
        if (ui.more) {
            more_scroll(e);
            ui.turn_t = plat_ms();
        } else
        if (btn >> B_HOME & 1u) {
            turn(EN_SELECT, P_TEMPO, e);
            ui.btn_used |= 1u << B_HOME;
            if (ui.view == V_GARDEN) {           /* Tempo is the Garden's first knob */
                ui.touched = 0;
                ui.touch_until = plat_ms() + 1200u;
            } else {
                char t[8];
                itoa_u((uint32_t)proj.par[P_TEMPO], t);
                say("TEMPO", t);
            }
        } else if (ui.mode == UI_DEFAULT && !ui.overlay) {
            set_view(e > 0 ? V_GARDEN : V_SETUP);
            ui.overlay = 1;
        } else if (ui.mode == UI_DEFAULT && ui.overlay) {
            int v = (int)ui.view + (e > 0 ? 1 : -1);
            if (v < 0 || v >= NVIEWS) {
                ui.overlay = 0;
            } else
                set_view(v);
        } else if (ui.mode == UI_CLASSIC || ui.overlay) {
            int v = ((int)ui.view + (e > 0 ? 1 : -1) + NVIEWS) % NVIEWS;
            set_view(v);
        }
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        set_mode(proj.par[P_MODE] + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        set_piece(proj.piece + (e > 0 ? 1 : -1));
        ui.turn_t = plat_ms();
    }
    if ((btn >> B_SAVE & 1u) && !ui.reset_done &&
        plat_ms() - ui.down_t[B_SAVE] > RESET_HOLD) {
        ui.reset_done = 1;                     /* held: the piece back to its recipe (not saved) */
        ui.btn_used |= 1u << B_SAVE;
        ui.help = 0;
        project_piece_reset();
        project_apply();
        en_regrow();
        say("RESET", piece_name(proj.piece));
        mark_dirty();
    }
    for (i = 0; i < 4; i++)
        if ((e = plat_enc(EN_K1 + (int)i)) != 0) {
            int k;
            if (ui.more == MORE_SLEEP && i < 2) {
                if (i == 0)
                    ui.sleep_h = (uint8_t)((ui.sleep_h + e + 24) % 24);
                else
                    ui.sleep_m = (uint8_t)((ui.sleep_m + e + 60) % 60);
                ui.touched = (int8_t)i;
                ui.touch_until = plat_ms() + 1200u;
            } else if (ui.more == MORE_PIECE_NAME) {
                more_name_char((int)i, e);
            } else if (ui.more) {
                continue;
            } else {
                k = ui.mode == UI_DEFAULT && !ui.overlay ? art_knob((int)i) : VIEW_KNOB[ui.view][i];
                turn(EN_K1 + (int)i, k, e);
            }
            ui.touched = (int8_t)i;
            ui.touch_until = plat_ms() + 1200u;
            ui.act_t = ui.turn_t = plat_ms();
        }
    help_tick(btn, keys);
}

/* ------------------------------------------------------------- screen --- */
#define SCREEN_H 240
#define SCENE_SLICE_H 120
#define KNB_Y 184
#define KNB_H (SCREEN_H - KNB_Y)

static uint32_t hash(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

/* a rectangle with rounded corners (radius r, up to 6) */
static void cv_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c)
{
    static const uint8_t IN[7][6] = {{0}, {1}, {1, 0}, {2, 1, 0}, {2, 1, 0, 0}, {3, 2, 1, 0, 0}, {4, 2, 1, 1, 0, 0}};
    int32_t j;
    if (r > 6)
        r = 6;
    if (r > h / 2)
        r = h / 2;
    cv_rect(x, y + r, w, h - 2 * r, c);
    for (j = 0; j < r; j++) {
        int32_t d = IN[r][j];
        cv_rect(x + d, y + j, w - 2 * d, 1, c);
        cv_rect(x + d, y + h - 1 - j, w - 2 * d, 1, c);
    }
}

/* a filled circle of radius r (0..6) centred on (cx, cy): HW[r][d] is the half width d rows from the middle */
static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    static const uint8_t HW[7][7] = {{0}, {1, 0}, {2, 1, 0}, {3, 2, 2, 0}, {4, 4, 3, 2, 0}, {5, 5, 4, 4, 3, 0},
                                     {6, 6, 5, 5, 4, 3, 0}};
    int32_t j;
    if (r <= 0) {
        cv_rect(cx, cy, 1, 1, c);
        return;
    }
    if (r > 6)
        r = 6;
    for (j = -r + 1; j < r; j++) {
        int32_t w = HW[r][j < 0 ? -j : j];
        cv_rect(cx - w, cy + j, 2 * w + 1, 1, c);
    }
}

static int pixel_text_scale(const felucca_font_t *f)
{
    return f == &FONT_B ? 4 : 2;
}

static int32_t pixel_text_length(const char *s)
{
    int32_t n = 0;
    while (s[n])
        n++;
    return n;
}

static int32_t pixel_text_w(const felucca_font_t *f, const char *s)
{
    return pixel_text_length(s) * 6 * pixel_text_scale(f) / 2;
}

static int32_t pixel_text_w_at_scale(const char *s, int scale)
{
    return pixel_text_length(s) * 6 * scale / 2;
}

static uint8_t pixel_glyph_row(char c, int row)
{
    static const uint8_t GLYPH[36][7] = {
        {14, 17, 17, 31, 17, 17, 17}, {30, 17, 17, 30, 17, 17, 30}, {14, 17, 16, 16, 16, 17, 14},
        {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 31}, {31, 16, 16, 30, 16, 16, 16},
        {14, 17, 16, 23, 17, 17, 15}, {17, 17, 17, 31, 17, 17, 17}, {14, 4, 4, 4, 4, 4, 14},
        {7, 2, 2, 2, 18, 18, 12}, {17, 18, 20, 24, 20, 18, 17}, {16, 16, 16, 16, 16, 16, 31},
        {17, 27, 21, 21, 17, 17, 17}, {17, 25, 25, 21, 19, 19, 17}, {14, 17, 17, 17, 17, 17, 14},
        {30, 17, 17, 30, 16, 16, 16}, {14, 17, 17, 17, 21, 18, 13}, {30, 17, 17, 30, 20, 18, 17},
        {15, 16, 16, 14, 1, 1, 30}, {31, 4, 4, 4, 4, 4, 4}, {17, 17, 17, 17, 17, 17, 14},
        {17, 17, 17, 17, 17, 10, 4}, {17, 17, 17, 21, 21, 21, 10}, {17, 17, 10, 4, 10, 17, 17},
        {17, 17, 10, 4, 4, 4, 4}, {31, 1, 2, 4, 8, 16, 31},
        {14, 17, 19, 21, 25, 17, 14}, {4, 12, 4, 4, 4, 4, 14}, {14, 17, 1, 2, 4, 8, 31},
        {30, 1, 1, 14, 1, 1, 30}, {2, 6, 10, 18, 31, 2, 2}, {31, 16, 16, 30, 1, 1, 30},
        {14, 16, 16, 30, 17, 17, 14}, {31, 1, 2, 4, 8, 8, 8}, {14, 17, 17, 14, 17, 17, 14},
        {14, 17, 17, 15, 1, 1, 14},
    };
    static const uint8_t lower[][8] = {
        {'a', 0, 0, 14, 1, 15, 17, 15}, {'b', 16, 16, 30, 17, 17, 17, 30},
        {'d', 1, 1, 15, 17, 17, 17, 15}, {'i', 4, 0, 12, 4, 4, 4, 14},
        {'j', 2, 0, 6, 2, 2, 18, 12}, {'m', 0, 0, 26, 21, 21, 21, 21},
        {'o', 0, 0, 14, 17, 17, 17, 14}, {'r', 0, 0, 22, 25, 16, 16, 16},
        {'s', 0, 0, 15, 16, 14, 1, 30}, {'u', 0, 0, 17, 17, 17, 19, 13},
    };
    int i;
    if (row < 0 || row >= 7)
        return 0;
    if (c >= 'a' && c <= 'z') {
        for (i = 0; i < (int)(sizeof lower / sizeof lower[0]); i++)
            if (lower[i][0] == (uint8_t)c)
                return lower[i][row + 1];
        c = (char)(c - 'a' + 'A');
    }
    if (c >= 'A' && c <= 'Z')
        return GLYPH[c - 'A'][row];
    if (c >= '0' && c <= '9')
        return GLYPH[c - '0' + 26][row];
    switch (c) {
    case '#': { static const uint8_t g[7] = {10, 31, 10, 10, 31, 10, 0}; return g[row]; }
    case '+': { static const uint8_t g[7] = {0, 4, 4, 31, 4, 4, 0}; return g[row]; }
    case '-': { static const uint8_t g[7] = {0, 0, 0, 31, 0, 0, 0}; return g[row]; }
    case '.': { static const uint8_t g[7] = {0, 0, 0, 0, 0, 12, 12}; return g[row]; }
    case ':': { static const uint8_t g[7] = {0, 12, 12, 0, 12, 12, 0}; return g[row]; }
    case '/': { static const uint8_t g[7] = {1, 2, 2, 4, 8, 8, 16}; return g[row]; }
    case '%': { static const uint8_t g[7] = {17, 2, 4, 8, 16, 17, 0}; return g[row]; }
    case '?': { static const uint8_t g[7] = {14, 17, 1, 2, 4, 0, 4}; return g[row]; }
    case '!': { static const uint8_t g[7] = {4, 4, 4, 4, 4, 0, 4}; return g[row]; }
    case ' ': return 0;
    default: { static const uint8_t g[7] = {14, 17, 1, 2, 4, 0, 4}; return g[row]; }
    }
}

static uint16_t text_color_on_art(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t light)
{
    uint32_t total = 0, count = 0;
    int32_t row, col, py = y + cv_oy;
    for (row = 0; row < h; row++)
        for (col = 0; col < w; col++) {
            int32_t px = x + col, sy = py + row;
            uint16_t p;
            uint32_t r, g, b;
            if ((uint32_t)px >= cv_w || sy < cv_y0 || sy >= cv_y1)
                continue;
            p = swap16(cv_px[(uint32_t)sy * cv_w + (uint32_t)px]);
            r = ((p >> 11) & 31u) * 255u / 31u;
            g = ((p >> 5) & 63u) * 255u / 63u;
            b = (p & 31u) * 255u / 31u;
            total += 299u * r + 587u * g + 114u * b;
            count++;
        }
    return count && total / count >= 118000u ? RGB(72, 80, 74) : light;
}

static int32_t pixel_text_at_scale(int32_t x, int32_t y, const char *s, uint16_t c, int scale)
{
    int i, row, col;
    for (i = 0; s[i]; i++)
        for (row = 0; row < 7; row++) {
            uint8_t bits = pixel_glyph_row(s[i], row);
            for (col = 0; col < 5; col++)
                if (bits & (uint8_t)(16u >> col)) {
                    int32_t x0 = x + (i * 6 + col) * scale / 2;
                    int32_t y0 = y + row * scale / 2;
                    cv_rect(x0, y0, (i * 6 + col + 1) * scale / 2 - (i * 6 + col) * scale / 2,
                            (row + 1) * scale / 2 - row * scale / 2, c);
                }
        }
    return x + pixel_text_w_at_scale(s, scale);
}

static int32_t text_over_art_at_scale(int32_t x, int32_t y, const char *s, uint16_t light, int scale)
{
    uint16_t c = text_color_on_art(x, y, pixel_text_w_at_scale(s, scale), 7 * scale / 2, light);
    return pixel_text_at_scale(x, y, s, c, scale);
}

static int32_t text_over_art(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t light)
{
    return text_over_art_at_scale(x, y, s, light, pixel_text_scale(f));
}

static int32_t status_text_over_art(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t light)
{
    uint16_t c = text_color_on_art(x, y, text_w(f, s), f->h, light);
    return cv_text(x, y, f, s, c);
}

static void text_center_over_art(int32_t cx, int32_t y, const felucca_font_t *f, const char *s, uint16_t light)
{
    text_over_art(cx - pixel_text_w(f, s) / 2, y, f, s, light);
}

static const char FROG_SPRITE[6][22][25] = {
    {
        "........................", "........................", "........................", "........................",
        "..........DDDD..........", ".........DWDDWD.........", ".........DWDDWD.........", ".........DaaaaD.........",
        ".........DaaaaD.........", "..........DaaD..........", "..........DDaD..........", "............DaD.........",
        "............DaD.........", ".............DD.........", ".............DD.........", "............DD..........",
        "........................", "........................", "........................", "........................", "........................", "........................",
    },
    {
        "........................", "........................", "........................", "..........DDDD..........",
        ".........DbbbbD.........", "........DbbbbbbD........", "........DWDbbDWD........", ".......DbWDbbDWbD.......",
        "........DbbbbbbD........", "........DbbbbbbD........", ".........DbbbbD.........", "..........DbbD..........",
        "..........DDbD..........", "............DbD.........", "............DbD.........", ".............DD.........",
        ".............DD.........", "............DD..........", "...........DD...........", "............D...........", "........................", "........................",
    },
    {
        "........................", "........................", "........................", "..........DDDD..........",
        ".........DccccD.........", "........DccccccD........", ".......DcWDccDWcD.......", ".......DcWDccDWcD.......",
        ".......DccccccccD.......", ".......DccccccccD.......", ".....DDccccccccccDD.....", "....DccccccccccccccD....",
        "....DDccDDDDcccDccDD....", "......DD....DcD.DD......", "............DcD.........", ".............DD.........",
        ".............DD.........", "............DD..........", "...........DD...........", "............D...........", "........................", "........................",
    },
    {
        "........................", "........................", "........................", "..........DDDD..........",
        "........DDddddDD........", ".......DddddddddD.......", ".....DDddWDddDWddDD.....", "....DddddWDddDWddddD....",
        ".....DDddddddddddDD.....", ".......DddddddddD.......", ".....DDddddddddddDD.....", "...DDddddddddddddddDD...", "...DDdddDDddddDDdddDD...",
        ".....DDD..DDdD..DDD.....", "............DdD.........", "............DdD.........", ".............DD.........", ".............DD.........",
        "............DD..........", "........................", "........................", "........................",
    },
    {
        "........................", "........................", "........................", "........................", "........................",
        "......DDD......DDD......", ".....DWWeD....DeWWD.....", ".....DWDeDDDDDDeDWD.....", "....DeeeeeeeeeeeeeeD....",
        "....DeeeeeeeeeeeeeeD....", "....DeeggggggggggeeD....", ".....DeeeeeeeeeeeeD.....", "....DeeyyyyyyyyyyeeD....",
        "...DgDeyyyyyyyyyyeDgD...", "..DgeeDyyyyyyyyyyDeegD..", "..DeeeDyyyyyyyyyyDeeeD..", "..DeDeDDDDDDDDDDDDeDeD..",
        "..........gggg..........", "...........gg...........", "...........gg...........", "...........gg...........", "........................",
    },
    {
        "........................", "........................", "........................", "....DDDD........DDDD....",
        "...DffffD......DffffD...", "..DfWWWWfD....DfWWWWfD..", "..DfWWDDfD....DfDDWWfD..", "..DfWWDDfDDDDDDfDDWWfD..",
        ".DffffffffffffffffffffD.", "DfffffffffgffgfffffffffD", "DffffffffffffffffffffffD", "DfpppffffffffffffffpppfD",
        "DffffggggggggggggggffffD", ".DffffffffffffffffffffD.", ".DffffyyyyyyyyyyyyffffD.", "DggDfyyyyyyyyyyyyyyfDggD",
        "DgffDyyyyyyyyyyyyyyDffgD", "DffffDyyyyyyyyyyyyDffffD", "DffffDyyyyyyyyyyyyDffffD", "DfDfDfDDDDDDDDDDDDfDfDfD",
        "........................", "........................",
    },
};

static const char FLOWER_SELECTED_SPRITE[13][14] = {
    "......s......", "....sspss....", "....sppps....", ".ssspppppsss.", ".sppppypppps.",
    "sppppyyypppps", ".sppyyyyypps.", "..sppyyypps..", "..spppyppps..", "..sppppppps..",
    "..spppsppps..", "...sss.sss...", ".............",
};

static const char FLOWER_UNSELECTED_SPRITE[13][14] = {
    ".............", ".............", ".....sss.....", ".....sps.....", "..ssspppsss..",
    "..sppyyypps..", "..sppyyypps..", "...spyyyps...", "...sppppps...", "...sppspps...",
    "....ss.ss....", ".............", ".............",
};

static uint16_t frog_color(char pixel)
{
    switch (pixel) {
    case 'D': return RGB(11, 26, 16);
    case 'W': return RGB(255, 255, 255);
    case 'a': return RGB(111, 127, 74);
    case 'b': return RGB(111, 138, 70);
    case 'c': return RGB(107, 154, 69);
    case 'd': return RGB(105, 170, 70);
    case 'e': return RGB(106, 184, 74);
    case 'f': return RGB(108, 191, 75);
    case 'g': return RGB(47, 122, 58);
    case 'p': return RGB(240, 138, 154);
    case 'y': return RGB(217, 234, 160);
    default: return 0;
    }
}

static void draw_frog(int32_t cx, int32_t cy, int level)
{
    const char (*sprite)[25] = FROG_SPRITE[level < 0 ? 0 : level > 5 ? 5 : level];
    int32_t row, col;
    for (row = 0; row < 22; row++) {
        col = 0;
        while (col < 24) {
            char pixel = sprite[row][col];
            int32_t start = col, x0, x1, y0, y1;
            uint16_t color;
            if (pixel == '.') {
                col++;
                continue;
            }
            color = frog_color(pixel);
            while (col < 24 && sprite[row][col] == pixel)
                col++;
            x0 = cx - 15 + start * 30 / 24;
            x1 = cx - 15 + col * 30 / 24;
            y0 = cy - 14 + row * 27 / 22;
            y1 = cy - 14 + (row + 1) * 27 / 22;
            cv_rect(x0, y0, x1 - x0, y1 - y0, color);
        }
    }
}

static void draw_motion_frog(int32_t cx, int32_t cy, int airborne, int eyes_closed)
{
    const char (*sprite)[25] = FROG_SPRITE[4];
    int32_t row, col, leg_y = airborne ? cy + 3 : cy + 5;
    for (row = 0; row < 22; row++) {
        if (row >= 17 && row <= 20)
            continue;
        for (col = 0; col < 24; col++)
            if (sprite[row][col] != '.')
                cv_rect(cx - 12 + col, cy - 11 + row, 1, 1, frog_color(sprite[row][col]));
    }
    cv_rect(cx - 11, leg_y, 5, 3, RGB(11, 26, 16));
    cv_rect(cx - 10, leg_y, 3, 2, RGB(106, 184, 74));
    cv_rect(cx - 12, leg_y + 2, 7, 2, RGB(11, 26, 16));
    cv_rect(cx - 11, leg_y + 2, 5, 1, RGB(106, 184, 74));
    cv_rect(cx + 6, leg_y, 5, 3, RGB(11, 26, 16));
    cv_rect(cx + 7, leg_y, 3, 2, RGB(106, 184, 74));
    cv_rect(cx + 5, leg_y + 2, 7, 2, RGB(11, 26, 16));
    cv_rect(cx + 6, leg_y + 2, 5, 1, RGB(106, 184, 74));
    if (eyes_closed) {
        cv_rect(cx - 7, cy - 5, 4, 1, RGB(11, 26, 16));
        cv_rect(cx + 3, cy - 5, 4, 1, RGB(11, 26, 16));
    }
}

static void draw_flower(int32_t cx, int32_t cy, int selected, int size)
{
    static const uint16_t SELECTED[3] = {RGB(61, 16, 48), RGB(255, 111, 174), RGB(255, 216, 77)};
    static const uint16_t UNSELECTED[3] = {RGB(44, 48, 60), RGB(101, 107, 124), RGB(140, 146, 163)};
    const char (*sprite)[14] = selected ? FLOWER_SELECTED_SPRITE : FLOWER_UNSELECTED_SPRITE;
    int32_t width = size, start_x = cx - width / 2, start_y = cy - size / 2, row, col;
    for (row = 0; row < 13; row++)
        for (col = 0; col < 13; col++) {
            char pixel = sprite[row][col];
            int32_t x0, x1, y0, y1, color_index;
            if (pixel == '.')
                continue;
            color_index = pixel == 's' ? 0 : pixel == 'p' ? 1 : 2;
            x0 = start_x + col * size / 13;
            x1 = start_x + (col + 1) * size / 13;
            y0 = start_y + row * size / 13;
            y1 = start_y + (row + 1) * size / 13;
            if (x1 > x0 && y1 > y0)
                cv_rect(x0, y0, x1 - x0, y1 - y0, selected ? SELECTED[color_index] : UNSELECTED[color_index]);
        }
}

static void caps(char *d, const char *s, int n)  /* s in capitals, at most n - 1 characters */
{
    int i;
    for (i = 0; i < n - 1 && s[i]; i++)
        d[i] = (char)(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    d[i] = 0;
}

static uint16_t mix(uint16_t a, uint16_t b, int t)   /* t 0..16: a -> b */
{
    int r, g, bl;
    if (t <= 0)
        return a;
    if (t >= 16)
        return b;
    r = ((a >> 11) * (16 - t) + (b >> 11) * t) / 16;
    g = (((a >> 5) & 63) * (16 - t) + ((b >> 5) & 63) * t) / 16;
    bl = ((a & 31) * (16 - t) + (b & 31) * t) / 16;
    return (uint16_t)(r << 11 | g << 5 | bl);
}
/* the battery (plat_battery): 0 (low) .. 3 bars, 4 a USB host powers the FM-1, -1 not read yet. The
 * simulator's "battery N" (host.c) stands in for it */
#ifdef PLAT_HOST
static int8_t batt_host = -2;                  /* -2: plat_battery's */
static int batt(void) { return batt_host > -2 ? batt_host : plat_battery(); }
#else
#define batt() plat_battery()
#endif
#define BATT_W 20                              /* the body 18 wide and its nub */
/* lying down at the header's right, its middle on the beat light's: three bars, rust at one or none; a
 * bolt instead on USB power; nothing until it is read */
static void draw_batt(int32_t x, int b)
{
    static const int8_t BOLT[7][2] = {{10, 2}, {9, 2}, {8, 2}, {7, 5}, {9, 2}, {8, 2}, {7, 2}};
    uint16_t c = b <= 1 ? K_LOW : K_DIM;
    int i;
    cv_round(x, 9, 18, 10, 2, c);
    cv_rect(x + 1, 10, 16, 8, K_BG);
    cv_rect(x + 18, 12, 2, 4, c);
    if (b == 4) {
        for (i = 0; i < 7; i++)
            cv_rect(x + BOLT[i][0], 10 + i, BOLT[i][1], 1, K_TEXT);
        return;
    }
    for (i = 0; i < b && i < 3; i++)
        cv_rect(x + 2 + i * 5, 11, 4, 6, b <= 1 ? K_LOW : K_PAD);
}
static const char *batt_words(int b)
{
    static const char *const W[5] = {"Battery low", "Battery one third", "Battery two thirds", "Battery full",
                                     "On USB power"};
    return b >= 0 && b <= 4 ? W[b] : 0;
}

/* the header: the piece in a tag, its root and mode; on the right, the battery, the tempo with a slow
 * beat light (a play triangle while resting) and a dot while there is something unsaved. Messages take
 * its place for a moment. */
static void draw_header(void)
{
    char t[24];
    int msg = plat_ms() < ui.msg_until;
    if (msg) {
        int32_t x = status_text_over_art(10, 6, &FONT_B, ui.msg[0], K_TEXT);
        status_text_over_art(x + 8, 6, &FONT_B, ui.msg[1], K_ACC);
    } else {
        int32_t x = 232, w;
        if (batt() >= 0) {
            x -= BATT_W;
            draw_batt(x, batt());
            x -= 6;
        }
        if (ui.dirty) {                           /* unsaved */
            cv_round(x - 5, 12, 5, 5, 2, K_DIM);
            x -= 11;
        }
        if (en_ext) {
            t[0] = 'E';
            t[1] = 'X';
            t[2] = 'T';
            t[3] = 0;
        } else {
            itoa_u((uint32_t)proj.par[P_TEMPO], t);
        }
        x -= text_w(&FONT_S, t);
        status_text_over_art(x, 6, &FONT_S, t, en_playing ? K_TEXT : K_DIM);
        x -= 16;
        if (en_playing) {                         /* a slow beat light */
            int on = ((en_bars / 4u) & 1u) == 0u;
            cv_round(x, 9, 10, 10, 5, on ? K_PAD : K_PAD_T);
        } else {
            int32_t j;                            /* resting: a play triangle */
            for (j = 0; j < 5; j++)
                cv_rect(x + 2 + j, 9 + j, 1, 11 - 2 * j, K_DIM);
        }
        piece_title(piece_name(proj.piece), t);
        w = status_text_over_art(6, 6, &FONT_B, t, K_TEXT) + 4;
        if (w + text_w(&FONT_XS, EN_NOTE_NAME[proj.par[P_ROOT]]) + 4 <= x) {
            w = status_text_over_art(w, 8, &FONT_XS, EN_NOTE_NAME[proj.par[P_ROOT]], K_TEXT);
            if (w + 3 + text_w(&FONT_XS, mode_name()) + 4 <= x)
                status_text_over_art(w + 3, 8, &FONT_XS, mode_name(), K_DIM);
        }
    }
}

static const char *chord_now(char *nm)          /* the chord's name, as the garden shows it ("Em7") */
{
    int pcs[EN_NPAD + 1], k;
    pcs[0] = en_chord_root;
    for (k = 0; k < EN_NPAD; k++)
        pcs[k + 1] = en_chord[k] % 12;
    return en_chord_name(pcs, EN_NPAD + 1, nm);
}

/* a button's card (help_tick): its name, then what it does, in the garden's place. A line starting with a
 * space goes on from the one before (a screen reader joins them: sp_line) */
#define HELP_LINES 4
static const char *const BTN_LABEL[NB] = {"FX", "SEL", "ENV", "LFO", "EDIT", "GLO", "HOME", "SAVE", "ARP", "SEQ",
                                          "PLAY", "REC", "OCT-", "OCT+"};
static int help_lines(int b, const char *l[HELP_LINES])
{
    int n = 0;
#define L(t) (l[n++] = (t))
    switch (b) {
    case B_HOME: L("MAIN PAGE"); L("TEMPO, EVOLVE, MOTION, DRIFT"); L("+ SELECT: TEMPO"); break;
    case B_SEL: L("UNASSIGNED"); break;
    case B_ENV: L("THE PAD"); L("LEVEL, SWELL, BRIGHT,"); L("COLOUR"); break;
    case B_ARP: L("THE BELLS"); L("LEVEL, DENSITY, TONE,"); L("OCTAVE"); break;
    case B_LFO: L("THE BASS"); L("LEVEL, OCTAVE, GLIDE, FIFTH"); break;
    case B_SEQ: L("THE PULSE"); L("LEVEL, HITS, SWING, HATS"); break;
    case B_FX: L("THE SPACE"); L("ECHO, ECHO TIME, REVERB,"); L("SIZE"); break;
    case B_GLO: L("SETUP"); L("ROOT, TUNE, MIDI OUT, LIGHTS"); break;
    case B_EDIT: L("THE NEXT CHORD,"); L("ON THE NEXT BAR"); break;
    case B_REC: L("FREEZE: THE CHORD HOLDS"); L(" AND THE REVERB RINGS ON"); L("AGAIN: THAW"); break;
    case B_OCTDN: L("THE BELLS AN OCTAVE DOWN"); L("WITH OCT+, 5 S: UPDATE MODE"); break;
    case B_OCTUP: L("THE BELLS AN OCTAVE UP"); L("WITH OCT-, 5 S: UPDATE MODE"); break;
    case B_SAVE: L("SAVES ALL PIECES"); L("KEEP HOLDING: THE PIECE"); L(" BACK TO ITS RECIPE"); break;
    default: break;
    }
#undef L
    return n;
}

static void draw_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    text_center_over_art(120, 72, &FONT_B, BTN_LABEL[ui.help - 1], K_ACC);
    for (k = 0; k < n; k++)
        text_center_over_art(120, 110 + k * 20, &FONT_S, l[k] + (l[k][0] == ' '), K_TEXT);
}

/* A small, pixel-only garden. The chord colours its flowers; the four sounding layers determine
 * how tall their plants grow, and the loops and pulse move fireflies through it. */
#define G_SKY RGB(12, 31, 43)
#define G_SKY_L RGB(22, 52, 62)
#define G_HILL RGB(28, 67, 59)
#define G_LAND RGB(40, 83, 54)
#define G_GRASS RGB(69, 112, 62)
#define G_STEM RGB(85, 145, 78)
#define G_LEAF RGB(116, 171, 90)
#define G_GOLD RGB(246, 202, 111)
#define G_FROST RGB(146, 205, 218)
#define G_STATUS RGB(246, 239, 205)

static int icon_value(int k)
{
    int lo, hi;
    knob_range(k, &lo, &hi);
    return hi > lo ? (knob_get(k) - lo) * 100 / (hi - lo) : 0;
}

static void draw_icon_sun(int32_t cx, int32_t cy, uint16_t color, int size)
{
    cv_disc(cx, cy, size / 2, color);
    cv_rect(cx - 1, cy - size, 2, size / 3, color);
    cv_rect(cx - 1, cy + size - 1, 2, size / 3, color);
    cv_rect(cx - size, cy - 1, size / 3, 2, color);
    cv_rect(cx + size - 1, cy - 1, size / 3, 2, color);
    cv_rect(cx - size + 1, cy - size + 1, 2, 2, color);
    cv_rect(cx + size - 2, cy - size + 1, 2, 2, color);
    cv_rect(cx - size + 1, cy + size - 2, 2, 2, color);
    cv_rect(cx + size - 2, cy + size - 2, 2, 2, color);
}

static void draw_icon_moon(int32_t cx, int32_t cy)
{
    static const char MOON[16][17] = {
        "................", ".......cccc.....", ".....cccc.......", "....cccc........",
        "...cccc.........", "...ccc..........", "...ccc..........", "...ccc..........",
        "...cccc.........", "....cccc......c.", ".....ccccc..cc..", "......ccccccc...",
        "........cccc....", "................", "................", "................",
    };
    int row, col;
    for (row = 0; row < 16; row++)
        for (col = 0; col < 16; col++)
            if (MOON[row][col] == 'c')
                cv_rect(cx - 8 + col, cy - 8 + row, 1, 1, G_FROST);
}

static void draw_icon_lilypad(int32_t cx, int32_t base)
{
    cv_rect(cx - 7, base - 2, 13, 2, G_STEM);
    cv_rect(cx - 5, base - 4, 10, 2, G_LEAF);
    cv_rect(cx - 2, base - 5, 5, 2, G_LEAF);
    cv_rect(cx + 3, base - 4, 2, 2, G_SKY);
}

static void draw_icon_keyboard(int32_t cx, int32_t cy, int muted)
{
    uint16_t edge = muted ? RGB(44, 48, 60) : RGB(11, 26, 16);
    uint16_t white = muted ? RGB(140, 146, 163) : RGB(226, 234, 196);
    uint16_t black = muted ? RGB(101, 107, 124) : RGB(47, 72, 53);
    int32_t x = cx - 17, y = cy - 7, i;
    cv_rect(x, y, 34, 14, edge);
    cv_rect(x + 1, y + 1, 32, 12, white);
    for (i = 1; i < 8; i++)
        cv_rect(x + 1 + i * 4, y + 7, 1, 5, edge);
    for (i = 0; i < 7; i++)
        if (i != 2 && i != 6)
            cv_rect(x + 3 + i * 4, y + 1, 2, 7, black);
}

static void draw_icon_face(int32_t cx, int32_t cy, int mouth)
{
    int32_t x = cx - 8, y = cy - 8;
    uint16_t hair = RGB(72, 48, 39), skin = RGB(201, 141, 102), blush = RGB(240, 138, 154);
    cv_rect(x + 3, y, 10, 2, hair);
    cv_rect(x + 1, y + 2, 14, 2, hair);
    cv_rect(x, y + 4, 2, 8, hair);
    cv_rect(x + 14, y + 4, 2, 8, hair);
    cv_rect(x + 2, y + 4, 12, 9, skin);
    cv_rect(x + 4, y + 7, 2, 1, hair);
    cv_rect(x + 10, y + 7, 2, 1, hair);
    cv_rect(x + 3, y + 10, 2, 1, blush);
    cv_rect(x + 11, y + 10, 2, 1, blush);
    if (mouth == 0) {
        cv_rect(cx - 1, y + 10, 3, 3, hair);
        cv_rect(cx, y + 11, 1, 1, RGB(217, 101, 104));
    } else if (mouth == 1) {
        cv_rect(cx - 2, y + 10, 5, 2, hair);
        cv_rect(cx - 1, y + 11, 3, 1, RGB(217, 101, 104));
    } else {
        cv_rect(cx - 4, y + 10, 9, 2, hair);
        cv_rect(cx - 3, y + 10, 7, 1, RGB(248, 238, 215));
        cv_rect(cx - 2, y + 11, 5, 1, RGB(217, 101, 104));
    }
}

static void draw_icon_flower(int32_t x, int32_t y)
{
    static const uint8_t PETALS[5][5] = {
        {0, 1, 1, 1, 0}, {1, 1, 2, 1, 1}, {1, 2, 2, 2, 1}, {1, 1, 2, 1, 1}, {0, 1, 1, 1, 0}
    };
    static const uint16_t COLORS[3] = {RGB(255, 111, 174), G_GOLD, RGB(47, 72, 53)};
    int row, col;
    for (row = 0; row < 5; row++)
        for (col = 0; col < 5; col++)
            if (PETALS[row][col])
                cv_rect(x + col, y + row, 1, 1, COLORS[PETALS[row][col] == 2 ? 1 : 0]);
    cv_rect(x + 2, y + 4, 1, 1, COLORS[2]);
}

static void draw_hits_icon(int32_t cx, int32_t cy, int value)
{
    static const uint8_t POS[12][2] = {{16, 8}, {3, 2}, {30, 12}, {9, 13}, {27, 1}, {1, 9},
                                       {35, 5}, {20, 15}, {12, 1}, {22, 0}, {0, 15}, {34, 14}};
    int i, count = 1 + (value * 11 + 50) / 100;
    for (i = 0; i < count; i++)
        draw_icon_flower(cx - 20 + POS[i][0], cy - 10 + POS[i][1]);
}

static void draw_hat_icon(int32_t cx, int32_t cy, int value)
{
    int crown_width = 18 - value * 10 / 100;
    int crown_height = 5 + value * 5 / 100;
    int brim_width = 28 - value * 10 / 100;
    uint16_t ink = RGB(47, 72, 53);
    uint16_t body = mix(RGB(125, 79, 49), G_GOLD, value * 16 / 100);
    int32_t crown_left = cx - crown_width / 2;
    int32_t crown_top = cy - crown_height;
    int32_t brim_top = cy;

    cv_rect(cx - brim_width / 2, brim_top, brim_width, 3, ink);
    cv_rect(cx - brim_width / 2 + 1, brim_top + 1, brim_width - 2, 1, body);
    cv_rect(crown_left, crown_top, crown_width, crown_height + 2, ink);
    cv_rect(crown_left + 1, crown_top + 1, crown_width - 2, crown_height, body);
    cv_rect(crown_left + 1, cy - 2, crown_width - 2, 1, G_GOLD);
}

static void draw_bell_icon(int32_t cx, int32_t cy, int value)
{
    int width = 10 + value * 12 / 100;
    int height = 8 + value * 8 / 100;
    int body_height = height - 3;
    int top = cy - height / 2, base, row, row_width, left;
    uint16_t outline = RGB(47, 72, 53);
    uint16_t metal = mix(RGB(125, 79, 49), G_GOLD, value * 16 / 100);

    cv_rect(cx - 1, top - 3, 2, 1, outline);
    cv_rect(cx - 2, top - 2, 1, 1, outline);
    cv_rect(cx + 1, top - 2, 1, 1, outline);
    cv_rect(cx - 3, top - 1, 6, 1, outline);
    for (row = 0; row < body_height; row++) {
        row_width = 5 + (width - 5) * (row + 1) * (row + 1) / (body_height * body_height);
        left = cx - row_width / 2;
        cv_rect(left - 1, top + row, row_width + 2, 1, outline);
        cv_rect(left, top + row, row_width, 1, metal);
    }
    base = top + body_height;
    cv_rect(cx - width / 2 - 2, base, width + 4, 2, outline);
    cv_rect(cx - width / 2 - 1, base, width + 2, 1, metal);
    cv_rect(cx - 1, base + 2, 2, 2, outline);
    cv_rect(cx, base + 2, 1, 1, G_GOLD);
    if (value > 70) {
        cv_rect(cx - width / 2 - 5, base - 4, 2, 1, G_FROST);
        cv_rect(cx + width / 2 + 3, base - 4, 2, 1, G_FROST);
    }
}

static void draw_root_icon(int32_t cx, int32_t cy, int note)
{
    static const uint8_t NATURAL[12] = {0, 0, 2, 2, 4, 5, 5, 7, 7, 9, 9, 11};
    int n = NATURAL[note % 12], sharp = n != note % 12;
    int32_t x = cx - 8, y = cy - 8;
    uint16_t ink = RGB(11, 26, 16), warm = RGB(201, 141, 102), cloth = RGB(240, 138, 154);
    if (n == 0) {                              /* doe */
        cv_rect(x + 2, y + 5, 11, 7, RGB(145, 105, 68));
        cv_rect(x + 9, y + 3, 6, 6, warm);
        cv_rect(x + 10, y, 2, 4, ink);
        cv_rect(x + 14, y + 1, 2, 3, ink);
        cv_rect(x + 12, y + 5, 1, 1, ink);
        cv_rect(x + 3, y + 11, 2, 4, ink);
        cv_rect(x + 10, y + 11, 2, 4, ink);
    } else if (n == 2) {                       /* sunray */
        draw_icon_sun(cx, cy, G_GOLD, 6);
        cv_rect(x + 2, y + 14, 12, 1, G_STEM);
    } else if (n == 4) {                       /* portrait */
        draw_icon_face(cx, cy, 1);
        cv_rect(x + 2, y + 1, 3, 3, RGB(72, 48, 39));
        cv_rect(x + 12, y + 1, 3, 3, RGB(72, 48, 39));
    } else if (n == 5) {                       /* runner on hills */
        cv_rect(x + 1, y + 13, 7, 2, G_STEM);
        cv_rect(x + 8, y + 11, 8, 4, G_LEAF);
        cv_disc(x + 8, y + 3, 2, warm);
        cv_rect(x + 7, y + 5, 2, 5, RGB(217, 101, 104));
        cv_rect(x + 4, y + 6, 4, 2, RGB(217, 101, 104));
        cv_rect(x + 8, y + 9, 2, 2, ink);
        cv_rect(x + 5, y + 11, 4, 1, ink);
        cv_rect(x + 10, y + 10, 4, 1, ink);
    } else if (n == 7) {                       /* needle and thread */
        cv_rect(x + 12, y + 1, 2, 2, RGB(140, 146, 163));
        cv_rect(x + 10, y + 3, 2, 2, RGB(140, 146, 163));
        cv_rect(x + 8, y + 5, 2, 2, RGB(140, 146, 163));
        cv_rect(x + 6, y + 7, 2, 2, RGB(140, 146, 163));
        cv_rect(x + 4, y + 9, 2, 2, RGB(140, 146, 163));
        cv_rect(x + 2, y + 11, 2, 2, RGB(140, 146, 163));
        cv_rect(x + 1, y + 6, 2, 5, cloth);
        cv_rect(x + 3, y + 10, 4, 2, cloth);
        cv_rect(x + 6, y + 12, 4, 2, cloth);
    } else if (n == 9) {                       /* t-shirt */
        cv_rect(x + 5, y + 2, 6, 2, ink);
        cv_rect(x + 2, y + 4, 12, 3, cloth);
        cv_rect(x, y + 5, 4, 5, cloth);
        cv_rect(x + 12, y + 5, 4, 5, cloth);
        cv_rect(x + 3, y + 7, 10, 7, cloth);
        cv_rect(x + 5, y + 13, 6, 2, ink);
    } else {                                   /* teacup and saucer */
        cv_rect(x + 3, y + 8, 9, 5, RGB(226, 234, 196));
        cv_rect(x + 4, y + 13, 8, 1, ink);
        cv_rect(x + 12, y + 9, 3, 3, ink);
        cv_rect(x + 13, y + 10, 2, 1, RGB(226, 234, 196));
        cv_rect(x + 2, y + 15, 13, 1, ink);
        cv_rect(x + 9, y + 2, 1, 5, RGB(140, 146, 163));
        cv_rect(x + 10, y + 2, 3, 3, G_GOLD);
    }
    if (sharp) {                               /* sharps use the lower natural's icon */
        cv_rect(x + 12, y, 1, 5, K_TEXT);
        cv_rect(x + 14, y, 1, 5, K_TEXT);
        cv_rect(x + 11, y + 1, 5, 1, K_TEXT);
        cv_rect(x + 11, y + 3, 5, 1, K_TEXT);
    }
}

enum { PH_TEMPO, PH_EVOLVE, PH_MOTION, PH_DRIFT, PH_SWELL, PH_GLIDE, N_ICON_PHASES };
static struct {
    uint32_t last, period, cycles;
    float phase;
    uint8_t ready;
} icon_phase[N_ICON_PHASES];

static void advance_icon_phase(int id, uint32_t period, uint32_t now)
{
    uint32_t elapsed, whole;
    float progress;
    if (!icon_phase[id].ready) {
        icon_phase[id].last = now;
        icon_phase[id].period = period;
        icon_phase[id].ready = 1;
        return;
    }
    elapsed = now - icon_phase[id].last;
    progress = icon_phase[id].phase + (float)elapsed / (float)icon_phase[id].period;
    whole = (uint32_t)progress;
    icon_phase[id].phase = progress - (float)whole;
    icon_phase[id].cycles += whole;
    icon_phase[id].period = period;
    icon_phase[id].last = now;
}

static void update_icon_phases(uint32_t now)
{
    uint32_t beat = 60000u / (uint32_t)knob_get(P_TEMPO);
    uint32_t motion = (uint32_t)(4000 - icon_value(P_MOTION) * 34);
    uint32_t drift = (uint32_t)(20000.0f * fm_exp2f((float)knob_get(P_DRIFT) * 0.039069f));
    uint32_t swell = (uint32_t)(8000 - icon_value(P_SWELL) * 68);
    uint32_t glide = (uint32_t)(2000 - icon_value(P_GLIDE) * 17);
    advance_icon_phase(PH_TEMPO, beat, now);
    advance_icon_phase(PH_EVOLVE, beat, now);
    advance_icon_phase(PH_MOTION, motion, now);
    advance_icon_phase(PH_DRIFT, drift, now);
    advance_icon_phase(PH_SWELL, swell, now);
    advance_icon_phase(PH_GLIDE, glide * 2u, now);
}

static void draw_custom_icon(int k, int32_t cx, int32_t cy)
{
    int value = icon_value(k);
    if (k == P_TEMPO) {
        float phase = icon_phase[PH_TEMPO].phase;
        int lift = phase < 0.5f ? (int)(4.0f * fm_sinf(phase * FM_TWO_PI) + 0.5f) : 0;
        draw_motion_frog(cx, cy - lift, lift > 0, 0);
    } else if (k == P_EVOLVE) {
        uint32_t seed = hash(2166136261u, icon_phase[PH_EVOLVE].cycles);
        uint32_t period = icon_phase[PH_EVOLVE].period;
        uint32_t within = (uint32_t)(icon_phase[PH_EVOLVE].phase * (float)period);
        int chance = value * 256 / 100, lift = 0, dx = 0;
        if ((int)(seed & 255u) < chance) {
            int range = (value * 12 + 50) / 100;
            dx = range ? (int)((seed >> 8) % (uint32_t)(range * 2 + 1)) - range : 0;
            if (within < 250u)
                lift = (int)(4.0f * fm_sinf((float)within * FM_PI / 250.0f) + 0.5f);
        }
        draw_icon_lilypad(cx, cy + 10);
        draw_motion_frog(cx + dx, cy - lift, lift > 0, 0);
    } else if (k == P_MOTION) {
        float phase = icon_phase[PH_MOTION].phase;
        float sway = value ? fm_sinf(phase * FM_TWO_PI) * (1.0f + 2.0f * value * 0.01f) : 0.0f;
        int row, col, shift;
        for (row = 0; row < 13; row++) {
            shift = (int)(sway * (12 - row) / 12.0f + (sway >= 0.0f ? 0.5f : -0.5f));
            for (col = 0; col < 13; col++) {
                char p = FLOWER_SELECTED_SPRITE[row][col];
                if (p != '.')
                    cv_rect(cx - 9 + col * 18 / 13 + shift, cy - 9 + row * 18 / 13, 2, 2,
                            p == 's' ? RGB(61, 16, 48) : p == 'p' ? RGB(255, 111, 174) : G_GOLD);
            }
        }
    } else if (k == P_DRIFT) {
        float phase = icon_phase[PH_DRIFT].phase;
        float u = phase < 0.5f ? phase * 2.0f : (phase - 0.5f) * 2.0f;
        int32_t x = cx - 16 + (int32_t)(32.0f * u + 0.5f);
        int32_t horizon = cy + 7, y = horizon - (int32_t)(7.0f * fm_sinf(u * FM_PI) + 0.5f);
        cv_rect(cx - 19, horizon, 38, 1, G_STEM);
        if (phase < 0.5f)
            draw_icon_sun(x, y, G_GOLD, 4);
        else
            draw_icon_moon(x, y);
    } else if (k == P_SWELL) {
        uint32_t period = (uint32_t)(8000u - value * 68u);
        float phase = icon_phase[PH_SWELL].phase;
        int sleeping = value == 0 || phase < 0.5f;
        draw_motion_frog(cx, cy + (sleeping ? 1 : 0), 0, sleeping);
        if (sleeping) {
            int32_t rise = (int32_t)(phase * (float)period / (float)(period / 8u + 1u));
            cv_rect(cx + 10, cy - 9 - rise, 3, 1, G_FROST);
            cv_rect(cx + 12, cy - 11 - rise, 3, 1, G_FROST);
            cv_rect(cx + 15, cy - 13 - rise, 3, 1, G_FROST);
        }
    } else if (k == P_BRIGHT && !proj.par[P_PADTONE]) {
        uint16_t sky = mix(RGB(59, 42, 74), RGB(90, 169, 214), value * 16 / 100);
        int32_t horizon = cy + 6, sun_y = horizon - value * 10 / 100;
        cv_rect(cx - 18, cy - 9, 36, 18, sky);
        draw_icon_sun(cx, sun_y, mix(RGB(245, 154, 60), G_GOLD, value * 16 / 100), 5);
        cv_rect(cx - 18, horizon, 36, 3, G_HILL);
        cv_rect(cx - 18, horizon, 36, 1, G_STEM);
    } else if (k == P_BRIGHT) {
        draw_icon_face(cx, cy, value < 33 ? 0 : value < 67 ? 1 : 2);
    } else if (k == P_PADTONE) {
        if (knob_get(k))
            draw_icon_face(cx, cy, 1);
        else
            draw_icon_keyboard(cx, cy, 0);
    } else if (k == P_GLIDE) {
        float phase = icon_phase[PH_GLIDE].phase;
        float u = phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f;
        float ease = u * u * (3.0f - 2.0f * u);
        int32_t x = cx - 14 + (int32_t)(28.0f * ease + 0.5f);
        int32_t lift = (int32_t)(6.0f * fm_sinf(u * FM_PI) + 0.5f);
        draw_icon_lilypad(cx - 14, cy + 10);
        draw_icon_lilypad(cx + 14, cy + 10);
        draw_motion_frog(x, cy - lift, lift > 0, 0);
    } else if (k == P_DENSITY || k == P_HITS) {
        draw_hits_icon(cx, cy, value);
    } else if (k == P_HATS) {
        draw_hat_icon(cx, cy, value);
    } else if (k == P_BTONE) {
        draw_bell_icon(cx, cy, value);
    } else if (k == P_SWING) {
        int swing = 50 + knob_get(k) / 4, i, offset = (16 * swing + 50) / 100;
        for (i = 0; i < 4; i++)
            cv_rect(cx - 16 + (i / 2) * 16 + (i % 2 ? 8 : 0), cy - 8, 1, 16, RGB(68, 96, 91));
        for (i = 0; i < 2; i++) {
            int32_t x = cx - 16 + i * 16;
            cv_rect(x, cy + 3, 3, 3, G_FROST);
            cv_rect(x + offset, cy - 5, 3, 3, G_GOLD);
        }
    } else if (k == P_ROOT) {
        draw_root_icon(cx, cy, knob_get(k));
    } else if (k == P_TUNE) {
        int32_t left = cx - 19, x = left + (knob_get(k) + 50) * 38 / 100;
        cv_rect(left, cy, 39, 2, G_STEM);
        cv_rect(cx, cy - 3, 1, 8, G_GOLD);
        cv_round(x - 3, cy - 4, 7, 10, 2, RGB(11, 26, 16));
        cv_rect(x - 2, cy - 3, 5, 8, G_FROST);
    } else if (k == P_MIDI) {
        draw_icon_keyboard(cx, cy, !knob_get(k));
    } else if (k == K_LEDS) {
        if (knob_get(k))
            draw_icon_sun(cx, cy, G_GOLD, 6);
        else
            draw_icon_moon(cx, cy);
    }
}

static void pixel_flower(int32_t cx, int32_t base, int32_t height, float level, int seed)
{
    static const uint16_t PETAL[4] = {RGB(246, 143, 125), RGB(246, 202, 111), RGB(167, 201, 140), RGB(154, 190, 229)};
    int32_t top = base - height, y, leaf_y = base - height / 2;
    int i, spread = level > 0.55f ? 7 : level > 0.2f ? 5 : 3;
    uint16_t centre = en_frozen ? G_FROST : G_GOLD;

    for (y = base - 4; y >= top + 4; y -= 4)
        cv_rect(cx - 2 + ((y / 8 + seed) & 1), y, 4, 4, G_STEM);
    cv_rect(cx - 10, leaf_y, 8, 4, G_LEAF);
    cv_rect(cx + 2, leaf_y - 4, 8, 4, G_LEAF);
    cv_rect(cx - 14, base - 8, 8, 4, G_STEM);
    cv_rect(cx + 6, base - 12, 8, 4, G_STEM);

    if (level < 0.02f) {
        cv_rect(cx - 3, top - 3, 6, 6, centre);
        cv_rect(cx - 1, top - 5, 2, 2, G_LEAF);
        return;
    }
    for (i = 0; i < 4 && i < EN_NPAD; i++) {
        int32_t px = cx + (i == 0 ? -spread - 5 : i == 1 ? spread - 3 : -4);
        int32_t py = top + (i < 2 ? -4 : i == 2 ? -spread - 5 : spread - 3);
        uint16_t c = en_frozen ? G_FROST : PETAL[((uint32_t)en_chord[i] + (uint32_t)proj.par[P_ROOT]) & 3u];
        cv_rect(px, py, 8, 8, c);
    }
    cv_rect(cx - 3, top - 3, 6, 6, centre);
    if (level > 0.72f)
        cv_rect(cx - 1, top - 1, 2, 2, RGB(255, 239, 177));
}

static void draw_header(void);
static void draw_knobs(void);
static void draw_overlay(void);

static void draw_art_level(void)
{
    int i = ui.touched;
    int k;
    char t[24], v[16];
    if (i < 0 || i >= 4 || plat_ms() >= ui.touch_until)
        return;
    k = art_knob(i);
    caps(t, knob_name(k), sizeof t);
    knob_text(k, v);
    {
        int n = 0;
        while (t[n])
            n++;
        if (n < 23) {
            t[n++] = ' ';
            t[n] = 0;
        }
        for (i = 0; n < 23 && v[i]; i++, n++)
            t[n] = v[i];
        t[n] = 0;
    }
    text_center_over_art(120, 220, &FONT_XS, t, K_ACC);
}

static void draw_pixel_garden(int32_t origin)
{
    static const uint8_t STAR[13][2] = {{18, 19}, {42, 42}, {64, 15}, {83, 34}, {101, 20}, {132, 44}, {152, 15},
                                         {174, 31}, {195, 13}, {219, 40}, {32, 63}, {186, 58}, {222, 68}};
    static const uint16_t SKY[4] = {G_SKY, RGB(91, 63, 88), RGB(72, 144, 167), RGB(194, 106, 82)};
    static const uint16_t SKY_LINE[4] = {G_SKY_L, RGB(145, 96, 116), RGB(126, 187, 184), RGB(237, 158, 111)};
    static const uint16_t HILL[4] = {G_HILL, RGB(88, 69, 76), RGB(85, 123, 83), RGB(94, 57, 78)};
    static const uint16_t LAND[4] = {G_LAND, RGB(113, 81, 62), RGB(77, 117, 65), RGB(70, 56, 70)};
    static const uint16_t GRASS[4] = {G_GRASS, RGB(163, 121, 73), RGB(137, 160, 79), RGB(181, 95, 65)};
    static const uint16_t WATER[4] = {RGB(24, 62, 81), RGB(64, 101, 114), RGB(42, 123, 147), RGB(70, 76, 108)};
    static const uint16_t SUN[4] = {G_GOLD, RGB(255, 230, 149), RGB(255, 155, 122), RGB(219, 178, 157)};
    float lv[4], bell = 0.0f, pulse = 0.0f;
    uint32_t i, phase = ((plat_ms() - ui.pixel_started) / 1000u) % 240u, wave = ui.frame / 12u % 4u;
    int x, stage = (int)(phase / 60u), next = (stage + 1) & 3, blend = (int)(phase % 60u) * 16 / 60;
    uint16_t sky = mix(SKY[stage], SKY[next], blend), sky_line = mix(SKY_LINE[stage], SKY_LINE[next], blend);
    uint16_t hill = mix(HILL[stage], HILL[next], blend), land = mix(LAND[stage], LAND[next], blend);
    uint16_t grass = mix(GRASS[stage], GRASS[next], blend), water = mix(WATER[stage], WATER[next], blend);
    int32_t sun_x = 0, sun_y = 0;

    for (i = 0; i < EN_NLOOP; i++)
        bell = fm_maxf(bell, en_loop_glow[i]);
    for (i = 0; i < EN_NDRUM; i++)
        pulse = fm_maxf(pulse, en_drum_glow[i]);
    lv[0] = en_pad_level * (float)proj.par[P_PAD] * 0.01f;
    lv[1] = bell * (float)proj.par[P_BELLS] * 0.01f;
    lv[2] = en_bass_level * (float)proj.par[P_BASS] * 0.01f;
    lv[3] = pulse * (float)proj.par[P_PULSE] * 0.01f;
    for (i = 0; i < 4; i++)
        lv[i] = fm_clampf(lv[i], 0.0f, 1.0f);

    cv_begin_at(240, SCENE_SLICE_H, sky, origin);
    cv_rect(0, 0, 240, 1, sky_line);
    for (i = 0; i < 13; i++) {
        uint32_t twinkle = (ui.frame / 9u + i * 5u) % 7u;
        uint32_t stars = phase < 60u ? 5u - phase / 15u : phase >= 150u ? (phase - 150u) / 6u + 1u : 0u;
        if (twinkle < stars)
            cv_rect(STAR[i][0], STAR[i][1], twinkle == 0u ? 3 : 2, 2, twinkle < 2u ? G_GOLD : G_FROST);
    }
    if (phase < 60u) {
        sun_x = 20 + (int32_t)phase * 2;
        sun_y = 86 - (int32_t)phase;
    } else if (phase < 120u) {
        sun_x = 140 + (int32_t)(phase - 60u);
        sun_y = 26;
    } else if (phase < 180u) {
        sun_x = 200 + (int32_t)(phase - 120u) / 2;
        sun_y = 26 + (int32_t)(phase - 120u);
    }
    if (phase < 180u) {
        cv_rect(sun_x - 6, sun_y - 6, 12, 12, SUN[stage]);
        cv_rect(sun_x - 3, sun_y - 9, 6, 18, SUN[stage]);
        cv_rect(sun_x - 9, sun_y - 3, 18, 6, SUN[stage]);
    } else {
        cv_rect(207, 20, 8, 8, G_FROST);
        cv_rect(211, 16, 8, 8, sky);
    }

    {
        char nm[16];
        int32_t f = (int32_t)(fm_clampf(en_drift, 0.0f, 1.0f) * 58.0f + 0.5f);
        chord_now(nm);
        text_over_art(10, 34, &FONT_B, nm, G_STATUS);
        cv_rect(10, 55, 60, 4, mix(sky, G_FROST, 7));
        if (!en_frozen && f > 0)
            cv_rect(11, 55, f, 4, G_GOLD);
    }

    cv_rect(0, 150, 240, 62, hill);
    cv_rect(12, 143, 48, 10, hill);
    cv_rect(60, 136, 54, 17, hill);
    cv_rect(114, 143, 57, 10, hill);
    cv_rect(171, 137, 50, 16, hill);
    cv_rect(221, 147, 19, 6, hill);
    cv_rect(0, 158, 240, 82, land);
    cv_rect(0, 158, 240, 4, grass);
    for (x = 8; x < 240; x += 24)
        cv_rect(x, 164 + (x / 24 % 2) * 5, 4, 2, grass);
    for (x = 5; x < 240; x += 19)
        cv_rect(x + (x / 19 % 3), 176 + (x / 19 % 5) * 11, 2, 1, mix(land, K_BG, 4));
    for (x = 13; x < 240; x += 31)
        cv_rect(x, 183 + (x / 31 % 4) * 13, 1, 1, mix(land, G_FROST, 2));

    pixel_flower(37, 173, 23 + (int32_t)(lv[3] * 18.0f), lv[3], 3);
    pixel_flower(72, 171, 38 + (int32_t)(lv[1] * 28.0f), lv[1], 0);
    pixel_flower(121, 178, 42 + (int32_t)(lv[0] * 34.0f), lv[0], 1);
    pixel_flower(176, 173, 32 + (int32_t)(lv[2] * 30.0f), lv[2], 2);
    pixel_flower(207, 176, 24 + (int32_t)(lv[3] * 18.0f), lv[3], 2);

    for (i = 0; i < EN_NLOOP; i++) {
        if (en_loop_glow[i] > 0.12f) {
            int32_t fx = 22 + (int32_t)((ui.frame / 3u * (i + 2u) + en_loop_pos[i] * 13u) % 196u);
            int32_t fy = 26 + (int32_t)((i * 17u + ui.frame / 9u) % 44u);
            cv_rect(fx, fy, 3, 3, en_frozen ? G_FROST : G_GOLD);
            if (en_loop_glow[i] > 0.55f)
                cv_rect(fx - 3, fy + 1, 2, 1, G_FROST);
        }
    }
    cv_rect(78, 167, 84, 16, mix(land, hill, 8));
    cv_rect(84, 161, 72, 18, water);
    cv_rect(94, 157, 53, 6, water);
    cv_rect(91, 164, 18, 2, mix(water, G_FROST, 10));
    cv_rect(119 + (int32_t)(wave % 4u) * 6, 171, 16, 2, mix(water, G_FROST, 10));
    cv_rect(100, 166, 16, 4, G_LEAF);
    cv_rect(104, 164, 8, 2, G_LEAF);
    cv_rect(110, 166, 3, 3, water);
    cv_rect(134, 172, 12, 4, G_LEAF);
    cv_rect(137, 170, 6, 2, G_LEAF);
    cv_rect(141, 172, 3, 3, water);
    if (lv[3] > 0.08f) {
        uint32_t beat = ui.frame / 6u;
        int32_t rx = 196 + (int32_t)(beat % 4u) * 4;
        cv_rect(rx, 165, 2, 2, en_frozen ? G_FROST : G_GOLD);
        cv_rect(rx - 4, 170, 2, 2, G_LEAF);
    }
    if (ui.help)
        draw_help();
    if (origin == 0) {
        cv_rect(0, 0, 240, 24, mix(sky, K_BG, 9));
        draw_header();
    } else if (ui.mode == UI_CLASSIC) {
        draw_knobs();
    } else if (!ui.overlay) {
        draw_art_level();
    }
    cv_blit(0, (uint32_t)origin);
}

static void draw_more(void);
static void draw_screen_off(void);

static void draw_main(void)
{
    if (ui.screen_off) {
        draw_screen_off();
        return;
    }
    if (ui.more) {
        draw_more();
        return;
    }
    if (ui.frame % 3u)
        return;
    if (ui.mode == UI_DEFAULT && ui.overlay) {
        draw_overlay();
        return;
    }
    draw_pixel_garden(0);
    draw_pixel_garden(SCENE_SLICE_H);
}

static void draw_overlay_slice(int32_t origin)
{
    uint32_t i;
    cv_begin_at(240, SCENE_SLICE_H, K_BG, origin);
    if (origin == 0) {
        char t[12];
        int32_t xd = 237 - NVIEWS * 6;
        caps(t, VIEW_NAME[ui.view], sizeof t);
        text_center_over_art(120, 31, &FONT_B, t, K_ACC);
        text_center_over_art(120, 68, &FONT_XS, "SELECT: PAGE", K_DIM);
        text_center_over_art(120, 80, &FONT_XS, "EDIT: MORE", K_DIM);
        text_center_over_art(120, 92, &FONT_XS, "SEL: CLOSE", K_DIM);
        {
            char c[12] = "CPU ";
            int32_t x;
            itoa_u(plat_cpu_pct(), c + 4);
            x = 232 - text_w(&FONT_XS, c);
            status_text_over_art(x, 8, &FONT_XS, c, K_DIM);
        }
        for (i = 0; i < NVIEWS; i++) {
            int32_t cx = xd + (int32_t)i * 6 + 2;
            cv_disc(cx, 89, 2, i == ui.view ? K_ACC : K_TEXT);
        }
        if (ui.help)
            draw_help();
    } else {
        for (i = 0; i < 4; i++) {
            int k = VIEW_KNOB[ui.view][i], lo, hi, v, level, hot = plat_ms() < ui.touch_until &&
                ui.touched == (int)i;
            int32_t cx = (int32_t)i * 60 + 30, bar_y = 153, bar_h = 68;
            char t[16];
            if (k == K_NONE)
                continue;
            knob_range(k, &lo, &hi);
            v = knob_get(k);
            level = hi > lo ? (v - lo) * 100 / (hi - lo) : 0;
            caps(t, KNOB_LABEL[ui.view][i], sizeof t);
            text_center_over_art(cx, 133, &FONT_XS, t, hot ? K_TEXT : K_DIM);
            cv_rect(cx - 16, bar_y, 32, bar_h, K_LINE);
            cv_rect(cx - 14, bar_y + 2, 28, bar_h - 4, K_BG);
            if (level > 0) {
                int fill = (bar_h - 4) * level / 100;
                cv_rect(cx - 12, bar_y + bar_h - 2 - fill, 24, fill, hot ? K_ACC : K_PAD);
            }
            knob_text(k, t);
            if (k == P_PADTONE)
                caps(t, t, sizeof t);
            text_center_over_art(cx, 230, &FONT_XS, t, hot ? K_ACC : K_TEXT);
        }
    }
    cv_blit(0, (uint32_t)origin);
}

static void draw_overlay(void)
{
    draw_overlay_slice(0);
    draw_overlay_slice(SCENE_SLICE_H);
}

static void draw_more_row(int y, const char *s, int selected)
{
    char upper[24];
    caps(upper, s, sizeof upper);
    if (selected)
        cv_rect(20, y - 4, 200, 21, K_LINE);
    text_center_over_art(120, y, &FONT_S, upper, selected ? K_ACC : K_TEXT);
}

static void draw_more_footer(const char *s)
{
    text_center_over_art(120, 218, &FONT_XS, s, K_DIM);
}

static void draw_more_slice(int32_t origin)
{
    char t[48], c[2] = {0};
    int i, p;
    cv_begin_at(240, SCENE_SLICE_H, K_BG, origin);
    switch (ui.more) {
    case MORE_LIST:
        text_center_over_art(120, 22, &FONT_B, "MORE", K_ACC);
        for (i = 0; i < 5; i++)
            draw_more_row(53 + i * 29, MORE_LABEL[i], i == ui.more_sel);
        draw_more_footer("SELECT: SCROLL  SEL: SELECT");
        break;
    case MORE_GUIDE_LIST:
        text_center_over_art(120, 22, &FONT_B, "GUIDE", K_ACC);
        for (i = 0; i < NVIEWS; i++)
            draw_more_row(53 + i * 24, VIEW_NAME[i], i == ui.more_sel);
        draw_more_footer("SELECT: PAGE  SEL: OPEN");
        break;
    case MORE_GUIDE_DETAIL:
        caps(t, VIEW_NAME[ui.guide_view], sizeof t);
        text_center_over_art(120, 22, &FONT_B, t, K_ACC);
        for (i = 0; i < 5; i++) {
            if (!guide_line_at((int)ui.guide_scroll + i, t))
                break;
            text_center_over_art(120, 57 + i * 29, &FONT_S, t, K_TEXT);
        }
        draw_more_footer("SELECT: SCROLL  EDIT: BACK");
        break;
    case MORE_SLEEP:
        text_center_over_art(120, 22, &FONT_B, "SLEEP TIMER", K_ACC);
        itoa_u(ui.sleep_h, t);
        text_center_over_art(72, 82, &FONT_B, t, K_ACC);
        text_center_over_art(72, 106, &FONT_XS, "HOURS", K_DIM);
        itoa_u(ui.sleep_m, t);
        text_center_over_art(168, 82, &FONT_B, t, K_ACC);
        text_center_over_art(168, 106, &FONT_XS, "MINUTES", K_DIM);
        text_center_over_art(120, 145, &FONT_S, "K1: HOURS  K2: MINUTES", K_TEXT);
        draw_more_footer("SEL: START  EDIT: BACK");
        break;
    case MORE_MACRO_LIST:
        text_center_over_art(120, 22, &FONT_B, "MACROS", K_ACC);
        for (i = 0; i < 4; i++) {
            int k = proj.macro[i];
            char q[24];
            c[0] = (char)('1' + i);
            c[1] = 0;
            caps(q, en_param_info(k)->name, sizeof q);
            t[0] = 'K';
            t[1] = c[0];
            t[2] = ':';
            t[3] = ' ';
            for (p = 0; q[p] && p < 19; p++)
                t[4 + p] = q[p];
            t[4 + p] = 0;
            draw_more_row(66 + i * 34, t, i == ui.more_sel);
        }
        draw_more_footer("SELECT: KNOB  SEL: CHANGE");
        break;
    case MORE_MACRO_PARAM:
        text_center_over_art(120, 22, &FONT_B, "MACRO PARAM", K_ACC);
        p = ui.param_sel;
        for (i = 0; i < 5; i++) {
            if (i)
                p = macro_param_step(p, 1, ui.macro_sel);
            if (macro_param_available(p, ui.macro_sel)) {
                caps(t, en_param_info(p)->name, sizeof t);
                draw_more_row(65 + i * 31, t, i == 0);
            }
        }
        draw_more_footer("SELECT: PARAM  SEL: ASSIGN");
        break;
    case MORE_PIECES:
        text_center_over_art(120, 22, &FONT_B, "PIECES", K_ACC);
        for (i = 0; i < 5; i++) {
            int q = ((int)ui.more_sel - 2 + i + NPIECES) % NPIECES;
            caps(t, piece_name(q), sizeof t);
            draw_more_row(65 + i * 31, t, q == ui.more_sel);
        }
        draw_more_footer("SELECT: PIECE  SEL: OPEN");
        break;
    case MORE_PIECE_ACTION:
        caps(t, piece_name(ui.piece_sel), sizeof t);
        text_center_over_art(120, 22, &FONT_B, t, K_ACC);
        draw_more_row(76, "RENAME", ui.piece_action == 0);
        draw_more_row(112, "RANDOMIZE", ui.piece_action == 1);
        draw_more_row(148, "RESET", ui.piece_action == 2);
        draw_more_footer("SELECT: OPTION  SEL: SELECT");
        break;
    case MORE_PIECE_NAME:
        text_center_over_art(120, 22, &FONT_B, "RENAME", K_ACC);
        for (i = 0; i < PIECE_NAME_MAX; i++) {
            int width = pixel_text_w(&FONT_B, "A");
            int x = 120 - PIECE_NAME_MAX * width / 2 + i * width;
            c[0] = ui.name_edit[i] ? ui.name_edit[i] : ' ';
            if (i == ui.name_cursor)
                cv_rect(x, 93, width, 22, K_LINE);
            text_over_art(x, 97, &FONT_B, c, i == ui.name_cursor ? K_ACC : K_TEXT);
        }
        text_center_over_art(120, 180, &FONT_XS, "SELECT: CURSOR", K_DIM);
        text_center_over_art(120, 194, &FONT_XS, "KNOBS: CHARACTER", K_DIM);
        draw_more_footer("SEL: SAVE  EDIT: BACK");
        break;
    default:
        break;
    }
    cv_blit(0, (uint32_t)origin);
}

static void draw_more(void)
{
    draw_more_slice(0);
    draw_more_slice(SCENE_SLICE_H);
}

static void draw_screen_off_slice(int32_t origin)
{
    cv_begin_at(240, SCENE_SLICE_H, RGB(0, 0, 0), origin);
    if (ui.screen_off_notice)
        text_center_over_art(120, 112, &FONT_S, "PRESS SEL TO WAKE SCREEN", K_TEXT);
    cv_blit(0, (uint32_t)origin);
}

static void draw_screen_off(void)
{
    draw_screen_off_slice(0);
    draw_screen_off_slice(SCENE_SLICE_H);
}

static void draw_splash_slice(int32_t origin)
{
    cv_begin_at(240, SCENE_SLICE_H, K_BG, origin);
    text_center_over_art(120, 92, &FONT_B, "GRDN-1", K_ACC);
    text_center_over_art(120, 120, &FONT_XS, "POWERED BY AMB-1", K_TEXT);
    cv_blit(0, (uint32_t)origin);
}

void app_splash(void)
{
    draw_splash_slice(0);
    draw_splash_slice(SCENE_SLICE_H);
}

/* Parameter controls sit over the garden's lower ground. */
static void draw_knobs(void)
{
    uint32_t i;
    int now_touch = plat_ms() < ui.touch_until;
    update_icon_phases(plat_ms());
    {   /* the rule; at its right end, where you are: the page, then the dots */
        char t[12];
        int k;
        int32_t xd = 237 - NVIEWS * 6, xt;
        caps(t, VIEW_NAME[ui.view], sizeof t);
        xt = xd - 5 - pixel_text_w(&FONT_XS, t);
        cv_rect(4, KNB_Y + 5, xt - 9, 1, K_TEXT);
        text_over_art(xt, KNB_Y - 1, &FONT_XS, t, K_ACC);
        for (k = 0; k < NVIEWS; k++) {
            int32_t cx = xd + k * 6 + 2, cy = KNB_Y + 5;
            cv_disc(cx, cy, 2, k == ui.view ? K_ACC : K_TEXT);
        }
    }
    for (i = 0; i < 4; i++) {
        int k = VIEW_KNOB[ui.view][i], lo, hi, v, hot = now_touch && ui.touched == (int)i;
        int32_t x = (int32_t)i * 60, cx = x + 30;
        char t[16];
        if (k == K_NONE)
            continue;
        if (i)
            cv_rect(x, KNB_Y + 18, 1, KNB_H - 20, K_LINE);
        knob_range(k, &lo, &hi);
        v = knob_get(k);
        caps(t, KNOB_LABEL[ui.view][i], sizeof t);
        text_center_over_art(cx, KNB_Y + 10, &FONT_XS, t, hot ? K_TEXT : K_DIM);
        if (k == P_TEMPO || k == P_EVOLVE || k == P_MOTION || k == P_DRIFT || k == P_SWELL ||
            k == P_BRIGHT || k == P_PADTONE || k == P_GLIDE || k == P_DENSITY || k == P_HITS ||
            k == P_BTONE || k == P_SWING || k == P_HATS || k == P_ROOT || k == P_TUNE ||
            k == P_MIDI || k == K_LEDS) {
            draw_custom_icon(k, cx, KNB_Y + 31);
        } else if (k != K_CPU && hi - lo < 6) {  /* a switch: its positions as pips */
            int n = hi - lo + 1, j, size = n <= 3 ? 13 : n == 4 ? 12 : n == 5 ? 10 : 8, gap = 2;
            int w0 = n * size + (n - 1) * gap;
            for (j = 0; j < n; j++)
                draw_flower(cx - w0 / 2 + j * (size + gap) + size / 2, KNB_Y + 31, j == v - lo, size);
        } else if (k != K_CPU) {
            int level = hi > lo ? ((v - lo) * 5 + (hi - lo) / 2) / (hi - lo) : 0;
            draw_frog(cx, KNB_Y + 31 + (level == 0 ? 2 : 0), level); /* centre the short tadpole silhouette */
        }
        knob_text(k, t);
        if (k == P_PADTONE)
            caps(t, t, sizeof t);
        text_center_over_art(cx, KNB_Y + 47, &FONT_XS, t, hot ? K_ACC : K_TEXT);
    }
}

static void leds(void)
{
    uint32_t b = 0, k = 0, i, ap = pool_abs();
    if (ui.screen_off) {
        plat_glow(0);
        plat_leds(0, 0);
        return;
    }
    if (ui.mode == UI_CLASSIC || ui.overlay)
        b |= 1u << VIEW_BTN[ui.view];
    if (en_playing)
        b |= 1u << B_PLAY;
    if (en_frozen)
        b |= 1u << B_REC;
    if (proj.leds)
        for (i = 0; i < NKEYS; i++)
            if (ap >> ((5u + i) % 12u) & 1u)
                k |= 1u << i;
    plat_glow(proj.leds == 1);
    plat_leds(b, k);
}

/* AUTOSAVE: a few seconds after a change, while resting and quiet, nothing touched (a flash erase
 * silences the audio for a moment: never while the garden grows; SAVE saves then) */
#define AUTOSAVE_QUIET 4000u
static void autosave(void)
{
    uint32_t now = plat_ms();
    if (!ui.dirty || en_playing || ui.btn || ui.keys || now - ui.act_t < AUTOSAVE_QUIET || en_pad_level > 0.01f)
        return;
    if (project_save() == 0) {
        ui.dirty = 0;
        ui.saved_t = now;
    }
}

/* ------------------------------------------------------ screen reader --- */
/* The screen as text for a screen reader on the computer (announce.c; fm1-reader): a page once it settles,
 * with its knobs; a knob's value as it turns; a help card as it comes up; the chord as it moves (queued: the
 * garden moves it by itself, every 20 s at the quickest); growing and resting from MIDI, and a MIDI clock
 * arriving or going; what a button did (say). WHERE (the reader asks, or it has just started listening) is
 * the whole screen in two: the page, its knobs and the header, then the garden (the chord, the scale).
 * Nothing is built while no reader listens. */
static struct {
    uint8_t view, help, ext, started;
    int16_t val[4];
    uint32_t chord;                            /* the chord's name, hashed */
} sp;
static char sp_buf[ANN_MAX + 1];
static uint32_t sp_n;
/* the chord names (en_chord_name's, after the root) in words: "m" and "M7" differ only in capitals, which
 * the words file ignores */
static const char *const CHORD_Q[][2] = {
    {"", "major"}, {"m", "minor"}, {"7", "7"}, {"M7", "major 7"}, {"m7", "minor 7"}, {"6", "6"},
    {"m6", "minor 6"}, {"add9", "add 9"}, {"madd9", "minor add 9"}, {"aug", "augmented"}, {"dim", "diminished"},
    {"dim7", "diminished 7"}, {"m7b5", "half diminished"}, {"mM7", "minor major 7"}, {"sus2", "suspended 2"},
    {"sus4", "suspended 4"}, {"7sus4", "7 suspended 4"}, {"5", "5"},
};
#define NCHORD_Q (sizeof CHORD_Q / sizeof CHORD_Q[0])

static void sp_cat(const char *s)
{
    while (*s && sp_n < ANN_MAX)
        sp_buf[sp_n++] = *s++;
    sp_buf[sp_n] = 0;
}

static void sp_piece_name(void)
{
    char t[24];
    piece_title(piece_name(proj.piece), t);
    sp_cat(t);
}
static void sp_int(uint32_t v)
{
    char t[12];
    itoa_u(v, t);
    sp_cat(t);
}
static int sp_same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* a value as it is said: Drift in minutes and seconds (the screen's "1:05", "45s"), the rest as shown */
static void sp_value(int k)
{
    char t[16];
    knob_text(k, t);
    if (k == P_DRIFT) {
        uint32_t m = 0, s = 0, i;
        for (i = 0; t[i] >= '0' && t[i] <= '9'; i++)
            s = s * 10u + (uint32_t)(t[i] - '0');
        if (t[i] == ':') {
            m = s;
            s = 0;
            for (i++; t[i] >= '0' && t[i] <= '9'; i++)
                s = s * 10u + (uint32_t)(t[i] - '0');
        }
        if (m) {
            sp_int(m);
            sp_cat(m == 1u ? " minute" : " minutes");
            if (!s)
                return;
            sp_cat(" ");
        }
        sp_int(s);
        sp_cat(s == 1u ? " second" : " seconds");
        return;
    }
    sp_cat(t);
}
static void sp_knob(int view, int i)           /* "Swell 60": the name the page gives it, then its value */
{
    sp_cat(KNOB_LABEL[view][i]);
    sp_cat(" ");
    sp_value(VIEW_KNOB[view][i]);
}

static void sp_chord_q(int root, const char *q)   /* "E minor 7" */
{
    uint32_t i;
    sp_cat(EN_NOTE_NAME[root % 12]);
    sp_cat(" ");
    for (i = 0; i < NCHORD_Q; i++)
        if (sp_same(q, CHORD_Q[i][0])) {
            sp_cat(CHORD_Q[i][1]);
            return;
        }
    sp_cat(q);
}
static void sp_chord(void)                     /* the chord in the middle of the garden */
{
    char nm[16];
    const char *q = chord_now(nm), *r = EN_NOTE_NAME[en_chord_root % 12u];
    while (*r && *q == *r)
        q++, r++;
    sp_chord_q(en_chord_root % 12u, q);
}

/* the page: its name and its knobs; all: the header too (the piece, its key, the tempo, growing or resting) */
static void sp_page(int all)
{
    int i;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(VIEW_NAME[ui.view]);
    sp_cat(" page");
    for (i = 0; i < 4; i++) {
        sp_cat(i ? ", " : ": ");
        sp_knob(ui.view, i);
    }
    if (!all)
        return;
    sp_cat(". Piece ");
    sp_piece_name();
    sp_cat(", ");
    sp_cat(EN_NOTE_NAME[proj.par[P_ROOT]]);
    sp_cat(" ");
    sp_cat(mode_name());
    if (en_ext) {
        sp_cat(", tempo EXT");
    } else if (ui.view != V_GARDEN) {          /* (the Garden's first knob says it) */
        sp_cat(", tempo ");
        sp_int((uint32_t)proj.par[P_TEMPO]);
    }
    sp_cat(sp_tp.playing ? ", growing" : ", resting");
    if (ui.dirty)
        sp_cat(", not saved yet");
    if (ui.view == V_SETUP) {
        sp_cat(". CPU ");
        sp_int(plat_cpu_pct());
        sp_cat("%");
    }
    if (batt_words(batt())) {
        sp_cat(". ");
        sp_cat(batt_words(batt()));
    }
}

/* the garden: the chord and how far to the next, the scale from the root up ("F and F sharp": one letter's
 * two notes joined, so they are heard as two), the pulse sitting out */
static void sp_garden(void)
{
    uint32_t ap = pool_abs();
    int i, last = -1;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("Chord ");
    sp_chord();
    if (en_frozen) {
        sp_cat(", frozen");
    } else {
        sp_cat(", next chord ");
        sp_int((uint32_t)(fm_clampf(en_drift, 0.0f, 1.0f) * 100.0f + 0.5f));
        sp_cat("% of the way");
    }
    sp_cat(". Scale");
    for (i = 0; i < 12; i++) {
        int pc = (proj.par[P_ROOT] + i) % 12;
        if (ap >> pc & 1u) {
            sp_cat(last < 0 ? " " : EN_NOTE_NAME[last][0] == EN_NOTE_NAME[pc][0] ? " and " : ", ");
            sp_cat(EN_NOTE_NAME[pc]);
            last = pc;
        }
    }
    if (en_pulse_rest && proj.par[P_PULSE])
        sp_cat(". Pulse resting");
}

/* a help card: its button, then its lines ("ENV button. THE PAD. LEVEL, SWELL, BRIGHT, COLOUR") */
static void sp_line(const char *s)
{
    char p = sp_n ? sp_buf[sp_n - 1] : 0;
    if (*s == ' ')                             /* it goes on from the line before */
        s++;
    else if (p != ',' && p != ':')
        sp_cat(".");
    sp_cat(" ");
    sp_cat(s);
}
static void sp_help(void)
{
    const char *l[HELP_LINES];
    int n = help_lines(ui.help - 1, l), k;
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat(BTN_LABEL[ui.help - 1]);
    sp_cat(" button");
    for (k = 0; k < n; k++)
        sp_line(l[k]);
}

static void sp_piece_text(void)                /* "PIECE Departures, C# Ionian, tempo 60" */
{
    sp_n = 0;
    sp_buf[0] = 0;
    sp_cat("PIECE ");
    sp_piece_name();
    sp_cat(", ");
    sp_cat(EN_NOTE_NAME[proj.par[P_ROOT]]);
    sp_cat(" ");
    sp_cat(mode_name());
    sp_cat(", tempo ");
    sp_int((uint32_t)proj.par[P_TEMPO]);
}
static void sp_piece(void)
{
    if (!ann_on())
        return;
    sp_piece_text();
    ann_say(sp_buf, 0, ANN_NOW);
    sp_said = 1;
}

static uint32_t sp_chord_sig(void)
{
    char nm[16];
    const char *s = chord_now(nm);
    uint32_t h = 2166136261u;
    while (*s)
        h = hash(h, (uint8_t)*s++);
    return h;
}
static void sp_snap(void)
{
    int i;
    for (i = 0; i < 4; i++)
        sp.val[i] = (int16_t)knob_get(VIEW_KNOB[ui.view][i]);
    sp.view = ui.view;
    sp.help = ui.help;
    sp.ext = en_ext;
    sp.chord = sp_chord_sig();
}

static void speak(void)
{
    uint32_t now = plat_ms(), c;
    int where = ann_where(), i, changed = -1;
    if (!ann_on()) {
        sp.started = 0;
        sp_said = 0;
        return;
    }
    if (!sp.started || where) {                       /* everything on the screen, in two */
        sp.started = 1;
        sp_snap();
        if (ui.help) {
            sp_help();
            ann_say(sp_buf, 0, ANN_NOW);
            sp_page(1);
        } else {
            sp_page(1);
            ann_say(sp_buf, 0, ANN_NOW);
            sp_garden();
        }
        ann_say(sp_buf, 0, 0);
        sp_said = 0;
        return;
    }
    if (sp_said) {                                    /* a button said what it did (and what it changed) */
        sp_said = 0;
        sp_snap();
        return;
    }
    if (en_playing != sp_tp.playing && now - sp_tp.play_t > 150u) {   /* MIDI start / stop */
        sp_tp.playing = en_playing;
        ann_say(en_playing ? "GROWING" : "RESTING", 0, 0);
    }
    if (en_ext != sp.ext) {                           /* a MIDI clock arrived, or stopped */
        sp.ext = en_ext;
        sp_n = 0;
        sp_cat("Tempo ");
        if (en_ext)
            sp_cat("EXT");
        else
            sp_int((uint32_t)proj.par[P_TEMPO]);
        ann_say(sp_buf, 0, 0);
    }
    if (ui.help != sp.help) {                         /* a help card: at once */
        sp.help = ui.help;
        if (ui.help) {
            sp_help();
            ann_say(sp_buf, 0, ANN_NOW);
            return;
        }
    }
    if (ui.view != sp.view) {                         /* a new page: said when it settles */
        sp_snap();
        sp_page(0);
        ann_later(sp_buf, ANN_NOW, 200u, now);
        return;
    }
    for (i = 0; i < 4; i++) {                         /* a knob turning */
        int v = knob_get(VIEW_KNOB[ui.view][i]);
        if (v != sp.val[i]) {
            sp.val[i] = (int16_t)v;
            if (changed < 0)
                changed = i;
        }
    }
    if (changed >= 0) {
        sp_n = 0;
        sp_knob(ui.view, changed);
        ann_later(sp_buf, ANN_NOW, 120u, now);
    }
    c = sp_chord_sig();
    if (c != sp.chord) {                              /* the chord moved: queued, after what is being said */
        sp.chord = c;
        sp_n = 0;
        sp_cat("Chord ");
        sp_chord();
        ann_say(sp_buf, 0, 0);
    }
}

#ifdef PLAT_HOST
/* every page, knob value, help card, chord and message as a screen reader gets them (the "speakdump"
 * command): KIND <tab> the text sent (fm1-reader/tools/audit.mjs puts it in words with web/words/ and checks it) */
static void sp_print(const char *kind, const char *t) { printf("%s\t%s\n", kind, t); }
static void speak_dump(void)
{
    static const char *const MSG[][2] = {{"UPDATE MODE IN", "3.."}, {"UPDATE MODE", "CANCELLED"},
                                         {"NEXT CHORD", "ON THE BAR"}, {"NEXT CHORD", 0}, {"RESTING", 0},
                                         {"GROWING", 0}, {"FREEZE", "ON"}, {"FREEZE", "OFF"}, {"SAVED", 0}};
    static const char *const WARN[][2] = {{"THE ROOT STAYS", "(SETUP)"}, {"3 NOTES", "AT LEAST"},
                                          {"NOT SAVED", "FLASH ERROR"}};
    project_t keep = proj;
    uint8_t keep_view = ui.view, keep_help = ui.help, keep_dirty = ui.dirty, keep_play = sp_tp.playing;
    uint8_t keep_ext = en_ext, keep_frozen = en_frozen, keep_rest = en_pulse_rest;
    int v, i, x, lo, hi;
    char t[48];
    for (v = 0; v < NVIEWS; v++) {
        ui.view = (uint8_t)v;
        sp_page(0);
        sp_print("SCREEN", sp_buf);
        for (i = 0; i < 4; i++) {
            int k = VIEW_KNOB[v][i];
            knob_range(k, &lo, &hi);
            for (x = lo; x <= hi; x++) {
                if (k < P_NPARAMS)
                    proj.par[k] = (int16_t)x;
                else
                    proj.leds = (uint8_t)x;
                sp_n = 0;
                sp_knob(v, i);
                sp_print("KNOB", sp_buf);
            }
            proj = keep;
        }
    }
    for (x = 0; x < 8; x++) {                         /* WHERE: growing, resting, unsaved, a clock, frozen, custom */
        ui.view = (uint8_t)(x * 3 % NVIEWS);
        sp_tp.playing = (uint8_t)(x & 1);
        ui.dirty = (uint8_t)(x >> 1 & 1);
        en_ext = (uint8_t)(x == 3);
        en_frozen = (uint8_t)(x == 5);
        en_pulse_rest = (uint8_t)(x == 2);
        proj.pool = x == 6 ? 0xFFFu : x == 7 ? 0x91u : keep.pool;
        proj.par[P_ROOT] = (int16_t)(x * 5 % 12);
        sp_page(1);
        sp_print("WHERE", sp_buf);
        sp_garden();
        sp_print("WHERE", sp_buf);
    }
    proj = keep;
    ui.dirty = keep_dirty;
    sp_tp.playing = keep_play;
    en_ext = keep_ext;
    en_frozen = keep_frozen;
    en_pulse_rest = keep_rest;
    ui.view = keep_view;
    for (i = 0; i < NB; i++) {
        const char *l[HELP_LINES];
        if (!help_lines(i, l))
            continue;
        ui.help = (uint8_t)(i + 1);
        sp_help();
        sp_print("HELP", sp_buf);
    }
    ui.help = keep_help;
    for (x = 0; x < 12; x++)
        for (i = 0; i < (int)NCHORD_Q; i++) {
            sp_n = 0;
            sp_cat("Chord ");
            sp_chord_q(x, CHORD_Q[i][0]);
            sp_print("CHORD", sp_buf);
        }
    for (i = 0; i < (int)(sizeof MSG / sizeof MSG[0]); i++) {
        msg_text(MSG[i][0], MSG[i][1], t);
        sp_print("MSG", t);
    }
    for (i = 0; i < (int)(sizeof WARN / sizeof WARN[0]); i++) {
        msg_text(WARN[i][0], WARN[i][1], t);
        sp_print("WARN", t);
    }
    for (x = 0; x < 12; x++) {
        msg_text("ADDED", EN_NOTE_NAME[x], t);
        sp_print("MSG", t);
        msg_text("REMOVED", EN_NOTE_NAME[x], t);
        sp_print("MSG", t);
    }
    for (x = 0; x < EN_NMODES; x++) {
        msg_text("MODE", EN_MODE_NAME[x], t);
        sp_print("MSG", t);
    }
    for (x = -2; x <= 2; x++) {
        char o[8];
        en_param_text(P_BOCT, x, o);
        msg_text("BELL OCTAVE", o, t);
        sp_print("MSG", t);
    }
    for (x = 30; x <= 120; x += 45) {
        char o[8];
        itoa_u((uint32_t)x, o);
        msg_text("TEMPO", o, t);
        sp_print("MSG", t);
    }
    for (x = 0; x < NPIECES; x++) {
        project_piece(x);
        sp_piece_text();
        sp_print("MSG", sp_buf);
        msg_text("RESET", piece_name(x), t);
        sp_print("MSG", t);
    }
    proj = keep;
    sp_print("MSG", "Tempo EXT");
    sp_print("MSG", "Tempo 72");
    for (x = 0; x <= 4; x++)                          /* the battery, at the end of WHERE's first part */
        sp_print("WHERE", batt_words(x));
}
#endif

void ui_init(void)
{
    memset(&ui, 0, sizeof ui);
    ui.touched = -1;
    ui.mode = UI_DEFAULT;
    ui.pixel_started = plat_ms();
    lcd_fill(0, 0, 240, 240, K_BG);
    if (!en_playing)
        en_play(1);                              /* it grows from the start */
    sp_tp.playing = 1;
    sp_tp.play_t = plat_ms();
}

static void sleep_tick(void)
{
    if (!ui.sleep_active || (int32_t)(plat_ms() - ui.sleep_until) < 0)
        return;
    ui.sleep_active = 0;
    sp_tp.playing = 0;
    sp_tp.play_t = plat_ms();
    en_play(0);
    say("RESTING", "SLEEP TIMER");
}

void ui_frame(void)
{
    input();
    sleep_tick();
    autosave();
    draw_main();
    leds();
    speak();
    ann_tick(plat_ms());
    ui.frame++;
}

void ui_input_only(void) { input(); }
