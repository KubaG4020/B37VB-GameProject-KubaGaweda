/*
 * ===========================================================================
 *  tetris.c  -  Tetris Clone
 * ===========================================================================
 *
 *  A Tetris inspired game written in C using the Raylib library for graphics and input.
 *
 *  Features:
 *    - Classic NES-style Tetris gameplay and scoring
 *    - Ghost piece showing where the current piece will land
 *    - Next-piece preview panel
 *    - Hold piece mechanic
 *    - Delayed Auto Shift (DAS) for smooth left/right movement
 *    - Line-clear flash animation
 *    - Level-based speed progression (up to level 29)
 *    - High score tracking per session
 *
 *  Controls:
 *    Left / Right  - Move piece horizontally
 *    Up            - Rotate piece clockwise
 *    Down          - Soft drop (faster descent)
 *    Space         - Hard drop (instant placement)
 *    C             - Hold current piece
 *    Enter         - Confirm on menu screens
 *    Up / Down     - Adjust starting level on the start screen
 *    Escape        - Quit the game
 *
 *  (requires Raylib installed):
 *    gcc tetris.c -o tetris -lraylib -lm
 *
 *  Dependencies:
 *    - Raylib  (https://www.raylib.com)
 *    - C standard library (stdlib, string, stdio, stdbool)
 * ===========================================================================
 */

#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>

#include <raylib.h>

/* -----------------------------------------------------------------------
 *  Type aliases – shorter names for fixed-width integers keep the code
 *  readable without relying on non-standard types.
 * ----------------------------------------------------------------------- */
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef float    f32;
typedef double   f64;

/* -----------------------------------------------------------------------
 *  Window constants
 * ----------------------------------------------------------------------- */
#define BOARD_WIDTH      10          /* columns in the play field           */
#define BOARD_HEIGHT     22          /* total rows (top 2 are hidden to hide blocks and used for game over code)       */
#define VISIBLE_HEIGHT   20          /* rows the player can see             */
#define CELL_SIZE        30          /* pixel size of each board cell       */
#define HIDDEN_ROWS       2          /* rows above the visible area         */

/* Side-panel dimensions (right of the board) */
#define PANEL_X          (BOARD_WIDTH * CELL_SIZE + 20)
#define PANEL_WIDTH      160

/* Total window size */
#define WINDOW_WIDTH     (BOARD_WIDTH * CELL_SIZE + PANEL_WIDTH + 40)
#define WINDOW_HEIGHT    (VISIBLE_HEIGHT * CELL_SIZE + 10)

/* Convenience macro – zero-initialise a struct in one call */
#define ZERO_STRUCT(s)   memset(&(s), 0, sizeof(s))
/* Element count of a fixed-size array */
#define ARRAY_COUNT(a)   (sizeof(a) / sizeof((a)[0]))

/* -----------------------------------------------------------------------
 *  NES Tetris gravity table
 *  Each entry is the number of 60-fps frames between automatic drops.
 *  Index == level number; clamped at 29.
 * ----------------------------------------------------------------------- */
static const u8 FRAMES_PER_DROP[] = {
    48, 43, 38, 33, 28, 23, 18, 13,  8,  6,
     5,  5,  5,  4,  4,  4,  3,  3,  3,  2,
     2,  2,  2,  2,  2,  2,  2,  2,  2,  1
};

static const f32 TARGET_SPF = 1.0f / 60.0f; /* seconds per logic frame     */

/* -----------------------------------------------------------------------
 *  Delayed Auto Shift (DAS) settings
 *  DAS_DELAY  – how long (seconds) the player must hold a direction
 *               before the piece starts repeating automatically.
 *  DAS_REPEAT – interval (seconds) between repeated moves once DAS fires.
 * ----------------------------------------------------------------------- */
#define DAS_DELAY    0.170f
#define DAS_REPEAT   0.050f

/* -----------------------------------------------------------------------
 *  Colour palette
 *  Each shape (Tetromino) has a base colour, plus lighter highlight and darker
 *  shadow to give the cells a 3D effect.
 *  Index 0 is the empty-cell / background colour.
 * ----------------------------------------------------------------------- */

/* Base colours */
static const Color BASE_COLORS[] = {
    { 0x28, 0x28, 0x28, 0xFF }, /* 0 – background / empty                 */
    { 0x2D, 0x99, 0x99, 0xFF }, /* 1 – Shape 1  (cyan)                    */
    { 0x99, 0x99, 0x2D, 0xFF }, /* 2 – Shape 2  (yellow)                  */
    { 0x99, 0x2D, 0x99, 0xFF }, /* 3 – Shape 3  (purple)                  */
    { 0x2D, 0x99, 0x51, 0xFF }, /* 4 – Shape 4  (green)                   */
    { 0x99, 0x2D, 0x2D, 0xFF }, /* 5 – Shape 5  (red)                     */
    { 0x2D, 0x63, 0x99, 0xFF }, /* 6 – Shape 6  (blue)                    */
    { 0x99, 0x63, 0x2D, 0xFF }, /* 7 – Shape 7  (orange)                  */
};

