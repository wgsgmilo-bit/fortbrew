#ifndef FB_GAME_INTERNAL_H
#define FB_GAME_INTERNAL_H

#include "fortbrew.h"
#include "fb.h"
#include "render.h"
#include "hero.h"
#include "net.h"
#include <stdint.h>

#define FB_MAX_PLAYERS 8
#define FB_MAX_HOUSES 9
#define FB_MAX_PROPS 52
#define FB_MAX_CHESTS 12
#define FB_MAX_BUILDS 48
#define FB_MAX_COLLIDERS 72
#define FB_MAX_TRACERS 24
#define FB_MAX_PARTICLES 120
#define FB_MAX_FLOATERS 16
#define FB_MAX_FEED 5
#define FB_MAX_SERVERS 7
#define FB_MAP_HALF 48.0f
#define FB_PLAY_HALF 45.5f
#define FB_INVITE_CODE_LEN 4

enum { CP_NONE = 0, CP_BROWSE, CP_HOST, CP_JOIN };
enum { BOT_ROAM = 0, BOT_FIGHT = 1, BOT_LOOT = 2, BOT_FLEE = 3 };

typedef struct HouseDef {
    float cx, cz, w, d;
    int door; /* 0=+Z, 1=-Z, 2=+X, 3=-X */
    uint16_t wall, roof, floor;
} HouseDef;

typedef struct Collider {
    float x0, x1, z0, z1, top;
    uint16_t color;
} Collider;

typedef struct Prop {
    int active, kind; /* 0 tree, 1 rock */
    float x, z, r, hp, maxhp;
    float seed;
} Prop;

typedef struct Chest {
    float x, z;
    int opened;
    float opening;
    int idx;
} Chest;

typedef struct Build {
    int active;
    int axis; /* 0 = wall spans X, 1 = wall spans Z */
    float x0, x1, z0, z1, cx, cz, hp, maxhp;
    int owner;
    int indestructible;
    uint16_t color;
    char owner_id[24];
} Build;

typedef struct Player {
    int active, is_bot, is_remote;
    char name[20];
    char net_id[24];
    int style;
    float x, z, yaw;
    float hp, shield;
    int alive;
    int rarity, ammo;
    float fire_cd, reload_t;
    int wood;
    float anim_phase, anim_amt, hop, hop_v;
    float hit_flash, firing_anim, swing_anim;
    float foot_timer;
    int score;
    /* Bots */
    int bot_mode, bot_target, bot_chest;
    float bot_think, bot_goal_x, bot_goal_z, bot_fire_cd, bot_strafe, bot_strafe_t, damage_taken, bot_build_cd;
    int bot_last_attacker;
    /* Online remotes */
    float rx, rz, ryaw;       /* interpolated render position */
    float tx, tz, tyaw;       /* latest snapshot target */
    int snap_firing, snap_anim_x100, snap_count;
    uint32_t net_seen_ms;     /* local clock of last message */
    uint32_t net_ts;          /* wall-clock timestamp for presence */
    int net_host;
    int dead_seen;            /* retained dead message already processed */
} Player;

typedef struct Tracer {
    int active;
    float ax, ay, az, bx, by, bz, life, maxlife;
    uint16_t color;
} Tracer;

typedef struct Particle {
    int active;
    float x, y, z, vx, vy, vz, life, maxlife, size;
    uint16_t color;
} Particle;

typedef struct Floater {
    int active;
    float x, y, z, life;
    char text[12];
    uint16_t color;
} Floater;

typedef struct FeedItem {
    char text[52];
    float life;
    uint16_t color;
} FeedItem;

typedef struct ServerEntry {
    int used;
    char code[8];
    char name[36];
    int players, maxp, state;
    uint32_t ts;
    uint32_t seen_ms;
    char host_id[24];
} ServerEntry;

typedef struct Storm {
    float cx, cz, r, dps;
    int phase;
    float left;
    int shrinking;
} Storm;

