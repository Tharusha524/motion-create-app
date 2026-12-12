#include "model3d/ModelBuilder.h"

#include <QJsonArray>

#include <cmath>
#include <numbers>

namespace cf::model3d {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

void addQuad(MeshData& m, const QVector3D& c, const QVector3D& u, const QVector3D& v, const QVector3D& n)
{
    const auto base = quint32(m.positions.size());
    for (const QVector3D& p : {c - u - v, c + u - v, c + u + v, c - u + v}) {
        m.positions.push_back(p);
        m.normals.push_back(n);
    }
    m.uvs.insert(m.uvs.end(), {QVector2D(0, 1), QVector2D(1, 1), QVector2D(1, 0), QVector2D(0, 0)});
    m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

QVector3D around(float radius, float angle, float y) { return {radius * std::sin(angle), y, radius * std::cos(angle)}; }

void addCap(MeshData& m, float radius, float y, int segments, bool up)
{
    const auto centre = quint32(m.positions.size());
    const QVector3D n(0, up ? 1.0f : -1.0f, 0);
    m.positions.push_back(QVector3D(0, y, 0));
    m.normals.push_back(n);
    for (int i = 0; i <= segments; ++i) {
        m.positions.push_back(around(radius, 2 * kPi * i / segments, y));
        m.normals.push_back(n);
    }
    for (int i = 0; i < segments; ++i) {
        const quint32 a = centre + 1 + quint32(i), b = a + 1;
        if (up)
            m.indices.insert(m.indices.end(), {centre, a, b});
        else
            m.indices.insert(m.indices.end(), {centre, b, a});
    }
}

QJsonArray vec(const QVector3D& v) { return {v.x(), v.y(), v.z()}; }

double toLinear(double c) { return std::pow(std::clamp(c, 0.0, 1.0), 2.2); }

QQuaternion axisAngle(float x, float y, float z, float degrees) { return QQuaternion::fromAxisAndAngle(x, y, z, degrees); }

} // namespace

void MeshData::append(const MeshData& o, const QMatrix4x4& t)
{
    const auto base = quint32(positions.size());
    const QMatrix3x3 nm = t.normalMatrix();
    const float* a = nm.constData();
    for (size_t i = 0; i < o.positions.size(); ++i) {
        positions.push_back(t.map(o.positions[i]));
        if (i < o.normals.size()) {
            const QVector3D& v = o.normals[i];
            normals.push_back(QVector3D(a[0] * v.x() + a[3] * v.y() + a[6] * v.z(),
                                        a[1] * v.x() + a[4] * v.y() + a[7] * v.z(),
                                        a[2] * v.x() + a[5] * v.y() + a[8] * v.z())
                                  .normalized());
        }
    }
    uvs.insert(uvs.end(), o.uvs.begin(), o.uvs.end());
    colors.insert(colors.end(), o.colors.begin(), o.colors.end());
    joints.insert(joints.end(), o.joints.begin(), o.joints.end());
    weights.insert(weights.end(), o.weights.begin(), o.weights.end());
    for (quint32 i : o.indices)
        indices.push_back(base + i);
}

MeshData makeBox(const QVector3D& size)
{
    MeshData m;
    const QVector3D h = size / 2;
    addQuad(m, {h.x(), 0, 0}, {0, 0, -h.z()}, {0, h.y(), 0}, {1, 0, 0});
    addQuad(m, {-h.x(), 0, 0}, {0, 0, h.z()}, {0, h.y(), 0}, {-1, 0, 0});
    addQuad(m, {0, h.y(), 0}, {h.x(), 0, 0}, {0, 0, -h.z()}, {0, 1, 0});
    addQuad(m, {0, -h.y(), 0}, {h.x(), 0, 0}, {0, 0, h.z()}, {0, -1, 0});
    addQuad(m, {0, 0, h.z()}, {h.x(), 0, 0}, {0, h.y(), 0}, {0, 0, 1});
    addQuad(m, {0, 0, -h.z()}, {-h.x(), 0, 0}, {0, h.y(), 0}, {0, 0, -1});
    return m;
}

MeshData makeCylinder(float radius, float height, int segments)
{
    MeshData m;
    const float y0 = -height / 2, y1 = height / 2;
    const auto base = quint32(m.positions.size());
    for (int i = 0; i <= segments; ++i) {
        const float a = 2 * kPi * i / segments;
        m.positions.push_back(around(radius, a, y0));
        m.positions.push_back(around(radius, a, y1));
        m.normals.push_back(around(1, a, 0));
        m.normals.push_back(around(1, a, 0));
    }
    for (int i = 0; i < segments; ++i) {
        const quint32 b0 = base + quint32(i) * 2, t0 = b0 + 1, b1 = b0 + 2, t1 = b0 + 3;
        m.indices.insert(m.indices.end(), {b0, b1, t1, b0, t1, t0});
    }
    addCap(m, radius, y1, segments, true);
    addCap(m, radius, y0, segments, false);
    return m;
}

MeshData makeCone(float radius, float height, int segments)
{
    MeshData m;
    const float y0 = -height / 2, y1 = height / 2;
    for (int i = 0; i < segments; ++i) {
        const float a0 = 2 * kPi * i / segments, a1 = 2 * kPi * (i + 1) / segments, am = (a0 + a1) / 2;
        const auto base = quint32(m.positions.size());
        m.positions.insert(m.positions.end(), {around(radius, a0, y0), around(radius, a1, y0), QVector3D(0, y1, 0)});
        for (float a : {a0, a1, am})
            m.normals.push_back(QVector3D(std::sin(a), radius / height, std::cos(a)).normalized());
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2});
    }
    addCap(m, radius, y0, segments, false);
    return m;
}