/* Lighter versions for the top / left highlights */
static const Color LIGHT_COLORS[] = {
    { 0x28, 0x28, 0x28, 0xFF },
    { 0x44, 0xE5, 0xE5, 0xFF },
    { 0xE5, 0xE5, 0x44, 0xFF },
    { 0xE5, 0x44, 0xE5, 0xFF },
    { 0x44, 0xE5, 0x7A, 0xFF },
    { 0xE5, 0x44, 0x44, 0xFF },
    { 0x44, 0x95, 0xE5, 0xFF },
    { 0xE5, 0x95, 0x44, 0xFF },
};

/* Darker versions for the bottom / right shadows */
static const Color DARK_COLORS[] = {
    { 0x28, 0x28, 0x28, 0xFF },
    { 0x1E, 0x66, 0x66, 0xFF },
    { 0x66, 0x66, 0x1E, 0xFF },
    { 0x66, 0x1E, 0x66, 0xFF },
    { 0x1E, 0x66, 0x36, 0xFF },
    { 0x66, 0x1E, 0x1E, 0xFF },
    { 0x1E, 0x42, 0x66, 0xFF },
    { 0x66, 0x42, 0x1E, 0xFF },
};

/* -----------------------------------------------------------------------
 *  shape (Tetromino) definitions
 *  Each shape is stored as a flat array of (side × side) cells.
 *  A non-zero value indicates the colour index for that cell.
 *  Four rotations are calculated in tetrino_get().
 * ----------------------------------------------------------------------- */

/* First shape – 4×4 bounding box */
static const u8 TETRINO_1[] = {
    0, 0, 0, 0,
    1, 1, 1, 1,
    0, 1, 0, 0,
    0, 0, 0, 0,
};

/* Second shape – 2×2 bounding box */
static const u8 TETRINO_2[] = {
    2, 2,
    2, 2,
};

/* Third shape – 3×3 bounding box */
static const u8 TETRINO_3[] = {
    0, 3, 0,
    3, 3, 3,
    0, 0, 0,
};

/* Fourth shape – 3×3 bounding box */
static const u8 TETRINO_4[] = {
    0, 0, 4,
    0, 4, 0,
    4, 0, 0,
};

/* Fifth shape – 3×3 bounding box */
static const u8 TETRINO_5[] = {
    0, 5, 0,
    0, 5, 0,
    0, 5, 0,
};

/* Sixth shape – 2x2 bounding box */
static const u8 TETRINO_6[] = {
    6, 0,
    6, 6,
};

/* Seventh shape – 3×3 bounding box */
static const u8 TETRINO_7[] = {
    7, 0, 7,
    7, 0, 7,
    0, 0, 0,
};

/* Wraps a shapes (Tetromino's) raw data together with its bounding-box side length */
typedef struct {
    const u8 *data;
    s32       side;
} Tetrino;

static const Tetrino TETRINOS[] = {
    { TETRINO_1, 4 },
    { TETRINO_2, 2 },
    { TETRINO_3, 3 },
    { TETRINO_4, 3 },
    { TETRINO_5, 3 },
    { TETRINO_6, 2 },   
    { TETRINO_7, 3 },
};

/* -----------------------------------------------------------------------
 *  Game states
 * ----------------------------------------------------------------------- */

/* Screens / phases the game can be in */
typedef enum {
    PHASE_START,    /* title / level-select screen                         */
    PHASE_PLAY,     /* normal gameplay                                      */
    PHASE_LINE,     /* flash animation after clearing lines           */
    PHASE_GAMEOVER, /* game-over screen                                     */
} GamePhase;

/* -----------------------------------------------------------------------
 *  Data structures
 * ----------------------------------------------------------------------- */

/* Represents the active (or stored) falling piece */
typedef struct {
    u8  tetrino_index; /* which tetromino (0-6)                            */
    s32 offset_row;    /* board row of the piece's top-left corner         */
    s32 offset_col;    /* board column of the piece's top-left corner      */
    s32 rotation;      /* 0-3, clockwise                                   */
} PieceState;

