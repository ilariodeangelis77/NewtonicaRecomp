// Primitives.m -- Primitives (class methods), subdivide(), CCircle, CCircline
#include "game/Primitives.h"
#include "game/CCircle.h"
#include "game/CCircline.h"
#include "game/mathlib.h"

// Function-local statics of Primitives.m (__const / __data)
static float* const C_67 = (float*)NTDATA(0x17d48);                        // C.67.23925 {x,y,z}
static float* const worldaxisColors = (float*)NTDATA(0x1fe74);             // worldaxisColors.23595
static float* const worldaxisVertices = (float*)NTDATA(0x1fe8c);           // worldaxisVertices.23594
static uint8_t* const squareColors = (uint8_t*)NTDATA(0x1fed4);            // squareColors.23602
static float* const squareVertices = (float*)NTDATA(0x1fee4);              // squareVertices.23601
static uint8_t* const cubeColors = (uint8_t*)NTDATA(0x1ff14);              // cubeColors.23610
static float* const cubeNormals = (float*)NTDATA(0x1ff74);                 // cubeNormals.23609
static float* const cubeVertices = (float*)NTDATA(0x20094);                // cubeVertices.23608
static uint8_t* const cdata_23703 = (uint8_t*)NTDATA(0x201b4);             // DrawSphere12 colors (7)
static uint8_t* const tindices_23698 = (uint8_t*)NTDATA(0x201d0);          // DrawSphere12 faces (12 x 5)
static uint8_t* const cdata_23848 = (uint8_t*)NTDATA(0x2020c);             // subdivide colors (3)
static uint8_t* const tindices_23843 = (uint8_t*)NTDATA(0x20218);          // subdivide (4 x 3)
static uint8_t* const tindices_23617 = (uint8_t*)NTDATA(0x20224);          // DrawSphere8 faces (8 x 3)
static float* const vdata_23616 = (float*)NTDATA(0x2023c);                 // DrawSphere8 verts (6)
static uint8_t* const tindices_23644 = (uint8_t*)NTDATA(0x20284);          // DrawSphere20 faces (20 x 3)
static float* const vdata_23643 = (float*)NTDATA(0x202c0);                 // DrawSphere20 verts (12)

// +[Primitives DrawWorldAxis]  0xea1c
void Primitives::DrawWorldAxis() {
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, worldaxisVertices);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, worldaxisColors);
    glDrawArrays(GL_LINES, 0, 6);
}

// +[Primitives DrawTile]  0xea68
void Primitives::DrawTile() {
    glEnable(GL_COLOR_MATERIAL);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, squareVertices);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, squareColors);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_COLOR_MATERIAL);
}

// +[Primitives DrawCube]  0xeac8
void Primitives::DrawCube() {
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, cubeVertices);
    glEnableClientState(GL_NORMAL_ARRAY);
    glNormalPointer(GL_FLOAT, 0, cubeNormals);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, cubeColors);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 4, 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 8, 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 12, 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 16, 4);
    glDrawArrays(GL_TRIANGLE_STRIP, 20, 4);
}

static inline float negf(float f) { return -f; }  // the original flips the sign bit (eor 0x80000000)

