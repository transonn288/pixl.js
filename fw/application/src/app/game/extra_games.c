#include "extra_games.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "port/common/driver.h"
#include "mui_core.h"
#include "mui_u8g2.h"
#include "nrf_delay.h"
#include "nrf_pwr_mgmt.h"
#include "u8g2.h"

extern const uint8_t u8g2_font_wqy12_t_gb2312a[];

// Common helpers for all 8 extra 3-button u8g2 games
static u8g2_t *eg_begin(void) {
    u8g2_t *u8g2 = &mui()->u8g2;
    u8g2_SetFont(u8g2, u8g2_font_wqy12_t_gb2312a);
    u8g2_SetDrawColor(u8g2, 1);
    // Wait until user releases CENTER from menu selection
    while (JOY_act_pressed()) {
        nrf_pwr_mgmt_feed();
        JOY_idle();
        nrf_delay_ms(10);
    }
    return u8g2;
}

static void eg_end(u8g2_t *u8g2) {
    u8g2_SetDrawColor(u8g2, 1);
    u8g2_SetFont(u8g2, u8g2_font_wqy12_t_gb2312a);
    u8g2_ClearBuffer(u8g2);
    u8g2_SendBuffer(u8g2);
    while (JOY_act_pressed()) {
        nrf_pwr_mgmt_feed();
        JOY_idle();
        nrf_delay_ms(10);
    }
}

static void eg_step_delay(uint16_t ms) {
    uint16_t elapsed = 0;
    while (elapsed < ms) {
        nrf_pwr_mgmt_feed();
        JOY_idle();
        uint16_t chunk = (ms - elapsed > 10) ? 10 : (ms - elapsed);
        nrf_delay_ms(chunk);
        elapsed += chunk;
    }
}

// Returns true to play again, false to exit game
static bool eg_game_over_screen(u8g2_t *u8g2, const char *title, int score, int best) {
    char buf[40];
    // Wait for button release first
    while (JOY_act_pressed()) {
        if (JOY_exit()) return false;
        eg_step_delay(15);
    }

    u8g2_SetDrawColor(u8g2, 0);
    u8g2_DrawBox(u8g2, 8, 8, 112, 48);
    u8g2_SetDrawColor(u8g2, 1);
    u8g2_DrawFrame(u8g2, 8, 8, 112, 48);

    u8g2_DrawUTF8(u8g2, 14, 21, title);
    snprintf(buf, sizeof(buf), "Điểm:%d  Cao:%d", score, best);
    u8g2_DrawUTF8(u8g2, 14, 35, buf);
    u8g2_DrawUTF8(u8g2, 14, 49, "Giữa:Chơi  Giữ:Thoát");
    u8g2_SendBuffer(u8g2);

    bool pressed = false;
    while (1) {
        if (JOY_exit()) return false;
        if (JOY_act_pressed()) {
            pressed = true;
        } else if (pressed) {
            return true;
        }
        eg_step_delay(15);
    }
}

static uint16_t eg_rand(uint16_t max_val) {
    if (max_val == 0) return 0;
    return JOY_random() % max_val;
}

