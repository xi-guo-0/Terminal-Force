// Basic ncurses TUI platformer: tile map + gravity + jump
#include <curses.h>
#include <math.h>
#include <stdbool.h>

#define MAP_W 120
#define MAP_H 28

// Player bounds are treated as a small AABB within a tile
static const float P_HX = 0.30f; // half width in tiles
static const float P_HY = 0.45f; // half height in tiles

static const float GRAVITY = 20.0f;        // tiles/s^2
static const float JUMP_VELOCITY = 16.0f;  // tiles/s upward
static const float MAX_FALL_SPEED = 20.0f; // tiles/s

typedef struct {
  int w, h;           // screen size (chars)
  int running;        // loop flag
  float px, py;       // player position (world tiles)
  float vx, vy;       // player velocities (tiles/s)
  int camx, camy;     // camera top-left (world tiles)
  int view_w, view_h; // drawable area inside border
  bool on_ground;     // grounded state
  int intent_dir;     // last horizontal intent: -1, 0, +1
  int intent_timer;   // frames to keep intent (buffer for simultaneous jump)
} Game;

static char g_map[MAP_H][MAP_W];

static int clampi(int v, int lo, int hi) {
  if (v < lo)
    return lo;
  if (v > hi)
    return hi;
  return v;
}

static float clampf(float v, float lo, float hi) {
  if (v < lo)
    return lo;
  if (v > hi)
    return hi;
  return v;
}

static void build_level(void) {
  for (int y = 0; y < MAP_H; ++y) {
    for (int x = 0; x < MAP_W; ++x) {
      g_map[y][x] = ' ';
    }
  }

  // World bounds
  for (int x = 0; x < MAP_W; ++x) {
    g_map[MAP_H - 1][x] = '#';
  }
  for (int y = 0; y < MAP_H; ++y) {
    g_map[y][0] = '#';
    g_map[y][MAP_W - 1] = '#';
  }

  // A few platforms
  for (int x = 6; x < 35; ++x)
    g_map[MAP_H - 6][x] = '#';
  for (int x = 40; x < 75; ++x)
    g_map[MAP_H - 10][x] = '#';
  for (int x = 75; x < 95; ++x)
    g_map[MAP_H - 14][x] = '#';
  for (int x = 20; x < 35; ++x)
    g_map[MAP_H - 14][x] = '#';
}

static bool is_solid(int tx, int ty) {
  if (tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H)
    return true;
  char c = g_map[ty][tx];
  return (c == '#');
}

static bool rect_hits_solid(float cx, float cy, float hx, float hy) {
  // Shrink AABB slightly so exact edge contacts don't count as penetration
  const float eps = 1e-4f;
  int x0 = (int)floorf(cx - hx + eps);
  int x1 = (int)floorf(cx + hx - eps);
  int y0 = (int)floorf(cy - hy + eps);
  int y1 = (int)floorf(cy + hy - eps);
  for (int y = y0; y <= y1; ++y) {
    for (int x = x0; x <= x1; ++x) {
      if (is_solid(x, y))
        return true;
    }
  }
  return false;
}

static bool is_on_ground(float px, float py) {
  float probe_y = py + P_HY + 0.05f;
  int y = (int)probe_y;
  int x0 = (int)(px - P_HX);
  int x1 = (int)(px + P_HX);
  for (int x = x0; x <= x1; ++x) {
    if (is_solid(x, y))
      return true;
  }
  return false;
}

static void game_init(Game *g) {
  getmaxyx(stdscr, g->h, g->w);
  g->running = 1;
  g->px = 2.0f;
  g->py = (float)(MAP_H - 5);
  g->vx = 0.0f;
  g->vy = 0.0f;
  g->camx = 0;
  g->camy = 0;
  g->view_w = g->w - 2;
  g->view_h = g->h - 2;
  g->on_ground = false;
  g->intent_dir = 0;
  g->intent_timer = 0;

  build_level();
}

