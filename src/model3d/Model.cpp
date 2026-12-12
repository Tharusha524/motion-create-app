#include "model3d/Model.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>

namespace cf::model3d {

namespace {

constexpr quint32 kGlbMagic = 0x46546C67; // "glTF"
constexpr quint32 kChunkJson = 0x4E4F534A;
constexpr quint32 kChunkBin = 0x004E4942;

quint32 readU32(const char* p)
{
    quint32 v;
    std::memcpy(&v, p, 4);
    return v; // little-endian on Windows / x86
}

QString damaged(const QString& what) { return QStringLiteral("The 3D model file is damaged: %1.").arg(what); }

/// sRGB-ish display value of a linear colour channel (glTF factors are linear).
float toDisplay(float linear) { return std::pow(std::clamp(linear, 0.0f, 1.0f), 1.0f / 2.2f); }

bool readFileLimited(const QString& path, QByteArray& out, QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Cannot open \"%1\": %2").arg(QDir::toNativeSeparators(path), f.errorString());
        return false;
    }
    if (f.size() > kMaxModelFileBytes) {
        error = QStringLiteral("\"%1\" is too large (over %2 MB).")
                    .arg(QFileInfo(path).fileName())
                    .arg(kMaxModelFileBytes / (1024 * 1024));
        return false;
    }
    out = f.readAll();
    return true;
}

/// A file named in a .gltf: relative, and inside baseDir.
bool resolveUri(const QString& baseDir, const QString& uri, QString& path, QString& error)
{
    if (baseDir.isEmpty()) {
        error = QStringLiteral("The model refers to a separate file \"%1\". Import the .gltf file itself, or a "
                               ".glb file.")
                    .arg(uri);
        return false;
    }
    const QString decoded = QUrl::fromPercentEncoding(uri.toUtf8());
    if (decoded.contains(QLatin1Char(':')) || QDir::isAbsolutePath(decoded)) {
        error = QStringLiteral("The model refers to \"%1\", which is not a file next to it. Only files next to the "
                               "model (or in folders below it) can be read.")
                    .arg(uri);
        return false;
    }
    const QString root = QDir::cleanPath(QDir(baseDir).absolutePath());
    path = QDir::cleanPath(QDir(root).filePath(decoded));
    if (!path.startsWith(root + QLatin1Char('/'), Qt::CaseInsensitive)) {
        error = QStringLiteral("The model refers to \"%1\", outside its folder.").arg(uri);
        return false;
    }
    return true;
}

bool decodeDataUri(const QString& uri, QByteArray& out, QString* mime = nullptr)
{
    if (!uri.startsWith(QStringLiteral("data:")))
        return false;
    const qsizetype comma = uri.indexOf(QLatin1Char(','));
    if (comma < 0)
        return false;
    const QString header = uri.mid(5, comma - 5);
    if (mime)
        *mime = header.section(QLatin1Char(';'), 0, 0);
    const QByteArray payload = uri.mid(comma + 1).toLatin1();
    if (header.endsWith(QStringLiteral(";base64"))) {
        auto r = QByteArray::fromBase64Encoding(payload);
        if (!r)
            return false;
        out = *r;
    } else {
        out = QByteArray::fromPercentEncoding(payload);
    }
    return true;
}

/// Bytes of a buffer or image named by uri (data: URI or a file).
bool uriBytes(const QString& baseDir, const QString& uri, QByteArray& out, QString& error, QString* mime = nullptr)
{
    if (uri.startsWith(QStringLiteral("data:"))) {
        if (!decodeDataUri(uri, out, mime)) {
            error = damaged(QStringLiteral("embedded data cannot be decoded"));
            return false;
        }
        return true;
    }
    QString path;
    if (!resolveUri(baseDir, uri, path, error))
        return false;
    if (!QFileInfo::exists(path)) {
        error = QStringLiteral("The model needs the file \"%1\", which is missing. Keep it next to the .gltf file.")
                    .arg(QDir::toNativeSeparators(QDir(baseDir).relativeFilePath(path)));
        return false;
    }
    return readFileLimited(path, out, error);
}

QJsonArray arr(const QJsonObject& o, const char* key) { return o.value(QLatin1String(key)).toArray(); }
QJsonObject obj(const QJsonObject& o, const char* key) { return o.value(QLatin1String(key)).toObject(); }
int intOf(const QJsonObject& o, const char* key, int fallback = -1)
{
    const QJsonValue v = o.value(QLatin1String(key));
    return v.isDouble() ? v.toInt(fallback) : fallback;
}

int componentCount(const QString& type)
{
    static const QHash<QString, int> counts = {
        {QStringLiteral("SCALAR"), 1}, {QStringLiteral("VEC2"), 2}, {QStringLiteral("VEC3"), 3},
        {QStringLiteral("VEC4"), 4},   {QStringLiteral("MAT2"), 4}, {QStringLiteral("MAT3"), 9},
        {QStringLiteral("MAT4"), 16}};
    return counts.value(type, 0);
}

int componentBytes(int componentType)
{
    switch (componentType) {
    case 5120: // BYTE
    case 5121: return 1; // UNSIGNED_BYTE
    case 5122: // SHORT
    case 5123: return 2; // UNSIGNED_SHORT
    case 5125: // UNSIGNED_INT
    case 5126: return 4; // FLOAT
    default: return 0;
    }
}

double readComponent(const char* p, int componentType, bool normalized)
{
    switch (componentType) {
    case 5120: {
        const auto v = qint8(*p);
        return normalized ? std::max(v / 127.0, -1.0) : v;
    }
    case 5121: {
        const auto v = quint8(*p);
        return normalized ? v / 255.0 : v;
    }
    case 5122: {
        qint16 v;
        std::memcpy(&v, p, 2);
        return normalized ? std::max(v / 32767.0, -1.0) : v;
    }
    case 5123: {
        quint16 v;
        std::memcpy(&v, p, 2);
        return normalized ? v / 65535.0 : v;
    }
    case 5125: {
        quint32 v;
        std::memcpy(&v, p, 4);
        return v;
    }
    case 5126: {
        float v;
        std::memcpy(&v, p, 4);
        return v;
    }
    default: return 0.0;
    }
}