/* Complete game state*/
typedef struct {
    /* --- board --------------------------------------------------------- */
    u8  board[BOARD_WIDTH * BOARD_HEIGHT]; /* 0 = empty, else colour index */
    u8  lines[BOARD_HEIGHT];               /* 1 if row is complete          */
    s32 pending_line_count;                /* lines cleared in this batch   */

    /* --- shapes -------------------------------------------------------- */
    PieceState piece;                      /* currently active piece        */
    s32        next_tetrino_index;         /* piece shown in preview panel  */
    s32        held_tetrino_index;         /* held piece (-1 = none)        */
    bool       hold_used;                  /* can only hold once per drop   */

    /* --- phase / timing ------------------------------------------------ */
    GamePhase  phase;
    f32        time;               /* accumulated game time in seconds      */
    f32        next_drop_time;     /* when gravity should pull piece down   */
    f32        highlight_end_time; /* when line-clear flash should end      */

    /* --- scoring ------------------------------------------------------- */
    s32 start_level;
    s32 level;
    s32 line_count;
    s32 points;
    s32 high_score;

    /* --- DAS (Delayed Auto Shift) -------------------------------------- */
    f32 das_left_timer;  /* seconds key has been held (left direction)     */
    f32 das_right_timer; /* seconds key has been held (right direction)    */
    f32 das_left_repeat; /* countdown to next auto-repeat move (left)      */
    f32 das_right_repeat;/* countdown to next auto-repeat move (right)     */
} GameState;

/* Snapshot of which keys are pressed this frame and previous frame */
typedef struct {
    bool left, right, up, down, space, c_key, enter;
    /* delta: +1 on press, -1 on release, 0 otherwise */
    s8 dleft, dright, dup, ddown, dspace, dc, denter;
} InputState;

/* -----------------------------------------------------------------------
 *  Low-level board helpers
 * ----------------------------------------------------------------------- */

/* Read a single cell from a flat row-major matrix */
static u8 matrix_get(const u8 *values, s32 width, s32 row, s32 col) {
    return values[row * width + col];
}

/* Write a single cell in a flat row-major matrix */
static void matrix_set(u8 *values, s32 width, s32 row, s32 col, u8 value) {
    values[row * width + col] = value;
}

/*
 * Read a cell from a shape (Tetromino), applying rotation.
 *   rotation 0 = identity
 *   rotation 1 = 90° clockwise
 *   rotation 2 = 180°
 *   rotation 3 = 270° clockwise  (= 90° counter-clockwise)
 */
static u8 tetrino_get(const Tetrino *t, s32 row, s32 col, s32 rotation) {
    s32 s = t->side;
    switch (rotation % 4) {
        case 0: return t->data[row * s + col];
        case 1: return t->data[(s - col - 1) * s + row];
        case 2: return t->data[(s - row - 1) * s + (s - col - 1)];
        case 3: return t->data[col * s + (s - row - 1)];
    }
    return 0;
}

/* Returns 1 if every cell in `row` of `values` is non-zero */
static u8 check_row_filled(const u8 *values, s32 width, s32 row) {
    for (s32 col = 0; col < width; ++col)
        if (!matrix_get(values, width, row, col)) return 0;
    return 1;
}

/* Returns 1 if every cell in `row` of `values` is zero */
static u8 check_row_empty(const u8 *values, s32 width, s32 row) {
    for (s32 col = 0; col < width; ++col)
        if (matrix_get(values, width, row, col)) return 0;
    return 1;
}

/*
 * Scans all rows and marks complete ones in lines_out[].
 * Returns the total count of complete rows.
 */
static s32 find_lines(const u8 *values, s32 width, s32 height, u8 *lines_out) {
    s32 count = 0;
    for (s32 row = 0; row < height; ++row) {
        u8 filled = check_row_filled(values, width, row);
        lines_out[row] = filled;
        count += filled;
    }
    return count;
}

/*
 * Removes marked rows and shifts everything above downward.
 * Rows marked in `lines` (non-zero = clear) are skipped;
 * unmarked rows are copied toward the bottom.
 */
static void clear_lines(u8 *values, s32 width, s32 height, const u8 *lines) {
    s32 src_row = height - 1;
    for (s32 dst_row = height - 1; dst_row >= 0; --dst_row) {
        /* Skip over cleared rows */
        while (src_row >= 0 && lines[src_row]) --src_row;

        if (src_row < 0) {
            /* No more source rows – fill remaining rows with empty cells */
            memset(values + dst_row * width, 0, width);
        } else {
            if (src_row != dst_row)
                memcpy(values + dst_row * width, values + src_row * width, width);
            --src_row;
        }
    }
}

/* -----------------------------------------------------------------------
 *  Piece / collision helpers
 * ----------------------------------------------------------------------- */

/*
 * Returns true if the piece is in a legal position:
 *   - all filled cells are within board bounds
 *   - no filled cell overlaps an occupied board cell
 */