MeshData makeSphere(float radius, int segments, int rings)
{
    MeshData m;
    for (int r = 0; r <= rings; ++r) {
        const float phi = kPi * r / rings;
        for (int s = 0; s <= segments; ++s) {
            const float theta = 2 * kPi * s / segments;
            const QVector3D n(std::sin(phi) * std::sin(theta), std::cos(phi), std::sin(phi) * std::cos(theta));
            m.positions.push_back(n * radius);
            m.normals.push_back(n);
        }
    }
    const auto row = quint32(segments + 1);
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < segments; ++s) {
            const quint32 ul = quint32(r) * row + quint32(s), ur = ul + 1, ll = ul + row, lr = ll + 1;
            m.indices.insert(m.indices.end(), {ll, lr, ur, ll, ur, ul});
        }
    }
    return m;
}

QVector4D quatValue(const QQuaternion& q) { return {q.x(), q.y(), q.z(), q.scalar()}; }

int ModelBuilder::addMaterial(const QString& name, const QColor& colour, bool unlit, bool doubleSided)
{
    m_materials << MaterialData{name, colour, unlit, doubleSided};
    return int(m_materials.size()) - 1;
}

int ModelBuilder::addMesh(const QString& name, const MeshData& mesh, int material)
{
    m_meshes << MeshEntry{name, mesh, material};
    return int(m_meshes.size()) - 1;
}

int ModelBuilder::addNode(const QString& name, int mesh, const QVector3D& t, const QQuaternion& r, int parent)
{
    NodeData n;
    n.name = name;
    n.mesh = mesh;
    n.t = t;
    n.r = r;
    n.parent = parent;
    m_nodes << n;
    return int(m_nodes.size()) - 1;
}

void ModelBuilder::setScale(int node, const QVector3D& scale) { m_nodes[node].s = scale; }

int ModelBuilder::addSkin(const std::vector<int>& joints, const std::vector<QMatrix4x4>& inverseBind)
{
    m_skins << SkinData{joints, inverseBind};
    return int(m_skins.size()) - 1;
}

void ModelBuilder::setSkin(int node, int skin) { m_nodes[node].skin = skin; }

void ModelBuilder::addClip(const QString& name, const QList<Track>& tracks) { m_clips << ClipData{name, tracks}; }

