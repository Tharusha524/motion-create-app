#include "model3d/ModelRenderer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace cf::model3d {

QString toString(Style style)
{
    switch (style) {
    case Style::Toon: return QStringLiteral("toon");
    case Style::Soft: return QStringLiteral("soft");
    case Style::Flat: return QStringLiteral("flat");
    }
    return QStringLiteral("toon");
}

Style styleFromString(const QString& id)
{
    for (Style s : allStyles()) {
        if (toString(s) == id)
            return s;
    }
    return Style::Toon;
}

QString displayName(Style style)
{
    switch (style) {
    case Style::Toon: return QStringLiteral("Cartoon");
    case Style::Soft: return QStringLiteral("Soft shading");
    case Style::Flat: return QStringLiteral("Flat colours");
    }
    return {};
}

QList<Style> allStyles() { return {Style::Toon, Style::Soft, Style::Flat}; }

namespace {

constexpr float kNoDepth = -std::numeric_limits<float>::infinity();
const QVector4D kOutlineColour(0.11f, 0.10f, 0.16f, 1.0f);

struct Target {
    int w = 0, h = 0;
    std::vector<float> depth;
    std::vector<QVector4D> colour; ///< Straight RGBA
};

struct Vert {
    float x, y, z;   ///< Screen x, y; view depth (bigger = nearer)
    QVector3D vp;    ///< View-space position
    QVector3D n;     ///< View-space normal
    QVector2D uv;
    QVector4D c;     ///< Vertex colour
};

QVector4D texel(const QImage& img, float u, float v)
{
    const int w = img.width(), h = img.height();
    float x = (u - std::floor(u)) * w - 0.5f;
    float y = (v - std::floor(v)) * h - 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    auto at = [&](int xi, int yi) {
        xi = ((xi % w) + w) % w;
        yi = ((yi % h) + h) % h;
        const QRgb p = reinterpret_cast<const QRgb*>(img.constScanLine(yi))[xi];
        return QVector4D(qRed(p), qGreen(p), qBlue(p), qAlpha(p)) / 255.0f;
    };
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) +
           (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}

struct Shader {
    const Material* mat;
    const QImage* image;
    Style style;
    QVector3D light;

    /// Colour (straight alpha) at a pixel, or alpha < 0 to discard.
    QVector4D shade(const QVector3D& normal, const QVector2D& uv, const QVector4D& vc) const
    {
        QVector4D c = mat->baseColor * vc;
        if (image)
            c *= texel(*image, uv.x(), uv.y());
        if (mat->alphaMode == Material::Alpha::Mask && c.w() < mat->alphaCutoff)
            return QVector4D(0, 0, 0, -1);
        if (mat->alphaMode == Material::Alpha::Opaque || mat->alphaMode == Material::Alpha::Mask)
            c.setW(1.0f);
        if (!mat->unlit && style != Style::Flat) {
            const float d = std::max(0.0f, QVector3D::dotProduct(normal, light));
            float k;
            if (style == Style::Toon)
                k = d > 0.55f ? 1.0f : d > 0.12f ? 0.78f : 0.60f;
            else
                k = 0.42f + 0.58f * d;
            c.setX(c.x() * k);
            c.setY(c.y() * k);
            c.setZ(c.z() * k);
        }
        c.setX(std::min(1.0f, c.x() + mat->emissive.x()));
        c.setY(std::min(1.0f, c.y() + mat->emissive.y()));
        c.setZ(std::min(1.0f, c.z() + mat->emissive.z()));
        return c;
    }
};

void rasterize(Target& t, const Vert& a, const Vert& b, const Vert& c, bool front, bool flat,
               const QVector3D& faceNormal, const Shader& shader, bool blend)
{
    const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::abs(area) < 1e-12f)
        return;
    const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
    const int x1 = std::min(t.w - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
    const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y}))));
    const int y1 = std::min(t.h - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
    if (x0 > x1 || y0 > y1)
        return;
    const float inv = 1.0f / area;
    const float flip = front ? 1.0f : -1.0f;
    for (int y = y0; y <= y1; ++y) {
        const float py = y + 0.5f;
        for (int x = x0; x <= x1; ++x) {
            const float px = x + 0.5f;
            float w0 = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) * inv;
            float w1 = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) * inv;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            const float z = w0 * a.z + w1 * b.z + w2 * c.z;
            const size_t i = size_t(y) * t.w + x;
            if (z <= t.depth[i])
                continue;
            QVector3D n = flat ? faceNormal : (a.n * w0 + b.n * w1 + c.n * w2);
            n = n.normalized() * flip;
            const QVector4D col = shader.shade(n, a.uv * w0 + b.uv * w1 + c.uv * w2, a.c * w0 + b.c * w1 + c.c * w2);
            if (col.w() < 0)
                continue;
            if (!blend) {
                t.depth[i] = z;
                t.colour[i] = col;
            } else {
                const QVector4D dst = t.colour[i];
                const float outA = col.w() + dst.w() * (1 - col.w());
                if (outA <= 0)
                    continue;
                const QVector3D rgb =
                    (col.toVector3D() * col.w() + dst.toVector3D() * dst.w() * (1 - col.w())) / outA;
                t.colour[i] = QVector4D(rgb, outA);
                if (t.depth[i] == kNoDepth)
                    t.depth[i] = z; // so the outline sees see-through parts
            }
        }
    }
}

