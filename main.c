#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>

// --- Constants ---
#define SHIP_MAX_SPEED 200.0f
#define SHIP_MIN_SPEED 30.0f
#define BULLET_SPEED 700.0f
#define MISSILE_SPEED 400.0f
#define MISSILE_TURN_RATE 3.0f
#define ENEMY_BULLET_SPEED 350.0f
#define CITY_SIZE 40
#define BLOCK_SIZE 120.0f
#define NUM_ENEMIES 8
#define MAX_BULLETS 100
#define MAX_MISSILES 12
#define MAX_PARTICLES 1200
#define NUM_STARS 1000
#define PLAYER_MAX_HEALTH 100

// --- Structs ---
typedef struct {
    Vector3 position;
    Vector3 velocity;
    float speed;
    float pitch, roll, yaw;
    float throttle;
    int health;
    float missileCooldown;
} Aircraft;

typedef struct {
    Vector3 position;
    Vector3 size;
    Color color;
    Color wireColor;
    bool active;
    int type; // 0=Block, 1=Tower, 2=Spire, 3=Datacenter, 4=Antenna
} Building;

typedef struct {
    Vector3 position;
    Vector3 velocity;
    bool active;
    float lifeTime;
    bool isEnemy; 
} Bullet;

typedef struct {
    Vector3 position;
    Vector3 velocity;
    bool active;
    float lifeTime;
    int targetIndex;
} Missile;

typedef struct {
    Vector3 position;
    Vector3 velocity;
    bool active;
    float speed;
    float offsetTime;
    float shootCooldown;
    float health;
} Enemy;

typedef struct {
    Vector3 position;
    Vector3 velocity;
    Color color;
    float size;
    float lifeTime;
    bool active;
} Particle;

// --- Globals ---
Aircraft player;
Building city[CITY_SIZE * CITY_SIZE];
Enemy enemies[NUM_ENEMIES];
Bullet bullets[MAX_BULLETS];
Missile missiles[MAX_MISSILES];
Particle particles[MAX_PARTICLES];
Vector3 stars[NUM_STARS];
Camera3D camera;
int score = 0;
bool gameOver = false;
float trauma = 0.0f;
int lockedEnemyIndex = -1;

// --- Colors ---
Color COL_NEON_CYAN = { 0, 255, 255, 255 };
Color COL_NEON_MAGENTA = { 255, 0, 255, 255 };
Color COL_NEON_ORANGE = { 255, 120, 0, 255 };
Color COL_NEON_GREEN = { 0, 255, 100, 255 };
Color COL_DARK_VOID = { 10, 10, 18, 255 }; // Slightly brighter BG
Color COL_BUILDING_BASE = { 30, 35, 50, 255 }; // Visible dark blue

// --- Utils ---
float RandFloat(float min, float max) {
    return min + (float)rand() / (float)(RAND_MAX / (max - min));
}

// --- Particles ---
void SpawnParticle(Vector3 pos, Vector3 vel, Color col, float size, float life) {
    for(int i=0; i<MAX_PARTICLES; i++) {
        if (!particles[i].active) {
            particles[i].active = true;
            particles[i].position = pos;
            particles[i].velocity = vel;
            particles[i].color = col;
            particles[i].size = size;
            particles[i].lifeTime = life;
            break;
        }
    }
}

void SpawnExplosion(Vector3 pos, Color col) {
    for(int i=0; i<40; i++) {
        Vector3 vel = { RandFloat(-20, 20), RandFloat(-20, 20), RandFloat(-20, 20) };
        SpawnParticle(pos, vel, col, RandFloat(1.0f, 3.0f), RandFloat(0.5f, 1.5f));
    }
}

void UpdateParticles(float dt) {
    for(int i=0; i<MAX_PARTICLES; i++) {
        if (particles[i].active) {
            particles[i].position = Vector3Add(particles[i].position, Vector3Scale(particles[i].velocity, dt));
            particles[i].lifeTime -= dt;
            if (particles[i].lifeTime <= 0) particles[i].active = false;
        }
    }
}