QJsonObject ModelBuilder::build(QByteArray* binOut) const
{
    QByteArray bin;
    QJsonArray views, accessors;
    auto align = [&bin] {
        while (bin.size() % 4)
            bin.append('\0');
    };
    auto addView = [&](const QByteArray& bytes) {
        align();
        views.append(QJsonObject{{QStringLiteral("buffer"), 0},
                                 {QStringLiteral("byteOffset"), double(bin.size())},
                                 {QStringLiteral("byteLength"), double(bytes.size())}});
        bin.append(bytes);
        return int(views.size()) - 1;
    };
    auto addFloats = [&](const std::vector<float>& f, int count, const char* type, bool minMax = false) {
        QJsonObject a{{QStringLiteral("bufferView"),
                       addView(QByteArray(reinterpret_cast<const char*>(f.data()), qsizetype(f.size() * 4)))},
                      {QStringLiteral("componentType"), 5126},
                      {QStringLiteral("count"), count},
                      {QStringLiteral("type"), QLatin1String(type)}};
        if (minMax && count > 0) {
            QJsonArray mn, mx;
            for (int c = 0; c < 3; ++c) {
                float lo = f[size_t(c)], hi = lo;
                for (int i = 0; i < count; ++i) {
                    lo = std::min(lo, f[size_t(i) * 3 + c]);
                    hi = std::max(hi, f[size_t(i) * 3 + c]);
                }
                mn.append(lo);
                mx.append(hi);
            }
            a[QStringLiteral("min")] = mn;
            a[QStringLiteral("max")] = mx;
        }
        accessors.append(a);
        return int(accessors.size()) - 1;
    };

    QJsonArray meshes;
    for (const MeshEntry& e : m_meshes) {
        const MeshData& d = e.data;
        const int n = int(d.positions.size());
        QJsonObject attrs;
        std::vector<float> f;
        for (const QVector3D& p : d.positions)
            f.insert(f.end(), {p.x(), p.y(), p.z()});
        attrs[QStringLiteral("POSITION")] = addFloats(f, n, "VEC3", true);
        if (int(d.normals.size()) == n) {
            f.clear();
            for (const QVector3D& p : d.normals)
                f.insert(f.end(), {p.x(), p.y(), p.z()});
            attrs[QStringLiteral("NORMAL")] = addFloats(f, n, "VEC3");
        }
        if (int(d.uvs.size()) == n) {
            f.clear();
            for (const QVector2D& p : d.uvs)
                f.insert(f.end(), {p.x(), p.y()});
            attrs[QStringLiteral("TEXCOORD_0")] = addFloats(f, n, "VEC2");
        }
        if (int(d.colors.size()) == n) {
            f.clear();
            for (const QVector4D& p : d.colors)
                f.insert(f.end(), {p.x(), p.y(), p.z(), p.w()});
            attrs[QStringLiteral("COLOR_0")] = addFloats(f, n, "VEC4");
        }
        if (int(d.joints.size()) == n && int(d.weights.size()) == n) {
            QByteArray j;
            for (const auto& q : d.joints)
                j.append(reinterpret_cast<const char*>(q.data()), 8);
            accessors.append(QJsonObject{{QStringLiteral("bufferView"), addView(j)},
                                         {QStringLiteral("componentType"), 5123},
                                         {QStringLiteral("count"), n},
                                         {QStringLiteral("type"), QStringLiteral("VEC4")}});
            attrs[QStringLiteral("JOINTS_0")] = int(accessors.size()) - 1;
            f.clear();
            for (const QVector4D& p : d.weights)
                f.insert(f.end(), {p.x(), p.y(), p.z(), p.w()});
            attrs[QStringLiteral("WEIGHTS_0")] = addFloats(f, n, "VEC4");
        }
        accessors.append(QJsonObject{
            {QStringLiteral("bufferView"),
             addView(QByteArray(reinterpret_cast<const char*>(d.indices.data()), qsizetype(d.indices.size() * 4)))},
            {QStringLiteral("componentType"), 5125},
            {QStringLiteral("count"), int(d.indices.size())},
            {QStringLiteral("type"), QStringLiteral("SCALAR")}});
        QJsonObject prim{{QStringLiteral("attributes"), attrs}, {QStringLiteral("indices"), int(accessors.size()) - 1}};
        if (e.material >= 0)
            prim[QStringLiteral("material")] = e.material;
        meshes.append(QJsonObject{{QStringLiteral("name"), e.name}, {QStringLiteral("primitives"), QJsonArray{prim}}});
    }

    QJsonArray materials;
    for (const MaterialData& m : m_materials) {
        QJsonObject mo{{QStringLiteral("name"), m.name},
                       {QStringLiteral("pbrMetallicRoughness"),
                        QJsonObject{{QStringLiteral("baseColorFactor"),
                                     QJsonArray{toLinear(m.colour.redF()), toLinear(m.colour.greenF()),
                                                toLinear(m.colour.blueF()), m.colour.alphaF()}},
                                    {QStringLiteral("metallicFactor"), 0.0},
                                    {QStringLiteral("roughnessFactor"), 0.8}}}};
        if (m.unlit)
            mo[QStringLiteral("extensions")] =
                QJsonObject{{QStringLiteral("KHR_materials_unlit"), QJsonObject{}}};
        if (m.doubleSided)
            mo[QStringLiteral("doubleSided")] = true;
        if (m.colour.alphaF() < 1.0)
            mo[QStringLiteral("alphaMode")] = QStringLiteral("BLEND");
        materials.append(mo);
    }

    QJsonArray nodes, roots;
    QList<QJsonArray> children(m_nodes.size());
    for (int i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes[i].parent >= 0)
            children[m_nodes[i].parent].append(i);
        else
            roots.append(i);
    }
    for (int i = 0; i < m_nodes.size(); ++i) {
        const NodeData& n = m_nodes[i];
        QJsonObject no{{QStringLiteral("name"), n.name}};
        if (n.mesh >= 0)
            no[QStringLiteral("mesh")] = n.mesh;
        if (n.skin >= 0)
            no[QStringLiteral("skin")] = n.skin;
        if (!n.t.isNull())
            no[QStringLiteral("translation")] = vec(n.t);
        if (!n.r.isIdentity())
            no[QStringLiteral("rotation")] = QJsonArray{n.r.x(), n.r.y(), n.r.z(), n.r.scalar()};
        if (n.s != QVector3D(1, 1, 1))
            no[QStringLiteral("scale")] = vec(n.s);
        if (!children[i].isEmpty())
            no[QStringLiteral("children")] = children[i];
        nodes.append(no);
    }

    QJsonArray skins;
    for (const SkinData& s : m_skins) {
        QJsonArray joints;
        for (int j : s.joints)
            joints.append(j);
        QJsonObject so{{QStringLiteral("joints"), joints}};
        if (!s.inverseBind.empty()) {
            std::vector<float> f;
            for (const QMatrix4x4& m : s.inverseBind) {
                const float* d = m.constData(); // column-major, as glTF
                f.insert(f.end(), d, d + 16);
            }
            so[QStringLiteral("inverseBindMatrices")] = addFloats(f, int(s.inverseBind.size()), "MAT4");
        }
        skins.append(so);
    }

    QJsonArray animations;
    for (const ClipData& c : m_clips) {
        QJsonArray samplers, channels;
        for (const Track& t : c.tracks) {
            const bool rot = t.path == QStringLiteral("rotation");
            const int input = addFloats(t.times, int(t.times.size()), "SCALAR");
            std::vector<float> f;
            for (const QVector4D& v : t.values) {
                f.insert(f.end(), {v.x(), v.y(), v.z()});
                if (rot)
                    f.push_back(v.w());
            }
            const int output = addFloats(f, int(t.values.size()), rot ? "VEC4" : "VEC3");
            samplers.append(QJsonObject{{QStringLiteral("input"), input},
                                        {QStringLiteral("output"), output},
                                        {QStringLiteral("interpolation"), t.interpolation}});
            channels.append(QJsonObject{
                {QStringLiteral("sampler"), int(samplers.size()) - 1},
                {QStringLiteral("target"), QJsonObject{{QStringLiteral("node"), t.node}, {QStringLiteral("path"), t.path}}}});
        }
        animations.append(QJsonObject{{QStringLiteral("name"), c.name},
                                      {QStringLiteral("samplers"), samplers},
                                      {QStringLiteral("channels"), channels}});
    }

    QJsonObject json{{QStringLiteral("asset"),
                      QJsonObject{{QStringLiteral("version"), QStringLiteral("2.0")},
                                  {QStringLiteral("generator"), QStringLiteral("CartoonForge Studio")}}},
                     {QStringLiteral("scene"), 0},
                     {QStringLiteral("scenes"), QJsonArray{QJsonObject{{QStringLiteral("nodes"), roots}}}},
                     {QStringLiteral("nodes"), nodes},
                     {QStringLiteral("meshes"), meshes},
                     {QStringLiteral("accessors"), accessors},
                     {QStringLiteral("bufferViews"), views}};
    if (!materials.isEmpty())
        json[QStringLiteral("materials")] = materials;
    if (!skins.isEmpty())
        json[QStringLiteral("skins")] = skins;
    if (!animations.isEmpty())
        json[QStringLiteral("animations")] = animations;
    bool unlit = false;
    for (const MaterialData& m : m_materials)
        unlit |= m.unlit;
    if (unlit)
        json[QStringLiteral("extensionsUsed")] = QJsonArray{QStringLiteral("KHR_materials_unlit")};
    align();
    json[QStringLiteral("buffers")] = QJsonArray{QJsonObject{{QStringLiteral("byteLength"), double(bin.size())}}};
    if (binOut)
        *binOut = bin;
    return json;
}