// Horizontal sweep-and-resolve against solid tiles
static void resolve_horizontal(Game *g, float dt) {
  float new_px = g->px + g->vx * dt;
  if (g->vx > 0.0f) {
    int right = (int)floorf(new_px + P_HX);
    int y0 = (int)floorf(g->py - P_HY + 1e-4f);
    int y1 = (int)floorf(g->py + P_HY - 1e-4f);
    bool blocked = false;
    for (int y = y0; y <= y1; ++y) {
      if (is_solid(right, y)) {
        blocked = true;
        break;
      }
    }
    if (blocked) {
      new_px = (float)right - P_HX - 1e-4f;
      g->vx = 0.0f;
    }
  } else if (g->vx < 0.0f) {
    int left = (int)floorf(new_px - P_HX);
    int y0 = (int)floorf(g->py - P_HY + 1e-4f);
    int y1 = (int)floorf(g->py + P_HY - 1e-4f);
    bool blocked = false;
    for (int y = y0; y <= y1; ++y) {
      if (is_solid(left, y)) {
        blocked = true;
        break;
      }
    }
    if (blocked) {
      new_px = (float)(left + 1) + P_HX + 1e-4f;
      g->vx = 0.0f;
    }
  }
  g->px = clampf(new_px, P_HX, (float)MAP_W - 1 - P_HX);
}

static void handle_input(Game *g) {
  bool jump_pressed = false;
  int move_dir = 0; // -1 left, +1 right

  int ch;
  while ((ch = getch()) != ERR) {
    switch (ch) {
    case 'q':
    case 'Q':
      g->running = 0;
      break;
    case KEY_LEFT:
    case 'a':
    case 'A':
      move_dir = -1;
      break;
    case KEY_RIGHT:
    case 'd':
    case 'D':
      move_dir = +1;
      break;
    case 'k':
    case 'K':
      jump_pressed = true;
      break;
    default:
      break;
    }
  }

  // Buffer horizontal intent briefly to allow simultaneous K + direction
  if (move_dir != 0) {
    g->intent_dir = move_dir;
    g->intent_timer = 10; // ~166ms at 60 FPS
  }

  // Jump if grounded
  if (jump_pressed && g->on_ground) {
    g->vy = -JUMP_VELOCITY;
    g->on_ground = false;
    // Inject horizontal launch if there was recent directional intent
    if (g->intent_timer > 0 && g->intent_dir != 0) {
      g->vx = 12.0f * (float)g->intent_dir;
    }
  }
}

static void update(Game *g) {
  // Fixed timestep ~60 FPS
  const float dt = 1.0f / 60.0f;
  if (g->intent_timer > 0)
    g->intent_timer--;

  // Horizontal acceleration/drag
  const float MAX_RUN = 14.0f;     // tiles/sec
  const float ACC_GROUND = 100.0f; // tiles/sec^2 (snappy)
  const float ACC_AIR = 60.0f;     // tiles/sec^2 (air control)
  const float FRICTION = 50.0f;    // tiles/sec^2 (ground decel)

  int axis = (g->intent_timer > 0) ? g->intent_dir : 0;
  float acc = g->on_ground ? ACC_GROUND : ACC_AIR;
  if (axis != 0) {
    g->vx += acc * dt * (float)axis;
    if (g->vx > MAX_RUN)
      g->vx = MAX_RUN;
    if (g->vx < -MAX_RUN)
      g->vx = -MAX_RUN;
  } else if (g->on_ground) {
    // Apply friction toward 0 when no input and grounded
    if (g->vx > 0) {
      g->vx -= FRICTION * dt;
      if (g->vx < 0)
        g->vx = 0;
    } else if (g->vx < 0) {
      g->vx += FRICTION * dt;
      if (g->vx > 0)
        g->vx = 0;
    }
  }

  // Gravity
  g->vy += GRAVITY * dt;
  if (g->vy > MAX_FALL_SPEED)
    g->vy = MAX_FALL_SPEED;

  // Horizontal movement with collision resolution
  resolve_horizontal(g, dt);

  // Vertical movement with collision resolution
  float new_py = g->py + g->vy * dt;
  if (g->vy > 0) { // moving down
    int y_bottom = (int)(new_py + P_HY);
    int x0 = (int)(g->px - P_HX);
    int x1 = (int)(g->px + P_HX);
    bool blocked = false;
    for (int x = x0; x <= x1; ++x) {
      if (is_solid(x, y_bottom)) {
        blocked = true;
        break;
      }
    }
    if (blocked) {
      new_py = (float)y_bottom - P_HY; // place on surface
      g->vy = 0.0f;
      g->on_ground = true;
    } else {
      g->on_ground = false;
    }
  } else if (g->vy < 0) { // moving up
    int y_top = (int)(new_py - P_HY);
    int x0 = (int)(g->px - P_HX);
    int x1 = (int)(g->px + P_HX);
    bool blocked = false;
    for (int x = x0; x <= x1; ++x) {
      if (is_solid(x, y_top)) {
        blocked = true;
        break;
      }
    }
    if (blocked) {
      new_py = (float)(y_top + 1) + P_HY; // place just below ceiling
      g->vy = 0.0f;
    }
    // on_ground unchanged here
  } else {
    // vy == 0, update grounded state via probe
    g->on_ground = is_on_ground(g->px, g->py);
  }

  // Clamp to world
  new_py = clampf(new_py, P_HY, (float)MAP_H - 1 - P_HY);
  g->py = new_py;
}

