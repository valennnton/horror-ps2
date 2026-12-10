// level2_anim.h - tablas de personajes animados extraídas de la versión con animaciones.
// Los índices de textura se remapearon por nombre al level2_ps2.h actual.
// Los índices de entidad y de referencia corresponden al nivel actual.
#ifndef LEVEL2_ANIM_H
#define LEVEL2_ANIM_H

struct LevelCharPart { int skm; short tex[3]; float uv[3][4]; };
struct LevelChar {
    int entity;
    int ref;
    float root[12];
    float center[3];
    float radius;
    float dur;
    int loop;
    int partStart;
    int partCount;
};

#define LEVEL2_CHAR_COUNT 5
#define LEVEL2_CHARPART_COUNT 20
#define LEVEL2_SKM_COUNT 16

static const char* const level2_skm_files[LEVEL2_SKM_COUNT] = {
    "meshes/char_82.skm", "meshes/char_165.skm", "meshes/char_545.skm",
    "meshes/char_915.skm", "meshes/char_211.skm", "meshes/char_451.skm",
    "meshes/char_653.skm", "meshes/char_955.skm", "meshes/char_322.skm",
    "meshes/char_331.skm", "meshes/char_578.skm", "meshes/char_872.skm",
    "meshes/char_747.skm", "meshes/char_758.skm", "meshes/char_1136.skm",
    "meshes/char_1178.skm"
};

static const LevelCharPart level2_charparts[LEVEL2_CHARPART_COUNT] = {
    { 0, {-1,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 1, {29,30,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 2, {49,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 3, {64,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 4, {33,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 5, {45,46,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 6, {-1,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 7, {46,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 8, {-1,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 9, {38,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {10, {52,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {11, {40,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {11, {40,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {13, {-1,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {14, {38,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {15, {52,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {12, {56,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    { 9, {59,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {14, {-1,-1,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} },
    {15, {58,59,-1}, {{1,1,0,0},{1,1,0,0},{1,1,0,0}} }
};

static const LevelChar level2_chars[LEVEL2_CHAR_COUNT] = {
    { -1, 3, {-0.0000f,0.0000f,1.0000f,23.1582f, 0.0000f,1.0000f,0.0000f,1.3886f, -1.0000f,0.0000f,-0.0000f,-12.8292f}, {-0.0580f,2.3189f,-0.0679f}, 2.5657f,0.0833f,0,0,4 },
    { -1, 4, {-0.0565f,-0.0000f,-0.9984f,-33.7127f, 0.0000f,1.0000f,-0.0000f,1.4347f, 0.9984f,0.0000f,-0.0565f,-18.7136f}, {-0.1364f,2.0306f,-0.0482f}, 2.4767f,0.0833f,0,4,4 },
    { 60, 1, {0.1087f,-0.0000f,-0.9941f,44.0810f, 0.0000f,0.8317f,-0.0000f,2.9521f, 0.9941f,0.0000f,0.1087f,-45.9517f}, {-0.1333f,2.3871f,-0.3731f}, 3.3032f,0.6667f,1,8,4 },
    { 19, 0, {0.1278f,0.0000f,0.9918f,-20.5003f, 0.0000f,0.8317f,0.0000f,2.9521f, -0.9918f,0.0000f,0.1278f,8.6773f}, {-0.1333f,2.3871f,-0.3731f}, 3.3032f,0.6667f,1,12,4 },
    { -1, 2, {-0.0000f,-0.0000f,-1.0000f,24.1130f, 0.0000f,1.0000f,-0.0000f,1.4347f, 1.0000f,0.0000f,-0.0000f,20.4712f}, {-0.0993f,2.3271f,-0.0760f}, 2.5602f,0.0833f,0,16,4 }
};
#endif
