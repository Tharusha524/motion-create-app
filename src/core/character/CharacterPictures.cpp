#include "core/character/CharacterPictures.h"

#include "core/character/CharacterRig.h"

#include <QLineF>
#include <QObject>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

namespace cf::character {

namespace {

const QColor kLine(40, 30, 30);
const QColor kMouthInside(110, 30, 40);
const QColor kTongue(225, 105, 110);

/// Usual height of a pose picture compared with the standing one, when the
/// face marks cannot tell.
double usualHeight(const QString& role)
{
    if (role == QLatin1String("sit"))
        return 0.74;
    if (role == QLatin1String("run") || role == QLatin1String("run2"))
        return 0.94;
    return 1.0;
}

QPointF onPicture(const QRectF& rect, const QPointF& fraction)
{
    return {rect.left() + fraction.x() * rect.width(), rect.top() + fraction.y() * rect.height()};
}

double eyePixels(const CharacterPicture& p, const QSize& size)
{
    const QPointF a(p.leftEye.x() * size.width(), p.leftEye.y() * size.height());
    const QPointF b(p.rightEye.x() * size.width(), p.rightEye.y() * size.height());
    return QLineF(a, b).length();
}

/// Skin colour of a picture with face marks: the middle value of the
/// pixels on both cheeks (below and a little outside each eye), so a
/// highlight or a line there does not change it much.
QColor skinColour(const QImage& image, const CharacterPicture& p)
{
    const QSizeF size = image.size();
    auto px = [&](const QPointF& f) { return QPointF(f.x() * size.width(), f.y() * size.height()); };
    const QPointF l = px(p.leftEye), r = px(p.rightEye), m = px(p.mouth);
    const QPointF mid = (l + r) / 2, down = m - mid, across = r - l;
    const double d = QLineF(l, r).length();
    const int radius = std::max(1, int(d * 0.08));
    std::vector<int> reds, greens, blues;
    for (const QPointF& cheek : {l + down * 0.55 - across * 0.12, r + down * 0.55 + across * 0.12}) {
        for (int y = int(cheek.y()) - radius; y <= int(cheek.y()) + radius; ++y) {
            for (int x = int(cheek.x()) - radius; x <= int(cheek.x()) + radius; ++x) {
                if (x < 0 || y < 0 || x >= image.width() || y >= image.height())
                    continue;
                const QRgb c = image.pixel(x, y);
                if (qAlpha(c) < 200)
                    continue;
                reds.push_back(qRed(c));
                greens.push_back(qGreen(c));
                blues.push_back(qBlue(c));
            }
        }
    }
    if (reds.empty())
        return QColor(0xE8, 0xB9, 0x8E);
    auto middle = [](std::vector<int>& v) {
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    };
    return QColor(middle(reds), middle(greens), middle(blues));
}

/// Face of a pose picture, in character units.
struct Face {
    QPointF leftEye, rightEye, mouth;
    double eyes = 0; ///< Distance between the eyes
    QPointF middle() const { return (leftEye + rightEye) / 2; }
};

Face faceOf(const CharacterPicture& p, const QRectF& rect)
{
    Face f;
    f.leftEye = onPicture(rect, p.leftEye);
    f.rightEye = onPicture(rect, p.rightEye);
    f.mouth = onPicture(rect, p.mouth);
    f.eyes = QLineF(f.leftEye, f.rightEye).length();
    return f;
}

/// The face area: from the brows to the chin, between the cheeks.
QRectF faceOval(const Face& f)
{
    const QPointF mid = f.middle();
    const double down = std::max(QLineF(mid, f.mouth).length(), f.eyes * 0.5);
    const double top = mid.y() - f.eyes * 0.5;
    const double bottom = f.mouth.y() + down * 0.62;
    const double halfWidth = f.eyes * 1.02;
    return QRectF(mid.x() - halfWidth, top, 2 * halfWidth, bottom - top);
}

/// Draws another face picture (same character, other expression) over the
/// face of the pose picture, lined up by the eyes and faded at the edge.
void paintFaceSwap(QPainter& p, const Face& face, const CharacterPicture& facePicture, const QImage& faceImage,
                   const QColor& skin)
{
    // Picture pixels → character units: eyes on eyes (move, turn, scale).
    const QPointF a(facePicture.leftEye.x() * faceImage.width(), facePicture.leftEye.y() * faceImage.height());
    const QPointF b(facePicture.rightEye.x() * faceImage.width(), facePicture.rightEye.y() * faceImage.height());
    const QLineF from(a, b), to(face.leftEye, face.rightEye);
    if (from.length() < 1 || to.length() < 0.01)
        return;
    QTransform t;
    t.translate(to.p1().x(), to.p1().y());
    t.rotate(from.angle() - to.angle()); // QLineF angles turn the other way
    t.scale(to.length() / from.length(), to.length() / from.length());
    t.translate(-from.p1().x(), -from.p1().y());

    const QRectF oval = faceOval(face);
    const QTransform world = p.worldTransform();
    const double zoom = std::clamp(std::hypot(world.m11(), world.m12()), 0.05, 8.0);
    const QSize size(std::max(1, int(std::ceil(oval.width() * zoom))), std::max(1, int(std::ceil(oval.height() * zoom))));
    if (size.width() > 4096 || size.height() > 4096)
        return;
    QImage layer(size, QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    {
        QPainter q(&layer);
        q.setRenderHint(QPainter::SmoothPixmapTransform, true);
        q.scale(zoom, zoom);
        q.translate(-oval.topLeft());
        q.setTransform(t, true);
        q.drawImage(QPointF(0, 0), faceImage);
        q.resetTransform();
        // The other picture's skin may be a little lighter or darker.
        if (skin.isValid()) {
            const QColor theirs = skinColour(faceImage, facePicture);
            const double kr = std::clamp(double(skin.redF()) / std::max(0.05, double(theirs.redF())), 0.8, 1.25);
            const double kg = std::clamp(double(skin.greenF()) / std::max(0.05, double(theirs.greenF())), 0.8, 1.25);
            const double kb = std::clamp(double(skin.blueF()) / std::max(0.05, double(theirs.blueF())), 0.8, 1.25);
            q.end();
            for (int y = 0; y < layer.height(); ++y) {
                auto* line = reinterpret_cast<QRgb*>(layer.scanLine(y));
                for (int x = 0; x < layer.width(); ++x) {
                    const QRgb c = line[x];
                    const int a = qAlpha(c);
                    line[x] = qRgba(std::min(a, int(qRed(c) * kr)), std::min(a, int(qGreen(c) * kg)),
                                    std::min(a, int(qBlue(c) * kb)), a);
                }
            }
            q.begin(&layer);
        }
        // Fade out toward the edge of the oval.
        q.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        // A circle squeezed to the oval: centre and radius in the unsqueezed space.
        QRadialGradient g(QPointF(size.width() / 2.0, size.width() / 2.0), size.width() / 2.0);
        g.setColorAt(0.0, QColor(0, 0, 0, 255));
        g.setColorAt(0.78, QColor(0, 0, 0, 255));
        g.setColorAt(1.0, QColor(0, 0, 0, 0));
        q.scale(1.0, double(size.height()) / size.width());
        q.fillRect(QRectF(0, 0, size.width(), size.width()), g);
    }
    p.drawImage(oval, layer);
}

/// Closing eyelids in the skin colour.
void paintBlink(QPainter& p, const Face& face, double blink, const QColor& skin)
{
    const double r = face.eyes * 0.2;
    for (const QPointF& eye : {face.leftEye, face.rightEye}) {
        const QRectF eyeBox(eye.x() - r * 1.25, eye.y() - r * 1.05, r * 2.5, r * 2.1);
        p.save();
        QPainterPath clip;
        clip.addEllipse(eyeBox);
        p.setClipPath(clip);
        p.setPen(Qt::NoPen);
        p.setBrush(skin);
        const double covered = eyeBox.height() * std::clamp(blink, 0.0, 1.0);
        p.drawRect(QRectF(eyeBox.left(), eyeBox.top(), eyeBox.width(), covered));
        p.restore();
        // The lid's edge: a line that becomes the closed eye.
        const double y = eyeBox.top() + covered;
        p.setPen(QPen(kLine, std::max(1.0, face.eyes * 0.035), Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        QPainterPath lid;
        const double half = r * 1.05 * std::sqrt(std::max(0.0, 1.0 - std::pow((y - eye.y()) / (r * 1.05), 2)));
        if (blink > 0.9) {
            // Closed: a curved line where the eye was.
            const double ly = eye.y() + r * 0.15;
            lid.moveTo(eye.x() - r * 1.05, ly - r * 0.1);
            lid.quadTo(eye.x(), ly + r * 0.45, eye.x() + r * 1.05, ly - r * 0.1);
            p.drawPath(lid);
        } else if (blink > 0.3 && half > 0.5) {
            lid.moveTo(eye.x() - half, y);
            lid.quadTo(eye.x(), y + r * 0.2, eye.x() + half, y);
            p.drawPath(lid);
        }
    }
}

/// An open mouth over the picture's own: the skin is painted over it, then
/// a mouth shape (TD-028 shapes) is drawn.
void paintTalk(QPainter& p, const Face& face, const QString& shape, double openness, const QColor& skin)
{
    const double d = face.eyes;
    const QPointF m = face.mouth;
    // Cover the drawn mouth.
    p.setPen(Qt::NoPen);
    QRadialGradient cover(m, d * 0.42);
    cover.setColorAt(0.0, skin);
    cover.setColorAt(0.75, skin);
    QColor edge = skin;
    edge.setAlpha(0);
    cover.setColorAt(1.0, edge);
    p.setBrush(cover);
    p.drawEllipse(m, d * 0.42, d * 0.26);

    double w = d * 0.42, h = d * 0.22 * std::clamp(openness, 0.2, 1.0);
    bool teeth = false, tongue = true, closed = false;
    if (shape == QLatin1String("a"))
        h = d * 0.3 * std::clamp(openness, 0.5, 1.0);
    else if (shape == QLatin1String("e")) {
        w = d * 0.46;
        h = d * 0.16;
        teeth = true;
        tongue = false;
    } else if (shape == QLatin1String("o")) {
        w = d * 0.24;
        h = d * 0.26;
    } else if (shape == QLatin1String("u")) {
        w = d * 0.16;
        h = d * 0.16;
        tongue = false;
    } else if (shape == QLatin1String("f")) {
        w = d * 0.36;
        h = d * 0.08;
        teeth = true;
        tongue = false;
    } else if (shape == QLatin1String("m")) {
        closed = true;
    }
    const double line = std::max(1.0, d * 0.035);
    if (closed) {
        p.setPen(QPen(kLine, line, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(m.x() - w * 0.45, m.y()), QPointF(m.x() + w * 0.45, m.y()));
        return;
    }
    const QRectF box(m.x() - w / 2, m.y() - h / 2, w, h);
    QPainterPath mouth;
    mouth.addEllipse(box);
    p.setPen(QPen(kLine, line));
    p.setBrush(kMouthInside);
    p.drawPath(mouth);
    p.save();
    p.setClipPath(mouth);
    p.setPen(Qt::NoPen);
    if (teeth) {
        p.setBrush(Qt::white);
        p.drawRect(QRectF(box.left(), box.top(), box.width(), box.height() * 0.4));
    }
    if (tongue && h > d * 0.12) {
        p.setBrush(kTongue);
        p.drawEllipse(QPointF(m.x(), box.bottom()), w * 0.32, h * 0.38);
    }
    p.restore();
}

/// One group of touching pixels, for findPictures.
struct Box {
    QRect rect;
    qint64 pixels = 0;
};

} // namespace

QList<PictureRole> pictureRoles()
{
    QList<PictureRole> roles{
        {QStringLiteral("stand"), QObject::tr("Standing (main picture)")},
        {QStringLiteral("walk"), QObject::tr("Walking")},
        {QStringLiteral("walk2"), QObject::tr("Walking, other step")},
        {QStringLiteral("run"), QObject::tr("Running")},
        {QStringLiteral("run2"), QObject::tr("Running, other step")},
        {QStringLiteral("sit"), QObject::tr("Sitting")},
        {QStringLiteral("wave"), QObject::tr("Waving / arm up")},
        {QStringLiteral("cheer"), QObject::tr("Both arms up")},
    };
    for (const Expression& e : builtInExpressions()) {
        if (e.id != QLatin1String("neutral"))
            roles << PictureRole{faceRole(e.id), QObject::tr("Face: %1").arg(e.name)};
    }
    return roles;
}

QString pictureRoleName(const QString& role)
{
    for (const PictureRole& r : pictureRoles()) {
        if (r.id == role)
            return r.name;
    }
    return role;
}

bool isFaceRole(const QString& role) { return role.startsWith(QLatin1String("face:")); }

QString faceRole(const QString& expressionId) { return QStringLiteral("face:") + expressionId; }

QString poseRoleFor(const Pose& pose, const QStringList& roles)
{
    auto has = [&](const char* r) { return roles.contains(QLatin1String(r)); };
    // Sitting: the body went down (the "sit" motion lowers it).
    if (pose.bodyOffset.y() >= 35 && has("sit"))
        return QStringLiteral("sit");
    // Arms up: waving, cheering, jumping.
    const bool leftUp = pose.leftShoulder >= 100, rightUp = pose.rightShoulder >= 100;
    if (leftUp && rightUp && has("cheer"))
        return QStringLiteral("cheer");
    if ((leftUp || rightUp) && has("wave"))
        return QStringLiteral("wave");
    if (leftUp && rightUp && has("wave"))
        return QStringLiteral("wave");
    // Walking and running: a leg is lifted. Running keeps the elbows bent.
    const double swing = std::max(std::abs(pose.leftHip), std::abs(pose.rightHip));
    if (swing >= 4) {
        const bool leftStep = pose.leftHip >= pose.rightHip;
        const bool running = pose.leftElbow <= -40 && pose.rightElbow <= -40;
        if (running && has("run"))
            return (!leftStep && has("run2")) ? QStringLiteral("run2") : QStringLiteral("run");
        if (has("walk"))
            return (!leftStep && has("walk2")) ? QStringLiteral("walk2") : QStringLiteral("walk");
    }
    if (has("stand"))
        return QStringLiteral("stand");
    return roles.value(0);
}

const CharacterPicture* findPicture(const Character& c, const QString& role)
{
    for (const CharacterPicture& p : c.pictures) {
        if (p.role == role)
            return &p;
    }
    return nullptr;
}

QStringList poseRoles(const Character& c)
{
    QStringList roles;
    for (const CharacterPicture& p : c.pictures) {
        if (!isFaceRole(p.role))
            roles << p.role;
    }
    return roles;
}

QRectF pictureRect(const Character& c, const CharacterPicture& picture, const ImageResolver& images)
{
    const QImage img = images ? images(picture.assetId) : QImage();
    const QSize size = img.isNull() ? QSize(300, 500) : img.size();
    const CharacterPicture* main = findPicture(c, kStandRole);
    if (!main) {
        for (const CharacterPicture& p : c.pictures) {
            if (!isFaceRole(p.role)) {
                main = &p;
                break;
            }
        }
    }
    double unitsPerPixel = 0;
    if (main && main != &picture && main->role != picture.role) {
        const QImage mainImg = images ? images(main->assetId) : QImage();
        const QSize mainSize = mainImg.isNull() ? QSize(300, 500) : mainImg.size();
        const double mainUnits = kStandardHeight * main->scale / mainSize.height();
        if (main->hasFace() && picture.hasFace() && eyePixels(picture, size) > 1)
            unitsPerPixel = eyePixels(*main, mainSize) * mainUnits / eyePixels(picture, size);
        else
            unitsPerPixel = kStandardHeight * main->scale * usualHeight(picture.role) / size.height();
        unitsPerPixel *= picture.scale;
    } else {
        unitsPerPixel = kStandardHeight * picture.scale / size.height();
    }
    const double w = size.width() * unitsPerPixel, h = size.height() * unitsPerPixel;
    return QRectF(picture.offsetX - w / 2, picture.offsetY - h, w, h);
}

QRectF picturesBounds(const Character& c, const ImageResolver& images)
{
    QRectF bounds;
    for (const CharacterPicture& p : c.pictures) {
        if (isFaceRole(p.role))
            continue;
        const QRectF r = pictureRect(c, p, images);
        const QImage img = (p.isRigged() && images) ? images(p.assetId) : QImage();
        bounds = bounds.united(img.isNull() ? r : riggedReach(p, img.size(), r));
    }
    if (bounds.isEmpty())
        bounds = QRectF(-120, -kStandardHeight, 240, kStandardHeight);
    return bounds.adjusted(-12, -12, 12, 16);
}

namespace {

/// The picture shown for a pose and its role.
QString roleShown(const Character& c, const Pose& pose)
{
    QString role = poseRoleFor(pose, poseRoles(c));
    // A rigged standing picture bends into every pose (TD-040); only a
    // sitting picture is still used for sitting.
    if (const CharacterPicture* stand = findPicture(c, kStandRole);
        stand && stand->isRigged() && role != QLatin1String("sit"))
        role = kStandRole;
    return role;
}

} // namespace

QPointF pictureHandPoint(const Character& c, const Pose& pose, bool right, const ImageResolver& images)
{
    const QString role = roleShown(c, pose);
    const CharacterPicture* picture = findPicture(c, role);
    if (!picture)
        return QPointF(right ? 60 : -60, -kStandardHeight * 0.45);
    const QImage img = images ? images(picture->assetId) : QImage();
    const QRectF rect = pictureRect(c, *picture, images);
    QPointF offset = pose.bodyOffset;
    if (role == QLatin1String("sit"))
        offset.setY(0);
    if (picture->isRigged() && !img.isNull()) {
        Pose bent = pose;
        if (role == QLatin1String("sit")) {
            bent.bodyOffset.setY(0);
            bent.leftHip = bent.leftKnee = bent.rightHip = bent.rightKnee = 0;
        }
        const double sx = rect.width() / img.width(), sy = rect.height() / img.height();
        const QList<QPointF> joints = jointPixels(*picture, img.size());
        const auto t = boneTransforms(joints, picture->facing, bent,
                                      QPointF(bent.bodyOffset.x() / sx, bent.bodyOffset.y() / sy));
        // From the side the near hand is the one that shows.
        const bool useRight = picture->facing != 0 ? true : right;
        const QPointF px = t[int(useRight ? Bone::RightForearm : Bone::LeftForearm)].map(
            joints.at(useRight ? kRightHand : kLeftHand));
        return QPointF(rect.left() + px.x() * sx, rect.top() + px.y() * sy);
    }
    return QPointF(right ? rect.right() - rect.width() * 0.08 : rect.left() + rect.width() * 0.08,
                   rect.top() + rect.height() * 0.55) +
           offset;
}

void paintPictures(QPainter& p, const Character& c, const Expression& expression, const Pose& pose,
                   const ImageResolver& images, bool groundShadow)
{
    const QString role = roleShown(c, pose);
    const CharacterPicture* picture = findPicture(c, role);
    if (!picture)
        return;
    const QImage img = images ? images(picture->assetId) : QImage();
    const QRectF rect = pictureRect(c, *picture, images);
    if (groundShadow) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 50));
        p.drawEllipse(QPointF(pose.bodyOffset.x() + picture->offsetX, 2), std::min(rect.width() * 0.4, 120.0), 9);
    }
    p.save();
    // The sitting picture already sits: the motion's lowering is not added.
    QPointF offset = pose.bodyOffset;
    if (role == QLatin1String("sit"))
        offset.setY(0);
    p.translate(offset);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (img.isNull()) {
        p.setPen(QPen(QColor(200, 80, 80), 3, Qt::DashLine));
        p.setBrush(QColor(200, 80, 80, 30));
        p.drawRect(rect);
        p.restore();
        return;
    }
    auto drawFace = [&] {
        if (!picture->hasFace())
            return;
        const Face face = faceOf(*picture, rect);
        if (face.eyes <= 0.5)
            return;
        // Another face picture for the expression.
        const QColor skin = skinColour(img, *picture);
        if (const CharacterPicture* fp = findPicture(c, faceRole(expression.id)); fp && fp->hasFace()) {
            const QImage faceImg = images(fp->assetId);
            if (!faceImg.isNull())
                paintFaceSwap(p, face, *fp, faceImg, skin);
        }
        const double openness = std::clamp(pose.mouthOpen, 0.0, 1.0);
        if (isMouthShape(pose.mouthShape) || openness > 0.1)
            paintTalk(p, face, pose.mouthShape, openness > 0.1 ? openness : 0.7, skin);
        if (pose.blink > 0.05)
            paintBlink(p, face, pose.blink, skin);
    };
    if (picture->isRigged()) {
        // The parts bend with the pose and take the body's move themselves.
        p.translate(-offset);
        Pose bent = pose;
        if (role == QLatin1String("sit")) {
            bent.bodyOffset.setY(0);
            bent.leftHip = bent.leftKnee = bent.rightHip = bent.rightKnee = 0;
        }
        paintRigged(p, img, *picture, rect, bent, drawFace);
    } else {
        p.drawImage(rect, img);
        drawFace();
    }
    p.restore();
}

// --- Getting pictures ready -----------------------------------------------------

QImage eraseArea(const QImage& image, const QPoint& at, int tolerance)
{
    if (image.isNull() || !image.rect().contains(at))
        return image;
    QImage out = image.convertToFormat(QImage::Format_ARGB32);
    const QRgb seed = out.pixel(at);
    if (qAlpha(seed) < 16)
        return image;
    const int w = out.width(), h = out.height();
    auto close = [&](QRgb c) {
        return qAlpha(c) >= 16 && std::abs(qRed(c) - qRed(seed)) + std::abs(qGreen(c) - qGreen(seed)) +
                                          std::abs(qBlue(c) - qBlue(seed)) <=
                                      tolerance;
    };
    std::vector<char> seen(size_t(w) * h, 0);
    std::vector<QPoint> todo{at};
    seen[size_t(at.y()) * w + at.x()] = 1;
    std::vector<QPoint> area;
    while (!todo.empty()) {
        const QPoint p = todo.back();
        todo.pop_back();
        area.push_back(p);
        for (const QPoint d : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
            const QPoint n = p + d;
            if (n.x() < 0 || n.y() < 0 || n.x() >= w || n.y() >= h || seen[size_t(n.y()) * w + n.x()])
                continue;
            seen[size_t(n.y()) * w + n.x()] = 1;
            if (close(out.pixel(n)))
                todo.push_back(n);
        }
    }
    for (const QPoint& p : area)
        out.setPixel(p, qRgba(qRed(seed), qGreen(seed), qBlue(seed), 0));
    // Soften the new edge: pixels next to the cleared area that are close
    // to its colour become partly see-through.
    for (const QPoint& p : area) {
        for (const QPoint d : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
            const QPoint n = p + d;
            if (n.x() < 0 || n.y() < 0 || n.x() >= w || n.y() >= h)
                continue;
            const QRgb c = out.pixel(n);
            if (qAlpha(c) < 255)
                continue;
            const int diff = std::abs(qRed(c) - qRed(seed)) + std::abs(qGreen(c) - qGreen(seed)) +
                             std::abs(qBlue(c) - qBlue(seed));
            if (diff < tolerance * 3)
                out.setPixel(n, qRgba(qRed(c), qGreen(c), qBlue(c), std::clamp(diff * 255 / (tolerance * 3), 60, 255)));
        }
    }
    return out;
}

QImage removeBackground(const QImage& image, int tolerance)
{
    if (image.isNull())
        return image;
    QImage out = image.convertToFormat(QImage::Format_ARGB32);
    const int w = out.width(), h = out.height();
    // Already cut out: most of the edge is transparent.
    int clear = 0, edge = 0;
    for (int x = 0; x < w; ++x) {
        clear += qAlpha(out.pixel(x, 0)) < 128 ? 1 : 0;
        clear += qAlpha(out.pixel(x, h - 1)) < 128 ? 1 : 0;
        edge += 2;
    }
    if (clear * 2 > edge)
        return out;

    // Background colour: the middle value of the edge pixels.
    std::vector<int> rs, gs, bs;
    auto addEdge = [&](int x, int y) {
        const QRgb px = out.pixel(x, y);
        rs.push_back(qRed(px));
        gs.push_back(qGreen(px));
        bs.push_back(qBlue(px));
    };
    for (int x = 0; x < w; ++x) {
        addEdge(x, 0);
        addEdge(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        addEdge(0, y);
        addEdge(w - 1, y);
    }
    auto middle = [](std::vector<int>& v) {
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
    };
    const int br = middle(rs), bg = middle(gs), bb = middle(bs);
    auto distance = [&](QRgb px) {
        return std::max({std::abs(qRed(px) - br), std::abs(qGreen(px) - bg), std::abs(qBlue(px) - bb)});
    };

    // Follow the background inward from every edge pixel.
    std::vector<quint8> removed(size_t(w) * h, 0);
    std::vector<int> stack;
    stack.reserve(size_t(w + h) * 4);
    auto push = [&](int x, int y) {
        const size_t i = size_t(y) * w + x;
        if (removed[i] || distance(out.pixel(x, y)) > tolerance)
            return;
        removed[i] = 1;
        stack.push_back(int(i));
    };
    for (int x = 0; x < w; ++x) {
        push(x, 0);
        push(x, h - 1);
    }
    for (int y = 0; y < h; ++y) {
        push(0, y);
        push(w - 1, y);
    }
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const int x = i % w, y = i / w;
        if (x > 0)
            push(x - 1, y);
        if (x + 1 < w)
            push(x + 1, y);
        if (y > 0)
            push(x, y - 1);
        if (y + 1 < h)
            push(x, y + 1);
    }
    for (int y = 0; y < h; ++y) {
        auto* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            if (removed[i]) {
                line[x] = qRgba(0, 0, 0, 0);
                continue;
            }
            // Soft edge: kept pixels next to the background that are close
            // to its colour become partly see-through.
            const bool touches = (x > 0 && removed[i - 1]) || (x + 1 < w && removed[i + 1]) ||
                                 (y > 0 && removed[i - w]) || (y + 1 < h && removed[i + w]);
            if (touches) {
                const int d = distance(line[x]);
                if (d < tolerance * 3) {
                    const int a = std::clamp(255 * (d - tolerance) / std::max(1, tolerance * 2), 60, 255);
                    line[x] = qRgba(qRed(line[x]), qGreen(line[x]), qBlue(line[x]), a);
                }
            }
        }
    }
    return out;
}

QImage cropToContent(const QImage& image, int margin)
{
    if (image.isNull())
        return image;
    const QImage img = image.convertToFormat(QImage::Format_ARGB32);
    int left = img.width(), top = img.height(), right = -1, bottom = -1;
    for (int y = 0; y < img.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(line[x]) > 16) {
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
            }
        }
    }
    if (right < 0)
        return img;
    const QRect r = QRect(QPoint(left, top), QPoint(right, bottom)).adjusted(-margin, -margin, margin, margin)
                        .intersected(img.rect());
    return img.copy(r);
}