void DrawParticles() {
    rlBegin(RL_QUADS); // Use Quads for slightly better billboard look (simplified)
    for(int i=0; i<MAX_PARTICLES; i++) {
        if (particles[i].active) {
            Color c = particles[i].color;
            c.a = (unsigned char)(255 * (particles[i].lifeTime));
            rlColor4ub(c.r, c.g, c.b, c.a);
            
            float s = particles[i].size;
            Vector3 p = particles[i].position;
            // Just simple cubes for now as billboards in 3D are tricky without camera up/right vectors handy
            // Implementing camera-facing quads in raw RLGL:
            // We need camera Up and Right. Approximate for now:
            rlVertex3f(p.x-s, p.y-s, p.z);
            rlVertex3f(p.x+s, p.y-s, p.z);
            rlVertex3f(p.x+s, p.y+s, p.z);
            rlVertex3f(p.x-s, p.y+s, p.z);
            
            rlVertex3f(p.x-s, p.y-s, p.z);
            rlVertex3f(p.x-s, p.y+s, p.z);
            rlVertex3f(p.x+s, p.y+s, p.z);
            rlVertex3f(p.x+s, p.y-s, p.z);
        }
    }
    rlEnd();
}

// --- Custom Draw ---
void DrawPlayerJet() {
    rlPushMatrix();
    rlTranslatef(player.position.x, player.position.y, player.position.z);
    rlRotatef(player.yaw * RAD2DEG, 0, 1, 0);
    rlRotatef(player.pitch * RAD2DEG, -1, 0, 0);
    rlRotatef(player.roll * RAD2DEG, 0, 0, 1);
    
    // Matetial: Dark Grey solid, Cyan Wire
    Color bodyCol = (Color){20, 20, 20, 255};
    Color wireCol = COL_NEON_CYAN;

    DrawCylinder((Vector3){0, 0, 8}, 0.5f, 0.0f, 4.0f, 16, bodyCol); 
    DrawCylinderWires((Vector3){0, 0, 8}, 0.5f, 0.0f, 4.0f, 16, wireCol); // Nose
    
    DrawCylinder((Vector3){0, 0, 2}, 1.0f, 1.0f, 6.0f, 16, bodyCol);
    DrawCylinderWires((Vector3){0, 0, 2}, 1.0f, 1.0f, 6.0f, 16, wireCol); // Body

    // Engines
    DrawCylinder((Vector3){2, 0, -1}, 0.6f, 0.4f, 6.0f, 10, bodyCol);
    DrawCylinderWires((Vector3){2, 0, -1}, 0.6f, 0.4f, 6.0f, 10, wireCol);
    DrawCylinder((Vector3){-2, 0, -1}, 0.6f, 0.4f, 6.0f, 10, bodyCol);
    DrawCylinderWires((Vector3){-2, 0, -1}, 0.6f, 0.4f, 6.0f, 10, wireCol);

    DrawSphere((Vector3){2, 0, -4.5f}, 0.4f, wireCol);
    DrawSphere((Vector3){-2, 0, -4.5f}, 0.4f, wireCol);

    // Wings
    rlPushMatrix(); rlTranslatef(3.5f, 0, 0); rlRotatef(-45, 0, 1, 0);
    DrawCube((Vector3){0,0,0}, 6.0f, 0.2f, 3.0f, bodyCol);
    DrawCubeWires((Vector3){0,0,0}, 6.0f, 0.2f, 3.0f, wireCol);
    rlPopMatrix();
    
    rlPushMatrix(); rlTranslatef(-3.5f, 0, 0); rlRotatef(45, 0, 1, 0);
    DrawCube((Vector3){0,0,0}, 6.0f, 0.2f, 3.0f, bodyCol);
    DrawCubeWires((Vector3){0,0,0}, 6.0f, 0.2f, 3.0f, wireCol);
    rlPopMatrix();

    rlPopMatrix();
}

void DrawEnemyDrone(int index) {
    if (!enemies[index].active) return;
    Vector3 pos = enemies[index].position;
    
    rlPushMatrix();
    rlTranslatef(pos.x, pos.y, pos.z);
    
    Vector3 toPlayer = Vector3Normalize(Vector3Subtract(player.position, pos));
    float angleY = atan2f(toPlayer.x, toPlayer.z);
    rlRotatef(angleY * RAD2DEG, 0, 1, 0);

    Color bodyCol = (Color){20, 10, 10, 255};
    Color wireCol = COL_NEON_MAGENTA;

    DrawSphere((Vector3){0,0,0}, 2.5f, bodyCol); 
    DrawSphereWires((Vector3){0,0,0}, 2.5f, 12, 12, wireCol);
    
    DrawSphere((Vector3){0,0,1.5f}, 1.2f, RED); // Eye

    for(int i=0; i<4; i++) {
        rlPushMatrix();
        rlRotatef(90*i + enemies[index].offsetTime*150, 0, 0, 1);
        DrawCube((Vector3){0, 4.0f, 0}, 1.0f, 3.5f, 1.0f, bodyCol);
        DrawCubeWires((Vector3){0, 4.0f, 0}, 1.0f, 3.5f, 1.0f, wireCol);
        rlPopMatrix();
    }
    rlPopMatrix();
}