static void render(Game *g) {
  // Update screen dims and view size each frame (resizes)
  getmaxyx(stdscr, g->h, g->w);
  g->view_w = (g->w > 2) ? g->w - 2 : 0;
  g->view_h = (g->h > 2) ? g->h - 2 : 0;

  // Camera follows player
  g->camx = clampi((int)(g->px) - g->view_w / 2, 0,
                   (MAP_W > g->view_w ? MAP_W - g->view_w : 0));
  g->camy = clampi((int)(g->py) - g->view_h / 2, 0,
                   (MAP_H > g->view_h ? MAP_H - g->view_h : 0));

  erase();
  box(stdscr, 0, 0);
  mvprintw(0, 2, "Terminal-Force | Move: A/D | Jump: K | Quit: Q ");

  if (g->view_w <= 0 || g->view_h <= 0) {
    refresh();
    return;
  }

  // Draw visible slice of map
  for (int sy = 0; sy < g->view_h; ++sy) {
    int wy = g->camy + sy;
    if (wy < 0 || wy >= MAP_H)
      continue;
    for (int sx = 0; sx < g->view_w; ++sx) {
      int wx = g->camx + sx;
      if (wx < 0 || wx >= MAP_W)
        continue;
      char c = g_map[wy][wx];
      mvaddch(1 + sy, 1 + sx, c);
    }
  }

  // Draw player at floored world coords so it appears above tiles
  int spx = (int)floorf(g->px) - g->camx + 1;
  int spy = (int)floorf(g->py) - g->camy + 1;
  if (spx >= 1 && spx < g->w - 1 && spy >= 1 && spy < g->h - 1) {
    mvaddch(spy, spx, '@');
  }

  // Grounded indicator
  mvprintw(g->h - 1, 2, g->on_ground ? "GROUND" : "AIR   ");

  refresh();
}

int main(void) {
  // Initialize ncurses
  initscr();             // start curses mode
  noecho();              // don't echo typed characters
  cbreak();              // disable line buffering
  keypad(stdscr, TRUE);  // enable function/arrow keys
  curs_set(0);           // hide cursor
  nodelay(stdscr, TRUE); // non-blocking input for getch()

  Game game;
  game_init(&game);

  // Main loop: input → update → render → sleep
  while (game.running) {
    handle_input(&game);
    update(&game);
    render(&game);
    napms(16); // ~60 FPS pacing
  }

  // Cleanup
  nodelay(stdscr, FALSE);
  endwin();
  return 0;
}