QList<QRect> findPictures(const QImage& cutOut)
{
    QList<QRect> out;
    if (cutOut.isNull())
        return out;
    const QImage img = cutOut.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width(), h = img.height();
    std::vector<quint8> seen(size_t(w) * h, 0);
    auto solid = [&](int x, int y) { return qAlpha(img.pixel(x, y)) > 16; };
    QList<Box> boxes;
    std::vector<int> stack;
    for (int y0 = 0; y0 < h; ++y0) {
        for (int x0 = 0; x0 < w; ++x0) {
            const size_t start = size_t(y0) * w + x0;
            if (seen[start] || !solid(x0, y0))
                continue;
            Box b;
            int left = x0, right = x0, top = y0, bottom = y0;
            seen[start] = 1;
            stack.push_back(int(start));
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                const int x = i % w, y = i / w;
                ++b.pixels;
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = x + dx, ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h)
                            continue;
                        const size_t j = size_t(ny) * w + nx;
                        if (!seen[j] && solid(nx, ny)) {
                            seen[j] = 1;
                            stack.push_back(int(j));
                        }
                    }
                }
            }
            b.rect = QRect(QPoint(left, top), QPoint(right, bottom));
            boxes << b;
        }
    }
    if (boxes.isEmpty())
        return out;

    // Small parts inside a bigger part's box (tears, buttons, a detached
    // strand of hair) join it; specks go.
    std::sort(boxes.begin(), boxes.end(), [](const Box& a, const Box& b) { return a.pixels > b.pixels; });
    const qint64 biggest = boxes.first().pixels;
    QList<Box> kept;
    for (const Box& b : boxes) {
        bool joined = false;
        for (Box& k : kept) {
            const QRect both = k.rect.intersected(b.rect);
            const qint64 overlap = qint64(both.width()) * both.height();
            if (!both.isEmpty() && overlap * 2 >= qint64(b.rect.width()) * b.rect.height()) {
                k.rect = k.rect.united(b.rect);
                k.pixels += b.pixels;
                joined = true;
                break;
            }
        }
        if (!joined && b.pixels * 200 >= biggest)
            kept << b;
    }
    // Labels and section titles are wide and short; lines are thin.
    const int minSide = std::max(16, std::min(w, h) / 40);
    for (const Box& b : kept) {
        const QRect& r = b.rect;
        if (r.width() < minSide || r.height() < minSide)
            continue;
        if (r.width() > r.height() * 2.2 && r.height() < h / 12)
            continue;
        out << r;
    }
    // Reading order: rows (by the middle of the box), then left to right.
    std::sort(out.begin(), out.end(), [](const QRect& a, const QRect& b) {
        const int rowGap = std::min(a.height(), b.height()) / 2;
        if (std::abs(a.center().y() - b.center().y()) > rowGap)
            return a.center().y() < b.center().y();
        return a.left() < b.left();
    });
    return out;
}