QByteArray ModelBuilder::glb() const
{
    QByteArray bin;
    const QJsonObject json = build(&bin);
    return writeGlb(json, bin);
}

// ---- Sample models --------------------------------------------------------

namespace {

QMatrix4x4 at(const QVector3D& t, const QQuaternion& r = {})
{
    QMatrix4x4 m;
    m.translate(t);
    m.rotate(r);
    return m;
}

ModelBuilder::Track rotationTrack(int node, const std::vector<float>& times, const std::vector<QQuaternion>& q)
{
    ModelBuilder::Track t;
    t.node = node;
    t.path = QStringLiteral("rotation");
    t.times = times;
    for (const QQuaternion& r : q)
        t.values.push_back(quatValue(r));
    return t;
}

ModelBuilder::Track moveTrack(int node, const std::vector<float>& times, const std::vector<QVector3D>& v,
                              const QString& path = QStringLiteral("translation"))
{
    ModelBuilder::Track t;
    t.node = node;
    t.path = path;
    t.times = times;
    for (const QVector3D& p : v)
        t.values.push_back(QVector4D(p, 0));
    return t;
}

QByteArray rocket()
{
    ModelBuilder b;
    const int white = b.addMaterial(QStringLiteral("Body"), QColor(0xF4, 0xF1, 0xEA));
    const int red = b.addMaterial(QStringLiteral("Red"), QColor(0xE4, 0x48, 0x3C));
    const int blue = b.addMaterial(QStringLiteral("Window"), QColor(0x5B, 0xC0, 0xEB));
    const int grey = b.addMaterial(QStringLiteral("Engine"), QColor(0x55, 0x5B, 0x6E));
    const int flame = b.addMaterial(QStringLiteral("Flame"), QColor(0xFF, 0xB3, 0x47), true);

    MeshData body = makeCylinder(0.35f, 1.2f, 32);
    MeshData reds;
    reds.append(makeCone(0.35f, 0.55f, 32), at({0, 0.875f, 0}));
    for (int i = 0; i < 3; ++i) {
        const QQuaternion r = axisAngle(0, 1, 0, 120.0f * i + 60.0f);
        reds.append(makeBox({0.06f, 0.45f, 0.35f}), at(r.rotatedVector({0, -0.4f, 0.45f}), r));
    }
    MeshData window = makeSphere(0.14f, 24, 12);
    MeshData engine = makeCylinder(0.22f, 0.16f, 24);
    MeshData fire = makeCone(0.16f, 0.4f, 16);

    const int root = b.addNode(QStringLiteral("Rocket"), -1, {0, 0.95f, 0});
    b.addNode(QStringLiteral("Body"), b.addMesh(QStringLiteral("Body"), body, white), {}, {}, root);
    b.addNode(QStringLiteral("Nose and fins"), b.addMesh(QStringLiteral("Nose and fins"), reds, red), {}, {}, root);
    b.addNode(QStringLiteral("Window"), b.addMesh(QStringLiteral("Window"), window, blue), {0, 0.2f, 0.29f}, {}, root);
    b.addNode(QStringLiteral("Engine"), b.addMesh(QStringLiteral("Engine"), engine, grey), {0, -0.68f, 0}, {}, root);
    const int fireNode = b.addNode(QStringLiteral("Flame"), b.addMesh(QStringLiteral("Flame"), fire, flame),
                                   {0, -0.86f, 0}, axisAngle(1, 0, 0, 180), root);
    b.setScale(fireNode, {0.6f, 0.6f, 0.6f});

    b.addClip(QStringLiteral("Hover"),
              {moveTrack(root, {0, 0.8f, 1.6f}, {{0, 0.95f, 0}, {0, 1.07f, 0}, {0, 0.95f, 0}}),
               rotationTrack(root, {0, 0.8f, 1.6f},
                             {axisAngle(0, 0, 1, -4), axisAngle(0, 0, 1, 4), axisAngle(0, 0, 1, -4)}),
               moveTrack(fireNode, {0, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f, 1.2f, 1.4f, 1.6f},
                         {{0.6f, 0.6f, 0.6f}, {0.7f, 0.9f, 0.7f}, {0.6f, 0.6f, 0.6f}, {0.7f, 0.9f, 0.7f},
                          {0.6f, 0.6f, 0.6f}, {0.7f, 0.9f, 0.7f}, {0.6f, 0.6f, 0.6f}, {0.7f, 0.9f, 0.7f},
                          {0.6f, 0.6f, 0.6f}},
                         QStringLiteral("scale"))});
    b.addClip(QStringLiteral("Spin"),
              {rotationTrack(root, {0, 0.5f, 1.0f, 1.5f, 2.0f},
                             {axisAngle(0, 1, 0, 0), axisAngle(0, 1, 0, 90), axisAngle(0, 1, 0, 180),
                              axisAngle(0, 1, 0, 270), axisAngle(0, 1, 0, 360)})});
    return b.glb();
}

QByteArray robot()
{
    ModelBuilder b;
    const int body = b.addMaterial(QStringLiteral("Body"), QColor(0x6C, 0x8E, 0xBF));
    const int light = b.addMaterial(QStringLiteral("Head"), QColor(0xD9, 0xDE, 0xE6));
    const int yellow = b.addMaterial(QStringLiteral("Yellow"), QColor(0xF2, 0xC1, 0x4E));
    const int dark = b.addMaterial(QStringLiteral("Dark"), QColor(0x4A, 0x55, 0x68));
    const int eyes = b.addMaterial(QStringLiteral("Eyes"), QColor(0x3F, 0xE0, 0xD0), true);
    const int red = b.addMaterial(QStringLiteral("Red"), QColor(0xE4, 0x48, 0x3C));

    const int root = b.addNode(QStringLiteral("Robot"));
    MeshData torso = makeBox({0.8f, 0.7f, 0.5f});
    b.addNode(QStringLiteral("Torso"), b.addMesh(QStringLiteral("Torso"), torso, body), {0, 1.05f, 0}, {}, root);
    MeshData panel = makeBox({0.4f, 0.22f, 0.04f});
    b.addNode(QStringLiteral("Panel"), b.addMesh(QStringLiteral("Panel"), panel, yellow), {0, 1.0f, 0.25f}, {}, root);

    const int head = b.addNode(QStringLiteral("Head"), -1, {0, 1.4f, 0}, {}, root);
    MeshData headBox;
    headBox.append(makeBox({0.6f, 0.45f, 0.5f}), at({0, 0.25f, 0}));
    b.addNode(QStringLiteral("Face"), b.addMesh(QStringLiteral("Face"), headBox, light), {}, {}, head);
    MeshData eyeBalls;
    eyeBalls.append(makeSphere(0.07f, 16, 8), at({-0.13f, 0.29f, 0.24f}));
    eyeBalls.append(makeSphere(0.07f, 16, 8), at({0.13f, 0.29f, 0.24f}));
    b.addNode(QStringLiteral("Eyes"), b.addMesh(QStringLiteral("Eyes"), eyeBalls, eyes), {}, {}, head);
    MeshData darkBits;
    darkBits.append(makeBox({0.22f, 0.04f, 0.04f}), at({0, 0.13f, 0.25f}));
    darkBits.append(makeCylinder(0.02f, 0.2f, 8), at({0, 0.57f, 0}));
    b.addNode(QStringLiteral("Mouth"), b.addMesh(QStringLiteral("Mouth and antenna"), darkBits, dark), {}, {}, head);
    b.addNode(QStringLiteral("Antenna"), b.addMesh(QStringLiteral("Antenna ball"), makeSphere(0.05f, 12, 6), red),
              {0, 0.69f, 0}, {}, head);

    MeshData arm;
    arm.append(makeCylinder(0.09f, 0.55f, 16), at({0, -0.28f, 0}));
    MeshData hand;
    hand.append(makeSphere(0.11f, 16, 8), at({0, -0.6f, 0}));
    const int armMesh = b.addMesh(QStringLiteral("Arm"), arm, dark);
    const int handMesh = b.addMesh(QStringLiteral("Hand"), hand, yellow);
    const int rightArm = b.addNode(QStringLiteral("Right arm"), armMesh, {-0.5f, 1.32f, 0}, {}, root);
    b.addNode(QStringLiteral("Right hand"), handMesh, {}, {}, rightArm);
    const int leftArm = b.addNode(QStringLiteral("Left arm"), armMesh, {0.5f, 1.32f, 0}, {}, root);
    b.addNode(QStringLiteral("Left hand"), handMesh, {}, {}, leftArm);

    MeshData leg;
    leg.append(makeBox({0.2f, 0.6f, 0.24f}), at({0, -0.3f, 0}));
    leg.append(makeBox({0.26f, 0.1f, 0.34f}), at({0, -0.62f, 0.04f}));
    const int legMesh = b.addMesh(QStringLiteral("Leg"), leg, dark);
    const int rightLeg = b.addNode(QStringLiteral("Right leg"), legMesh, {-0.2f, 0.69f, 0}, {}, root);
    const int leftLeg = b.addNode(QStringLiteral("Left leg"), legMesh, {0.2f, 0.69f, 0}, {}, root);

    auto x = [](float d) { return axisAngle(1, 0, 0, d); };
    b.addClip(QStringLiteral("Idle"),
              {rotationTrack(head, {0, 1.0f, 2.0f, 3.0f},
                             {axisAngle(0, 1, 0, 0), axisAngle(0, 1, 0, 12), axisAngle(0, 1, 0, -12),
                              axisAngle(0, 1, 0, 0)}),
               moveTrack(root, {0, 1.5f, 3.0f}, {{0, 0, 0}, {0, 0.025f, 0}, {0, 0, 0}})});
    const QQuaternion down = axisAngle(0, 0, 1, 0);
    b.addClip(QStringLiteral("Wave"),
              {rotationTrack(rightArm, {0, 0.4f, 0.7f, 1.0f, 1.3f, 1.6f, 2.0f},
                             {down, axisAngle(0, 0, 1, -150), axisAngle(0, 0, 1, -125), axisAngle(0, 0, 1, -150),
                              axisAngle(0, 0, 1, -125), axisAngle(0, 0, 1, -150), down}),
               rotationTrack(head, {0, 0.5f, 1.6f, 2.0f},
                             {axisAngle(0, 0, 1, 0), axisAngle(0, 0, 1, -8), axisAngle(0, 0, 1, -8),
                              axisAngle(0, 0, 1, 0)})});
    b.addClip(QStringLiteral("Walk"),
              {rotationTrack(rightLeg, {0, 0.5f, 1.0f}, {x(-25), x(25), x(-25)}),
               rotationTrack(leftLeg, {0, 0.5f, 1.0f}, {x(25), x(-25), x(25)}),
               rotationTrack(rightArm, {0, 0.5f, 1.0f}, {x(20), x(-20), x(20)}),
               rotationTrack(leftArm, {0, 0.5f, 1.0f}, {x(-20), x(20), x(-20)}),
               moveTrack(root, {0, 0.25f, 0.5f, 0.75f, 1.0f},
                         {{0, 0, 0}, {0, 0.04f, 0}, {0, 0, 0}, {0, 0.04f, 0}, {0, 0, 0}})});
    return b.glb();
}

} // namespace

QList<SampleModel> sampleModels()
{
    return {{QStringLiteral("robot"), QStringLiteral("Robot"), QStringLiteral("Robot.glb")},
            {QStringLiteral("rocket"), QStringLiteral("Toy rocket"), QStringLiteral("Toy rocket.glb")}};
}

QByteArray sampleModelGlb(const QString& id)
{
    if (id == QStringLiteral("robot"))
        return robot();
    if (id == QStringLiteral("rocket"))
        return rocket();
    return {};
}

} // namespace cf::model3d