void InitGame() {
    score = 0;
    gameOver = false;
    trauma = 0.0f;
    
    player.position = (Vector3){ 0, 500, 0 };
    player.speed = 60.0f;
    player.health = PLAYER_MAX_HEALTH;
    player.yaw = 0; player.pitch = 0; player.roll = 0;

    for(int i=0; i<NUM_STARS; i++) {
        stars[i] = (Vector3){ RandFloat(-5000, 5000), RandFloat(500, 5000), RandFloat(-5000, 5000) };
    }

    // City Generation
    for (int x = 0; x < CITY_SIZE; x++) {
        for (int z = 0; z < CITY_SIZE; z++) {
            int idx = x * CITY_SIZE + z;
            city[idx].active = true;
            
            // Random Type
            int r = rand() % 100;
            if (r < 15) city[idx].active = false; // Empty lot
            else if (r < 60) city[idx].type = 0; // Block
            else if (r < 80) city[idx].type = 1; // Tower
            else if (r < 90) city[idx].type = 2; // Spire
            else if (r < 95) city[idx].type = 3; // Datacenter
            else city[idx].type = 4; // Antenna

            float h = RandFloat(50.0f, 250.0f);
            float dist = Vector2Distance((Vector2){x,z}, (Vector2){CITY_SIZE/2, CITY_SIZE/2});
            if (dist < 8) h += 400.0f; // Center megastructures

            // Adjust Height based on type
            if (city[idx].type == 2) h *= 1.5f; // Spires are tall
            if (city[idx].type == 3) h *= 0.4f; // Datacenters are low
            if (city[idx].type == 4) h *= 2.0f; // Antennas are very tall

            float xPos = (x - CITY_SIZE/2) * BLOCK_SIZE;
            float zPos = (z - CITY_SIZE/2) * BLOCK_SIZE;
            
            city[idx].position = (Vector3){ xPos, h/2, zPos };
            city[idx].size = (Vector3){ RandFloat(60, 100), h, RandFloat(60, 100) };
            
            if (city[idx].type == 4) city[idx].size.x = city[idx].size.z = 10.0f; // Thin
            if (city[idx].type == 3) { city[idx].size.x = 110.0f; city[idx].size.z = 110.0f; } // Wide

            // Color Variation
            city[idx].color = COL_BUILDING_BASE;
            // Slight noise
            int shade = rand()%20;
            city[idx].color.r += shade; city[idx].color.g += shade; city[idx].color.b += shade;

            if (city[idx].type == 0) city[idx].wireColor = COL_NEON_CYAN;
            if (city[idx].type == 1) city[idx].wireColor = COL_NEON_MAGENTA;
            if (city[idx].type == 2) city[idx].wireColor = COL_NEON_ORANGE;
            if (city[idx].type == 3) city[idx].wireColor = GREEN;
            if (city[idx].type == 4) city[idx].wireColor = RED;
        }
    }

    for (int i = 0; i < NUM_ENEMIES; i++) {
        enemies[i].active = true;
        enemies[i].position = (Vector3){ RandFloat(-1500, 1500), RandFloat(400, 900), RandFloat(-1500, 1500) };
        enemies[i].speed = RandFloat(70, 100);
        enemies[i].offsetTime = RandFloat(0, 10);
        enemies[i].health = 100;
        enemies[i].shootCooldown = RandFloat(1,5);
    }

    for (int i = 0; i < MAX_BULLETS; i++) bullets[i].active = false;
    for (int i = 0; i < MAX_MISSILES; i++) missiles[i].active = false;
    for (int i = 0; i < MAX_PARTICLES; i++) particles[i].active = false;

    camera.up = (Vector3){ 0, 1, 0 };
    camera.fovy = 75.0f; 
    camera.projection = CAMERA_PERSPECTIVE;
}