/// Chamfer distance (in pixels) from every pixel to the nearest seed.
std::vector<float> distanceTo(const std::vector<char>& seed, int w, int h)
{
    constexpr float kFar = 1e9f;
    constexpr float kDiag = 1.41421356f;
    std::vector<float> d(seed.size());
    for (size_t i = 0; i < seed.size(); ++i)
        d[i] = seed[i] ? 0.0f : kFar;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float& v = d[size_t(y) * w + x];
            if (x > 0)
                v = std::min(v, d[size_t(y) * w + x - 1] + 1);
            if (y > 0) {
                v = std::min(v, d[size_t(y - 1) * w + x] + 1);
                if (x > 0)
                    v = std::min(v, d[size_t(y - 1) * w + x - 1] + kDiag);
                if (x + 1 < w)
                    v = std::min(v, d[size_t(y - 1) * w + x + 1] + kDiag);
            }
        }
    }
    for (int y = h - 1; y >= 0; --y) {
        for (int x = w - 1; x >= 0; --x) {
            float& v = d[size_t(y) * w + x];
            if (x + 1 < w)
                v = std::min(v, d[size_t(y) * w + x + 1] + 1);
            if (y + 1 < h) {
                v = std::min(v, d[size_t(y + 1) * w + x] + 1);
                if (x + 1 < w)
                    v = std::min(v, d[size_t(y + 1) * w + x + 1] + kDiag);
                if (x > 0)
                    v = std::min(v, d[size_t(y + 1) * w + x - 1] + kDiag);
            }
        }
    }
    return d;
}

void drawOutline(Target& t, float thickness, float depthStep)
{
    const int w = t.w, h = t.h;
    std::vector<char> covered(t.depth.size()), crease(t.depth.size(), 0);
    for (size_t i = 0; i < covered.size(); ++i)
        covered[i] = t.depth[i] != kNoDepth;
    // Inner lines where one part lies in front of another.
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            if (!covered[i])
                continue;
            const float z = t.depth[i];
            auto check = [&](int nx, int ny) {
                if (nx < 0 || ny < 0 || nx >= w || ny >= h)
                    return;
                const size_t j = size_t(ny) * w + nx;
                if (covered[j] && t.depth[j] - z > depthStep)
                    crease[i] = 1; // this pixel is behind its neighbour
            };
            check(x + 1, y);
            check(x - 1, y);
            check(x, y + 1);
            check(x, y - 1);
        }
    }
    const std::vector<float> out = distanceTo(covered, w, h);
    const std::vector<float> in = distanceTo(crease, w, h);
    const float inner = std::max(1.0f, thickness * 0.6f);
    for (size_t i = 0; i < covered.size(); ++i) {
        if (!covered[i]) {
            const float a = std::clamp(thickness + 0.5f - out[i], 0.0f, 1.0f);
            if (a > 0)
                t.colour[i] = QVector4D(kOutlineColour.toVector3D(), a);
        } else {
            const float a = std::clamp(inner + 0.5f - in[i], 0.0f, 1.0f);
            if (a > 0) {
                const QVector4D c = t.colour[i];
                t.colour[i] = QVector4D(c.toVector3D() * (1 - a) + kOutlineColour.toVector3D() * a,
                                        std::max(c.w(), a));
            }
        }
    }
}

} // namespace