/// Reads a glTF document whose buffers are already in memory.
class Reader {
public:
    Reader(QJsonObject json, std::vector<QByteArray> buffers, QString baseDir)
        : m_json(std::move(json)), m_buffers(std::move(buffers)), m_baseDir(std::move(baseDir))
    {
    }

    Result<Model> read();

private:
    struct View {
        const char* data = nullptr;
        qint64 length = 0;
        int stride = 0;
    };
    struct Access {
        int count = 0;
        int comps = 0;
        int componentType = 5126;
        bool normalized = false;
        const char* base = nullptr; ///< nullptr = all zeros
        qint64 stride = 0;
    };

    bool view(int index, View& out);
    bool accessor(int index, Access& out, std::initializer_list<int> allowedComps);
    bool floats(int index, int comps, std::vector<float>& out, std::initializer_list<int> allowedComps);
    bool uints(int index, std::vector<quint32>& out, int comps);
    bool readMaterials(Model& m);
    void readImages(Model& m);
    bool readMeshes(Model& m);
    bool readPrimitive(const QJsonObject& p, Primitive& out, Model& m);
    bool readNodes(Model& m);
    bool readSkins(Model& m);
    void readClips(Model& m);
    bool fail(const QString& message)
    {
        if (m_error.isEmpty())
            m_error = message;
        return false;
    }

    QJsonObject m_json;
    std::vector<QByteArray> m_buffers;
    QString m_baseDir;
    QString m_error;
    std::vector<int> m_textureImage; ///< texture index -> image index
    bool m_sparseSkipped = false;
    bool m_linesSkipped = false;
    bool m_morphSkipped = false;
};

bool Reader::view(int index, View& out)
{
    const QJsonArray views = arr(m_json, "bufferViews");
    if (index < 0 || index >= views.size())
        return fail(damaged(QStringLiteral("a data block is missing")));
    const QJsonObject v = views.at(index).toObject();
    const int buffer = intOf(v, "buffer");
    if (buffer < 0 || buffer >= int(m_buffers.size()))
        return fail(damaged(QStringLiteral("a data block points to a missing buffer")));
    const qint64 offset = v.value(QStringLiteral("byteOffset")).toInteger(0);
    const qint64 length = v.value(QStringLiteral("byteLength")).toInteger(-1);
    const QByteArray& b = m_buffers.at(size_t(buffer));
    if (offset < 0 || length < 0 || offset > b.size() || length > b.size() - offset)
        return fail(damaged(QStringLiteral("a data block is larger than its buffer")));
    out.data = b.constData() + offset;
    out.length = length;
    out.stride = intOf(v, "byteStride", 0);
    if (out.stride != 0 && (out.stride < 4 || out.stride > 252))
        return fail(damaged(QStringLiteral("a data block has a bad stride")));
    return true;
}

bool Reader::accessor(int index, Access& out, std::initializer_list<int> allowedComps)
{
    const QJsonArray accessors = arr(m_json, "accessors");
    if (index < 0 || index >= accessors.size())
        return fail(damaged(QStringLiteral("a value list is missing")));
    const QJsonObject a = accessors.at(index).toObject();
    out.count = intOf(a, "count", -1);
    out.comps = componentCount(a.value(QStringLiteral("type")).toString());
    out.componentType = intOf(a, "componentType", 0);
    out.normalized = a.value(QStringLiteral("normalized")).toBool(false);
    const int bytes = componentBytes(out.componentType);
    if (out.count < 0 || out.count > kMaxVertices * 4 || bytes == 0 || out.comps == 0)
        return fail(damaged(QStringLiteral("a value list has a bad type or size")));
    if (std::find(allowedComps.begin(), allowedComps.end(), out.comps) == allowedComps.end())
        return fail(damaged(QStringLiteral("a value list has the wrong shape")));
    if (a.contains(QStringLiteral("sparse")))
        m_sparseSkipped = true;
    if (!a.contains(QStringLiteral("bufferView"))) {
        out.base = nullptr; // all zeros (glTF allows this)
        return true;
    }
    View v;
    if (!view(intOf(a, "bufferView"), v))
        return false;
    const qint64 offset = a.value(QStringLiteral("byteOffset")).toInteger(0);
    const qint64 element = qint64(bytes) * out.comps;
    out.stride = v.stride > 0 ? v.stride : element;
    if (offset < 0 || offset > v.length)
        return fail(damaged(QStringLiteral("a value list starts outside its data")));
    if (out.count > 0 && (out.count - 1) * out.stride + element > v.length - offset)
        return fail(damaged(QStringLiteral("a value list is longer than its data")));
    out.base = v.data + offset;
    return true;
}

bool Reader::floats(int index, int comps, std::vector<float>& out, std::initializer_list<int> allowedComps)
{
    Access a;
    if (!accessor(index, a, allowedComps))
        return false;
    const int bytes = componentBytes(a.componentType);
    out.assign(size_t(a.count) * comps, 0.0f);
    if (!a.base)
        return true;
    const int n = std::min(comps, a.comps);
    for (int i = 0; i < a.count; ++i) {
        const char* e = a.base + qint64(i) * a.stride;
        for (int c = 0; c < n; ++c) {
            const double v = readComponent(e + c * bytes, a.componentType, a.normalized);
            if (!std::isfinite(v))
                return fail(damaged(QStringLiteral("it contains invalid numbers")));
            out[size_t(i) * comps + c] = float(v);
        }
    }
    return true;
}

bool Reader::uints(int index, std::vector<quint32>& out, int comps)
{
    Access a;
    if (!accessor(index, a, {comps}))
        return false;
    if (a.componentType != 5121 && a.componentType != 5123 && a.componentType != 5125)
        return fail(damaged(QStringLiteral("index values are not whole numbers")));
    const int bytes = componentBytes(a.componentType);
    out.assign(size_t(a.count) * comps, 0);
    if (!a.base)
        return true;
    for (int i = 0; i < a.count; ++i) {
        const char* e = a.base + qint64(i) * a.stride;
        for (int c = 0; c < comps; ++c)
            out[size_t(i) * comps + c] = quint32(readComponent(e + c * bytes, a.componentType, false));
    }
    return true;
}