typedef struct Game {
    GameState state;
    float state_time, clock, clock_ms;
    GameInput input, prev_input;
    uint32_t pressed;
    float dt;
    float fade;

    /* Menu / settings */
    int title_sel;
    int outfit, outfit_sel;
    int help_page;
    uint32_t net_salt;

    /* Attract scene */
    float attract_t;

    /* World */
    HouseDef houses[FB_MAX_HOUSES];
    int house_count;
    Collider colliders[FB_MAX_COLLIDERS];
    int collider_count;
    Prop props[FB_MAX_PROPS];
    int prop_count;
    Chest chests[FB_MAX_CHESTS];
    int chest_count;
    Build builds[FB_MAX_BUILDS];

    /* Match */
    int online;
    float match_time;
    uint32_t match_seed;
    Player players[FB_MAX_PLAYERS];
    int player_count;
    Storm storm;
    float storm_audio_cd;

    Tracer tracers[FB_MAX_TRACERS];
    Particle particles[FB_MAX_PARTICLES];
    Floater floaters[FB_MAX_FLOATERS];
    FeedItem feed[FB_MAX_FEED];
    int feed_head;

    float cam_yaw, cam_elev, cam_shake;
    int spectating;
    float hit_marker_t;
    int hit_marker_kill;
    char banner[72];
    float banner_t;
    uint16_t banner_color;
    float storm_warning_cd;

    /* Result */
    int result_win;
    int result_kills;
    int result_placement;
    char result_title[32];
    char result_sub[72];
    int result_online;
    float result_disconnect_timer;
    int result_cleanup_done;

    /* Online connect + browser */
    int connect_purpose;
    char join_code[8];
    char self_id[24];
    char player_name[20];
    ServerEntry servers[FB_MAX_SERVERS];
    int server_count;
    int browser_sel;
    char status_msg[80];
    float status_t;

    /* Online room */
    int is_host;
    int online_phase; /* 0 lobby, 1 playing, 2 ended */
    char room_code[8];
    char room_name[36];
    int room_name_idx;
    char host_id[24];
    char winner_id[24];
    uint32_t online_seed;
    uint32_t online_elapsed_ms;
    uint32_t last_presence_ms, last_server_ms, last_game_ms, last_snap_ms, last_publish_check;
    uint32_t game_last_rx_ms, game_rx_count;
    uint32_t hit_seq;
    float client_sync_delay;
    float storm_flash_t;
} Game;

extern Game g;
extern uint32_t g_net_salt;

/* Shared helpers (game.c). */
float fb_clampf(float v, float lo, float hi);
float fb_lerp_angle(float a, float b, float t);
const char *fb_rarity_name(int rarity);
uint16_t fb_rarity_color(int rarity);
void fb_set_banner(const char *text, uint16_t color, float time);
void fb_add_feed(const char *text, uint16_t color);
void fb_spawn_particles(float x, float y, float z, uint16_t color, int count, float speed);
void fb_spawn_tracer(float ax, float ay, float az, float bx, float by, float bz, uint16_t color, float life);
void fb_spawn_floater(float x, float y, float z, const char *text, uint16_t color);
int fb_ray_block(float ox, float oz, float dx, float dz, float maxd, int ignore_index, int *hit_build);
int fb_point_blocked(float x, float z, float radius, int for_shot);

/* Renderer (game_render.c). */
void game_render_attract(float t, int style);
void game_render_playfield(void);
void game_render_hud(void);
void game_render_title(void);
void game_render_outfits(void);
void game_render_help(void);
void game_render_connecting(void);
void game_render_browser(void);
void game_render_lobby(void);
void game_render_result(void);
float fb_camera_target_x_shift(void);

/* Shared match setup (game.c). */
uint32_t fb_hash_str(const char *s, uint32_t seed);
void fb_world_prepare_match(void);
void fb_spawn_from_seed(uint32_t seed, const char *id, float *x, float *z);
void fb_finish_match(int win, const char *title, const char *sub);
void fb_start_offline_match(void);
uint32_t fb_random_u32(void);
void fb_storm_eval(uint32_t seed, float t, Storm *out);
void fb_set_net_salt(uint32_t s);

/* Online session (game_online.c). */
void online_start_connect(int purpose, const char *code);
void online_update_connecting(void);
void online_update_browser(void);
void online_update_lobby(void);
void online_update_playing(void);
void online_handle_result(void);
void online_leave_room(void);
void online_start_host_match(void);
void online_reset_room_players(void);

#endif