static bool check_piece_valid(const PieceState *piece,
                              const u8 *board, s32 width, s32 height) {
    const Tetrino *t = &TETRINOS[piece->tetrino_index];
    for (s32 row = 0; row < t->side; ++row) {
        for (s32 col = 0; col < t->side; ++col) {
            if (!tetrino_get(t, row, col, piece->rotation)) continue;
            s32 br = piece->offset_row + row;
            s32 bc = piece->offset_col + col;
            if (br < 0 || br >= height) return false;
            if (bc < 0 || bc >= width)  return false;
            if (matrix_get(board, width, br, bc)) return false;
        }
    }
    return true;
}

/*
 * Permanently writes the active piece into the board array.
 * Called when the piece can no longer move down.
 */
static void merge_piece(GameState *game) {
    const Tetrino *t = &TETRINOS[game->piece.tetrino_index];
    for (s32 row = 0; row < t->side; ++row) {
        for (s32 col = 0; col < t->side; ++col) {
            u8 value = tetrino_get(t, row, col, game->piece.rotation);
            if (value) {
                matrix_set(game->board, BOARD_WIDTH,
                           game->piece.offset_row + row,
                           game->piece.offset_col + col,
                           value);
            }
        }
    }
}

/* -----------------------------------------------------------------------
 *  Game-logic helpers
 * ----------------------------------------------------------------------- */

/* Random integer in [min, max) */
static s32 random_int(s32 min, s32 max) {
    return min + rand() % (max - min);
}

/* Convert level number to seconds between gravity drops */
static f32 get_drop_interval(s32 level) {
    if (level > 29) level = 29;
    return FRAMES_PER_DROP[level] * TARGET_SPF;
}

/* NES scoring formula: multiply base value by (level + 1) */
static s32 compute_points(s32 level, s32 line_count) {
    switch (line_count) {
        case 1: return  40 * (level + 1);
        case 2: return 100 * (level + 1);
        case 3: return 300 * (level + 1);
        case 4: return 1200 * (level + 1); /* "Tetris" bonus              */
    }
    return 0;
}

static s32 clamp_min(s32 x, s32 min) { return x < min ? min : x; }
static s32 clamp_max(s32 x, s32 max) { return x > max ? max : x; }

/*
 * Returns how many total lines must be cleared to advance past `level`.
 * Inspired by the NES formula so speed progression feels authentic.
 */
static s32 get_lines_for_next_level(s32 start_level, s32 level) {
    s32 first = clamp_max(start_level * 10 + 10,
                          clamp_min(100, start_level * 10 - 50));
    if (level == start_level) return first;
    return first + (level - start_level) * 10;
}

/*
 * Spawns a new piece at the top-centre of the board.
 * Uses the queued next_tetrino_index and picks a new piece.
 */
static void spawn_piece(GameState *game) {
    ZERO_STRUCT(game->piece);
    game->piece.tetrino_index = (u8)game->next_tetrino_index;
    game->piece.offset_col    = BOARD_WIDTH / 2 - 1;
    game->next_tetrino_index  = random_int(0, ARRAY_COUNT(TETRINOS));
    game->next_drop_time      = game->time + get_drop_interval(game->level);
    game->hold_used           = false;
}

/*
 * Moves the piece down one row (soft drop).
 * If that move is invalid the piece is merged and a new one spawns.
 * Returns false when the piece was locked.
 */
static bool soft_drop(GameState *game) {
    ++game->piece.offset_row;
    if (!check_piece_valid(&game->piece, game->board, BOARD_WIDTH, BOARD_HEIGHT)) {
        --game->piece.offset_row;
        merge_piece(game);
        spawn_piece(game);
        return false;
    }
    game->next_drop_time = game->time + get_drop_interval(game->level);
    return true;
}

/* -----------------------------------------------------------------------
 *  Phase update functions
 * ----------------------------------------------------------------------- */

/* Handles input on the start / level-select screen */
static void update_start(GameState *game, const InputState *input) {
    if (input->dup > 0)
        ++game->start_level;
    if (input->ddown > 0 && game->start_level > 0)
        --game->start_level;

    if (input->denter > 0) {
        /* Reset everything and start playing */
        memset(game->board, 0, sizeof(game->board));
        game->level      = game->start_level;
        game->line_count = 0;
        game->points     = 0;
        game->held_tetrino_index = -1;
        spawn_piece(game);
        game->phase = PHASE_PLAY;
    }
}

/* After game-over, pressing Enter returns to the start screen */
static void update_gameover(GameState *game, const InputState *input) {
    if (input->denter > 0)
        game->phase = PHASE_START;
}

/* Waits for the line-clear flash to finish, then clears lines and scores */
static void update_line(GameState *game) {
    if (game->time < game->highlight_end_time) return;

    clear_lines(game->board, BOARD_WIDTH, BOARD_HEIGHT, game->lines);
    game->line_count += game->pending_line_count;
    game->points     += compute_points(game->level, game->pending_line_count);

    /* Update high score */
    if (game->points > game->high_score)
        game->high_score = game->points;

    /* Level up if enough lines have been cleared */
    s32 needed = get_lines_for_next_level(game->start_level, game->level);
    if (game->line_count >= needed)
        ++game->level;

    game->phase = PHASE_PLAY;
}