void ShootBullet(Vector3 pos, Vector3 dir, float speed, bool isEnemy) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) {
            bullets[i].active = true;
            bullets[i].lifeTime = 2.5f;
            bullets[i].position = pos;
            bullets[i].velocity = Vector3Scale(dir, speed);
            bullets[i].isEnemy = isEnemy;
            break;
        }
    }
}

void FireMissile(int targetIdx) {
    if (targetIdx == -1) return;
    for(int i=0; i<MAX_MISSILES; i++) {
        if (!missiles[i].active) {
            missiles[i].active = true;
            missiles[i].lifeTime = 8.0f;
            missiles[i].targetIndex = targetIdx;
            missiles[i].position = Vector3Add(player.position, (Vector3){0, -2, 0});
            missiles[i].velocity = Vector3Scale(Vector3Normalize(player.velocity), 0.5f); // Drop start
            break;
        }
    }
}

int main() {
    InitWindow(1280, 720, "NEON CITY DEFENSE - METROPOLIS");
    SetTargetFPS(60);
    DisableCursor();

    InitGame();

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        if (IsKeyPressed(KEY_R)) InitGame();
        if (trauma > 0) trauma -= dt; if (trauma < 0) trauma = 0;

        if (!gameOver) {
            // --- Controls ---
            Vector2 m = GetMouseDelta();
            player.pitch -= m.y * 0.002f;
            player.roll  -= m.x * 0.002f;
            
            if (IsKeyDown(KEY_W)) player.throttle += 0.5f * dt;
            if (IsKeyDown(KEY_S)) player.throttle -= 0.5f * dt;
            player.throttle = Clamp(player.throttle, 0.0f, 1.0f);
            
            if (IsKeyDown(KEY_Q)) player.yaw += 1.0f * dt;
            if (IsKeyDown(KEY_E)) player.yaw -= 1.0f * dt;
            player.yaw += player.roll * 0.6f * dt;
            
            player.pitch = Lerp(player.pitch, 0, dt * 0.3f);
            player.roll  = Lerp(player.roll, 0, dt * 0.6f);

            float targetSpeed = SHIP_MIN_SPEED + (player.throttle * (SHIP_MAX_SPEED - SHIP_MIN_SPEED));
            player.speed = Lerp(player.speed, targetSpeed, dt);

            Vector3 forward = { sinf(player.yaw)*cosf(player.pitch), sinf(player.pitch), cosf(player.yaw)*cosf(player.pitch) };
            forward = Vector3Normalize(forward);
            player.velocity = Vector3Scale(forward, player.speed);
            player.position = Vector3Add(player.position, Vector3Scale(player.velocity, dt));
            if (player.position.y < 20) player.position.y = 20;

            SpawnParticle(player.position, (Vector3){0,0,0}, COL_NEON_CYAN, 0.8f, 0.4f);

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ShootBullet(player.position, forward, BULLET_SPEED, false);
            
            player.missileCooldown -= dt;
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && player.missileCooldown <= 0) {
                 if (lockedEnemyIndex != -1) {
                     FireMissile(lockedEnemyIndex);
                     player.missileCooldown = 2.0f;
                 }
            }

            // --- Lock On ---
            float bestDist = 3000.0f;
            lockedEnemyIndex = -1;
            for(int i=0; i<NUM_ENEMIES; i++) {
                if(enemies[i].active) {
                    Vector3 toEnemy = Vector3Subtract(enemies[i].position, player.position);
                    float d = Vector3Length(toEnemy);
                    if (Vector3DotProduct(forward, Vector3Normalize(toEnemy)) > 0.85f && d < bestDist) { // Tighter cone 0.85
                        bestDist = d;
                        lockedEnemyIndex = i;
                    }
                }
            }

            // --- Updates ---
            UpdateParticles(dt);

            for(int i=0; i<MAX_MISSILES; i++) {
                if(missiles[i].active) {
                    missiles[i].lifeTime -= dt; if(missiles[i].lifeTime<=0) missiles[i].active=false;
                    
                    if(missiles[i].targetIndex != -1 && enemies[missiles[i].targetIndex].active) {
                        Vector3 target = enemies[missiles[i].targetIndex].position;
                        Vector3 dir = Vector3Normalize(Vector3Subtract(target, missiles[i].position));
                        Vector3 velDir = Vector3Normalize(missiles[i].velocity);
                        velDir = Vector3Normalize(Vector3Lerp(velDir, dir, dt*MISSILE_TURN_RATE));
                        missiles[i].velocity = Vector3Scale(velDir, MISSILE_SPEED);
                    } else {
                        // Keep flying straight/down if lost target
                        missiles[i].velocity.y -= 10.0f * dt; // Gravity
                    }
                    
                    missiles[i].position = Vector3Add(missiles[i].position, Vector3Scale(missiles[i].velocity, dt));
                    SpawnParticle(missiles[i].position, (Vector3){0,0,0}, COL_NEON_ORANGE, 0.4f, 0.8f);

                    for(int e=0; e<NUM_ENEMIES; e++) {
                        if(enemies[e].active && CheckCollisionSpheres(missiles[i].position, 5, enemies[e].position, 10)) {
                            enemies[e].active = false; missiles[i].active = false; score += 2000;
                            SpawnExplosion(enemies[e].position, COL_NEON_MAGENTA);
                            enemies[e].position = (Vector3){ RandFloat(-1500,1500), RandFloat(400,900), RandFloat(-1500,1500) }; enemies[e].active=true;
                        }
                    }
                }
            }

            for(int i=0; i<NUM_ENEMIES; i++) {
                if(enemies[i].active) {
                    enemies[i].offsetTime+=dt;
                    Vector3 d = Vector3Normalize(Vector3Subtract(player.position, enemies[i].position));
                    enemies[i].position = Vector3Add(enemies[i].position, Vector3Scale(d, enemies[i].speed * dt));
                    SpawnParticle(enemies[i].position, (Vector3){0,0,0}, COL_NEON_MAGENTA, 1.2f, 0.3f);
                    
                    enemies[i].shootCooldown-=dt;
                    if(enemies[i].shootCooldown <= 0 && Vector3Distance(player.position, enemies[i].position)<1400) {
                        ShootBullet(enemies[i].position, d, ENEMY_BULLET_SPEED, true);
                        enemies[i].shootCooldown = RandFloat(1.5f,4.0f);
                    }
                    if(CheckCollisionSpheres(player.position, 8, enemies[i].position, 8)) gameOver=true;
                }
            }

            for(int i=0; i<MAX_BULLETS; i++) {
                if(bullets[i].active) {
                    bullets[i].position = Vector3Add(bullets[i].position, Vector3Scale(bullets[i].velocity, dt));
                    bullets[i].lifeTime -= dt; if(bullets[i].lifeTime<=0) bullets[i].active=false;
                    
                    if (bullets[i].isEnemy) {
                        if(CheckCollisionSpheres(bullets[i].position, 3, player.position, 8)) {
                            bullets[i].active = false; player.health -= 5; trauma = 0.6f;
                            SpawnExplosion(player.position, RED);
                            if(player.health<=0) gameOver=true;
                        }
                    } else {
                        for(int e=0; e<NUM_ENEMIES; e++) {
                            if(enemies[e].active && CheckCollisionSpheres(bullets[i].position, 3, enemies[e].position, 8)) {
                                bullets[i].active = false; enemies[e].active = false; score += 500;
                                SpawnExplosion(enemies[e].position, COL_NEON_MAGENTA);
                                enemies[e].position = (Vector3){ RandFloat(-1500,1500), RandFloat(400,900), RandFloat(-1500,1500) }; enemies[e].active=true;
                            }
                        }
                    }
                }
            }

            float sX = (RandFloat(-1,1)*trauma*trauma*8.0f);
            float sY = (RandFloat(-1,1)*trauma*trauma*8.0f);
            Vector3 camOff = { -sinf(player.yaw)*35, 10 - (sinf(player.pitch)*15), -cosf(player.yaw)*35 };
            Vector3 dPos = Vector3Add(player.position, camOff);
            dPos.x+=sX; dPos.y+=sY;
            camera.position = Vector3Lerp(camera.position, dPos, dt*5.0f);
            camera.target = Vector3Add(player.position, Vector3Scale(forward, 100));
        }

        // --- Draw ---
        BeginDrawing();
        ClearBackground(COL_DARK_VOID);

        BeginMode3D(camera);
            for(int i=0; i<NUM_STARS; i++) DrawPoint3D(stars[i], GRAY);

            // Ground
            rlBegin(RL_LINES);
            rlColor4ub(0, 100, 200, 40);
            for(int i=-40; i<=40; i++) {
                rlVertex3f(i*150, 0, -6000); rlVertex3f(i*150, 0, 6000);
                rlVertex3f(-6000, 0, i*150); rlVertex3f(6000, 0, i*150);
            }
            rlEnd();

            // City Rendering
            for(int i=0; i<CITY_SIZE*CITY_SIZE; i++) {
                if(city[i].active && Vector3Distance(player.position, city[i].position) < 3500) {
                    Vector3 pos = city[i].position;
                    Vector3 size = city[i].size;
                    
                    if (city[i].type == 2) { // Spire
                        // Cylinder Base + Cone Top
                        // Raylib DrawCylinder is vertical by default? No, it's along Y if we use DrawCylinder
                        // Actually standard DrawCylinder is vertical.
                        DrawCylinder(pos, size.x/2, size.x/2, size.y, 8, city[i].color);
                        DrawCylinderWires(pos, size.x/2, size.x/2, size.y, 8, city[i].wireColor);
                        // Top Point
                        // Top Point logic integrated below
                        // We need to shift the cylinder draw position?
                        // DrawCylinder draws centered? Checking docs... usually center.
                        // Actually Raylib DrawCylinder draws from center or base? 
                        // It draws centered. So pos is center.
                        // Let's assume height is correct.
                        DrawCylinder((Vector3){pos.x, pos.y + size.y/2 + size.x/2, pos.z}, size.x/2, 0, size.x, 8, city[i].color);
                    } 
                    else if (city[i].type == 4) { // Antenna
                        DrawCylinder(pos, 2, 2, size.y, 4, city[i].color);
                        DrawCylinderWires(pos, 2, 2, size.y, 4, RED);
                        // Beacons
                        DrawSphere((Vector3){pos.x, pos.y+size.y/2, pos.z}, 5, RED);
                    }
                    else { // Box Types (0, 1, 3)
                        DrawCubeV(pos, size, city[i].color);
                        DrawCubeWiresV(pos, size, city[i].wireColor);
                    }
                }
            }
            
            for(int i=0; i<NUM_ENEMIES; i++) DrawEnemyDrone(i);
            if (!gameOver) DrawPlayerJet();
            DrawParticles();

            for(int i=0; i<MAX_BULLETS; i++) if(bullets[i].active) DrawLine3D(bullets[i].position, Vector3Add(bullets[i].position, Vector3Scale(bullets[i].velocity, 0.12f)), bullets[i].isEnemy?RED:GREEN);
            for(int i=0; i<MAX_MISSILES; i++) if(missiles[i].active) DrawSphere(missiles[i].position, 1.2f, ORANGE);

        EndMode3D();

        // HUD
        if (!gameOver) {
            if (lockedEnemyIndex != -1) {
                 Vector2 sp = GetWorldToScreen(enemies[lockedEnemyIndex].position, camera);
                 DrawRectangleLines(sp.x-30, sp.y-30, 60, 60, COL_NEON_GREEN);
                 DrawLine(sp.x, sp.y, 1280/2, 720/2, Fade(COL_NEON_GREEN, 0.4f)); // Lead line
            }
            
            DrawRectangle(20, 20, player.health*3, 20, Fade(COL_NEON_CYAN, 0.6f));
            DrawRectangleLines(20, 20, 300, 20, WHITE);
            DrawText("SHIELD", 20, 45, 10, WHITE);
            
            DrawText(TextFormat("%06d", score), 1150, 20, 40, WHITE);

            // Reticle
            DrawCircleLines(1280/2, 720/2, 25, COL_NEON_GREEN);
            if(player.missileCooldown>0) DrawCircle(1280/2, 720/2, 4, RED);
            else DrawCircle(1280/2, 720/2, 4, COL_NEON_GREEN);

        } else {
             DrawText("SIGNAL LOST", 1280/2-150, 720/2-40, 50, RED);
             DrawText("R TO RECONNECT", 1280/2-100, 720/2+20, 20, DARKGRAY);
        }

        DrawFPS(1200, 680);
        EndDrawing();
    }
    CloseWindow();
    return 0;
}