QImage brushStroke(const QImage& image, const QList<QPointF>& points, double radius, BrushMode mode,
                   const QColor& colour)
{
    if (image.isNull() || points.isEmpty() || !(radius > 0.0))
        return image;
    QImage out = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QRect area = [&] {
        // (Zero-size rectangles do not join, so take the edges by hand.)
        double l = points.first().x(), t = points.first().y(), r = l, bt = t;
        for (const QPointF& pt : points) {
            l = std::min(l, pt.x());
            r = std::max(r, pt.x());
            t = std::min(t, pt.y());
            bt = std::max(bt, pt.y());
        }
        const QRectF b(QPointF(l, t), QPointF(r, bt));
        return b.adjusted(-radius - 2, -radius - 2, radius + 2, radius + 2).toAlignedRect() & out.rect();
    }();
    if (area.isEmpty())
        return image;

    // How much the brush covers each pixel of the area, 0 … 255.
    QImage cover(area.size(), QImage::Format_Grayscale8);
    cover.fill(0);
    {
        QPainter p(&cover);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(-area.topLeft());
        QPainterPath path(points.first());
        for (int i = 1; i < points.size(); ++i)
            path.lineTo(points.at(i));
        if (points.size() == 1) {
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawEllipse(points.first(), radius, radius);
        } else {
            p.strokePath(path, QPen(Qt::white, radius * 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        }
    }
    const int w = area.width(), h = area.height();
    auto coverAt = [&](int x, int y) { return int(cover.constScanLine(y)[x]); };
    auto pixel = [&](int x, int y) -> QRgb& {
        return reinterpret_cast<QRgb*>(out.scanLine(area.top() + y))[area.left() + x];
    };

    if (mode == BrushMode::Mend) {
        // Onion peeling: pixels under the brush are unknown; each round,
        // those beside known pixels take the average of their known
        // neighbours, until all are filled.
        std::vector<QRgb> filled(size_t(w) * h);
        std::vector<char> known(size_t(w) * h);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                known[size_t(y) * w + x] = coverAt(x, y) < 128;
                filled[size_t(y) * w + x] = pixel(x, y);
            }
        }
        // Outside the area counts as known (its pixels are the picture's).
        auto knownAt = [&](int x, int y, QRgb& c) {
            if (x < 0 || y < 0 || x >= w || y >= h) {
                const int ix = area.left() + x, iy = area.top() + y;
                if (ix < 0 || iy < 0 || ix >= out.width() || iy >= out.height())
                    return false;
                c = reinterpret_cast<const QRgb*>(out.constScanLine(iy))[ix];
                return true;
            }
            if (!known[size_t(y) * w + x])
                return false;
            c = filled[size_t(y) * w + x];
            return true;
        };
        bool any = true;
        while (any) {
            any = false;
            std::vector<std::pair<int, QRgb>> next;
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    if (known[size_t(y) * w + x])
                        continue;
                    int r = 0, g = 0, b = 0, a = 0, n = 0;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            QRgb c;
                            if ((dx || dy) && knownAt(x + dx, y + dy, c)) {
                                r += qRed(c);
                                g += qGreen(c);
                                b += qBlue(c);
                                a += qAlpha(c);
                                ++n;
                            }
                        }
                    }
                    if (n)
                        next.emplace_back(y * w + x, qRgba(r / n, g / n, b / n, a / n));
                }
            }
            for (const auto& [i, c] : next) {
                known[size_t(i)] = 1;
                filled[size_t(i)] = c;
                any = true;
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int k = coverAt(x, y);
                if (!k)
                    continue;
                const QRgb was = pixel(x, y), now = filled[size_t(y) * w + x];
                auto mix = [k](int a, int b) { return (a * (255 - k) + b * k) / 255; };
                pixel(x, y) = qRgba(mix(qRed(was), qRed(now)), mix(qGreen(was), qGreen(now)),
                                    mix(qBlue(was), qBlue(now)), mix(qAlpha(was), qAlpha(now)));
            }
        }
        return out.convertToFormat(image.format());
    }

    const QRgb paint = qPremultiply(colour.rgba());
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int k = coverAt(x, y);
            if (!k)
                continue;
            QRgb& px = pixel(x, y);
            if (mode == BrushMode::Erase) {
                const int keep = 255 - k;
                px = qRgba(qRed(px) * keep / 255, qGreen(px) * keep / 255, qBlue(px) * keep / 255,
                           qAlpha(px) * keep / 255);
            } else {
                auto mix = [k](int a, int b) { return (a * (255 - k) + b * k) / 255; };
                px = qRgba(mix(qRed(px), qRed(paint)), mix(qGreen(px), qGreen(paint)), mix(qBlue(px), qBlue(paint)),
                           mix(qAlpha(px), qAlpha(paint)));
            }
        }
    }
    return out.convertToFormat(image.format());
}

} // namespace cf::character