/*
 * Main gameplay update – handles all input and gravity.
 * DAS (Delayed Auto Shift) is applied for horizontal movement so holding
 * left/right feels responsive rather than jerky.
 */
static void update_play(GameState *game, const InputState *input, f32 dt) {

    /* ---------- Rotation -------------------------------------------- */
    if (input->dup > 0) {
        PieceState rotated = game->piece;
        rotated.rotation = (rotated.rotation + 1) % 4;
        if (check_piece_valid(&rotated, game->board, BOARD_WIDTH, BOARD_HEIGHT))
            game->piece = rotated;
    }

    /* ---------- Hold piece ------------------------------------------ */
    if (input->dc > 0 && !game->hold_used) {
        s32 prev_hold = game->held_tetrino_index;
        game->held_tetrino_index = (s32)game->piece.tetrino_index;
        game->hold_used = true;

        if (prev_hold < 0) {
            /* No previously held piece – spawn next from queue */
            spawn_piece(game);
        } else {
            /* Swap held piece onto the board */
            ZERO_STRUCT(game->piece);
            game->piece.tetrino_index = (u8)prev_hold;
            game->piece.offset_col    = BOARD_WIDTH / 2 - 1;
            game->next_drop_time      = game->time + get_drop_interval(game->level);
        }
    }

    /* ---------- Horizontal movement with DAS ------------------------- */
    if (input->left) {
        game->das_left_timer += dt;
        if (input->dleft > 0) {
            /* Immediate move on first press */
            PieceState moved = game->piece;
            --moved.offset_col;
            if (check_piece_valid(&moved, game->board, BOARD_WIDTH, BOARD_HEIGHT))
                game->piece = moved;
            game->das_left_repeat = DAS_DELAY; /* reset repeat timer       */
        } else if (game->das_left_timer >= DAS_DELAY) {
            /* Auto-repeat while held */
            game->das_left_repeat -= dt;
            while (game->das_left_repeat <= 0.0f) {
                PieceState moved = game->piece;
                --moved.offset_col;
                if (check_piece_valid(&moved, game->board, BOARD_WIDTH, BOARD_HEIGHT))
                    game->piece = moved;
                game->das_left_repeat += DAS_REPEAT;
            }
        }
    } else {
        game->das_left_timer  = 0.0f;
        game->das_left_repeat = DAS_DELAY;
    }

    if (input->right) {
        game->das_right_timer += dt;
        if (input->dright > 0) {
            PieceState moved = game->piece;
            ++moved.offset_col;
            if (check_piece_valid(&moved, game->board, BOARD_WIDTH, BOARD_HEIGHT))
                game->piece = moved;
            game->das_right_repeat = DAS_DELAY;
        } else if (game->das_right_timer >= DAS_DELAY) {
            game->das_right_repeat -= dt;
            while (game->das_right_repeat <= 0.0f) {
                PieceState moved = game->piece;
                ++moved.offset_col;
                if (check_piece_valid(&moved, game->board, BOARD_WIDTH, BOARD_HEIGHT))
                    game->piece = moved;
                game->das_right_repeat += DAS_REPEAT;
            }
        }
    } else {
        game->das_right_timer  = 0.0f;
        game->das_right_repeat = DAS_DELAY;
    }

    /* ---------- Soft drop ------------------------------------------- */
    if (input->ddown > 0)
        soft_drop(game);

    /* ---------- Hard drop ------------------------------------------- */
    if (input->dspace > 0) {
        while (soft_drop(game)); /* drop until piece locks */
    }

    /* ---------- Gravity --------------------------------------------- */
    while (game->time >= game->next_drop_time)
        soft_drop(game);

    /* ---------- Check for completed lines ---------------------------- */
    game->pending_line_count = find_lines(
        game->board, BOARD_WIDTH, BOARD_HEIGHT, game->lines);

    if (game->pending_line_count > 0) {
        game->phase             = PHASE_LINE;
        game->highlight_end_time = game->time + 0.5f;
    }

    /* ---------- Check for game over ---------------------------------- */
    /* If the very top (hidden) row is not empty the stack has overflowed */
    if (!check_row_empty(game->board, BOARD_WIDTH, 0))
        game->phase = PHASE_GAMEOVER;
}