void Reader::readImages(Model& m)
{
    const QJsonArray images = arr(m_json, "images");
    for (int i = 0; i < images.size(); ++i) {
        const QJsonObject im = images.at(i).toObject();
        QByteArray bytes;
        QString error;
        bool ok = false;
        if (im.contains(QStringLiteral("bufferView"))) {
            View v;
            ok = view(intOf(im, "bufferView"), v);
            if (ok)
                bytes = QByteArray(v.data, v.length);
            else
                m_error.clear(); // a bad picture is not fatal
        } else if (im.contains(QStringLiteral("uri"))) {
            ok = uriBytes(m_baseDir, im.value(QStringLiteral("uri")).toString(), bytes, error);
        }
        QImage image;
        if (ok) {
            QBuffer buffer(&bytes);
            QImageReader reader(&buffer);
            const QSize size = reader.size();
            if (size.isValid() && (size.width() > kMaxTextureEdge || size.height() > kMaxTextureEdge))
                reader.setScaledSize(size.scaled(kMaxTextureEdge, kMaxTextureEdge, Qt::KeepAspectRatio));
            image = reader.read();
        }
        if (image.isNull()) {
            m.warnings << QStringLiteral("A texture (picture %1) could not be read; its plain colour is used.")
                              .arg(i + 1);
        } else {
            image = image.convertToFormat(QImage::Format_ARGB32);
        }
        m.images.push_back(image);
    }
    const QJsonArray textures = arr(m_json, "textures");
    for (const QJsonValue& t : textures) {
        const QJsonObject to = t.toObject();
        int source = intOf(to, "source");
        if (source < 0) { // WebP / Basis sources live in extensions
            const QJsonObject ext = obj(to, "extensions");
            for (auto it = ext.constBegin(); it != ext.constEnd() && source < 0; ++it)
                source = intOf(it.value().toObject(), "source");
        }
        m_textureImage.push_back(source >= 0 && source < int(m.images.size()) ? source : -1);
    }
}

bool Reader::readMaterials(Model& m)
{
    for (const QJsonValue& v : arr(m_json, "materials")) {
        const QJsonObject mo = v.toObject();
        Material mat;
        mat.name = mo.value(QStringLiteral("name")).toString();
        const QJsonObject pbr = obj(mo, "pbrMetallicRoughness");
        const QJsonArray f = arr(pbr, "baseColorFactor");
        if (f.size() == 4) {
            mat.baseColor = QVector4D(toDisplay(float(f.at(0).toDouble(1))), toDisplay(float(f.at(1).toDouble(1))),
                                      toDisplay(float(f.at(2).toDouble(1))),
                                      std::clamp(float(f.at(3).toDouble(1)), 0.0f, 1.0f));
        }
        const QJsonObject tex = obj(pbr, "baseColorTexture");
        const int t = intOf(tex, "index");
        if (t >= 0 && t < int(m_textureImage.size()))
            mat.image = m_textureImage.at(size_t(t));
        mat.texCoord = std::clamp(intOf(tex, "texCoord", 0), 0, 1);
        const QString alpha = mo.value(QStringLiteral("alphaMode")).toString(QStringLiteral("OPAQUE"));
        mat.alphaMode = alpha == QStringLiteral("MASK")    ? Material::Alpha::Mask
                        : alpha == QStringLiteral("BLEND") ? Material::Alpha::Blend
                                                           : Material::Alpha::Opaque;
        mat.alphaCutoff = float(mo.value(QStringLiteral("alphaCutoff")).toDouble(0.5));
        mat.doubleSided = mo.value(QStringLiteral("doubleSided")).toBool(false);
        mat.unlit = obj(mo, "extensions").contains(QStringLiteral("KHR_materials_unlit"));
        const QJsonArray e = arr(mo, "emissiveFactor");
        if (e.size() == 3)
            mat.emissive = QVector3D(toDisplay(float(e.at(0).toDouble())), toDisplay(float(e.at(1).toDouble())),
                                     toDisplay(float(e.at(2).toDouble())));
        m.materials.push_back(mat);
    }
    return true;
}

