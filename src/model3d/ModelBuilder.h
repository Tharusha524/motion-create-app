#pragma once

#include "model3d/Model.h"

#include <QColor>
#include <QList>

namespace cf::model3d {

/// Triangles for ModelBuilder (one material).
struct MeshData {
    std::vector<QVector3D> positions;
    std::vector<QVector3D> normals;
    std::vector<QVector2D> uvs;
    std::vector<QVector4D> colors;
    std::vector<std::array<quint16, 4>> joints;
    std::vector<QVector4D> weights;
    std::vector<quint32> indices;

    /// Adds other (moved by transform) to this mesh.
    void append(const MeshData& other, const QMatrix4x4& transform = {});
};

// Simple solids with normals, centred on the origin.
MeshData makeBox(const QVector3D& size);
MeshData makeCylinder(float radius, float height, int segments = 24);
MeshData makeCone(float radius, float height, int segments = 24);
MeshData makeSphere(float radius, int segments = 24, int rings = 12);

/// Writes small glTF 2.0 models (.glb) from code: the sample models and
/// test models.
class ModelBuilder {
public:
    int addMaterial(const QString& name, const QColor& colour, bool unlit = false, bool doubleSided = false);
    int addMesh(const QString& name, const MeshData& mesh, int material = -1);
    /// parent = -1 makes a root of the scene.
    int addNode(const QString& name, int mesh = -1, const QVector3D& translation = {},
                const QQuaternion& rotation = {}, int parent = -1);
    void setScale(int node, const QVector3D& scale);
    /// Skin over joint nodes; inverse bind matrices default to identity.
    int addSkin(const std::vector<int>& joints, const std::vector<QMatrix4x4>& inverseBind = {});
    void setSkin(int node, int skin);

    struct Track {
        int node = -1;
        QString path; ///< "translation", "rotation" or "scale"
        std::vector<float> times;
        std::vector<QVector4D> values; ///< xyz, or quaternion as (x, y, z, w)
        QString interpolation = QStringLiteral("LINEAR");
    };
    void addClip(const QString& name, const QList<Track>& tracks);

    QByteArray glb() const;
    QJsonObject json() const { return build(nullptr); }

private:
    QJsonObject build(QByteArray* bin) const;

    struct NodeData {
        QString name;
        int mesh = -1, parent = -1, skin = -1;
        QVector3D t, s{1, 1, 1};
        QQuaternion r;
    };
    struct MaterialData {
        QString name;
        QColor colour;
        bool unlit = false, doubleSided = false;
    };
    struct MeshEntry {
        QString name;
        MeshData data;
        int material = -1;
    };
    struct SkinData {
        std::vector<int> joints;
        std::vector<QMatrix4x4> inverseBind;
    };
    struct ClipData {
        QString name;
        QList<Track> tracks;
    };
    QList<MaterialData> m_materials;
    QList<MeshEntry> m_meshes;
    QList<NodeData> m_nodes;
    QList<SkinData> m_skins;
    QList<ClipData> m_clips;
};

/// Quaternion as (x, y, z, w) for a Track value.
QVector4D quatValue(const QQuaternion& q);

/// Ready-made models that come with the app (made in code, so there is no
/// asset licence to check).
struct SampleModel {
    QString id;
    QString name;
    QString fileName; ///< Suggested .glb name
};
QList<SampleModel> sampleModels();
QByteArray sampleModelGlb(const QString& id); ///< Empty for an unknown id

} // namespace cf::model3d
