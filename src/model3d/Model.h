#pragma once

#include "core/util/Result.h"

#include <QByteArray>
#include <QImage>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QQuaternion>
#include <QString>
#include <QStringList>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

#include <array>
#include <vector>

/// The optional 3D module (Phase 8, TD-033): reads glTF 2.0 models (.glb,
/// or .gltf with its files) and draws them as flat cartoon pictures that sit
/// in a 2D scene like an image. Nothing here is loaded until a project uses
/// a 3D model. No third-party code: the file format is JSON plus binary
/// buffers, read with Qt.
namespace cf::model3d {

/// Limits for untrusted files (a model is imported from anywhere).
inline constexpr qint64 kMaxModelFileBytes = 256LL * 1024 * 1024;
inline constexpr qint64 kMaxTriangles = 2'000'000;
inline constexpr qint64 kMaxVertices = 4'000'000;
inline constexpr int kMaxNodes = 20'000;
inline constexpr int kMaxTextureEdge = 2048;

struct Material {
    QString name;
    QVector4D baseColor{1, 1, 1, 1}; ///< Linear RGBA factor
    int image = -1;                   ///< Index into Model::images, -1 = none
    int texCoord = 0;                 ///< Which UV set the texture uses (0 or 1)
    enum class Alpha { Opaque, Mask, Blend } alphaMode = Alpha::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    bool unlit = false; ///< KHR_materials_unlit: shown in its own colour
    QVector3D emissive{0, 0, 0};
};

/// Triangles with one material.
struct Primitive {
    std::vector<QVector3D> positions;
    std::vector<QVector3D> normals;   ///< Empty = flat shading from the triangles
    std::vector<QVector2D> uv0, uv1;  ///< Empty when absent
    std::vector<QVector4D> colors;    ///< Vertex colours (RGBA), empty when absent
    std::vector<std::array<quint16, 4>> joints; ///< Skinning, empty when absent
    std::vector<QVector4D> weights;
    std::vector<quint32> indices;     ///< Three per triangle, all < positions.size()
    int material = -1;                ///< -1 = default grey material
};

struct Mesh {
    QString name;
    std::vector<Primitive> primitives;
};

struct Node {
    QString name;
    int parent = -1;
    std::vector<int> children;
    int mesh = -1;
    int skin = -1;
    QVector3D translation;
    QQuaternion rotation;
    QVector3D scale{1, 1, 1};
    bool hasMatrix = false; ///< matrix is used instead of translation/rotation/scale
    QMatrix4x4 matrix;
};

struct Skin {
    std::vector<int> joints;               ///< Node indices
    std::vector<QMatrix4x4> inverseBind;   ///< One per joint
};

/// One animated value of a node over time.
struct Channel {
    int node = -1;
    enum class Path { Translation, Rotation, Scale } path = Path::Translation;
    enum class Interpolation { Linear, Step, CubicSpline } interpolation = Interpolation::Linear;
    std::vector<float> times;       ///< Seconds, ascending
    std::vector<QVector4D> values;  ///< xyz (or quaternion xyzw); cubic: in-tangent, value, out-tangent per key
};

/// A named motion stored in the model (e.g. "Walk", "Wave").
struct Clip {
    QString name;
    std::vector<Channel> channels;
    float duration = 0.0f; ///< Seconds
};

/// Axis-aligned box.
struct Bounds {
    QVector3D min{0, 0, 0};
    QVector3D max{0, 0, 0};
    bool valid = false;
    void add(const QVector3D& p);
};

/// How a model is framed in its picture so it keeps the same size while
/// it turns: a vertical cylinder around the model in its rest pose. Motions
/// that reach further out use the picture's margin (RenderOptions).
struct Framing {
    QVector3D center; ///< On the cylinder's axis, halfway up
    float radius = 1.0f;
    float halfHeight = 1.0f;
};

struct Model {
    std::vector<Mesh> meshes;
    std::vector<Node> nodes;
    std::vector<int> roots; ///< Nodes of the default scene
    std::vector<Material> materials;
    std::vector<QImage> images; ///< ARGB32, straight alpha (null if unreadable)
    std::vector<Skin> skins;
    std::vector<Clip> clips;
    Framing framing;
    qint64 triangleCount = 0;
    qint64 vertexCount = 0;
    QStringList warnings; ///< Parts that were skipped (shown to the user)

    /// Rough memory use, for caches.
    qint64 approxBytes() const;
    QStringList clipNames() const;
    int clipIndex(const QString& name) const; ///< -1 if there is no such motion
    /// Width / height of the model's picture when seen straight on.
    double aspectRatio() const;
};

/// Reads a .glb or .gltf file. A .gltf may refer to .bin and image files
/// next to it (or in folders below it).
Result<Model> loadModelFile(const QString& path);
/// Reads a model from memory (GLB or glTF JSON). baseDir is where files
/// named in a .gltf are looked up; empty = such files are refused.
Result<Model> loadModel(const QByteArray& data, const QString& baseDir = {});

/// A single self-contained .glb with the model's buffers and images inside
/// (the form a project keeps). A .glb is checked and returned as it is.
Result<QByteArray> packAsGlb(const QString& path);

bool isGlb(const QByteArray& data);

/// Writes a .glb file: the JSON part and one binary buffer.
QByteArray writeGlb(const QJsonObject& json, const QByteArray& bin);

/// Local → model matrix of every node: rest pose (clip -1) or a motion at
/// a time in seconds (the motion loops).
std::vector<QMatrix4x4> nodeMatrices(const Model& model, int clip = -1, double seconds = 0.0);

/// The time within a motion that loops: seconds wrapped to its length.
double loopedTime(const Model& model, int clip, double seconds);

/// Positions (and normals, if asked) of a primitive of a node in model
/// space for the given node matrices, with skinning applied.
void posePrimitive(const Model& model, const std::vector<QMatrix4x4>& matrices, int node, const Primitive& primitive,
                   std::vector<QVector3D>& positions, std::vector<QVector3D>* normals);

} // namespace cf::model3d