bool Reader::readPrimitive(const QJsonObject& p, Primitive& out, Model& m)
{
    const QJsonObject attrs = obj(p, "attributes");
    if (!attrs.contains(QStringLiteral("POSITION")))
        return true; // nothing to draw
    std::vector<float> f;
    if (!floats(attrs.value(QStringLiteral("POSITION")).toInt(-1), 3, f, {3}))
        return false;
    const size_t n = f.size() / 3;
    if (m.vertexCount + qint64(n) > kMaxVertices)
        return fail(QStringLiteral("The 3D model is too detailed (over %1 points). Simplify it in your 3D program.")
                        .arg(kMaxVertices));
    out.positions.resize(n);
    for (size_t i = 0; i < n; ++i)
        out.positions[i] = QVector3D(f[i * 3], f[i * 3 + 1], f[i * 3 + 2]);

    auto sameCount = [n](size_t count) { return count == n; };
    if (attrs.contains(QStringLiteral("NORMAL"))) {
        if (!floats(attrs.value(QStringLiteral("NORMAL")).toInt(-1), 3, f, {3}) || !sameCount(f.size() / 3))
            return fail(damaged(QStringLiteral("normals do not match the points")));
        out.normals.resize(n);
        for (size_t i = 0; i < n; ++i)
            out.normals[i] = QVector3D(f[i * 3], f[i * 3 + 1], f[i * 3 + 2]).normalized();
    }
    for (int set = 0; set < 2; ++set) {
        const QString key = QStringLiteral("TEXCOORD_%1").arg(set);
        if (!attrs.contains(key))
            continue;
        if (!floats(attrs.value(key).toInt(-1), 2, f, {2}) || !sameCount(f.size() / 2))
            return fail(damaged(QStringLiteral("texture positions do not match the points")));
        auto& uv = set == 0 ? out.uv0 : out.uv1;
        uv.resize(n);
        for (size_t i = 0; i < n; ++i)
            uv[i] = QVector2D(f[i * 2], f[i * 2 + 1]);
    }
    if (attrs.contains(QStringLiteral("COLOR_0"))) {
        Access a;
        if (!accessor(attrs.value(QStringLiteral("COLOR_0")).toInt(-1), a, {3, 4}))
            return false;
        const int comps = a.comps;
        if (!floats(attrs.value(QStringLiteral("COLOR_0")).toInt(-1), 4, f, {3, 4}) || !sameCount(f.size() / 4))
            return fail(damaged(QStringLiteral("vertex colours do not match the points")));
        out.colors.resize(n);
        for (size_t i = 0; i < n; ++i)
            out.colors[i] = QVector4D(toDisplay(f[i * 4]), toDisplay(f[i * 4 + 1]), toDisplay(f[i * 4 + 2]),
                                      comps == 4 ? std::clamp(f[i * 4 + 3], 0.0f, 1.0f) : 1.0f);
    }
    if (attrs.contains(QStringLiteral("JOINTS_0")) && attrs.contains(QStringLiteral("WEIGHTS_0"))) {
        std::vector<quint32> j;
        if (!uints(attrs.value(QStringLiteral("JOINTS_0")).toInt(-1), j, 4) || !sameCount(j.size() / 4))
            return fail(damaged(QStringLiteral("skin joints do not match the points")));
        if (!floats(attrs.value(QStringLiteral("WEIGHTS_0")).toInt(-1), 4, f, {4}) || !sameCount(f.size() / 4))
            return fail(damaged(QStringLiteral("skin weights do not match the points")));
        out.joints.resize(n);
        out.weights.resize(n);
        for (size_t i = 0; i < n; ++i) {
            for (int c = 0; c < 4; ++c)
                out.joints[i][size_t(c)] = quint16(std::min<quint32>(j[i * 4 + c], 0xFFFF));
            out.weights[i] = QVector4D(f[i * 4], f[i * 4 + 1], f[i * 4 + 2], f[i * 4 + 3]);
        }
    }

    std::vector<quint32> idx;
    if (p.contains(QStringLiteral("indices"))) {
        if (!uints(p.value(QStringLiteral("indices")).toInt(-1), idx, 1))
            return false;
    } else {
        idx.resize(n);
        for (size_t i = 0; i < n; ++i)
            idx[i] = quint32(i);
    }
    const int mode = intOf(p, "mode", 4);
    std::vector<quint32>& tri = out.indices;
    if (mode == 4) {
        tri.assign(idx.begin(), idx.begin() + qsizetype(idx.size() / 3 * 3));
    } else if (mode == 5) { // strip
        for (size_t i = 2; i < idx.size(); ++i) {
            if (i % 2 == 0)
                tri.insert(tri.end(), {idx[i - 2], idx[i - 1], idx[i]});
            else
                tri.insert(tri.end(), {idx[i - 1], idx[i - 2], idx[i]});
        }
    } else if (mode == 6) { // fan
        for (size_t i = 2; i < idx.size(); ++i)
            tri.insert(tri.end(), {idx[0], idx[i - 1], idx[i]});
    } else {
        m_linesSkipped = true;
        out.positions.clear();
        return true;
    }
    for (quint32 i : tri) {
        if (i >= n)
            return fail(damaged(QStringLiteral("a triangle uses a point that does not exist")));
    }
    m.vertexCount += qint64(n);
    m.triangleCount += qint64(tri.size() / 3);
    if (m.triangleCount > kMaxTriangles)
        return fail(QStringLiteral("The 3D model is too detailed (over %1 triangles). Simplify it in your 3D "
                                   "program.")
                        .arg(kMaxTriangles));
    const int material = intOf(p, "material");
    out.material = material >= 0 && material < int(m.materials.size()) ? material : -1;
    return true;
}

bool Reader::readMeshes(Model& m)
{
    for (const QJsonValue& v : arr(m_json, "meshes")) {
        const QJsonObject mo = v.toObject();
        Mesh mesh;
        mesh.name = mo.value(QStringLiteral("name")).toString();
        for (const QJsonValue& pv : arr(mo, "primitives")) {
            Primitive prim;
            if (!readPrimitive(pv.toObject(), prim, m))
                return false;
            if (!prim.positions.empty() && !prim.indices.empty())
                mesh.primitives.push_back(std::move(prim));
        }
        m.meshes.push_back(std::move(mesh));
    }
    return true;
}

bool Reader::readNodes(Model& m)
{
    const QJsonArray nodes = arr(m_json, "nodes");
    if (nodes.size() > kMaxNodes)
        return fail(QStringLiteral("The 3D model has too many parts (over %1).").arg(kMaxNodes));
    m.nodes.resize(size_t(nodes.size()));
    for (int i = 0; i < nodes.size(); ++i) {
        const QJsonObject no = nodes.at(i).toObject();
        Node& n = m.nodes[size_t(i)];
        n.name = no.value(QStringLiteral("name")).toString();
        const int mesh = intOf(no, "mesh");
        n.mesh = mesh >= 0 && mesh < int(m.meshes.size()) ? mesh : -1;
        n.skin = intOf(no, "skin");
        const QJsonArray mat = arr(no, "matrix");
        if (mat.size() == 16) {
            float vals[16];
            for (int k = 0; k < 16; ++k)
                vals[k] = float(mat.at(k).toDouble());
            n.matrix = QMatrix4x4(vals).transposed(); // glTF is column-major
            n.hasMatrix = !n.matrix.isIdentity();
        }
        const QJsonArray t = arr(no, "translation");
        if (t.size() == 3)
            n.translation = QVector3D(float(t.at(0).toDouble()), float(t.at(1).toDouble()), float(t.at(2).toDouble()));
        const QJsonArray r = arr(no, "rotation");
        if (r.size() == 4)
            n.rotation = QQuaternion(float(r.at(3).toDouble(1)), float(r.at(0).toDouble()), float(r.at(1).toDouble()),
                                     float(r.at(2).toDouble()))
                             .normalized();
        const QJsonArray s = arr(no, "scale");
        if (s.size() == 3)
            n.scale = QVector3D(float(s.at(0).toDouble(1)), float(s.at(1).toDouble(1)), float(s.at(2).toDouble(1)));
        for (const QJsonValue& c : arr(no, "children")) {
            const int child = c.toInt(-1);
            if (child < 0 || child >= nodes.size() || child == i)
                return fail(damaged(QStringLiteral("a part has a missing child")));
            n.children.push_back(child);
        }
    }
    for (int i = 0; i < int(m.nodes.size()); ++i) {
        for (int child : m.nodes[size_t(i)].children) {
            if (m.nodes[size_t(child)].parent != -1)
                return fail(damaged(QStringLiteral("a part belongs to two parents")));
            m.nodes[size_t(child)].parent = i;
        }
    }
    const QJsonArray scenes = arr(m_json, "scenes");
    const int sceneIndex = std::clamp(intOf(m_json, "scene", 0), 0, std::max(0, int(scenes.size()) - 1));
    if (!scenes.isEmpty()) {
        for (const QJsonValue& v : arr(scenes.at(sceneIndex).toObject(), "nodes")) {
            const int n = v.toInt(-1);
            if (n >= 0 && n < int(m.nodes.size()) && m.nodes[size_t(n)].parent == -1)
                m.roots.push_back(n);
        }
    } else {
        for (int i = 0; i < int(m.nodes.size()); ++i) {
            if (m.nodes[size_t(i)].parent == -1)
                m.roots.push_back(i);
        }
    }
    return true;
}