QImage renderModel(const Model& m, const RenderOptions& opt, const QSize& sizeIn)
{
    const QSize size(std::clamp(sizeIn.width(), 1, 4096), std::clamp(sizeIn.height(), 1, 4096));
    const int ss = qint64(size.width()) * size.height() <= 2'500'000 ? 2 : 1;
    Target t;
    t.w = size.width() * ss;
    t.h = size.height() * ss;
    t.depth.assign(size_t(t.w) * t.h, kNoDepth);
    t.colour.assign(size_t(t.w) * t.h, QVector4D(0, 0, 0, 0));

    const Framing& f = m.framing;
    const double pitch = std::clamp(opt.pitch, -89.0, 89.0);
    const double pr = std::abs(pitch) * std::numbers::pi / 180.0;
    const float projW = 2 * f.radius;
    const float projH = float(2 * (f.halfHeight * std::cos(pr) + f.radius * std::sin(pr)));
    const float margin = float(std::clamp(opt.margin, 0.0, 2.0));
    const float frameW = t.w / (1 + 2 * margin), frameH = t.h / (1 + 2 * margin);
    const float thickness = opt.outline ? std::max(float(ss), std::round(std::min(frameW, frameH) * 0.006f)) : 0.0f;
    const float pad = thickness + ss;
    const float scale = std::max(1e-6f, std::min((frameW - 2 * pad) / projW, (frameH - 2 * pad) / projH));
    const float cx = t.w / 2.0f;
    const float cy = (t.h + frameH) / 2 - pad - projH * scale / 2;

    QMatrix4x4 view;
    view.rotate(float(pitch), 1, 0, 0);
    view.rotate(float(opt.yaw), 0, 1, 0);
    view.translate(-f.center);
    const QMatrix3x3 viewN = view.normalMatrix();
    auto rotN = [&viewN](const QVector3D& v) {
        const float* a = viewN.constData();
        return QVector3D(a[0] * v.x() + a[3] * v.y() + a[6] * v.z(), a[1] * v.x() + a[4] * v.y() + a[7] * v.z(),
                         a[2] * v.x() + a[5] * v.y() + a[8] * v.z());
    };
    const QVector3D light = QVector3D(-0.45f, 0.6f, 0.65f).normalized();

    const std::vector<QMatrix4x4> mats = nodeMatrices(m, opt.clip, opt.seconds);
    static const Material kDefault{QStringLiteral("default"), QVector4D(0.8f, 0.8f, 0.8f, 1.0f)};

    struct Deferred {
        Vert a, b, c;
        bool front, flat;
        QVector3D normal;
        Shader shader;
    };
    std::vector<Deferred> blended;
    std::vector<QVector3D> pos, nor;
    std::vector<Vert> verts;
    for (int ni = 0; ni < int(m.nodes.size()); ++ni) {
        const Node& node = m.nodes[size_t(ni)];
        if (node.mesh < 0)
            continue;
        const bool skinned = node.skin >= 0;
        const bool mirrored = !skinned && mats[size_t(ni)].determinant() < 0;
        for (const Primitive& prim : m.meshes[size_t(node.mesh)].primitives) {
            posePrimitive(m, mats, ni, prim, pos, &nor);
            const Material& mat = prim.material >= 0 ? m.materials[size_t(prim.material)] : kDefault;
            const QImage* image = nullptr;
            const std::vector<QVector2D>& uvs = mat.texCoord == 1 ? prim.uv1 : prim.uv0;
            if (mat.image >= 0 && !m.images[size_t(mat.image)].isNull() && !uvs.empty())
                image = &m.images[size_t(mat.image)];
            const Shader shader{&mat, image, opt.style, light};
            const bool flat = nor.empty();
            verts.resize(pos.size());
            for (size_t i = 0; i < pos.size(); ++i) {
                const QVector3D v = view.map(pos[i]);
                Vert& out = verts[i];
                out.x = cx + v.x() * scale;
                out.y = cy - v.y() * scale;
                out.z = v.z();
                out.vp = v;
                out.n = flat ? QVector3D() : rotN(nor[i]);
                out.uv = image ? uvs[i] : QVector2D();
                out.c = prim.colors.empty() ? QVector4D(1, 1, 1, 1) : prim.colors[i];
            }
            const bool blend = mat.alphaMode == Material::Alpha::Blend;
            for (size_t k = 0; k + 2 < prim.indices.size(); k += 3) {
                const Vert& a = verts[prim.indices[k]];
                const Vert& b = verts[prim.indices[k + 1]];
                const Vert& c = verts[prim.indices[k + 2]];
                const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
                const bool front = (area < 0) != mirrored;
                if (!front && !mat.doubleSided)
                    continue;
                QVector3D faceNormal;
                if (flat) {
                    faceNormal = QVector3D::crossProduct(b.vp - a.vp, c.vp - a.vp).normalized();
                    if (faceNormal.z() < 0)
                        faceNormal = -faceNormal; // face the camera; back faces flip below
                    if (!front)
                        faceNormal = -faceNormal;
                }
                if (blend)
                    blended.push_back({a, b, c, front, flat, faceNormal, shader});
                else
                    rasterize(t, a, b, c, front, flat, faceNormal, shader, false);
            }
        }
    }
    for (const Deferred& d : blended)
        rasterize(t, d.a, d.b, d.c, d.front, d.flat, d.normal, d.shader, true);

    if (opt.outline)
        drawOutline(t, thickness, f.radius * 0.08f);

    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    const float norm = 1.0f / float(ss * ss);
    for (int y = 0; y < size.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            QVector4D sum(0, 0, 0, 0);
            for (int sy = 0; sy < ss; ++sy) {
                for (int sx = 0; sx < ss; ++sx) {
                    const QVector4D& c = t.colour[size_t(y * ss + sy) * t.w + (x * ss + sx)];
                    sum += QVector4D(c.toVector3D() * c.w(), c.w()); // premultiplied
                }
            }
            sum *= norm;
            const int a = std::clamp(int(std::lround(sum.w() * 255)), 0, 255);
            line[x] = qRgba(std::clamp(int(std::lround(sum.x() * 255)), 0, a),
                            std::clamp(int(std::lround(sum.y() * 255)), 0, a),
                            std::clamp(int(std::lround(sum.z() * 255)), 0, a), a);
        }
    }
    return out;
}

} // namespace cf::model3d
