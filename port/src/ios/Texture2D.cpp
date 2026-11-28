// Texture2D (Apple sample code, as modified in this binary). Reconstructed from:
//   -[Texture2D(Image) initWithImage:] 0x1265c, -[Texture2D initWithData:pixelFormat:...] 0x11ea0,
//   -[Texture2D(Drawing) drawAtPoint:] / drawInRect: / draw, -[Texture2D dealloc].
#include "ios/Image.h"
#include "ios/ios.h"
#include "ios/platform_paths.h"

static unsigned pot(unsigned v) {
    if (v != 1 && (v & (v - 1)) != 0) {
        unsigned w = 1;
        while (w < v) w <<= 1;
        return w;
    }
    return v;
}

// -[Texture2D(Image) initWithImage:] + -[Texture2D initWithData:pixelFormat:pixelsWide:pixelsHigh:contentSize:]
Texture2D* Texture2D::initWithImage(const char* imageName) {
    ios::ImageRGBA img;
    if (!ios::loadImage(ios::assetPath(imageName), img)) {
        NSLog("Image is Null (%s)", imageName);
        return nullptr;
    }
    // all bundle PNGs have alpha -> kTexture2DPixelFormat_RGBA8888 (format 1)
    float imgW = (float)img.w, imgH = (float)img.h;
    unsigned width = pot((unsigned)imgW), height = pot((unsigned)imgH);
    int scaleShift = 0;
    while (width > 1024 || height > 1024) {  // kMaxTextureSize: halve the image (never happens here)
        width >>= 1;
        height >>= 1;
        imgW = imgW * 0.5f;
        imgH = imgH * 0.5f;
        scaleShift++;
    }
    // CGBitmapContext (premultipliedLast), cleared, image drawn at the top rows (row 0 = image top)
    std::vector<uint8_t> buf((size_t)width * height * 4, 0);
    int step = 1 << scaleShift;
    int dw = img.w / step, dh = img.h / step;
    for (int y = 0; y < dh && y < (int)height; y++)
        for (int x = 0; x < dw && x < (int)width; x++)
            memcpy(&buf[((size_t)y * width + x) * 4], &img.rgba[((size_t)(y * step) * img.w + x * step) * 4], 4);

    Texture2D* t = new Texture2D();
    GLint saveName = 0;
    glGenTextures(1, &t->_name);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveName);
    glBindTexture(GL_TEXTURE_2D, t->_name);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, buf.data());
    glBindTexture(GL_TEXTURE_2D, saveName);
    t->_size = CGSizeMake(imgW, imgH);
    t->_width = width;
    t->_height = height;
    t->_format = 1;
    t->_maxS = imgW / (float)width;
    t->_maxT = imgH / (float)height;
    return t;
}

// -[Texture2D dealloc]
void Texture2D::dealloc() {
    if (_name) glDeleteTextures(1, &_name);
}

// -[Texture2D(Drawing) drawAtPoint:]
void Texture2D::drawAtPoint(CGPoint point) {
    GLfloat coordinates[] = {0, _maxT, _maxS, _maxT, 0, 0, _maxS, 0};
    GLfloat width = (GLfloat)_width * _maxS, height = (GLfloat)_height * _maxT;
    GLfloat y0 = height * -0.5f + point.y, x0 = width * -0.5f + point.x;
    GLfloat x1 = width * 0.5f + point.x, y1 = height * 0.5f + point.y;
    GLfloat vertices[] = {x0, y0, 0, x1, y0, 0, x0, y1, 0, x1, y1, 0};
    glBindTexture(GL_TEXTURE_2D, _name);
    glVertexPointer(3, GL_FLOAT, 0, vertices);
    glTexCoordPointer(2, GL_FLOAT, 0, coordinates);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

// -[Texture2D(Drawing) drawInRect:]  (this binary: centered on rect.origin)
void Texture2D::drawInRect(CGRect rect) {
    GLfloat coordinates[] = {0, _maxT, _maxS, _maxT, 0, 0, _maxS, 0};
    GLfloat y0 = rect.size.height * -0.5f + rect.origin.y;
    GLfloat x0 = rect.size.width * -0.5f + rect.origin.x;
    GLfloat x1 = rect.size.width * 0.5f + rect.origin.x;
    GLfloat y1 = rect.origin.y + rect.size.height * 0.5f;
    GLfloat vertices[] = {x0, y0, 0, x1, y0, 0, x0, y1, 0, x1, y1, 0};
    glBindTexture(GL_TEXTURE_2D, _name);
    glVertexPointer(3, GL_FLOAT, 0, vertices);
    glTexCoordPointer(2, GL_FLOAT, 0, coordinates);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

// -[Texture2D(Drawing) draw]
void Texture2D::draw() {
    GLfloat coordinates[] = {0, _maxT, _maxS, _maxT, 0, 0, _maxS, 0};
    glBindTexture(GL_TEXTURE_2D, _name);
    glTexCoordPointer(2, GL_FLOAT, 0, coordinates);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}