bool Reader::readSkins(Model& m)
{
    for (const QJsonValue& v : arr(m_json, "skins")) {
        const QJsonObject so = v.toObject();
        Skin skin;
        for (const QJsonValue& j : arr(so, "joints")) {
            const int n = j.toInt(-1);
            if (n < 0 || n >= int(m.nodes.size()))
                return fail(damaged(QStringLiteral("a skin uses a missing bone")));
            skin.joints.push_back(n);
        }
        skin.inverseBind.assign(skin.joints.size(), QMatrix4x4());
        if (so.contains(QStringLiteral("inverseBindMatrices"))) {
            std::vector<float> f;
            if (!floats(intOf(so, "inverseBindMatrices"), 16, f, {16}))
                return false;
            for (size_t k = 0; k < skin.joints.size() && (k + 1) * 16 <= f.size(); ++k)
                skin.inverseBind[k] = QMatrix4x4(f.data() + k * 16).transposed();
        }
        m.skins.push_back(std::move(skin));
    }
    for (Node& n : m.nodes) {
        if (n.skin >= int(m.skins.size()))
            n.skin = -1;
    }
    return true;
}

void Reader::readClips(Model& m)
{
    const QJsonArray animations = arr(m_json, "animations");
    for (int a = 0; a < animations.size(); ++a) {
        const QJsonObject ao = animations.at(a).toObject();
        const QJsonArray samplers = arr(ao, "samplers");
        Clip clip;
        clip.name = ao.value(QStringLiteral("name")).toString().trimmed();
        if (clip.name.isEmpty())
            clip.name = QStringLiteral("Motion %1").arg(a + 1);
        for (const QJsonValue& cv : arr(ao, "channels")) {
            const QJsonObject co = cv.toObject();
            const QJsonObject target = obj(co, "target");
            const QString path = target.value(QStringLiteral("path")).toString();
            Channel ch;
            ch.node = intOf(target, "node");
            if (ch.node < 0 || ch.node >= int(m.nodes.size()))
                continue;
            int comps = 3;
            if (path == QStringLiteral("translation")) {
                ch.path = Channel::Path::Translation;
            } else if (path == QStringLiteral("rotation")) {
                ch.path = Channel::Path::Rotation;
                comps = 4;
            } else if (path == QStringLiteral("scale")) {
                ch.path = Channel::Path::Scale;
            } else {
                m_morphSkipped = true; // "weights" (shape keys)
                continue;
            }
            const int s = intOf(co, "sampler");
            if (s < 0 || s >= samplers.size())
                continue;
            const QJsonObject so = samplers.at(s).toObject();
            const QString interp = so.value(QStringLiteral("interpolation")).toString(QStringLiteral("LINEAR"));
            ch.interpolation = interp == QStringLiteral("STEP")          ? Channel::Interpolation::Step
                               : interp == QStringLiteral("CUBICSPLINE") ? Channel::Interpolation::CubicSpline
                                                                         : Channel::Interpolation::Linear;
            std::vector<float> in, out;
            if (!floats(intOf(so, "input"), 1, in, {1}) || !floats(intOf(so, "output"), 4, out, {comps})) {
                m_error.clear();
                m.warnings << QStringLiteral("A damaged part of the motion \"%1\" was skipped.").arg(clip.name);
                continue;
            }
            const size_t perKey = ch.interpolation == Channel::Interpolation::CubicSpline ? 3 : 1;
            if (in.empty() || out.size() / 4 != in.size() * perKey || !std::is_sorted(in.begin(), in.end())) {
                m.warnings << QStringLiteral("A damaged part of the motion \"%1\" was skipped.").arg(clip.name);
                continue;
            }
            ch.times = std::move(in);
            ch.values.resize(out.size() / 4);
            for (size_t k = 0; k < ch.values.size(); ++k)
                ch.values[k] = QVector4D(out[k * 4], out[k * 4 + 1], out[k * 4 + 2], out[k * 4 + 3]);
            clip.duration = std::max(clip.duration, ch.times.back());
            clip.channels.push_back(std::move(ch));
        }
        if (!clip.channels.empty())
            m.clips.push_back(std::move(clip));
    }
}

Result<Model> Reader::read()
{
    const QString version = obj(m_json, "asset").value(QStringLiteral("version")).toString();
    if (!version.startsWith(QStringLiteral("2")))
        return Status::failure(QStringLiteral("This 3D model uses glTF version \"%1\". Only glTF 2.0 models can be "
                                              "used; export it again as glTF 2.0 (.glb).")
                                   .arg(version.isEmpty() ? QStringLiteral("?") : version));
    static const QStringList supported = {QStringLiteral("KHR_materials_unlit"),
                                          QStringLiteral("KHR_mesh_quantization"),
                                          QStringLiteral("KHR_texture_transform"),
                                          QStringLiteral("KHR_materials_emissive_strength")};
    for (const QJsonValue& v : arr(m_json, "extensionsRequired")) {
        const QString ext = v.toString();
        if (supported.contains(ext))
            continue;
        if (ext.contains(QStringLiteral("draco"), Qt::CaseInsensitive) ||
            ext.contains(QStringLiteral("meshopt"), Qt::CaseInsensitive))
            return Status::failure(QStringLiteral("This 3D model uses compressed meshes (%1), which CartoonForge "
                                                  "cannot read. Export it again without mesh compression.")
                                       .arg(ext));
        return Status::failure(
            QStringLiteral("This 3D model needs the glTF extension \"%1\", which CartoonForge cannot read.").arg(ext));
    }

    Model m;
    readImages(m);
    if (!readMaterials(m) || !readMeshes(m) || !readNodes(m) || !readSkins(m))
        return Status::failure(m_error);
    readClips(m);
    if (m.triangleCount == 0)
        return Status::failure(QStringLiteral("The 3D model has no surfaces to draw."));
    if (m_sparseSkipped)
        m.warnings << QStringLiteral("Some changed points (sparse data) were ignored.");
    if (m_linesSkipped)
        m.warnings << QStringLiteral("Lines and points were skipped; only surfaces are drawn.");
    if (m_morphSkipped)
        m.warnings << QStringLiteral("Shape-key motions were skipped; bone and part motions play.");
    if (!m_error.isEmpty())
        return Status::failure(m_error);
    return m;
}