/* Dispatches to the correct phase update each frame */
static void update_game(GameState *game, const InputState *input, f32 dt) {
    switch (game->phase) {
        case PHASE_START:    update_start(game, input);       break;
        case PHASE_PLAY:     update_play(game, input, dt);    break;
        case PHASE_LINE:     update_line(game);               break;
        case PHASE_GAMEOVER: update_gameover(game, input);    break;
    }
}

/* -----------------------------------------------------------------------
 *  Rendering helpers
 * ----------------------------------------------------------------------- */

/*
 * Draws a single board cell with a 3-D appearance.
 * `outline` draws just a border (used for the ghost piece).
 */
static void draw_cell(s32 row, s32 col, u8 value,
                      s32 offset_x, s32 offset_y, bool outline) {
    /* Convert board coordinates to pixel coordinates.
     * Subtract HIDDEN_ROWS so the invisible buffer rows are not shown. */
    s32 x = col * CELL_SIZE + offset_x;
    s32 y = (row - HIDDEN_ROWS) * CELL_SIZE + offset_y;

    if (outline) {
        /* Ghost piece: translucent border only */
        Color c = BASE_COLORS[value];
        c.a = 180;
        DrawRectangleLines(x, y, CELL_SIZE, CELL_SIZE, c);
        return;
    }

    s32 edge = CELL_SIZE / 8; /* thickness                           */

    /* Dark shadow (bottom-right) */
    DrawRectangle(x, y, CELL_SIZE, CELL_SIZE,
                  DARK_COLORS[value]);
    /* Light highlight (top-left) */
    DrawRectangle(x + edge, y, CELL_SIZE - edge, CELL_SIZE - edge,
                  LIGHT_COLORS[value]);
    /* Base colour (centre) */
    DrawRectangle(x + edge, y + edge,
                  CELL_SIZE - edge * 2, CELL_SIZE - edge * 2,
                  BASE_COLORS[value]);
}

/*
 * Draws all filled cells of `piece`, offsetting by (offset_x, offset_y).
 * `outline` controls whether cells are solid or ghost outlines.
 */
static void draw_piece(const PieceState *piece,
                       s32 offset_x, s32 offset_y, bool outline) {
    const Tetrino *t = &TETRINOS[piece->tetrino_index];
    for (s32 row = 0; row < t->side; ++row) {
        for (s32 col = 0; col < t->side; ++col) {
            u8 value = tetrino_get(t, row, col, piece->rotation);
            if (value)
                draw_cell(piece->offset_row + row,
                          piece->offset_col + col,
                          value, offset_x, offset_y, outline);
        }
    }
}

/*
 * Draws a small preview of `tetrino_index` centred in a box at (px, py).
 * Used for both the Next and Hold panels.
 */
static void draw_piece_preview(s32 tetrino_index, s32 px, s32 py) {
    if (tetrino_index < 0) return;

    const Tetrino *t  = &TETRINOS[tetrino_index];
    s32 preview_cell  = 20; /* smaller cell size for preview              */
    s32 box_size      = t->side * preview_cell;
    s32 start_x       = px - box_size / 2;
    s32 start_y       = py - box_size / 2;

    for (s32 row = 0; row < t->side; ++row) {
        for (s32 col = 0; col < t->side; ++col) {
            u8 value = tetrino_get(t, row, col, 0);
            if (!value) continue;

            s32 x    = start_x + col * preview_cell;
            s32 y    = start_y + row * preview_cell;
            s32 edge = preview_cell / 8;

            DrawRectangle(x, y, preview_cell, preview_cell, DARK_COLORS[value]);
            DrawRectangle(x + edge, y, preview_cell - edge, preview_cell - edge,
                          LIGHT_COLORS[value]);
            DrawRectangle(x + edge, y + edge,
                          preview_cell - edge * 2, preview_cell - edge * 2,
                          BASE_COLORS[value]);
        }
    }
}

/*
 * Draws the 10×20 play field.
 * The top two hidden rows are cropped by starting render at HIDDEN_ROWS.
 */
static void draw_board(const u8 *board, s32 width, s32 height,
                       s32 offset_x, s32 offset_y) {
    /* Background */
    DrawRectangle(offset_x, offset_y,
                  width * CELL_SIZE, VISIBLE_HEIGHT * CELL_SIZE,
                  BASE_COLORS[0]);

    /* Grid lines for visual clarity */
    for (s32 col = 0; col <= width; ++col)
        DrawLine(offset_x + col * CELL_SIZE, offset_y,
                 offset_x + col * CELL_SIZE, offset_y + VISIBLE_HEIGHT * CELL_SIZE,
                 (Color){ 0x38, 0x38, 0x38, 0xFF });

    for (s32 row = 0; row <= VISIBLE_HEIGHT; ++row)
        DrawLine(offset_x, offset_y + row * CELL_SIZE,
                 offset_x + width * CELL_SIZE, offset_y + row * CELL_SIZE,
                 (Color){ 0x38, 0x38, 0x38, 0xFF });

    /* Filled cells */
    for (s32 row = HIDDEN_ROWS; row < height; ++row) {
        for (s32 col = 0; col < width; ++col) {
            u8 value = matrix_get(board, width, row, col);
            if (value)
                draw_cell(row, col, value, offset_x, offset_y, false);
        }
    }
}

