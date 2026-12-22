/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Charles Vestal */
/* AMB-1 project: one flash object (OBJ_PROJ). A project of another format, or none, gives the
 * defaults. Part of the unity build, after app.h.
 *
 * The pieces (their recipes are the engine's, en_piece): each keeps its own settings as you leave it;
 * Tune and MIDI out are global. */
project_t proj;

const char *piece_name(int i)
{
    return (unsigned)i < NPIECES && proj.piece_name[i][0] ? proj.piece_name[i] : en_piece_name(i);
}

static void piece_name_default(int i)
{
    const char *n = en_piece_name(i);
    int k;
    for (k = 0; k < PIECE_NAME_MAX && n[k]; k++)
        proj.piece_name[i][k] = n[k] >= 'a' && n[k] <= 'z' ? (char)(n[k] - ('a' - 'A')) : n[k];
    while (k < 16)
        proj.piece_name[i][k++] = 0;
}

static int global_par(int p) { return p == P_TUNE || p == P_MIDI; }

static void recipe(int i, slot_t *s) { en_piece(i, s->par, &s->pool); }

static void take(const slot_t *s)                /* a piece's settings into play, the globals kept */
{
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        if (!global_par(p))
            proj.par[p] = s->par[p];
    proj.pool = s->pool;
}

static void keep(void)                           /* the piece playing, into its slot */
{
    int p;
    for (p = 0; p < P_NPARAMS; p++)
        proj.slot[proj.piece].par[p] = proj.par[p];
    proj.slot[proj.piece].pool = proj.pool;
}

void project_defaults(void)
{
    int i;
    memset(&proj, 0, sizeof proj);
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    for (i = 0; i < NPIECES; i++)
        recipe(i, &proj.slot[i]);
    for (i = 0; i < P_NPARAMS; i++)
        proj.par[i] = en_param_info(i)->def;
    take(&proj.slot[0]);
    proj.leds = 1;
    proj.macro[0] = P_PAD;
    proj.macro[1] = P_BELLS;
    proj.macro[2] = P_BASS;
    proj.macro[3] = P_PULSE;
    for (i = 0; i < NPIECES; i++)
        piece_name_default(i);
}

static int pool_ok(uint32_t p)                   /* the root and at least two more notes */
{
    int n = 0, i;
    for (i = 0; i < 12; i++)
        n += (int)(p >> i & 1u);
    return (p & 1u) && !(p >> 12) && n >= 3;
}

static int pars_ok(const int16_t *par)
{
    int i;
    for (i = 0; i < P_NPARAMS; i++) {
        const en_param_t *p = en_param_info(i);
        if (par[i] < p->lo || par[i] > p->hi)
            return 0;
    }
    return 1;
}

static int project_valid(void)                  /* an older format: the recipes again */
{
    int i;
    if (proj.magic != PROJ_MAGIC || !pool_ok(proj.pool) || !pars_ok(proj.par))
        return 0;
    if (proj.format != PROJ_FORMAT || proj.piece >= NPIECES)
        return 0;
    for (i = 0; i < NPIECES; i++)
        if (!pool_ok(proj.slot[i].pool) || !pars_ok(proj.slot[i].par))
            return 0;
    for (i = 0; i < 4; i++)
        if (proj.macro[i] >= P_NPARAMS)
            return 0;
    for (i = 0; i < 4; i++)
        for (int j = i + 1; j < 4; j++)
            if (proj.macro[i] == proj.macro[j])
                return 0;
    for (i = 0; i < NPIECES; i++) {
        int k;
        for (k = 0; k < 15 && proj.piece_name[i][k]; k++)
            if (!((proj.piece_name[i][k] >= 'A' && proj.piece_name[i][k] <= 'Z') ||
                  (proj.piece_name[i][k] >= '0' && proj.piece_name[i][k] <= '9') ||
                  proj.piece_name[i][k] == ' '))
                return 0;
        if (k == 0 || proj.piece_name[i][k])
            return 0;
    }
    return 1;
}

/* format 3 (0.9 before the layer pages): 23 settings a piece. Carried over: each piece's own, the
 * new ones from its recipe */
#define V3_NPARAMS (P_PADTONE + 1)
#define OLD_NPIECES 8
typedef struct {
    int16_t par[V3_NPARAMS];
    uint16_t pool;
} slot_v3_t;
typedef struct {
    uint32_t magic, format;
    int16_t par[V3_NPARAMS];
    uint16_t pool;
    uint8_t leds, piece, rsv0[2];
    slot_v3_t slot[OLD_NPIECES];
    uint8_t rsv[16];
} project_v3_t;

typedef struct {
    uint32_t magic, format;
    int16_t par[P_NPARAMS];
    uint16_t pool;
    uint8_t leds, piece, rsv0[2];
    slot_t slot[OLD_NPIECES];
    uint8_t rsv[16];
} project_v4_t;

typedef struct {
    uint32_t magic, format;
    int16_t par[P_NPARAMS];
    uint16_t pool;
    uint8_t leds, piece, rsv0[2];
    slot_t slot[OLD_NPIECES];
    uint8_t macro[4];
    char piece_name[OLD_NPIECES][16];
    uint8_t rsv[16];
} project_v5_t;