// +[Primitives DrawSphere12]  0xeb60  (dodecahedron: 20 vertices, 12 pentagonal fans)
void Primitives::DrawSphere12() {
    const double K = (double)0x1.9e377ap+0f;  // 0x3ff9e377a0000000 == (double)1.618034f
    double c72 = cos(1.2566370614359172);
    float fVar1 = (float)c72;
    double s72 = sin(1.2566370614359172);
    float s72f = (float)s72;
    double c36 = cos(0.6283185307179586);
    float fVar2 = (float)c36;
    double s36 = sin(0.6283185307179586);
    float s36f = (float)s36;
    float sm36f = (float)sin(-0.6283185307179586);
    float sm72f = (float)sin(-1.2566370614359172);
    float c72K = (float)(c72 * K);
    float s72K = (float)(s72 * K);
    float fVar3 = (float)(c36 * -K);  // c36 * -1.618034
    float fVar4 = (float)(s36 * K);
    float s36mK = (float)(s36 * -K);
    float fVar5 = (float)(s72 * -K);
    float fVar6 = (float)(c36 * K);
    float c72mK = (float)(c72 * -K);
    const float A = -0x1.4f1bbcp+0f;   // 0xbfa78dde -1.309017
    const float B = -0x1.3c6efp-2f;    // 0xbe9e3778 -0.30901694
    const float C = 0x1.3c6ef8p-2f;    // 0x3e9e377c  0.30901706
    const float P = 0x1.9e377ap+0f;    // 0x3fcf1bbd  1.618034
    float v[60] = {
        1.0f, 0.0f, A,
        fVar1, s72f, A,
        negf(fVar2), s36f, A,
        negf(fVar2), sm36f, A,
        fVar1, sm72f, A,
        P, 0.0f, B,
        c72K, s72K, B,
        fVar3, fVar4, B,
        fVar3, s36mK, B,
        c72K, fVar5, B,
        fVar6, fVar4, C,
        c72mK, s72K, C,
        -P, 0.0f, C,
        c72mK, fVar5, C,
        fVar6, s36mK, C,
        -1.0f, 0.0f, -A,
        negf(fVar1), sm72f, -A,
        fVar2, sm36f, -A,
        fVar2, s36f, -A,
        negf(fVar1), s72f, -A,
    };
    for (int i = 0; i < 20; i++) VECNormalize(&v[i * 3], &v[i * 3]);

    for (const uint8_t* t = tindices_23698; t != tindices_23698 + 60; t += 5) {
        unsigned i0 = t[0], i1 = t[1], i2 = t[2], i3 = t[3], i4 = t[4];
        float cx = v[i0 * 3] + v[i1 * 3];
        cx = cx + v[i2 * 3];
        cx = cx + v[i3 * 3];
        cx = cx + v[i4 * 3];
        cx = cx / 5.0f;
        float cy = v[i0 * 3 + 1] + v[i1 * 3 + 1];
        cy = cy + v[i2 * 3 + 1];
        cy = cy + v[i3 * 3 + 1];
        cy = cy + v[i4 * 3 + 1];
        cy = cy / 5.0f;
        float cz = v[i0 * 3 + 2] + v[i1 * 3 + 2];
        cz = cz + v[i2 * 3 + 2];
        cz = cz + v[i3 * 3 + 2];
        cz = cz + v[i4 * 3 + 2];
        cz = cz / 5.0f;
        float vd[21];
        memset(vd, 0, sizeof vd);
        vd[0] = cx; vd[1] = cy; vd[2] = cz;
        const unsigned idx[6] = {i0, i1, i2, i3, i4, i0};
        for (int k = 0; k < 6; k++) {
            vd[3 + k * 3] = v[idx[k] * 3];
            vd[4 + k * 3] = v[idx[k] * 3 + 1];
            vd[5 + k * 3] = v[idx[k] * 3 + 2];
        }
        float nd[21];
        memset(nd, 0, sizeof nd);
        for (int k = 0; k < 7; k++) {
            nd[k * 3] = cx; nd[k * 3 + 1] = cy; nd[k * 3 + 2] = cz;
        }
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, vd);
        glEnableClientState(GL_NORMAL_ARRAY);
        glNormalPointer(GL_FLOAT, 0, nd);
        glEnableClientState(GL_COLOR_ARRAY);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_23703);
        glDrawArrays(GL_TRIANGLE_FAN, 0, 7);
    }
}