/*
 * Renders the right-hand side panel showing:
 *   Level, Lines, Score, High Score, Next piece, Hold piece.
 */
static void draw_panel(const GameState *game) {
    char buf[64];
    Color label_color = { 0xAA, 0xAA, 0xAA, 0xFF };
    Color value_color = WHITE;
    s32   px          = PANEL_X + PANEL_WIDTH / 2;

    /* ---- LEVEL ---- */
    DrawText("LEVEL", PANEL_X, 15, 14, label_color);
    snprintf(buf, sizeof(buf), "%d", game->level);
    DrawText(buf, PANEL_X, 32, 22, value_color);

    /* ---- LINES ---- */
    DrawText("LINES", PANEL_X, 70, 14, label_color);
    snprintf(buf, sizeof(buf), "%d", game->line_count);
    DrawText(buf, PANEL_X, 87, 22, value_color);

    /* ---- SCORE ---- */
    DrawText("SCORE", PANEL_X, 125, 14, label_color);
    snprintf(buf, sizeof(buf), "%d", game->points);
    DrawText(buf, PANEL_X, 142, 22, value_color);

    /* ---- HIGH SCORE ---- */
    DrawText("BEST", PANEL_X, 180, 14, label_color);
    snprintf(buf, sizeof(buf), "%d", game->high_score);
    DrawText(buf, PANEL_X, 197, 22, value_color);

    /* ---- NEXT piece preview ---- */
    DrawText("NEXT", PANEL_X, 250, 14, label_color);
    DrawRectangleLines(PANEL_X, 268, PANEL_WIDTH - 10, 70,
                       (Color){ 0x55, 0x55, 0x55, 0xFF });
    draw_piece_preview(game->next_tetrino_index, px, 303);

    /* ---- HOLD piece preview ---- */
    DrawText("HOLD", PANEL_X, 355, 14, label_color);
    DrawRectangleLines(PANEL_X, 373, PANEL_WIDTH - 10, 70,
                       (Color){ 0x55, 0x55, 0x55, 0xFF });
    if (game->held_tetrino_index >= 0)
        draw_piece_preview(game->held_tetrino_index, px, 408);
    else {
        /* Show "—" when nothing is held yet */
        DrawText("--", px - 8, 400, 20, label_color);
    }

    /* ---- Controls reminder ---- */
    DrawText("CONTROLS", PANEL_X, 460, 12, label_color);
    DrawText("< >  Move",    PANEL_X, 476, 11, label_color);
    DrawText("^    Rotate",  PANEL_X, 490, 11, label_color);
    DrawText("v    Soft",    PANEL_X, 504, 11, label_color);
    DrawText("SPC  Hard",    PANEL_X, 518, 11, label_color);
    DrawText("C    Hold",    PANEL_X, 532, 11, label_color);
    DrawText("ESC  Quit",    PANEL_X, 546, 11, label_color);
}

/*
 * Master render function called once per frame.
 * Draws board, active piece, ghost, overlays, and the side panel.
 */