static void from_v3(const project_v3_t *o)
{
    slot_t r;
    int i, p;
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    proj.pool = o->pool;
    proj.leds = o->leds;
    proj.piece = o->piece;
    memset(proj.rsv, 0, sizeof proj.rsv);
    proj.macro[0] = P_PAD;
    proj.macro[1] = P_BELLS;
    proj.macro[2] = P_BASS;
    proj.macro[3] = P_PULSE;
    for (i = 0; i < OLD_NPIECES; i++) {
        recipe(i, &r);
        for (p = 0; p < P_NPARAMS; p++)
            proj.slot[i].par[p] = p < V3_NPARAMS ? o->slot[i].par[p] : r.par[p];
        proj.slot[i].pool = o->slot[i].pool;
        piece_name_default(i);
    }
    recipe(proj.piece, &r);
    for (p = 0; p < P_NPARAMS; p++)
        proj.par[p] = p < V3_NPARAMS ? o->par[p] : r.par[p];
}

static void from_v4(const project_v4_t *o)
{
    int i, p;
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    proj.pool = o->pool;
    proj.leds = o->leds;
    proj.piece = o->piece;
    memset(proj.rsv, 0, sizeof proj.rsv);
    proj.macro[0] = P_PAD;
    proj.macro[1] = P_BELLS;
    proj.macro[2] = P_BASS;
    proj.macro[3] = P_PULSE;
    for (i = 0; i < OLD_NPIECES; i++) {
        for (p = 0; p < P_NPARAMS; p++)
            proj.slot[i].par[p] = o->slot[i].par[p];
        proj.slot[i].pool = o->slot[i].pool;
        piece_name_default(i);
    }
    for (p = 0; p < P_NPARAMS; p++)
        proj.par[p] = o->par[p];
}

static void from_v5(const project_v5_t *o)
{
    memcpy(proj.par, o->par, sizeof o->par);
    proj.pool = o->pool;
    proj.leds = o->leds;
    proj.piece = o->piece;
    memcpy(proj.slot, o->slot, sizeof o->slot);
    memcpy(proj.macro, o->macro, sizeof o->macro);
    memcpy(proj.piece_name, o->piece_name, sizeof o->piece_name);
}

int project_load(void)
{
    static union {
        project_t now;
        project_v5_t v5;
        project_v4_t v4;
        project_v3_t v3;
    } buf;
    int n;
    memset(&buf, 0, sizeof buf);
    n = plat_store_load(OBJ_PROJ, &buf, sizeof buf);
    project_defaults();
    if (n == (int)sizeof buf.v5 && buf.now.magic == PROJ_MAGIC && buf.now.format == 5u && buf.v5.piece < OLD_NPIECES)
        from_v5(&buf.v5);
    else if (n == (int)sizeof buf.v4 && buf.now.magic == PROJ_MAGIC && buf.now.format == 4u && buf.v4.piece < OLD_NPIECES)
        from_v4(&buf.v4);
    else if (n == (int)sizeof buf.v3 && buf.now.magic == PROJ_MAGIC && buf.now.format == 3u && buf.v3.piece < OLD_NPIECES)
        from_v3(&buf.v3);
    else if (n == (int)sizeof buf.now) {
        proj = buf.now;
        if (proj.format == 6u && proj.magic == PROJ_MAGIC) {
            int i;
            char placeholder[] = "NEW1";
            proj.format = PROJ_FORMAT;
            for (i = OLD_NPIECES; i < NPIECES; i++) {
                placeholder[3] = (char)('1' + i - OLD_NPIECES);
                if (!memcmp(proj.piece_name[i], placeholder, sizeof placeholder))
                    piece_name_default(i);
            }
        }
    } else
        return -1;
    if (project_valid()) {
        int i;
        for (i = 0; i < NPIECES; i++)
            proj.piece_name[i][PIECE_NAME_MAX] = 0;
        return 0;
    }
    project_defaults();
    return -1;
}

int project_save(void)
{
    keep();
    return plat_store_save(OBJ_PROJ, &proj, sizeof proj);
}

void project_piece(int i)
{
    keep();
    proj.piece = (uint8_t)((i % NPIECES + NPIECES) % NPIECES);
    take(&proj.slot[proj.piece]);
}

void project_piece_reset(void)
{
    slot_t s;
    recipe(proj.piece, &s);
    take(&s);
}

void project_piece_name_reset(int i)
{
    if ((unsigned)i >= NPIECES)
        return;
    piece_name_default(i);
}

void project_piece_reset_slot(int i)
{
    slot_t s;
    if ((unsigned)i >= NPIECES)
        return;
    recipe(i, &s);
    proj.slot[i] = s;
    project_piece_name_reset(i);
    if (i == proj.piece)
        take(&s);
}

void project_piece_randomize(int i)
{
    static uint32_t sequence;
    uint32_t rng;
    slot_t *s;
    int p;
    if ((unsigned)i >= NPIECES)
        return;
    if (i == proj.piece)
        keep();
    s = &proj.slot[i];
    sequence += 0x9E3779B9u;
    rng = plat_ms() ^ sequence;
    if (!rng)
        rng = 0x9E3779B9u;
    for (p = 0; p < P_NPARAMS; p++) {
        const en_param_t *info = en_param_info(p);
        int count = info->hi - info->lo;
        int v;
        if (global_par(p) || count <= 0)
            continue;
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        v = info->lo + (int)(rng % (uint32_t)count);
        if (v >= s->par[p])
            v++;
        s->par[p] = (int16_t)v;
    }
    s->pool = EN_MODE_POOL[s->par[P_MODE]];
    if (i == proj.piece)
        take(s);
}

void project_apply(void)
{
    int i;
    for (i = 0; i < P_NPARAMS; i++)
        en_set(i, proj.par[i]);
    en_pool(proj.pool);
}