struct Document {
    QJsonObject json;
    std::vector<QByteArray> buffers;
};

/// Splits GLB / glTF bytes into the JSON and loaded buffers.
Result<Document> parseDocument(const QByteArray& data, const QString& baseDir)
{
    if (data.size() > kMaxModelFileBytes)
        return Status::failure(
            QStringLiteral("The 3D model is too large (over %1 MB).").arg(kMaxModelFileBytes / (1024 * 1024)));
    Document doc;
    QByteArray jsonBytes;
    QByteArray bin;
    bool hasBin = false;
    if (isGlb(data)) {
        if (data.size() < 20)
            return Status::failure(damaged(QStringLiteral("it is too short")));
        const quint32 version = readU32(data.constData() + 4);
        if (version != 2)
            return Status::failure(QStringLiteral("This .glb file is glTF version %1. Only glTF 2.0 models can be used.")
                                       .arg(version));
        const qint64 total = std::min<qint64>(readU32(data.constData() + 8), data.size());
        qint64 pos = 12;
        while (pos + 8 <= total) {
            const qint64 len = readU32(data.constData() + pos);
            const quint32 type = readU32(data.constData() + pos + 4);
            pos += 8;
            if (len > total - pos)
                return Status::failure(damaged(QStringLiteral("a part of the file is cut off")));
            if (type == kChunkJson && jsonBytes.isEmpty())
                jsonBytes = data.mid(pos, len);
            else if (type == kChunkBin && !hasBin) {
                bin = data.mid(pos, len);
                hasBin = true;
            }
            pos += (len + 3) & ~qint64(3);
        }
        if (jsonBytes.isEmpty())
            return Status::failure(damaged(QStringLiteral("the description part is missing")));
    } else {
        jsonBytes = data;
    }
    QJsonParseError err{};
    const QJsonDocument jd = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !jd.isObject())
        return Status::failure(QStringLiteral("This is not a glTF 3D model (%1).").arg(err.errorString()));
    doc.json = jd.object();
    if (!doc.json.contains(QStringLiteral("asset")))
        return Status::failure(QStringLiteral("This is not a glTF 3D model."));

    const QJsonArray buffers = arr(doc.json, "buffers");
    qint64 totalBytes = 0;
    for (int i = 0; i < buffers.size(); ++i) {
        const QJsonObject b = buffers.at(i).toObject();
        QByteArray bytes;
        if (b.contains(QStringLiteral("uri"))) {
            QString error;
            if (!uriBytes(baseDir, b.value(QStringLiteral("uri")).toString(), bytes, error))
                return Status::failure(error);
        } else if (i == 0 && hasBin) {
            bytes = bin;
        } else {
            return Status::failure(damaged(QStringLiteral("a data buffer is missing")));
        }
        const qint64 declared = b.value(QStringLiteral("byteLength")).toInteger(-1);
        if (declared < 0 || declared > bytes.size())
            return Status::failure(damaged(QStringLiteral("a data buffer is shorter than it says")));
        totalBytes += bytes.size();
        if (totalBytes > kMaxModelFileBytes)
            return Status::failure(
                QStringLiteral("The 3D model is too large (over %1 MB).").arg(kMaxModelFileBytes / (1024 * 1024)));
        doc.buffers.push_back(bytes);
    }
    return doc;
}

QQuaternion quat(const QVector4D& v) { return QQuaternion(v.w(), v.x(), v.y(), v.z()); }

QVector4D sample(const Channel& ch, double t)
{
    const std::vector<float>& times = ch.times;
    const bool cubic = ch.interpolation == Channel::Interpolation::CubicSpline;
    auto value = [&](size_t k) { return ch.values[cubic ? k * 3 + 1 : k]; };
    if (t <= times.front())
        return value(0);
    if (t >= times.back())
        return value(times.size() - 1);
    const size_t k1 = size_t(std::upper_bound(times.begin(), times.end(), float(t)) - times.begin());
    const size_t k0 = k1 - 1;
    const double dt = double(times[k1]) - times[k0];
    const float s = dt > 0 ? float((t - times[k0]) / dt) : 0.0f;
    switch (ch.interpolation) {
    case Channel::Interpolation::Step: return value(k0);
    case Channel::Interpolation::Linear:
        if (ch.path == Channel::Path::Rotation) {
            const QQuaternion q = QQuaternion::slerp(quat(value(k0)).normalized(), quat(value(k1)).normalized(), s);
            return QVector4D(q.x(), q.y(), q.z(), q.scalar());
        }
        return value(k0) * (1 - s) + value(k1) * s;
    case Channel::Interpolation::CubicSpline: {
        const float s2 = s * s, s3 = s2 * s;
        const QVector4D v0 = ch.values[k0 * 3 + 1], b0 = ch.values[k0 * 3 + 2];
        const QVector4D v1 = ch.values[k1 * 3 + 1], a1 = ch.values[k1 * 3];
        QVector4D r = (2 * s3 - 3 * s2 + 1) * v0 + float(dt) * (s3 - 2 * s2 + s) * b0 + (-2 * s3 + 3 * s2) * v1 +
                      float(dt) * (s3 - s2) * a1;
        if (ch.path == Channel::Path::Rotation)
            r.normalize();
        return r;
    }
    }
    return value(k0);
}