static void render_game(const GameState *game) {
    s32 board_x = 0;
    s32 board_y = 0;

    /* --- Play field ------------------------------------------------- */
    draw_board(game->board, BOARD_WIDTH, BOARD_HEIGHT, board_x, board_y);

    if (game->phase == PHASE_PLAY) {
        /* Ghost piece: project downward until invalid */
        PieceState ghost = game->piece;
        while (check_piece_valid(&ghost, game->board, BOARD_WIDTH, BOARD_HEIGHT))
            ++ghost.offset_row;
        --ghost.offset_row;
        draw_piece(&ghost, board_x, board_y, true);

        /* Active piece */
        draw_piece(&game->piece, board_x, board_y, false);
    }

    /* --- Line-clear flash ------------------------------------------- */
    if (game->phase == PHASE_LINE) {
        /* Pulse the alpha using a sine wave for a smooth flicker */
        f32  t     = game->highlight_end_time - game->time;
        u8   alpha = (u8)(128 + 127 * sinf(t * 30.0f));
        Color flash = { 0xFF, 0xFF, 0xFF, alpha };

        for (s32 row = HIDDEN_ROWS; row < BOARD_HEIGHT; ++row) {
            if (!game->lines[row]) continue;
            s32 fy = (row - HIDDEN_ROWS) * CELL_SIZE + board_y;
            DrawRectangle(board_x, fy, BOARD_WIDTH * CELL_SIZE, CELL_SIZE, flash);
        }
    }

    /* --- Overlay screens -------------------------------------------- */
    s32 cx = BOARD_WIDTH * CELL_SIZE / 2;

    if (game->phase == PHASE_GAMEOVER) {
        /* Semi-transparent dark overlay */
        DrawRectangle(board_x, board_y,
                      BOARD_WIDTH * CELL_SIZE, VISIBLE_HEIGHT * CELL_SIZE,
                      (Color){ 0x00, 0x00, 0x00, 0xCC });
        DrawText("GAME OVER",
                 cx - MeasureText("GAME OVER", 26) / 2,
                 VISIBLE_HEIGHT * CELL_SIZE / 2 - 30,
                 26, RED);
        DrawText("Press ENTER to continue",
                 cx - MeasureText("Press ENTER to continue", 14) / 2,
                 VISIBLE_HEIGHT * CELL_SIZE / 2 + 10,
                 14, WHITE);
    } else if (game->phase == PHASE_START) {
        DrawRectangle(board_x, board_y,
                      BOARD_WIDTH * CELL_SIZE, VISIBLE_HEIGHT * CELL_SIZE,
                      (Color){ 0x00, 0x00, 0x00, 0xCC });

        DrawText("TETRIS",
                 cx - MeasureText("TETRIS", 36) / 2,
                 VISIBLE_HEIGHT * CELL_SIZE / 2 - 80,
                 36, YELLOW);

        char buf[64];
        snprintf(buf, sizeof(buf), "Start Level: %d", game->start_level);
        DrawText(buf,
                 cx - MeasureText(buf, 18) / 2,
                 VISIBLE_HEIGHT * CELL_SIZE / 2 - 20,
                 18, WHITE);

        DrawText("UP/DOWN to change level",
                 cx - MeasureText("UP/DOWN to change level", 13) / 2,
                 VISIBLE_HEIGHT * CELL_SIZE / 2 + 15,
                 13, LIGHTGRAY);

        DrawText("Press ENTER to play",
                 cx - MeasureText("Press ENTER to play", 16) / 2,
                 VISIBLE_HEIGHT * CELL_SIZE / 2 + 50,
                 16, GREEN);
    }

    /* --- Side panel ------------------------------------------------- */
    draw_panel(game);
}

/* -----------------------------------------------------------------------
 *  Input helper: read keyboard state, compute deltas
 * ----------------------------------------------------------------------- */
static void read_input(InputState *input) {
    InputState prev = *input;

    input->left   = IsKeyDown(KEY_LEFT);
    input->right  = IsKeyDown(KEY_RIGHT);
    input->up     = IsKeyDown(KEY_UP);
    input->down   = IsKeyDown(KEY_DOWN);
    input->space  = IsKeyDown(KEY_SPACE);
    input->c_key  = IsKeyDown(KEY_C);
    input->enter  = IsKeyDown(KEY_ENTER);

    /* Delta = pressed this frame but not last frame (positive on press) */
    input->dleft  = (s8)input->left  - (s8)prev.left;
    input->dright = (s8)input->right - (s8)prev.right;
    input->dup    = (s8)input->up    - (s8)prev.up;
    input->ddown  = (s8)input->down  - (s8)prev.down;
    input->dspace = (s8)input->space - (s8)prev.space;
    input->dc     = (s8)input->c_key - (s8)prev.c_key;
    input->denter = (s8)input->enter - (s8)prev.enter;
}

/* -----------------------------------------------------------------------
 *  Entry point
 * ----------------------------------------------------------------------- */
int main(void) {
    /* Seed the RNG with a time-based value so each game differs */
    srand((unsigned int)GetTime());

    InitWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "Tetris");
    SetTargetFPS(60);

    /* --- Initialise game and input structs --------------------------- */
    GameState  game;
    InputState input;
    ZERO_STRUCT(game);
    ZERO_STRUCT(input);

    game.held_tetrino_index  = -1;
    game.next_tetrino_index  = random_int(0, ARRAY_COUNT(TETRINOS));
    game.phase               = PHASE_START;
    game.das_left_repeat     = DAS_DELAY;
    game.das_right_repeat    = DAS_DELAY;
    spawn_piece(&game);

    /* --- Main loop --------------------------------------------------- */
    while (!WindowShouldClose()) {
        if (IsKeyDown(KEY_ESCAPE)) break;

        /* Accumulate time only while actually playing */
        f32 dt = GetFrameTime();
        game.time += dt;

        read_input(&input);
        update_game(&game, &input, dt);

        BeginDrawing();
            ClearBackground((Color){ 0x10, 0x10, 0x10, 0xFF });
            render_game(&game);
        EndDrawing();
    }

    CloseWindow();
    return 0;
}