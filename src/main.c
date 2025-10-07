#include <curses.h>

typedef struct {
  int w, h;    // screen size
  int running; // loop flag
  int px, py;  // player position
} Game;

static int clamp(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static void game_init(Game *g) {
  getmaxyx(stdscr, g->h, g->w);
  g->running = 1;
  g->px = g->w / 2;
  g->py = g->h / 2;
}

static void handle_input(Game *g) {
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
      g->px -= 1;
      break;
    case KEY_RIGHT:
    case 'd':
    case 'D':
      g->px += 1;
      break;
    case KEY_UP:
    case 'w':
    case 'W':
      g->py -= 1;
      break;
    case KEY_DOWN:
    case 's':
    case 'S':
      g->py += 1;
      break;
    default:
      break;
    }
  }

  // Keep player within the inner area (inside the border)
  g->px = clamp(g->px, 1, g->w - 2);
  g->py = clamp(g->py, 1, g->h - 2);
}

static void update(Game *g) {
  // Placeholder for game state updates (timers, physics, AI, etc.)
  (void)g;
}

static void render(const Game *g) {
  erase();
  box(stdscr, 0, 0);
  mvprintw(0, 2, " Terminal-Force | Move: Arrows/WASD | Quit: Q ");
  mvaddch(g->py, g->px, '@');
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