// ============================================================================
// 1. DINO RUN (Khủng long mất mạng)
// ============================================================================
void game_dino_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    while (1) {
        // Fixed-point y (x16). Ground at y=52 (dino height=14 -> top at 38)
        const int ground_y = 54;
        const int dino_x = 14;
        int dino_y16 = (ground_y - 14) * 16;
        int dino_vy16 = 0;
        bool on_ground = true;
        bool prev_act = false;

        typedef struct {
            int x;
            int w;
            int h;
            int y;
            bool active;
            bool bird;
        } obs_t;
        obs_t obs[3];
        memset(obs, 0, sizeof(obs));

        int score = 0;
        int frame = 0;
        int spawn_cd = 28;
        bool dead = false;

        while (!dead) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            bool act = JOY_act_pressed();
            bool jump_edge = act && !prev_act;
            prev_act = act;

            if ((jump_edge || act) && on_ground) {
                dino_vy16 = -96; // crisp jump
                on_ground = false;
            }

            // Physics
            dino_y16 += dino_vy16;
            dino_vy16 += 11; // gravity
            if (dino_y16 >= (ground_y - 14) * 16) {
                dino_y16 = (ground_y - 14) * 16;
                dino_vy16 = 0;
                on_ground = true;
            }

            int speed = 3 + score / 150;
            if (speed > 6) speed = 6;

            // Spawn obstacles
            spawn_cd--;
            if (spawn_cd <= 0) {
                for (int i = 0; i < 3; i++) {
                    if (!obs[i].active) {
                        obs[i].active = true;
                        obs[i].x = 128;
                        if (score > 120 && eg_rand(4) == 0) {
                            obs[i].bird = true;
                            obs[i].w = 10;
                            obs[i].h = 6;
                            obs[i].y = ground_y - (eg_rand(2) ? 20 : 12);
                        } else {
                            obs[i].bird = false;
                            obs[i].w = eg_rand(2) ? 6 : 10;
                            obs[i].h = 10 + eg_rand(5);
                            obs[i].y = ground_y - obs[i].h;
                        }
                        spawn_cd = 24 + eg_rand(20) - (speed * 2);
                        if (spawn_cd < 16) spawn_cd = 16;
                        break;
                    }
                }
            }

            int dy = dino_y16 / 16;
            for (int i = 0; i < 3; i++) {
                if (!obs[i].active) continue;
                obs[i].x -= speed;
                if (obs[i].x + obs[i].w < 0) {
                    obs[i].active = false;
                    continue;
                }
                // Fair hitbox (inset 2px)
                if (dino_x + 8 > obs[i].x + 1 && dino_x + 2 < obs[i].x + obs[i].w - 1 &&
                    dy + 13 > obs[i].y + 1 && dy + 2 < obs[i].y + obs[i].h - 1) {
                    dead = true;
                }
            }

            frame++;
            if (frame % 3 == 0) score++;
            if (score > best) best = score;

            // Draw
            u8g2_ClearBuffer(u8g2);
            char hud[28];
            snprintf(hud, sizeof(hud), "Điểm:%d  Cao:%d", score, best);
            u8g2_DrawUTF8(u8g2, 2, 10, hud);

            // Ground + scrolling pebbles
            u8g2_DrawHLine(u8g2, 0, ground_y, 128);
            for (int gx = -((frame * speed) % 16); gx < 128; gx += 16) {
                u8g2_DrawPixel(u8g2, gx + 3, ground_y + 2);
                u8g2_DrawHLine(u8g2, gx + 9, ground_y + 4, 3);
            }

            // Draw pixel T-Rex
            // Head
            u8g2_DrawBox(u8g2, dino_x + 4, dy, 7, 5);
            u8g2_SetDrawColor(u8g2, 0);
            u8g2_DrawPixel(u8g2, dino_x + 8, dy + 1); // eye
            u8g2_SetDrawColor(u8g2, 1);
            // Body & tail
            u8g2_DrawBox(u8g2, dino_x + 2, dy + 5, 6, 5);
            u8g2_DrawBox(u8g2, dino_x, dy + 6, 2, 3);
            u8g2_DrawHLine(u8g2, dino_x + 8, dy + 6, 2); // arm
            // Animated legs
            if (!on_ground || (frame / 3) % 2 == 0) {
                u8g2_DrawVLine(u8g2, dino_x + 3, dy + 10, 4);
                u8g2_DrawVLine(u8g2, dino_x + 6, dy + 10, 2);
            } else {
                u8g2_DrawVLine(u8g2, dino_x + 3, dy + 10, 2);
                u8g2_DrawVLine(u8g2, dino_x + 6, dy + 10, 4);
            }

            // Draw obstacles
            for (int i = 0; i < 3; i++) {
                if (!obs[i].active) continue;
                if (obs[i].bird) {
                    u8g2_DrawBox(u8g2, obs[i].x + 2, obs[i].y + 2, 6, 3);
                    u8g2_DrawPixel(u8g2, obs[i].x, obs[i].y + 3); // beak
                    if ((frame / 4) % 2 == 0) {
                        u8g2_DrawHLine(u8g2, obs[i].x + 3, obs[i].y, 4);
                    } else {
                        u8g2_DrawHLine(u8g2, obs[i].x + 3, obs[i].y + 5, 4);
                    }
                } else {
                    // Cactus
                    int cx = obs[i].x + obs[i].w / 2 - 1;
                    u8g2_DrawBox(u8g2, cx, obs[i].y, 3, obs[i].h);
                    if (obs[i].w >= 8) {
                        u8g2_DrawBox(u8g2, obs[i].x, obs[i].y + 3, 2, 4);
                        u8g2_DrawHLine(u8g2, obs[i].x, obs[i].y + 6, cx - obs[i].x);
                        u8g2_DrawBox(u8g2, obs[i].x + obs[i].w - 2, obs[i].y + 2, 2, 4);
                        u8g2_DrawHLine(u8g2, cx + 3, obs[i].y + 5, obs[i].w - 3 - (cx - obs[i].x));
                    }
                }
            }

            u8g2_SendBuffer(u8g2);
            eg_step_delay(30);
        }

        if (!eg_game_over_screen(u8g2, "THUA RỒI!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 2. FLAPPY BIRD
// ============================================================================
void game_flappy_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    while (1) {
        int bird_y16 = 28 * 16;
        int bird_vy16 = 0;
        const int bird_x = 26;
        bool prev_act = false;

        typedef struct {
            int x;
            int gap_y;
            bool scored;
        } pipe_t;
        pipe_t pipes[3];
        const int gap_h = 24;
        for (int i = 0; i < 3; i++) {
            pipes[i].x = 128 + i * 48;
            pipes[i].gap_y = 14 + eg_rand(24);
            pipes[i].scored = false;
        }

        int score = 0;
        bool dead = false;

        while (!dead) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            bool act = JOY_act_pressed();
            if (act && !prev_act) {
                bird_vy16 = -54; // flap!
            }
            prev_act = act;

            bird_y16 += bird_vy16;
            bird_vy16 += 7;
            if (bird_vy16 > 64) bird_vy16 = 64;

            int by = bird_y16 / 16;
            if (by < 1 || by > 58) dead = true;

            for (int i = 0; i < 3; i++) {
                pipes[i].x -= 2;
                if (pipes[i].x < -12) {
                    int max_x = 0;
                    for (int j = 0; j < 3; j++) {
                        if (pipes[j].x > max_x) max_x = pipes[j].x;
                    }
                    pipes[i].x = max_x + 48;
                    pipes[i].gap_y = 12 + eg_rand(26);
                    pipes[i].scored = false;
                }
                if (!pipes[i].scored && pipes[i].x + 10 < bird_x) {
                    pipes[i].scored = true;
                    score++;
                    if (score > best) best = score;
                }
                // Collision
                if (bird_x + 6 > pipes[i].x && bird_x < pipes[i].x + 10) {
                    if (by < pipes[i].gap_y || by + 5 > pipes[i].gap_y + gap_h) {
                        dead = true;
                    }
                }
            }

            // Draw
            u8g2_ClearBuffer(u8g2);
            // Pipes
            for (int i = 0; i < 3; i++) {
                if (pipes[i].x > 128 || pipes[i].x < -12) continue;
                // Top pipe
                if (pipes[i].gap_y > 2) {
                    u8g2_DrawFrame(u8g2, pipes[i].x + 1, 0, 8, pipes[i].gap_y - 2);
                    u8g2_DrawBox(u8g2, pipes[i].x, pipes[i].gap_y - 3, 10, 3);
                }
                // Bottom pipe
                int bot_y = pipes[i].gap_y + gap_h;
                if (bot_y < 62) {
                    u8g2_DrawBox(u8g2, pipes[i].x, bot_y, 10, 3);
                    u8g2_DrawFrame(u8g2, pipes[i].x + 1, bot_y + 3, 8, 64 - bot_y - 3);
                }
            }

            // Bird
            u8g2_DrawBox(u8g2, bird_x, by, 7, 5);
            u8g2_DrawPixel(u8g2, bird_x + 7, by + 2); // beak
            u8g2_SetDrawColor(u8g2, 0);
            u8g2_DrawPixel(u8g2, bird_x + 5, by + 1); // eye
            u8g2_SetDrawColor(u8g2, 1);
            if (bird_vy16 < 0) {
                u8g2_DrawHLine(u8g2, bird_x + 1, by + 5, 3); // wing down
            } else {
                u8g2_DrawHLine(u8g2, bird_x + 1, by - 1, 3); // wing up
            }

            // Score box top-left
            char sbuf[16];
            snprintf(sbuf, sizeof(sbuf), "%d", score);
            u8g2_SetDrawColor(u8g2, 0);
            u8g2_DrawBox(u8g2, 0, 0, 22, 11);
            u8g2_SetDrawColor(u8g2, 1);
            u8g2_DrawUTF8(u8g2, 2, 9, sbuf);

            u8g2_SendBuffer(u8g2);
            eg_step_delay(32);
        }

        if (!eg_game_over_screen(u8g2, "THUA RỒI!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 3. SNAKE (Rắn săn mồi - Gạt trái rẽ trái, gạt phải rẽ phải)
// ============================================================================
void game_snake_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    // Grid: 30 cols x 13 rows, 4x4 px cells, offset x=4, y=11
    const int GW = 30;
    const int GH = 13;
    const int MAX_LEN = 120;

    while (1) {
        uint8_t sx[120];
        uint8_t sy[120];
        int len = 4;
        for (int i = 0; i < len; i++) {
            sx[i] = 10 - i;
            sy[i] = 6;
        }
        // dir: 0=Right, 1=Down, 2=Left, 3=Up
        int dir = 0;
        int pending_turn = 0; // -1 left, +1 right
        bool prev_l = false, prev_r = false;

        uint8_t fx = 20, fy = 6;
        int score = 0;
        bool dead = false;
        int tick = 0;

        while (!dead) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            bool l = JOY_left_pressed();
            bool r = JOY_right_pressed();
            if (l && !prev_l) pending_turn = -1;
            if (r && !prev_r) pending_turn = 1;
            prev_l = l;
            prev_r = r;

            int step_div = 5 - (score / 10);
            if (step_div < 2) step_div = 2;

            tick++;
            if (tick >= step_div) {
                tick = 0;
                if (pending_turn != 0) {
                    dir = (dir + pending_turn + 4) % 4;
                    pending_turn = 0;
                }
                int nx = sx[0];
                int ny = sy[0];
                if (dir == 0) nx++;
                else if (dir == 1) ny++;
                else if (dir == 2) nx--;
                else ny--;

                // Wrap around walls for fun 3-button play
                if (nx < 0) nx = GW - 1;
                if (nx >= GW) nx = 0;
                if (ny < 0) ny = GH - 1;
                if (ny >= GH) ny = 0;

                // Self collision
                for (int i = 0; i < len - 1; i++) {
                    if (sx[i] == nx && sy[i] == ny) {
                        dead = true;
                        break;
                    }
                }
                if (dead) break;

                bool ate = (nx == fx && ny == fy);
                if (ate && len < MAX_LEN) {
                    len++;
                }
                for (int i = len - 1; i > 0; i--) {
                    sx[i] = sx[i - 1];
                    sy[i] = sy[i - 1];
                }
                sx[0] = (uint8_t)nx;
                sy[0] = (uint8_t)ny;

                if (ate) {
                    score++;
                    if (score > best) best = score;
                    // Spawn new food not on snake
                    for (int tries = 0; tries < 50; tries++) {
                        uint8_t cx = (uint8_t)eg_rand(GW);
                        uint8_t cy = (uint8_t)eg_rand(GH);
                        bool hit = false;
                        for (int i = 0; i < len; i++) {
                            if (sx[i] == cx && sy[i] == cy) {
                                hit = true;
                                break;
                            }
                        }
                        if (!hit) {
                            fx = cx;
                            fy = cy;
                            break;
                        }
                    }
                }
            }

            // Draw
            u8g2_ClearBuffer(u8g2);
            char hud[30];
            snprintf(hud, sizeof(hud), "Rắn:%d  Cao:%d", score, best);
            u8g2_DrawUTF8(u8g2, 2, 9, hud);
            u8g2_DrawFrame(u8g2, 3, 10, GW * 4 + 2, GH * 4 + 2);

            // Food (blinking diamond/box)
            u8g2_DrawFrame(u8g2, 4 + fx * 4, 11 + fy * 4, 4, 4);
            // Snake
            for (int i = 0; i < len; i++) {
                if (i == 0) {
                    u8g2_DrawBox(u8g2, 4 + sx[i] * 4, 11 + sy[i] * 4, 4, 4);
                } else {
                    u8g2_DrawBox(u8g2, 5 + sx[i] * 4, 12 + sy[i] * 4, 3, 3);
                }
            }
            u8g2_SendBuffer(u8g2);
            eg_step_delay(28);
        }

        if (!eg_game_over_screen(u8g2, "ĐỤNG ĐUÔI!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 4. NITRO RACING (Đua xe 3 làn - Trái/Phải chuyển làn, Giữa bật Turbo)
// ============================================================================
void game_racing_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    // 3 lanes centered at x = 40, 64, 88 (road x=26..102)
    const int lane_x[3] = {40, 64, 88};

    while (1) {
        int player_lane = 1;
        int cur_x = lane_x[1];
        bool prev_l = false, prev_r = false, prev_act = false;
        int nitro_timer = 0;

        typedef struct {
            int lane;
            int y;
            bool active;
        } car_t;
        car_t enemies[4];
        memset(enemies, 0, sizeof(enemies));

        int score = 0;
        int road_off = 0;
        int spawn_cd = 18;
        bool dead = false;

        while (!dead) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            bool l = JOY_left_pressed();
            bool r = JOY_right_pressed();
            bool act = JOY_act_pressed();
            if (l && !prev_l && player_lane > 0) player_lane--;
            if (r && !prev_r && player_lane < 2) player_lane++;
            if (act && !prev_act && nitro_timer == 0) nitro_timer = 35;
            prev_l = l;
            prev_r = r;
            prev_act = act;

            // Smooth slide toward target lane
            int target_x = lane_x[player_lane];
            if (cur_x < target_x) cur_x += 6;
            if (cur_x > target_x) cur_x -= 6;
            if (abs(cur_x - target_x) < 6) cur_x = target_x;

            int base_spd = 2 + score / 200;
            if (base_spd > 5) base_spd = 5;
            int spd = base_spd + (nitro_timer > 0 ? 3 : 0);
            if (nitro_timer > 0) nitro_timer--;

            road_off = (road_off + spd) % 12;
            score += (nitro_timer > 0 ? 2 : 1);
            if (score > best) best = score;

            // Spawn enemies (always leave at least 1 open lane)
            spawn_cd--;
            if (spawn_cd <= 0) {
                int l1 = eg_rand(3);
                for (int i = 0; i < 4; i++) {
                    if (!enemies[i].active) {
                        enemies[i].active = true;
                        enemies[i].lane = l1;
                        enemies[i].y = -14;
                        break;
                    }
                }
                if (score > 150 && eg_rand(2) == 0) {
                    int l2 = (l1 + 1 + eg_rand(2)) % 3;
                    for (int i = 0; i < 4; i++) {
                        if (!enemies[i].active) {
                            enemies[i].active = true;
                            enemies[i].lane = l2;
                            enemies[i].y = -14;
                            break;
                        }
                    }
                }
                spawn_cd = 26 - base_spd * 2;
                if (spawn_cd < 15) spawn_cd = 15;
            }

            // Update enemies & collision
            for (int i = 0; i < 4; i++) {
                if (!enemies[i].active) continue;
                enemies[i].y += spd;
                if (enemies[i].y > 68) {
                    enemies[i].active = false;
                    continue;
                }
                int ex = lane_x[enemies[i].lane];
                if (abs(cur_x - ex) < 10 && enemies[i].y + 12 > 48 && enemies[i].y < 60) {
                    dead = true;
                }
            }

            // Draw
            u8g2_ClearBuffer(u8g2);
            // Road borders
            u8g2_DrawVLine(u8g2, 27, 0, 64);
            u8g2_DrawVLine(u8g2, 101, 0, 64);
            // Lane dividers
            for (int dy = road_off - 12; dy < 64; dy += 12) {
                u8g2_DrawVLine(u8g2, 52, dy, 6);
                u8g2_DrawVLine(u8g2, 76, dy, 6);
            }

            // Side HUD
            char sb[12];
            snprintf(sb, sizeof(sb), "%d", score);
            u8g2_DrawUTF8(u8g2, 1, 12, "Đ:");
            u8g2_DrawUTF8(u8g2, 1, 24, sb);
            if (nitro_timer > 0) {
                u8g2_DrawUTF8(u8g2, 1, 44, "TUR");
                u8g2_DrawUTF8(u8g2, 1, 56, "BO!");
            }
            snprintf(sb, sizeof(sb), "%d", best);
            u8g2_DrawUTF8(u8g2, 104, 12, "Cao");
            u8g2_DrawUTF8(u8g2, 104, 24, sb);

            // Player car (centered at cur_x, y=48..60)
            u8g2_DrawBox(u8g2, cur_x - 4, 48, 9, 12);
            u8g2_DrawBox(u8g2, cur_x - 6, 50, 2, 3);
            u8g2_DrawBox(u8g2, cur_x + 5, 50, 2, 3);
            u8g2_DrawBox(u8g2, cur_x - 6, 56, 2, 3);
            u8g2_DrawBox(u8g2, cur_x + 5, 56, 2, 3);
            u8g2_SetDrawColor(u8g2, 0);
            u8g2_DrawBox(u8g2, cur_x - 2, 51, 5, 4); // windshield
            u8g2_SetDrawColor(u8g2, 1);

            // Enemy cars
            for (int i = 0; i < 4; i++) {
                if (!enemies[i].active) continue;
                int ex = lane_x[enemies[i].lane];
                int ey = enemies[i].y;
                u8g2_DrawFrame(u8g2, ex - 4, ey, 9, 12);
                u8g2_DrawBox(u8g2, ex - 2, ey + 2, 5, 8);
                u8g2_DrawBox(u8g2, ex - 6, ey + 2, 2, 3);
                u8g2_DrawBox(u8g2, ex + 5, ey + 2, 2, 3);
                u8g2_DrawBox(u8g2, ex - 6, ey + 7, 2, 3);
                u8g2_DrawBox(u8g2, ex + 5, ey + 7, 2, 3);
            }

            u8g2_SendBuffer(u8g2);
            eg_step_delay(30);
        }

        if (!eg_game_over_screen(u8g2, "TAI NẠN!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 5. PONG AI (Bóng bàn - Trái: Lên, Phải: Xuống, chạm 7 điểm thắng)
// ============================================================================
void game_pong_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int wins = 0;

    while (1) {
        int p_score = 0, ai_score = 0;
        int p_y = 30, ai_y = 30;
        const int pad_h = 14;
        const int top_y = 11, bot_y = 63;

        int bx16 = 64 * 16, by16 = 36 * 16;
        int vx16 = -36, vy16 = 18;

        while (p_score < 7 && ai_score < 7) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            if (JOY_left_pressed() && p_y > top_y + 1) p_y -= 3;
            if (JOY_right_pressed() && p_y + pad_h < bot_y) p_y += 3;

            // AI paddle
            int ball_cy = by16 / 16;
            int ai_cy = ai_y + pad_h / 2;
            if (vx16 > 0) {
                if (ai_cy < ball_cy - 2 && ai_y + pad_h < bot_y) ai_y += 2;
                else if (ai_cy > ball_cy + 2 && ai_y > top_y + 1) ai_y -= 2;
            }

            bx16 += vx16;
            by16 += vy16;
            int bx = bx16 / 16;
            int by = by16 / 16;

            if (by <= top_y + 2) {
                by16 = (top_y + 2) * 16;
                vy16 = -vy16;
            }
            if (by >= bot_y - 2) {
                by16 = (bot_y - 2) * 16;
                vy16 = -vy16;
            }

            // Player paddle hit (x=6..8)
            if (vx16 < 0 && bx <= 10 && bx >= 5 && by >= p_y - 2 && by <= p_y + pad_h + 2) {
                vx16 = -vx16 + 3;
                if (vx16 > 64) vx16 = 64;
                vy16 = (by - (p_y + pad_h / 2)) * 5;
                if (vy16 == 0) vy16 = 8;
            }
            // AI paddle hit (x=119..121)
            if (vx16 > 0 && bx >= 117 && bx <= 122 && by >= ai_y - 2 && by <= ai_y + pad_h + 2) {
                vx16 = -vx16 - 3;
                if (vx16 < -64) vx16 = -64;
                vy16 = (by - (ai_y + pad_h / 2)) * 5;
            }

            // Score check
            if (bx < 0) {
                ai_score++;
                bx16 = 64 * 16;
                by16 = (24 + eg_rand(24)) * 16;
                vx16 = 34;
                vy16 = eg_rand(2) ? 16 : -16;
                eg_step_delay(350);
            } else if (bx > 127) {
                p_score++;
                bx16 = 64 * 16;
                by16 = (24 + eg_rand(24)) * 16;
                vx16 = -34;
                vy16 = eg_rand(2) ? 16 : -16;
                eg_step_delay(350);
            }

            // Draw
            u8g2_ClearBuffer(u8g2);
            char hud[30];
            snprintf(hud, sizeof(hud), "Bạn %d - %d Máy", p_score, ai_score);
            u8g2_DrawUTF8(u8g2, 26, 9, hud);
            u8g2_DrawHLine(u8g2, 0, top_y, 128);
            u8g2_DrawHLine(u8g2, 0, bot_y, 128);
            for (int cy = top_y + 2; cy < bot_y; cy += 6) {
                u8g2_DrawVLine(u8g2, 64, cy, 3);
            }
            u8g2_DrawBox(u8g2, 6, p_y, 3, pad_h);
            u8g2_DrawBox(u8g2, 119, ai_y, 3, pad_h);
            u8g2_DrawBox(u8g2, bx - 1, by - 1, 3, 3);
            u8g2_SendBuffer(u8g2);
            eg_step_delay(26);
        }

        if (p_score >= 7) wins++;
        if (!eg_game_over_screen(u8g2, p_score >= 7 ? "BẠN THẮNG!" : "MÁY THẮNG!", p_score, wins)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 6. METEOR DODGE (Né thiên thạch - Trái/Phải né, Giữa bật Khiên)
// ============================================================================
void game_meteor_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    while (1) {
        int ship_x = 64;
        int shield_time = 0;
        int shield_cd = 0;
        bool prev_act = false;

        typedef struct {
            int x;
            int y;
            int r;
            int spd;
            bool active;
            bool star;
        } rock_t;
        rock_t rocks[8];
        memset(rocks, 0, sizeof(rocks));

        int score = 0;
        int frame = 0;
        bool dead = false;

        while (!dead) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            if (JOY_left_pressed() && ship_x > 6) ship_x -= 4;
            if (JOY_right_pressed() && ship_x < 121) ship_x += 4;

            bool act = JOY_act_pressed();
            if (act && !prev_act && shield_cd == 0) {
                shield_time = 45;
                shield_cd = 150;
            }
            prev_act = act;
            if (shield_time > 0) shield_time--;
            if (shield_cd > 0) shield_cd--;

            // Spawn meteors & bonus stars
            if (frame % 7 == 0) {
                for (int i = 0; i < 8; i++) {
                    if (!rocks[i].active) {
                        rocks[i].active = true;
                        rocks[i].x = 6 + eg_rand(116);
                        rocks[i].y = 11;
                        rocks[i].star = (eg_rand(6) == 0);
                        rocks[i].r = rocks[i].star ? 2 : (2 + eg_rand(3));
                        rocks[i].spd = 2 + eg_rand(2) + score / 250;
                        if (rocks[i].spd > 5) rocks[i].spd = 5;
                        break;
                    }
                }
            }

            for (int i = 0; i < 8; i++) {
                if (!rocks[i].active) continue;
                rocks[i].y += rocks[i].spd;
                if (rocks[i].y > 66) {
                    rocks[i].active = false;
                    continue;
                }
                int dx = abs(rocks[i].x - ship_x);
                int dy = abs(rocks[i].y - 56);
                if (dx < rocks[i].r + 5 && dy < rocks[i].r + 4) {
                    if (rocks[i].star) {
                        score += 10;
                        rocks[i].active = false;
                    } else if (shield_time > 0) {
                        score += 3;
                        rocks[i].active = false;
                    } else {
                        dead = true;
                    }
                }
            }

            frame++;
            if (frame % 4 == 0) score++;
            if (score > best) best = score;

            // Draw
            u8g2_ClearBuffer(u8g2);
            char hud[28];
            snprintf(hud, sizeof(hud), "Đ:%d %s", score, shield_cd == 0 ? "[Khiên OK]" : "");
            u8g2_DrawUTF8(u8g2, 2, 9, hud);
            if (shield_cd > 0) {
                int bar = (150 - shield_cd) * 32 / 150;
                u8g2_DrawFrame(u8g2, 92, 2, 34, 6);
                u8g2_DrawBox(u8g2, 93, 3, bar, 4);
            }
            u8g2_DrawHLine(u8g2, 0, 10, 128);

            // Spaceship triangle
            u8g2_DrawTriangle(u8g2, ship_x, 51, ship_x - 5, 60, ship_x + 5, 60);
            if (shield_time > 0) {
                u8g2_DrawCircle(u8g2, ship_x, 56, 8, U8G2_DRAW_ALL);
            }

            for (int i = 0; i < 8; i++) {
                if (!rocks[i].active) continue;
                if (rocks[i].star) {
                    u8g2_DrawHLine(u8g2, rocks[i].x - 2, rocks[i].y, 5);
                    u8g2_DrawVLine(u8g2, rocks[i].x, rocks[i].y - 2, 5);
                } else {
                    u8g2_DrawDisc(u8g2, rocks[i].x, rocks[i].y, rocks[i].r, U8G2_DRAW_ALL);
                }
            }
            u8g2_SendBuffer(u8g2);
            eg_step_delay(30);
        }

        if (!eg_game_over_screen(u8g2, "NỔ TÀU!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 7. DOODLE JUMP (Nhảy bậc - Trái/Phải điều khiển hướng rơi)
// ============================================================================
void game_doodle_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    while (1) {
        typedef struct {
            int x;
            int y;
            int vx;
            bool spring;
        } plat_t;
        plat_t plats[7];
        for (int i = 0; i < 7; i++) {
            plats[i].x = 10 + eg_rand(90);
            plats[i].y = 58 - i * 9;
            plats[i].vx = 0;
            plats[i].spring = false;
        }
        // Guaranteed start platform under player
        plats[0].x = 54;
        plats[0].y = 58;

        int px = 62;
        int py16 = 46 * 16;
        int vy16 = -55;
        int score = 0;
        bool dead = false;

        while (!dead) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            if (JOY_left_pressed()) px -= 4;
            if (JOY_right_pressed()) px += 4;
            if (px < 0) px = 127;
            if (px > 127) px = 0;

            int old_y = py16 / 16;
            py16 += vy16;
            vy16 += 5;
            if (vy16 > 64) vy16 = 64;
            int py = py16 / 16;

            // Update moving platforms
            for (int i = 0; i < 7; i++) {
                if (plats[i].vx != 0) {
                    plats[i].x += plats[i].vx;
                    if (plats[i].x < 2 || plats[i].x > 106) plats[i].vx = -plats[i].vx;
                }
            }

            // Land on platform when falling
            if (vy16 > 0) {
                for (int i = 0; i < 7; i++) {
                    if (px + 4 >= plats[i].x && px - 2 <= plats[i].x + 20 &&
                        old_y + 6 <= plats[i].y + 2 && py + 6 >= plats[i].y) {
                        vy16 = plats[i].spring ? -95 : -62;
                        py16 = (plats[i].y - 6) * 16;
                        break;
                    }
                }
            }

            // Scroll world up when player goes above y=24
            if (py < 24) {
                int dy = 24 - py;
                py16 = 24 * 16;
                score += dy;
                if (score > best) best = score;
                for (int i = 0; i < 7; i++) {
                    plats[i].y += dy;
                    if (plats[i].y > 63) {
                        plats[i].y -= 63;
                        plats[i].x = 4 + eg_rand(102);
                        plats[i].vx = (score > 120 && eg_rand(3) == 0) ? (eg_rand(2) ? 1 : -1) : 0;
                        plats[i].spring = (eg_rand(7) == 0);
                    }
                }
            }

            if (py16 / 16 > 64) dead = true;

            // Draw
            u8g2_ClearBuffer(u8g2);
            for (int i = 0; i < 7; i++) {
                u8g2_DrawBox(u8g2, plats[i].x, plats[i].y, 20, 3);
                if (plats[i].spring) {
                    u8g2_DrawBox(u8g2, plats[i].x + 8, plats[i].y - 2, 4, 2);
                }
            }
            // Jumper sprite
            int jy = py16 / 16;
            u8g2_DrawBox(u8g2, px - 2, jy, 6, 6);
            u8g2_SetDrawColor(u8g2, 0);
            u8g2_DrawPixel(u8g2, px - 1, jy + 1);
            u8g2_DrawPixel(u8g2, px + 2, jy + 1);
            u8g2_SetDrawColor(u8g2, 1);

            char sbuf[16];
            snprintf(sbuf, sizeof(sbuf), "%d", score);
            u8g2_DrawUTF8(u8g2, 2, 10, sbuf);

            u8g2_SendBuffer(u8g2);
            eg_step_delay(30);
        }

        if (!eg_game_over_screen(u8g2, "RƠI RỒI!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}

// ============================================================================
// 8. STAR CATCHER (Hứng sao - Hứng sao +1, kim cương +3, né bom)
// ============================================================================
void game_catcher_run(void) {
    u8g2_t *u8g2 = eg_begin();
    int best = 0;

    while (1) {
        int bx = 56;
        int lives = 3;
        int score = 0;
        int frame = 0;

        typedef struct {
            int x;
            int y;
            int spd;
            uint8_t kind; // 0=star, 1=gem, 2=bomb
            bool active;
        } drop_t;
        drop_t drops[6];
        memset(drops, 0, sizeof(drops));

        while (lives > 0) {
            if (JOY_exit()) {
                eg_end(u8g2);
                return;
            }
            if (JOY_left_pressed() && bx > 2) bx -= 5;
            if (JOY_right_pressed() && bx < 108) bx += 5;

            int spawn_rate = 14 - score / 25;
            if (spawn_rate < 6) spawn_rate = 6;

            if (frame % spawn_rate == 0) {
                for (int i = 0; i < 6; i++) {
                    if (!drops[i].active) {
                        drops[i].active = true;
                        drops[i].x = 6 + eg_rand(116);
                        drops[i].y = 12;
                        drops[i].spd = 2 + eg_rand(2) + score / 40;
                        if (drops[i].spd > 5) drops[i].spd = 5;
                        int r = eg_rand(10);
                        if (r < 3) drops[i].kind = 2;      // bomb 30%
                        else if (r == 9) drops[i].kind = 1; // gem 10%
                        else drops[i].kind = 0;             // star 60%
                        break;
                    }
                }
            }

            for (int i = 0; i < 6; i++) {
                if (!drops[i].active) continue;
                drops[i].y += drops[i].spd;
                if (drops[i].y >= 54 && drops[i].y <= 62 && drops[i].x >= bx - 2 && drops[i].x <= bx + 20) {
                    if (drops[i].kind == 2) {
                        lives--;
                    } else if (drops[i].kind == 1) {
                        score += 3;
                    } else {
                        score += 1;
                    }
                    if (score > best) best = score;
                    drops[i].active = false;
                } else if (drops[i].y > 64) {
                    drops[i].active = false;
                }
            }

            frame++;

            // Draw
            u8g2_ClearBuffer(u8g2);
            char hud[28];
            snprintf(hud, sizeof(hud), "Điểm:%d  Tim:%d", score, lives);
            u8g2_DrawUTF8(u8g2, 2, 9, hud);
            u8g2_DrawHLine(u8g2, 0, 10, 128);

            // Basket
            u8g2_DrawFrame(u8g2, bx, 56, 18, 6);
            u8g2_DrawBox(u8g2, bx + 1, 59, 16, 3);

            // Falling objects
            for (int i = 0; i < 6; i++) {
                if (!drops[i].active) continue;
                int x = drops[i].x, y = drops[i].y;
                if (drops[i].kind == 0) {
                    // Star '+'
                    u8g2_DrawHLine(u8g2, x - 2, y, 5);
                    u8g2_DrawVLine(u8g2, x, y - 2, 5);
                } else if (drops[i].kind == 1) {
                    // Gem diamond
                    u8g2_DrawBox(u8g2, x - 2, y - 2, 5, 5);
                    u8g2_SetDrawColor(u8g2, 0);
                    u8g2_DrawPixel(u8g2, x, y);
                    u8g2_SetDrawColor(u8g2, 1);
                } else {
                    // Bomb (disc + fuse)
                    u8g2_DrawDisc(u8g2, x, y, 3, U8G2_DRAW_ALL);
                    u8g2_DrawPixel(u8g2, x + 2, y - 4);
                }
            }

            u8g2_SendBuffer(u8g2);
            eg_step_delay(30);
        }

        if (!eg_game_over_screen(u8g2, "HẾT TIM!", score, best)) {
            break;
        }
    }
    eg_end(u8g2);
}