/// Cylinder around the model in its rest pose.
Framing computeFraming(const Model& m)
{
    const std::vector<QMatrix4x4> rest = nodeMatrices(m, -1, 0.0);
    std::vector<QVector3D> pos;
    Bounds box;
    auto eachPoint = [&](const std::function<void(const QVector3D&)>& f) {
        for (int ni = 0; ni < int(m.nodes.size()); ++ni) {
            const Node& node = m.nodes[size_t(ni)];
            if (node.mesh < 0)
                continue;
            for (const Primitive& prim : m.meshes[size_t(node.mesh)].primitives) {
                posePrimitive(m, rest, ni, prim, pos, nullptr);
                for (const QVector3D& p : pos)
                    f(p);
            }
        }
    };
    eachPoint([&box](const QVector3D& p) { box.add(p); });
    Framing f;
    if (!box.valid)
        return f;
    const QVector3D axis = (box.min + box.max) / 2;
    float radius2 = 0.0f;
    eachPoint([&](const QVector3D& p) {
        const float dx = p.x() - axis.x(), dz = p.z() - axis.z();
        radius2 = std::max(radius2, dx * dx + dz * dz);
    });
    f.center = axis;
    f.halfHeight = std::max((box.max.y() - box.min.y()) / 2, 1e-4f);
    f.radius = std::max(std::sqrt(radius2), f.halfHeight * 0.05f);
    return f;
}

} // namespace

void Bounds::add(const QVector3D& p)
{
    if (!valid) {
        min = max = p;
        valid = true;
        return;
    }
    min = QVector3D(std::min(min.x(), p.x()), std::min(min.y(), p.y()), std::min(min.z(), p.z()));
    max = QVector3D(std::max(max.x(), p.x()), std::max(max.y(), p.y()), std::max(max.z(), p.z()));
}

qint64 Model::approxBytes() const
{
    qint64 bytes = 1024;
    for (const Mesh& mesh : meshes) {
        for (const Primitive& p : mesh.primitives) {
            bytes += qint64(p.positions.size() + p.normals.size()) * 12 + qint64(p.uv0.size() + p.uv1.size()) * 8 +
                     qint64(p.colors.size() + p.weights.size()) * 16 + qint64(p.joints.size()) * 8 +
                     qint64(p.indices.size()) * 4;
        }
    }
    for (const QImage& image : images)
        bytes += image.sizeInBytes();
    for (const Clip& c : clips) {
        for (const Channel& ch : c.channels)
            bytes += qint64(ch.times.size()) * 4 + qint64(ch.values.size()) * 16;
    }
    return bytes;
}

QStringList Model::clipNames() const
{
    QStringList names;
    for (const Clip& c : clips)
        names << c.name;
    return names;
}

int Model::clipIndex(const QString& name) const
{
    if (name.isEmpty())
        return -1;
    for (int i = 0; i < int(clips.size()); ++i) {
        if (clips[size_t(i)].name == name)
            return i;
    }
    return -1;
}

double Model::aspectRatio() const { return double(framing.radius) / std::max(1e-6, double(framing.halfHeight)); }

bool isGlb(const QByteArray& data) { return data.size() >= 4 && readU32(data.constData()) == kGlbMagic; }

Result<Model> loadModel(const QByteArray& data, const QString& baseDir)
{
    auto doc = parseDocument(data, baseDir);
    if (!doc.ok())
        return doc.status();
    Reader reader(doc.value().json, std::move(doc.value().buffers), baseDir);
    auto model = reader.read();
    if (!model.ok())
        return model;
    model.value().framing = computeFraming(model.value());
    return model;
}

Result<Model> loadModelFile(const QString& path)
{
    QByteArray data;
    QString error;
    if (!readFileLimited(path, data, error))
        return Status::failure(error);
    return loadModel(data, QFileInfo(path).absolutePath());
}

QByteArray writeGlb(const QJsonObject& json, const QByteArray& binIn)
{
    QByteArray js = QJsonDocument(json).toJson(QJsonDocument::Compact);
    while (js.size() % 4)
        js.append(' ');
    QByteArray bin = binIn;
    while (bin.size() % 4)
        bin.append('\0');
    QByteArray out;
    auto u32 = [&out](quint32 v) { out.append(reinterpret_cast<const char*>(&v), 4); };
    const quint32 total = quint32(12 + 8 + js.size() + (bin.isEmpty() ? 0 : 8 + bin.size()));
    u32(kGlbMagic);
    u32(2);
    u32(total);
    u32(quint32(js.size()));
    u32(kChunkJson);
    out.append(js);
    if (!bin.isEmpty()) {
        u32(quint32(bin.size()));
        u32(kChunkBin);
        out.append(bin);
    }
    return out;
}

Result<QByteArray> packAsGlb(const QString& path)
{
    QByteArray data;
    QString error;
    if (!readFileLimited(path, data, error))
        return Status::failure(error);
    const QString baseDir = QFileInfo(path).absolutePath();
    if (isGlb(data)) {
        auto model = loadModel(data, baseDir);
        if (!model.ok())
            return model.status();
        // A .glb may still name outside files; pack those in as well.
        auto doc = parseDocument(data, baseDir);
        bool external = false;
        for (const QJsonValue& b : arr(doc.value().json, "buffers"))
            external |= b.toObject().contains(QStringLiteral("uri"));
        for (const QJsonValue& im : arr(doc.value().json, "images"))
            external |= im.toObject().contains(QStringLiteral("uri"));
        if (!external)
            return data;
    }
    auto doc = parseDocument(data, baseDir);
    if (!doc.ok())
        return doc.status();
    QJsonObject json = doc.value().json;
    QByteArray bin;
    auto align = [&bin] {
        while (bin.size() % 4)
            bin.append('\0');
    };
    std::vector<qint64> base;
    for (const QByteArray& b : doc.value().buffers) {
        align();
        base.push_back(bin.size());
        bin.append(b);
    }
    QJsonArray views = arr(json, "bufferViews");
    for (int i = 0; i < views.size(); ++i) {
        QJsonObject v = views.at(i).toObject();
        const int b = intOf(v, "buffer");
        if (b < 0 || b >= int(base.size()))
            return Status::failure(damaged(QStringLiteral("a data block points to a missing buffer")));
        v[QStringLiteral("buffer")] = 0;
        v[QStringLiteral("byteOffset")] = double(v.value(QStringLiteral("byteOffset")).toInteger(0) + base[size_t(b)]);
        views[i] = v;
    }
    QJsonArray images = arr(json, "images");
    for (int i = 0; i < images.size(); ++i) {
        QJsonObject im = images.at(i).toObject();
        if (!im.contains(QStringLiteral("uri")))
            continue;
        const QString uri = im.value(QStringLiteral("uri")).toString();
        QByteArray bytes;
        QString mime;
        if (!uriBytes(baseDir, uri, bytes, error, &mime))
            return Status::failure(error);
        if (mime.isEmpty()) {
            const QString ext = QFileInfo(QUrl::fromPercentEncoding(uri.toUtf8())).suffix().toLower();
            mime = ext == QStringLiteral("png")    ? QStringLiteral("image/png")
                   : ext == QStringLiteral("webp") ? QStringLiteral("image/webp")
                                                   : QStringLiteral("image/jpeg");
        }
        align();
        QJsonObject v;
        v[QStringLiteral("buffer")] = 0;
        v[QStringLiteral("byteOffset")] = double(bin.size());
        v[QStringLiteral("byteLength")] = double(bytes.size());
        bin.append(bytes);
        im.remove(QStringLiteral("uri"));
        im[QStringLiteral("bufferView")] = int(views.size());
        im[QStringLiteral("mimeType")] = mime;
        views.append(v);
        images[i] = im;
    }
    if (bin.size() > kMaxModelFileBytes)
        return Status::failure(
            QStringLiteral("The 3D model is too large (over %1 MB).").arg(kMaxModelFileBytes / (1024 * 1024)));
    json[QStringLiteral("bufferViews")] = views;
    if (!images.isEmpty())
        json[QStringLiteral("images")] = images;
    if (bin.isEmpty())
        json.remove(QStringLiteral("buffers"));
    else
        json[QStringLiteral("buffers")] = QJsonArray{QJsonObject{{QStringLiteral("byteLength"), double(bin.size())}}};
    const QByteArray glb = writeGlb(json, bin);
    auto check = loadModel(glb);
    if (!check.ok())
        return check.status();
    return glb;
}