// subdivide()  0xef60  (C function in Primitives.m; note the depth is a float)
static void subdivide(const float* a, const float* b, const float* c, float depth) {
    float v[18];  // a, b, c, ab, bc, ca
    memset(v, 0, sizeof v);
    v[0] = a[0]; v[1] = a[1]; v[2] = a[2];
    v[3] = b[0]; v[4] = b[1]; v[5] = b[2];
    v[6] = c[0]; v[7] = c[1]; v[8] = c[2];
    if (!(depth > 0.0f)) {
        float n[9];
        float f = v[0] + v[3];
        f = f + v[6];
        n[0] = n[3] = n[6] = f / 3.0f;
        f = v[1] + v[4];
        f = f + v[7];
        n[1] = n[4] = n[7] = f / 3.0f;
        f = v[2] + v[5];
        f = f + v[8];
        n[2] = n[5] = n[8] = f / 3.0f;
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, v);
        glEnableClientState(GL_NORMAL_ARRAY);
        glNormalPointer(GL_FLOAT, 0, n);
        glEnableClientState(GL_COLOR_ARRAY);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata_23848);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    } else {
        VECAdd(a, b, &v[9]);
        VECAdd(b, c, &v[12]);
        VECAdd(c, a, &v[15]);
        VECNormalize(&v[9], &v[9]);
        VECNormalize(&v[12], &v[12]);
        VECNormalize(&v[15], &v[15]);
        float d = depth - 1.0f;
        for (const uint8_t* t = tindices_23843; t != tindices_23843 + 12; t += 3)
            subdivide(&v[t[0] * 3], &v[t[1] * 3], &v[t[2] * 3], d);
    }
}

// +[Primitives DrawSphere8]  0xf0d8
void Primitives::DrawSphere8() {
    for (const uint8_t* t = tindices_23617; t != tindices_23617 + 24; t += 3)
        subdivide(vdata_23616 + t[0] * 3, vdata_23616 + t[1] * 3, vdata_23616 + t[2] * 3, 1.0f);
}

// +[Primitives DrawSphere20]  0xf120
void Primitives::DrawSphere20() {
    for (const uint8_t* t = tindices_23644; t != tindices_23644 + 60; t += 3)
        subdivide(vdata_23643 + t[0] * 3, vdata_23643 + t[1] * 3, vdata_23643 + t[2] * 3, 1.0f);
}

// -[CCircle init]  0xf168
CCircle* CCircle::init() {
    vdata[0].x = C_67[0];
    vdata[0].y = C_67[1];
    vdata[0].z = C_67[2];
    cdata[0] = Color4ub{0xff, 0xff, 0xff, 0xff};
    int i = 1;
    do {
        double d = (double)i;
        d = d * 0.39269908169872414;
        float r = (float)d;
        vdata[i].x = cosf(r);
        vdata[i].y = sinf(r);
        vdata[i].z = 0.0f;
        cdata[i] = Color4ub{0xff, 0xff, 0xff, 0};
        i = i + 1;
    } while (i != 18);
    return this;
}

// -[CCircle draw]  0xf250
void CCircle::draw() {
    glVertexPointer(3, GL_FLOAT, 0, vdata);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 18);
}

// -[CCircline init]  0xf294
CCircline* CCircline::init() {
    int i = 0;
    do {
        double d = (double)i;
        d = d * 0.09817477042468103;
        float r = (float)d;
        vdata[i].x = cosf(r);
        vdata[i].y = sinf(r);
        vdata[i].z = 0.0f;
        cdata[i] = Color4ub{0xff, 0xff, 0xff, 0};
        i = i + 1;
    } while (i != 65);
    return this;
}

// -[CCircline setColor::::]  0xf34c
void CCircline::setColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    int i = 0;
    do {
        cdata[i] = Color4ub{r, g, b, a};
        i = i + 1;
    } while (i != 65);
}

// -[CCircline draw]  0xf394
void CCircline::draw() {
    glVertexPointer(3, GL_FLOAT, 0, vdata);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, cdata);
    glDrawArrays(GL_LINE_STRIP, 0, 65);
}