std::vector<QMatrix4x4> nodeMatrices(const Model& m, int clipIndex, double seconds)
{
    const size_t n = m.nodes.size();
    std::vector<QVector3D> t(n), s(n);
    std::vector<QQuaternion> r(n);
    for (size_t i = 0; i < n; ++i) {
        t[i] = m.nodes[i].translation;
        r[i] = m.nodes[i].rotation;
        s[i] = m.nodes[i].scale;
    }
    if (clipIndex >= 0 && clipIndex < int(m.clips.size())) {
        const double time = loopedTime(m, clipIndex, seconds);
        for (const Channel& ch : m.clips[size_t(clipIndex)].channels) {
            const QVector4D v = sample(ch, time);
            switch (ch.path) {
            case Channel::Path::Translation: t[size_t(ch.node)] = v.toVector3D(); break;
            case Channel::Path::Rotation: r[size_t(ch.node)] = quat(v).normalized(); break;
            case Channel::Path::Scale: s[size_t(ch.node)] = v.toVector3D(); break;
            }
        }
    }
    std::vector<QMatrix4x4> world(n);
    std::vector<int> stack;
    for (int i = int(n) - 1; i >= 0; --i) {
        if (m.nodes[size_t(i)].parent == -1)
            stack.push_back(i);
    }
    std::vector<char> done(n, 0);
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        if (done[size_t(i)])
            continue;
        done[size_t(i)] = 1;
        const Node& node = m.nodes[size_t(i)];
        QMatrix4x4 local;
        if (node.hasMatrix) {
            local = node.matrix;
        } else {
            local.translate(t[size_t(i)]);
            local.rotate(r[size_t(i)]);
            local.scale(s[size_t(i)]);
        }
        world[size_t(i)] = node.parent >= 0 ? world[size_t(node.parent)] * local : local;
        for (int c : node.children)
            stack.push_back(c);
    }
    return world;
}

double loopedTime(const Model& m, int clip, double seconds)
{
    if (clip < 0 || clip >= int(m.clips.size()))
        return 0.0;
    const double d = m.clips[size_t(clip)].duration;
    if (d <= 0.0 || !std::isfinite(seconds))
        return 0.0;
    const double t = std::fmod(seconds, d);
    return t < 0 ? t + d : t;
}

void posePrimitive(const Model& m, const std::vector<QMatrix4x4>& mats, int nodeIndex, const Primitive& prim,
                   std::vector<QVector3D>& positions, std::vector<QVector3D>* normals)
{
    const Node& node = m.nodes[size_t(nodeIndex)];
    const size_t n = prim.positions.size();
    positions.resize(n);
    const bool wantNormals = normals && !prim.normals.empty();
    if (normals)
        normals->resize(wantNormals ? n : 0);
    const bool skinned = node.skin >= 0 && !prim.joints.empty();
    if (!skinned) {
        const QMatrix4x4& w = mats[size_t(nodeIndex)];
        for (size_t i = 0; i < n; ++i)
            positions[i] = w.map(prim.positions[i]);
        if (wantNormals) {
            const QMatrix3x3 nm = w.normalMatrix();
            const float* a = nm.constData(); // column-major 3x3
            for (size_t i = 0; i < n; ++i) {
                const QVector3D& v = prim.normals[i];
                (*normals)[i] = QVector3D(a[0] * v.x() + a[3] * v.y() + a[6] * v.z(),
                                          a[1] * v.x() + a[4] * v.y() + a[7] * v.z(),
                                          a[2] * v.x() + a[5] * v.y() + a[8] * v.z())
                                    .normalized();
            }
        }
        return;
    }
    const Skin& skin = m.skins[size_t(node.skin)];
    std::vector<QMatrix4x4> joint(skin.joints.size());
    for (size_t j = 0; j < joint.size(); ++j)
        joint[j] = mats[size_t(skin.joints[j])] * skin.inverseBind[j];
    for (size_t i = 0; i < n; ++i) {
        const auto& js = prim.joints[i];
        const QVector4D& ws = prim.weights[i];
        QMatrix4x4 blend;
        blend.fill(0.0f);
        float total = 0.0f;
        for (int k = 0; k < 4; ++k) {
            const float w = ws[k];
            if (w <= 0.0f || js[size_t(k)] >= joint.size())
                continue;
            blend += joint[js[size_t(k)]] * w;
            total += w;
        }
        if (total <= 1e-6f)
            blend = mats[size_t(nodeIndex)];
        else if (std::abs(total - 1.0f) > 1e-3f)
            blend /= total;
        positions[i] = blend.map(prim.positions[i]);
        if (wantNormals)
            (*normals)[i] = blend.mapVector(prim.normals[i]).normalized();
    }
}

} // namespace cf::model3d
