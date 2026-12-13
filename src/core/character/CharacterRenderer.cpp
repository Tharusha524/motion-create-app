#include "core/character/CharacterRenderer.h"

#include "core/character/CharacterPictures.h"

#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace cf::character {

namespace {

const QColor kOutline(42, 36, 52);
const QColor kMouthInside(118, 34, 46);
const QColor kTongue(236, 110, 120);
const QColor kTearColor(110, 182, 255);
constexpr double kLine = 3.0;
constexpr double kArmThick = 17.0;
constexpr double kLegThick = 24.0;
constexpr double kUpperArm = 50.0;
constexpr double kForearm = 46.0;
constexpr int kLeft = -1; // as seen on screen
constexpr int kRight = 1;

/// Positions of the main body landmarks for a design (default pose).
struct Layout {
    double legLength = 0;
    double ankleY = -12;
    double hipY = 0;
    double waistY = 0;
    double shoulderY = 0;
    double bodyW = 0;
    double hipW = 0;
    double headW = 0;
    double headH = 0;
    double headCY = 0;
    double k = 1; ///< Face feature scale (head width / 130)

    QPointF neckPivot() const { return {0, shoulderY - 4}; }
    double headTop() const { return headCY - headH / 2; }
    double eyeY() const { return headCY + headH * 0.03; }
    double eyeDX() const { return headW * 0.19; }
    double noseY() const { return headCY + headH * 0.17; }
    double mouthY() const { return headCY + headH * 0.31; }
};

Layout layoutFor(const CharacterDesign& d)
{
    Layout L;
    switch (d.legs) {
    case LegLength::Short: L.legLength = 70; break;
    case LegLength::Regular: L.legLength = 94; break;
    case LegLength::Long: L.legLength = 120; break;
    }
    switch (d.body) {
    case BodyShape::Slim: L.bodyW = 66; L.hipW = 60; break;
    case BodyShape::Regular: L.bodyW = 82; L.hipW = 76; break;
    case BodyShape::Broad: L.bodyW = 104; L.hipW = 86; break;
    case BodyShape::Round: L.bodyW = 90; L.hipW = 100; break;
    }
    switch (d.head) {
    case HeadShape::Round: L.headW = 132; L.headH = 126; break;
    case HeadShape::Oval: L.headW = 116; L.headH = 140; break;
    case HeadShape::Square: L.headW = 128; L.headH = 124; break;
    case HeadShape::Pear: L.headW = 126; L.headH = 134; break;
    case HeadShape::Long: L.headW = 108; L.headH = 150; break;
    }
    L.hipY = L.ankleY - L.legLength;
    L.waistY = L.hipY - 20;
    L.shoulderY = L.hipY - 104;
    L.headCY = L.shoulderY - 12 - L.headH / 2 + 6;
    L.k = L.headW / 130.0;
    return L;
}

QPen roundPen(const QColor& color, double width)
{
    return QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
}

void fillShape(QPainter& p, const QPainterPath& path, const QColor& fill, double line = kLine)
{
    p.setPen(line > 0 ? roundPen(kOutline, line) : QPen(Qt::NoPen));
    p.setBrush(fill);
    p.drawPath(path);
}

void strokePath(QPainter& p, const QPainterPath& path, double width, const QColor& color = kOutline)
{
    p.setBrush(Qt::NoBrush);
    p.setPen(roundPen(color, width));
    p.drawPath(path);
}

/// Thick limb drawn as a stroke: first the outline, then the fill.
void strokeLimbOutline(QPainter& p, const QPainterPath& path, double width)
{
    strokePath(p, path, width + 2 * kLine, kOutline);
}

void strokeLimbFill(QPainter& p, const QPainterPath& path, double width, const QColor& color)
{
    strokePath(p, path, width, color);
}

QPointF limbDir(double angleDeg, int side)
{
    const double a = qDegreesToRadians(angleDeg);
    return {side * std::sin(a), std::cos(a)};
}

QPointF lerp(const QPointF& a, const QPointF& b, double t) { return a + (b - a) * t; }

struct Limb {
    QPointF root;
    QPointF joint;
    QPointF end;
    QPointF dir; ///< Direction of the lower segment (unit)
};

Limb makeLimb(QPointF root, double upper, double lower, double angle1, double angle2, int side)
{
    Limb l;
    l.root = root;
    l.joint = root + limbDir(angle1, side) * upper;
    l.dir = limbDir(angle1 + angle2, side);
    l.end = l.joint + l.dir * lower;
    return l;
}

QPainterPath limbPath(const Limb& l, double toFraction = 1.0)
{
    QPainterPath path(l.root);
    if (toFraction <= 0.5) {
        path.lineTo(lerp(l.root, l.joint, toFraction * 2));
    } else {
        path.lineTo(l.joint);
        path.lineTo(lerp(l.joint, l.end, (toFraction - 0.5) * 2));
    }
    return path;
}

Limb armFor(const Layout& L, const Pose& pose, int side)
{
    const QPointF shoulder(side * (L.bodyW / 2 - 8), L.shoulderY + 14);
    const double shoulderAngle = 10 + (side == kLeft ? pose.leftShoulder : pose.rightShoulder);
    const double elbowAngle = 4 + (side == kLeft ? pose.leftElbow : pose.rightElbow);
    return makeLimb(shoulder, kUpperArm, kForearm, shoulderAngle, elbowAngle, side);
}

Limb legFor(const Layout& L, const Pose& pose, int side)
{
    const QPointF hip(side * L.hipW * 0.26, L.hipY);
    const double hipAngle = 2 + (side == kLeft ? pose.leftHip : pose.rightHip);
    const double kneeAngle = -2 + (side == kLeft ? pose.leftKnee : pose.rightKnee);
    return makeLimb(hip, L.legLength / 2, L.legLength / 2, hipAngle, kneeAngle, side);
}

// --- Body -------------------------------------------------------------------

QPainterPath torsoPath(const Layout& L, const CharacterDesign& d, double bottomY)
{
    const double sw = L.bodyW / 2;
    const double hw = L.hipW / 2;
    const double top = L.shoulderY;
    const double r = 18;
    const bool round = d.body == BodyShape::Round;
    const double mid = top + (bottomY - top) * 0.5;

    QPainterPath p;
    p.moveTo(-sw + r, top);
    p.lineTo(sw - r, top);
    p.quadTo(sw, top, sw, top + r);
    if (round)
        p.cubicTo(sw + 16, mid - 10, hw + 8, bottomY - 18, hw, bottomY);
    else
        p.lineTo(hw, bottomY);
    p.lineTo(-hw, bottomY);
    if (round)
        p.cubicTo(-hw - 8, bottomY - 18, -sw - 16, mid - 10, -sw, top + r);
    else
        p.lineTo(-sw, top + r);
    p.quadTo(-sw, top, -sw + r, top);
    p.closeSubpath();
    return p;
}

QPainterPath flaredSkirt(const Layout& L, double topW, double hemY, double hemW)
{
    QPainterPath p;
    p.moveTo(-topW / 2, L.waistY);
    p.lineTo(topW / 2, L.waistY);
    p.lineTo(hemW / 2, hemY);
    p.quadTo(0, hemY + 10, -hemW / 2, hemY);
    p.closeSubpath();
    return p;
}

void drawLegsAndBottom(QPainter& p, const Layout& L, const CharacterDesign& d, const Pose& pose)
{
    const Limb legs[2] = {legFor(L, pose, kLeft), legFor(L, pose, kRight)};

    // Bare legs (everything except trousers shows skin somewhere).
    if (d.bottom != BottomStyle::Pants) {
        for (const Limb& l : legs)
            strokeLimbOutline(p, limbPath(l), kLegThick);
        for (const Limb& l : legs)
            strokeLimbFill(p, limbPath(l), kLegThick, d.skin);
    }

    QPainterPath pelvis;
    pelvis.addRoundedRect(QRectF(-L.hipW / 2, L.waistY, L.hipW, L.hipY - L.waistY + 16), 12, 12);

    switch (d.bottom) {
    case BottomStyle::Pants:
    case BottomStyle::Shorts: {
        const double fraction = d.bottom == BottomStyle::Pants ? 1.0 : 0.36;
        const double width = kLegThick + 6;
        for (const Limb& l : legs)
            strokeLimbOutline(p, limbPath(l, fraction), width);
        fillShape(p, pelvis, d.bottomColor);
        for (const Limb& l : legs)
            strokeLimbFill(p, limbPath(l, fraction), width, d.bottomColor);
        break;
    }
    case BottomStyle::Skirt:
        break; // drawn over the top, see drawSkirt()
    }
}

void drawSkirt(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    if (d.bottom != BottomStyle::Skirt)
        return;
    const QPainterPath skirt = flaredSkirt(L, L.hipW + 6, L.hipY + L.legLength * 0.36, L.hipW + 40);
    fillShape(p, skirt, d.bottomColor);
    // Pleats
    for (double x : {-0.22, 0.0, 0.22}) {
        QPainterPath pleat;
        pleat.moveTo(x * L.hipW * 0.7, L.waistY + 12);
        pleat.lineTo(x * (L.hipW + 30), L.hipY + L.legLength * 0.36 - 2);
        strokePath(p, pleat, 1.6, d.bottomColor.darker(140));
    }
}

void drawShoes(QPainter& p, const Layout& L, const CharacterDesign& d, const Pose& pose)
{
    for (int side : {kLeft, kRight}) {
        const QPointF ankle = legFor(L, pose, side).end;
        const QPointF c(ankle.x() + side * 7, ankle.y() + 6);
        QPainterPath foot;
        foot.addRoundedRect(QRectF(c.x() - 20, c.y() - 10, 40, 20), 10, 10);

        switch (d.shoes) {
        case ShoeStyle::Barefoot:
            fillShape(p, foot, d.skin);
            break;
        case ShoeStyle::Sneakers: {
            fillShape(p, foot, d.shoeColor);
            p.save();
            p.setClipPath(foot);
            p.fillRect(QRectF(c.x() - 22, c.y() + 4, 44, 8), QColor(250, 250, 250));
            p.restore();
            strokePath(p, foot, kLine);
            QPainterPath lace;
            lace.moveTo(c.x() - 6, c.y() - 5);
            lace.lineTo(c.x() + 6, c.y() - 5);
            strokePath(p, lace, 2.0, QColor(250, 250, 250));
            break;
        }
        case ShoeStyle::Boots: {
            QPainterPath shaft;
            shaft.addRoundedRect(QRectF(ankle.x() - 15, ankle.y() - 26, 30, 32), 6, 6);
            fillShape(p, shaft.united(foot), d.shoeColor);
            QPainterPath cuff;
            cuff.moveTo(ankle.x() - 14, ankle.y() - 20);
            cuff.lineTo(ankle.x() + 14, ankle.y() - 20);
            strokePath(p, cuff, 2.0, d.shoeColor.darker(150));
            break;
        }
        case ShoeStyle::Sandals: {
            fillShape(p, foot, d.skin);
            QPainterPath sole;
            sole.addRoundedRect(QRectF(c.x() - 21, c.y() + 5, 42, 7), 3.5, 3.5);
            fillShape(p, sole, d.shoeColor.darker(130), 2.0);
            for (double dx : {-7.0, 6.0}) {
                QPainterPath strap;
                strap.moveTo(c.x() + dx - 5, c.y() + 6);
                strap.lineTo(c.x() + dx + 3, c.y() - 9);
                strokePath(p, strap, 4.0, d.shoeColor);
            }
            break;
        }
        }
    }
}

void drawNeck(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    QPainterPath neck;
    neck.addRoundedRect(QRectF(-13, L.shoulderY - 20, 26, 30), 6, 6);
    fillShape(p, neck, d.skin);
}

void drawTop(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    const double top = L.shoulderY;
    const QPainterPath torso = torsoPath(L, d, L.hipY - 6);

    if (d.top == TopStyle::Dress) {
        const QPainterPath dressSkirt = flaredSkirt(L, L.hipW + 4, L.hipY + L.legLength * 0.48, L.hipW + 58);
        fillShape(p, dressSkirt, d.topColor);
    }

    if (d.top == TopStyle::Tank) {
        fillShape(p, torso, d.skin);
        QPainterPath below;
        below.addRect(QRectF(-200, top + 22, 400, 400));
        QPainterPath tank = torso.intersected(below);
        for (int side : {kLeft, kRight}) {
            QPainterPath strap;
            strap.addRoundedRect(QRectF(side * L.bodyW * 0.24 - 7, top - 1, 14, 30), 4, 4);
            tank = tank.united(strap);
        }
        QPainterPath scoop;
        scoop.addEllipse(QPointF(0, top + 22), L.bodyW * 0.22, 16);
        tank = tank.subtracted(scoop);
        fillShape(p, tank.simplified(), d.topColor);
        return;
    }

    fillShape(p, torso, d.topColor);

    if (d.top == TopStyle::Jacket) {
        const QColor inner = d.topColor.lightness() > 200 ? QColor(70, 74, 86) : QColor(246, 246, 246);
        QPolygonF shirt;
        shirt << QPointF(-16, top) << QPointF(16, top) << QPointF(12, L.hipY - 6) << QPointF(-12, L.hipY - 6);
        QPainterPath shirtPath;
        shirtPath.addPolygon(shirt);
        shirtPath.closeSubpath();
        fillShape(p, shirtPath, inner, 2.0);
        QPainterPath v;
        v.moveTo(-14, top);
        v.lineTo(0, top + 18);
        v.lineTo(14, top);
        v.closeSubpath();
        fillShape(p, v, d.skin, 2.0);
        for (int side : {kLeft, kRight}) {
            QPainterPath lapel;
            lapel.moveTo(side * 16, top);
            lapel.lineTo(side * 4, top + 44);
            lapel.lineTo(side * 12, L.hipY - 6);
            strokePath(p, lapel, 2.5);
        }
        for (double y : {top + 58, top + 80}) {
            QPainterPath button;
            button.addEllipse(QPointF(-17, y), 3, 3);
            fillShape(p, button, d.topColor.darker(160), 1.5);
        }
        return;
    }

    // Round collar
    QPainterPath collar;
    collar.moveTo(-15, top);
    collar.quadTo(0, top + 22, 15, top);
    collar.closeSubpath();
    fillShape(p, collar, d.skin, 2.5);
}

void drawNecklace(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    if (!d.has(Accessory::Necklace))
        return;
    QPainterPath chain;
    chain.moveTo(-17, L.shoulderY + 1);
    chain.quadTo(0, L.shoulderY + 30, 17, L.shoulderY + 1);
    strokePath(p, chain, 2.5, d.accessoryColor.darker(120));
    QPainterPath pendant;
    pendant.addEllipse(QPointF(0, L.shoulderY + 17), 5.5, 5.5);
    fillShape(p, pendant, d.accessoryColor, 2.0);
}

void drawHand(QPainter& p, const Limb& arm, int side, const CharacterDesign& d)
{
    const QPointF dir = arm.dir;
    const QPointF perp(-dir.y(), dir.x());
    const QPointF palm = arm.end + dir * 5;

    if (d.hands == HandStyle::Cartoon) {
        for (double offset : {-7.0, 0.0, 7.0}) {
            QPainterPath finger;
            finger.addEllipse(palm + dir * 10 + perp * offset, 5, 5);
            fillShape(p, finger, d.skin, 2.2);
        }
        QPainterPath thumb;
        thumb.addEllipse(palm + perp * (-side * 10.0) - dir * 1, 5, 5);
        fillShape(p, thumb, d.skin, 2.2);
    }
    QPainterPath hand;
    hand.addEllipse(palm, 11.5, 11.5);
    fillShape(p, hand, d.skin);
}

void drawArms(QPainter& p, const Layout& L, const CharacterDesign& d, const Pose& pose)
{
    for (int side : {kLeft, kRight}) {
        const Limb arm = armFor(L, pose, side);
        const QPainterPath path = limbPath(arm);
        const bool longSleeve = d.top == TopStyle::LongSleeve || d.top == TopStyle::Jacket;

        if (longSleeve) {
            strokeLimbOutline(p, path, kArmThick + 6);
            strokeLimbFill(p, path, kArmThick + 6, d.topColor);
        } else {
            strokeLimbOutline(p, path, kArmThick);
            strokeLimbFill(p, path, kArmThick, d.skin);
            if (d.top == TopStyle::TShirt || d.top == TopStyle::Dress) {
                const QPainterPath sleeve = limbPath(arm, 0.28);
                strokeLimbOutline(p, sleeve, kArmThick + 10);
                strokeLimbFill(p, sleeve, kArmThick + 10, d.topColor);
            }
        }
        drawHand(p, arm, side, d);
    }
}

// --- Head -------------------------------------------------------------------

QPainterPath headPath(const Layout& L, const CharacterDesign& d)
{
    const QPointF c(0, L.headCY);
    const double w = L.headW;
    const double h = L.headH;
    QPainterPath path;
    switch (d.head) {
    case HeadShape::Round:
    case HeadShape::Oval:
        path.addEllipse(c, w / 2, h / 2);
        break;
    case HeadShape::Square:
        path.addRoundedRect(QRectF(-w / 2, c.y() - h / 2, w, h), 32, 32);
        break;
    case HeadShape::Long:
        path.addRoundedRect(QRectF(-w / 2, c.y() - h / 2, w, h), w * 0.42, w * 0.42);
        break;
    case HeadShape::Pear: {
        QPainterPath upper;
        upper.addEllipse(QPointF(0, c.y() - h * 0.13), w * 0.4, h * 0.37);
        QPainterPath lower;
        lower.addEllipse(QPointF(0, c.y() + h * 0.14), w / 2, h * 0.36);
        path = upper.united(lower).simplified();
        break;
    }
    }
    return path;
}

QPainterPath scaledAround(const QPainterPath& path, const QPointF& center, double sx, double sy)
{
    QTransform t;
    t.translate(center.x(), center.y());
    t.scale(sx, sy);
    t.translate(-center.x(), -center.y());
    return t.map(path);
}

/// Hair that covers the top of the head down to a fringe line.
QPainterPath hairCap(const Layout& L, const CharacterDesign& d, double fringeY, double sideY, int scallops,
                     double depth)
{
    const double w = L.headW;
    const QPainterPath head = scaledAround(headPath(L, d), QPointF(0, L.headCY + 4), 1.09, 1.09);
    const double inner = w * 0.34;

    QPainterPath region;
    region.moveTo(-w, L.headCY - L.headH);
    region.lineTo(w, L.headCY - L.headH);
    region.lineTo(w, sideY);
    region.lineTo(inner + w * 0.08, sideY);
    region.lineTo(inner, fringeY);
    const double seg = (2 * inner) / std::max(1, scallops);
    for (int i = 0; i < std::max(1, scallops); ++i) {
        const double x0 = inner - i * seg;
        const double x1 = x0 - seg;
        region.quadTo((x0 + x1) / 2, fringeY + depth, x1, fringeY);
    }
    region.lineTo(-inner - w * 0.08, sideY);
    region.lineTo(-w, sideY);
    region.closeSubpath();
    return head.intersected(region);
}

QPainterPath ellipsePoints(double rx, double ry, double cy, double fromDeg, double toDeg, double stepDeg,
                           double radius)
{
    QPainterPath path;
    for (double a = fromDeg; a <= toDeg + 0.01; a += stepDeg) {
        const double r = qDegreesToRadians(a);
        path.addEllipse(QPointF(rx * std::cos(r), cy + ry * std::sin(r)), radius, radius);
    }
    return path;
}

void drawBackHair(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    const double w = L.headW;
    const double h = L.headH;
    const double cy = L.headCY;
    QPainterPath back;
    switch (d.hair) {
    case HairStyle::Long:
        back.addRoundedRect(QRectF(-w / 2 - 13, cy - h * 0.3, w + 26, (L.shoulderY + 48) - (cy - h * 0.3)), 40,
                            40);
        break;
    case HairStyle::Bob:
        back.addRoundedRect(QRectF(-w / 2 - 15, cy - h * 0.35, w + 30, h * 0.75), 36, 30);
        break;
    case HairStyle::Ponytail: {
        QPainterPath tail;
        tail.addEllipse(QPointF(0, 0), 22, 50);
        QTransform t;
        t.translate(w / 2 + 12, cy + h * 0.02);
        t.rotate(-22);
        back = t.map(tail);
        QPainterPath tie;
        tie.addEllipse(QPointF(w / 2 - 2, cy - h * 0.3), 9, 9);
        back = back.united(tie);
        break;
    }
    case HairStyle::Curly:
        back = ellipsePoints(w / 2 + 2, h / 2, cy + 6, -10, 190, 25, w * 0.13);
        break;
    default:
        return;
    }
    fillShape(p, back.simplified(), d.hairColor);
}

void drawFrontHair(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    const double w = L.headW;
    const double h = L.headH;
    const double cy = L.headCY;
    QPainterPath hair;
    switch (d.hair) {
    case HairStyle::Bald:
        return;
    case HairStyle::Short:
        hair = hairCap(L, d, cy - h * 0.28, cy - h * 0.04, 3, 8);
        break;
    case HairStyle::Spiky: {
        hair = hairCap(L, d, cy - h * 0.28, cy - h * 0.06, 4, 6);
        QPolygonF spikes;
        const double rx = w / 2 + 2;
        const double ry = h / 2 + 2;
        const int count = 7;
        const double from = 196;
        const double to = 344;
        for (int i = 0; i <= count * 2; ++i) {
            const double a = qDegreesToRadians(from + (to - from) * i / (count * 2.0));
            const double r = (i % 2 == 1) ? 1.3 : 0.9;
            spikes << QPointF(rx * r * std::cos(a), cy + 6 + ry * r * std::sin(a));
        }
        spikes << QPointF(0, cy);
        QPainterPath spikePath;
        spikePath.addPolygon(spikes);
        spikePath.closeSubpath();
        hair = hair.united(spikePath);
        break;
    }
    case HairStyle::Long: {
        hair = hairCap(L, d, cy - h * 0.28, cy - h * 0.06, 2, 10);
        for (int side : {kLeft, kRight}) {
            QPainterPath lock;
            lock.addRoundedRect(QRectF(side > 0 ? w / 2 - 22 : -w / 2 - 4, cy - h * 0.28, 26, h * 0.72), 13, 13);
            hair = hair.united(lock);
        }
        break;
    }
    case HairStyle::Ponytail:
        hair = hairCap(L, d, cy - h * 0.27, cy - h * 0.08, 1, 10);
        break;
    case HairStyle::Curly:
        hair = hairCap(L, d, cy - h * 0.29, cy - h * 0.06, 5, 7)
                   .united(ellipsePoints(w / 2 - 2, h / 2 - 2, cy - 2, 195, 345, 21, w * 0.12));
        break;
    case HairStyle::Bob: {
        hair = hairCap(L, d, cy - h * 0.26, cy + h * 0.2, 1, 0);
        break;
    }
    }
    fillShape(p, hair.simplified(), d.hairColor);

    // Shine
    QPainterPath shine;
    shine.moveTo(-w * 0.26, cy - h * 0.36);
    shine.quadTo(-w * 0.14, cy - h * 0.45, -w * 0.02, cy - h * 0.46);
    strokePath(p, shine, 3.5, d.hairColor.lighter(150));
}

void drawEars(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    for (int side : {kLeft, kRight}) {
        QPainterPath ear;
        ear.addEllipse(QPointF(side * (L.headW / 2 - 2), L.eyeY() + 8), 11, 15);
        fillShape(p, ear, d.skin);
    }
}

QPainterPath eyeWhite(const QPointF& c, EyeStyle style, double s)
{
    QPainterPath path;
    switch (style) {
    case EyeStyle::Round:
        path.addEllipse(c, 13 * s, 14 * s);
        break;
    case EyeStyle::Oval:
        path.addEllipse(c, 10 * s, 16 * s);
        break;
    case EyeStyle::Almond:
        path.moveTo(c.x() - 16 * s, c.y());
        path.quadTo(c.x(), c.y() - 15 * s, c.x() + 16 * s, c.y());
        path.quadTo(c.x(), c.y() + 13 * s, c.x() - 16 * s, c.y());
        path.closeSubpath();
        break;
    case EyeStyle::Dot:
        path.addEllipse(c, 6.5 * s, 8.5 * s);
        break;
    }
    return path;
}

/// look: where the pupil goes (-1..1 each way); blink: 0 open … 1 closed.
void drawEye(QPainter& p, const QPointF& c, int side, const CharacterDesign& d, EyeState state, double k,
             const QPointF& look = {}, double blink = 0.0)
{
    if (blink >= 0.85 && state != EyeState::Happy)
        state = EyeState::Closed;
    if (state == EyeState::Happy || state == EyeState::Closed) {
        QPainterPath arc;
        const double half = (d.eyes == EyeStyle::Dot ? 9 : 13) * k;
        if (state == EyeState::Happy) {
            arc.moveTo(c.x() - half, c.y() + 4 * k);
            arc.quadTo(c.x(), c.y() - 13 * k, c.x() + half, c.y() + 4 * k);
        } else {
            arc.moveTo(c.x() - half, c.y());
            arc.quadTo(c.x(), c.y() + 10 * k, c.x() + half, c.y());
            // Lashes
            arc.moveTo(c.x() + side * half * 0.9, c.y() + 1 * k);
            arc.lineTo(c.x() + side * (half + 5 * k), c.y() - 3 * k);
        }
        strokePath(p, arc, 3.6 * k);
        return;
    }

    const double s = (state == EyeState::Wide ? 1.25 : 1.0) * k;
    const QPointF gaze(std::clamp(look.x(), -1.0, 1.0) * 7 * s, std::clamp(look.y(), -1.0, 1.0) * 5 * s);
    const QPointF lookAt = (state == EyeState::Down ? QPointF(0, 4 * s) : QPointF(0, 0)) + gaze;
    const QPainterPath white = eyeWhite(c, d.eyes, s);

    if (d.eyes == EyeStyle::Dot) {
        p.save();
        QPainterPath dot = white.translated(gaze * 0.5);
        if (blink > 0.05)
            dot = scaledAround(dot, c + gaze * 0.5, 1.0, std::max(0.15, 1.0 - blink));
        else if (state == EyeState::Narrow || state == EyeState::Down)
            dot = scaledAround(white, c + lookAt, 1.0, 0.55).translated(lookAt);
        fillShape(p, dot, d.eyeColor.darker(260), 0);
        if (blink < 0.5) {
            QPainterPath glint;
            glint.addEllipse(c + lookAt + QPointF(-2, -3) * s, 2 * s, 2 * s);
            fillShape(p, glint, Qt::white, 0);
        }
        p.restore();
        return;
    }

    fillShape(p, white, Qt::white, 2.6 * k);
    p.save();
    p.setClipPath(white, Qt::IntersectClip);
    const double irisR = (state == EyeState::Wide ? 6.5 : 8.5) * k;
    const double irisRy = d.eyes == EyeStyle::Oval ? irisR * 1.25 : irisR;
    QPainterPath iris;
    iris.addEllipse(c + lookAt + QPointF(0, 1 * k), irisR, irisRy);
    fillShape(p, iris, d.eyeColor, 0);
    QPainterPath pupil;
    pupil.addEllipse(c + lookAt + QPointF(0, 1 * k), irisR * 0.5, irisRy * 0.5);
    fillShape(p, pupil, QColor(24, 20, 28), 0);
    QPainterPath glint;
    glint.addEllipse(c + lookAt + QPointF(-2.6, -2.4) * k, 2.4 * k, 2.4 * k);
    fillShape(p, glint, Qt::white, 0);

    if (blink > 0.05 && state != EyeState::Narrow && state != EyeState::Down) {
        // Blinking: the lid comes down over part of the eye.
        const QRectF r = white.boundingRect();
        const double lidY = r.top() + r.height() * std::clamp(blink, 0.0, 1.0);
        QPainterPath lidPath;
        lidPath.addRect(QRectF(r.left() - 2 * k, r.top() - 4 * k, r.width() + 4 * k, lidY - r.top() + 4 * k));
        fillShape(p, lidPath, d.skin, 0);
        QPainterPath line(QPointF(r.left(), lidY));
        line.lineTo(QPointF(r.right(), lidY));
        strokePath(p, line, 3.0 * k);
    }
    if (state == EyeState::Narrow || state == EyeState::Down) {
        // Eyelid: skin over the top of the eye with a lid line.
        const double outerY = state == EyeState::Narrow ? c.y() - 9 * s : c.y() - 4 * s;
        const double innerY = state == EyeState::Narrow ? c.y() - 1 * s : c.y() - 4 * s;
        const QPointF outer(c.x() + side * 20 * s, outerY);
        const QPointF inner(c.x() - side * 20 * s, innerY);
        QPolygonF lid;
        lid << QPointF(outer.x(), c.y() - 30 * s) << QPointF(inner.x(), c.y() - 30 * s) << inner << outer;
        QPainterPath lidPath;
        lidPath.addPolygon(lid);
        lidPath.closeSubpath();
        fillShape(p, lidPath, d.skin, 0);
        QPainterPath line(inner);
        line.lineTo(outer);
        strokePath(p, line, 3.4 * k);
    }
    p.restore();
    strokePath(p, white, 2.6 * k);
}

void drawBrows(QPainter& p, const Layout& L, const CharacterDesign& d, BrowState state)
{
    if (d.brows == BrowStyle::None)
        return;
    const double k = L.k;
    const double width = d.brows == BrowStyle::Thin ? 3.6 : d.brows == BrowStyle::Thick ? 6.5 : 9.5;
    const QColor color = d.hair == HairStyle::Bald ? QColor(90, 70, 60) : d.hairColor.darker(125);

    for (int side : {kLeft, kRight}) {
        double inner = 0;
        double outer = 0;
        double arch = 3;
        double lift = 0;
        switch (state) {
        case BrowState::Neutral: break;
        case BrowState::Raised: lift = -8; arch = 6; break;
        case BrowState::Angry: inner = 7; outer = -5; arch = 0; break;
        case BrowState::Sad: inner = -7; outer = 4; arch = 1; break;
        case BrowState::Confused:
            if (side == kLeft) {
                lift = -9;
                arch = 6;
            } else {
                inner = 3;
                outer = 1;
                arch = -1;
            }
            break;
        }
        const double y = L.eyeY() - 23 * k + lift * k;
        const double x = side * L.eyeDX();
        const QPointF a(x - side * 13 * k, y + inner * k);
        const QPointF b(x + side * 13 * k, y + outer * k);
        QPainterPath brow(a);
        brow.quadTo((a + b) / 2 + QPointF(0, -arch * k * 2), b);
        strokePath(p, brow, width * k, color);
    }
}

void drawNose(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    const double k = L.k;
    const QPointF c(0, L.noseY());
    QPainterPath path;
    switch (d.nose) {
    case NoseStyle::None:
        return;
    case NoseStyle::Button:
        path.addEllipse(c, 6 * k, 4.5 * k);
        fillShape(p, path, d.skin.darker(122), 0);
        return;
    case NoseStyle::Round:
        path.addEllipse(c, 9 * k, 8 * k);
        fillShape(p, path, d.skin.darker(112), 2.2 * k);
        return;
    case NoseStyle::Pointy:
        path.moveTo(c.x() - 1 * k, c.y() - 14 * k);
        path.lineTo(c.x() + 8 * k, c.y() + 5 * k);
        path.lineTo(c.x() - 3 * k, c.y() + 6 * k);
        strokePath(p, path, 2.8 * k);
        return;
    case NoseStyle::Line:
        path.moveTo(c.x() - 5 * k, c.y() + 2 * k);
        path.quadTo(c.x(), c.y() + 7 * k, c.x() + 5 * k, c.y() + 2 * k);
        strokePath(p, path, 2.8 * k);
        return;
    }
}

/// openness (0..1) sizes the open "O" mouth used for talking and lip sync.
void drawMouth(QPainter& p, const Layout& L, const CharacterDesign& d, MouthState state, double openness = 1.0)
{
    const double k = L.k;
    const double base = d.mouth == MouthSize::Small ? 24 : d.mouth == MouthSize::Medium ? 34 : 48;
    const double half = base * k / 2;
    const double y = L.mouthY();
    QPainterPath path;

    auto openMouth = [&](const QPainterPath& shape, bool tongue) {
        fillShape(p, shape, kMouthInside, 3.0 * k);
        if (tongue) {
            p.save();
            p.setClipPath(shape, Qt::IntersectClip);
            QPainterPath t;
            const QRectF r = shape.boundingRect();
            t.addEllipse(QPointF(r.center().x(), r.bottom()), r.width() * 0.3, r.height() * 0.45);
            fillShape(p, t, kTongue, 0);
            p.restore();
            strokePath(p, shape, 3.0 * k);
        }
    };

    switch (state) {
    case MouthState::Neutral:
        path.moveTo(-half * 0.7, y);
        path.quadTo(0, y + 3 * k, half * 0.7, y);
        strokePath(p, path, 3.6 * k);
        break;
    case MouthState::Smile:
        path.moveTo(-half, y - 4 * k);
        path.quadTo(0, y + 15 * k, half, y - 4 * k);
        strokePath(p, path, 3.6 * k);
        break;
    case MouthState::Laugh:
        path.moveTo(-half, y - 6 * k);
        path.lineTo(half, y - 6 * k);
        path.cubicTo(half, y + 20 * k, -half, y + 20 * k, -half, y - 6 * k);
        path.closeSubpath();
        openMouth(path, true);
        break;
    case MouthState::Frown:
        path.moveTo(-half * 0.85, y + 7 * k);
        path.quadTo(0, y - 9 * k, half * 0.85, y + 7 * k);
        strokePath(p, path, 3.6 * k);
        break;
    case MouthState::OpenO:
        path.addEllipse(QPointF(0, y + 3 * k), std::max(7.0, half * 0.45) * (0.75 + 0.25 * openness),
                        std::max(9.0, half * 0.6) * (0.3 + 0.7 * openness));
        openMouth(path, false);
        break;
    case MouthState::Wavy: {
        path.moveTo(-half, y);
        const int segments = 4;
        const double seg = 2 * half / segments;
        for (int i = 0; i < segments; ++i) {
            const double x0 = -half + i * seg;
            path.quadTo(x0 + seg / 2, y + ((i % 2) ? 6 : -6) * k, x0 + seg, y);
        }
        strokePath(p, path, 3.4 * k);
        break;
    }
    case MouthState::Smirk:
        path.moveTo(-half * 0.6, y + 2 * k);
        path.quadTo(half * 0.2, y + 5 * k, half, y - 7 * k);
        strokePath(p, path, 3.6 * k);
        break;
    case MouthState::Cry:
        path.moveTo(-half, y + 9 * k);
        path.cubicTo(-half * 0.5, y - 11 * k, half * 0.5, y - 11 * k, half, y + 9 * k);
        path.quadTo(0, y + 2 * k, -half, y + 9 * k);
        path.closeSubpath();
        openMouth(path, false);
        break;
    case MouthState::Small:
        path.addEllipse(QPointF(0, y + 2 * k), 5 * k, 4 * k);
        openMouth(path, false);
        break;
    }
}

/// Talking mouth shapes (TD-028); openness 0..1 sizes the open ones.
void drawTalkMouth(QPainter& p, const Layout& L, const CharacterDesign& d, const QString& shape, double openness)
{
    const double k = L.k;
    const double base = d.mouth == MouthSize::Small ? 24 : d.mouth == MouthSize::Medium ? 34 : 48;
    const double half = base * k / 2;
    const double y = L.mouthY();
    const double o = std::clamp(openness, 0.2, 1.0);
    const QColor teeth(250, 250, 246);

    auto inside = [&](const QPainterPath& shapePath, bool tongue, bool topTeeth) {
        fillShape(p, shapePath, kMouthInside, 0);
        p.save();
        p.setClipPath(shapePath, Qt::IntersectClip);
        const QRectF r = shapePath.boundingRect();
        if (tongue) {
            QPainterPath t;
            t.addEllipse(QPointF(r.center().x(), r.bottom()), r.width() * 0.32, r.height() * 0.42);
            fillShape(p, t, kTongue, 0);
        }
        if (topTeeth) {
            QPainterPath t;
            t.addRect(QRectF(r.left(), r.top(), r.width(), std::max(3.0 * k, r.height() * 0.32)));
            fillShape(p, t, teeth, 0);
        }
        p.restore();
        strokePath(p, shapePath, 3.0 * k);
    };

    QPainterPath path;
    if (shape == QLatin1String("a")) {
        // Wide open, rounded at the bottom.
        const double w = half * 0.85;
        const double h = (8 + 18 * o) * k;
        path.moveTo(-w, y - 3 * k);
        path.quadTo(0, y - 7 * k, w, y - 3 * k);
        path.cubicTo(w, y + h, -w, y + h, -w, y - 3 * k);
        path.closeSubpath();
        inside(path, true, true);
    } else if (shape == QLatin1String("e")) {
        // Wide and flat, teeth showing.
        const double w = half * 1.0;
        const double h = (4 + 8 * o) * k;
        path.addRoundedRect(QRectF(-w, y - h * 0.4, 2 * w, h), h * 0.45, h * 0.45);
        inside(path, false, true);
    } else if (shape == QLatin1String("o")) {
        path.addEllipse(QPointF(0, y + 3 * k), std::max(7.0 * k, half * 0.45), std::max(9.0 * k, half * 0.4 + 14 * o * k));
        inside(path, true, false);
    } else if (shape == QLatin1String("u")) {
        // Small and pushed forward: thick lips round a small hole.
        const QPointF c(0, y + 2 * k);
        QPainterPath lips;
        lips.addEllipse(c, std::max(7.0 * k, half * 0.36), std::max(7.5 * k, half * 0.34 + 4 * o * k));
        fillShape(p, lips, d.skin.darker(118), 3.0 * k);
        path.addEllipse(c, std::max(3.0 * k, half * 0.16), std::max(3.5 * k, half * 0.16 + 3 * o * k));
        fillShape(p, path, kMouthInside, 0);
    } else if (shape == QLatin1String("f")) {
        // Top teeth resting on the lower lip.
        const double w = half * 0.75;
        QPainterPath lip;
        lip.moveTo(-w, y);
        lip.quadTo(0, y + 9 * k, w, y);
        strokePath(p, lip, 3.6 * k);
        path.addRoundedRect(QRectF(-w * 0.55, y - 4 * k, w * 1.1, 6 * k), 2 * k, 2 * k);
        fillShape(p, path, teeth, 2.2 * k);
    } else { // "m": lips pressed together
        const double w = half * 0.7;
        // A flat line with small dimples at the corners (not a frown).
        path.moveTo(-w, y);
        path.quadTo(0, y + 0.6 * k, w, y);
        strokePath(p, path, 4.4 * k);
        for (int side : {-1, 1}) {
            QPainterPath dimple;
            dimple.moveTo(side * (w + 1.5 * k), y - 2.5 * k);
            dimple.quadTo(side * (w + 3 * k), y, side * (w + 1.5 * k), y + 2.5 * k);
            strokePath(p, dimple, 2.0 * k);
        }
    }
}

QPainterPath dropPath(const QPointF& tip, double size)
{
    QPainterPath drop(tip);
    drop.cubicTo(tip + QPointF(size * 0.9, size * 1.1), tip + QPointF(size * 0.7, size * 2.0),
                 tip + QPointF(0, size * 2.0));
    drop.cubicTo(tip + QPointF(-size * 0.7, size * 2.0), tip + QPointF(-size * 0.9, size * 1.1), tip);
    drop.closeSubpath();
    return drop;
}

void drawFaceExtras(QPainter& p, const Layout& L, const Expression& e)
{
    const double k = L.k;
    if (e.has(FaceExtra::Blush)) {
        for (int side : {kLeft, kRight}) {
            QPainterPath blush;
            blush.addEllipse(QPointF(side * L.eyeDX() * 1.3, L.eyeY() + L.headH * 0.17), 12 * k, 6.5 * k);
            fillShape(p, blush, QColor(255, 105, 130, 120), 0);
        }
    }
    if (e.has(FaceExtra::Tears)) {
        for (int side : {kLeft, kRight}) {
            const QPointF start(side * (L.eyeDX() + 6 * k), L.eyeY() + 10 * k);
            QPainterPath stream(start);
            stream.quadTo(start + QPointF(side * 3 * k, 14 * k), start + QPointF(side * 2 * k, 26 * k));
            strokePath(p, stream, 5 * k, kTearColor);
            const QPainterPath drop = dropPath(start + QPointF(side * 2 * k, 26 * k), 6 * k);
            fillShape(p, drop, kTearColor, 1.8 * k);
        }
    }
    if (e.has(FaceExtra::Sweat)) {
        const QPainterPath drop = dropPath(QPointF(L.headW * 0.36, L.headCY - L.headH * 0.3), 8 * k);
        fillShape(p, drop, kTearColor, 2 * k);
        QPainterPath glint;
        glint.addEllipse(QPointF(L.headW * 0.36 - 2 * k, L.headCY - L.headH * 0.3 + 10 * k), 2 * k, 3 * k);
        fillShape(p, glint, Qt::white, 0);
    }
    if (e.has(FaceExtra::Sleep)) {
        double size = 12;
        QPointF origin(L.headW * 0.45, L.headTop() + 6);
        for (int i = 0; i < 3; ++i) {
            QPainterPath z;
            z.moveTo(origin);
            z.lineTo(origin + QPointF(size, 0));
            z.lineTo(origin + QPointF(0, size));
            z.lineTo(origin + QPointF(size, size));
            strokePath(p, z, 3.2, QColor(70, 110, 200));
            origin += QPointF(size + 4, -size - 6);
            size *= 1.3;
        }
    }
}

void drawAccessoriesOnHead(QPainter& p, const Layout& L, const CharacterDesign& d)
{
    const double w = L.headW;
    const double h = L.headH;
    const double cy = L.headCY;
    const QColor color = d.accessoryColor;

    if (d.has(Accessory::Glasses)) {
        const double r = 19 * L.k;
        QPainterPath lenses;
        for (int side : {kLeft, kRight})
            lenses.addEllipse(QPointF(side * L.eyeDX(), L.eyeY()), r, r);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 45));
        p.drawPath(lenses);
        QPainterPath frame = lenses;
        frame.moveTo(-L.eyeDX() + r, L.eyeY() - 2);
        frame.quadTo(0, L.eyeY() - 9, L.eyeDX() - r, L.eyeY() - 2);
        for (int side : {kLeft, kRight}) {
            frame.moveTo(side * (L.eyeDX() + r), L.eyeY() - 3);
            frame.lineTo(side * (w / 2 - 1), L.eyeY() - 5);
        }
        strokePath(p, frame, 6.5, kOutline);
        strokePath(p, frame, 3.5, color);
    }

    if (d.has(Accessory::Cap)) {
        const double rim = cy - h * 0.2;
        QPainterPath dome;
        dome.addEllipse(QPointF(0, rim + 2), w / 2 + 9, h * 0.47);
        QPainterPath above;
        above.addRect(QRectF(-w, rim - h, 2 * w, h));
        dome = dome.intersected(above);
        fillShape(p, dome, color);
        QPainterPath brim;
        brim.addRoundedRect(QRectF(-w / 2 - 6, rim - 6, w + 44, 13), 6.5, 6.5);
        fillShape(p, brim, color.darker(125));
        QPainterPath button;
        button.addEllipse(QPointF(0, rim - h * 0.47 + 2), 6, 4);
        fillShape(p, button, color.darker(140), 2);
        QPainterPath seam;
        seam.moveTo(0, rim - h * 0.45);
        seam.quadTo(-w * 0.12, rim - h * 0.2, -w * 0.1, rim - 6);
        strokePath(p, seam, 2, color.darker(150));
    }

    if (d.has(Accessory::Bow)) {
        const QPointF c(-w * 0.3, L.headTop() + h * 0.1);
        QPainterPath bow;
        for (int side : {kLeft, kRight}) {
            QPolygonF wing;
            wing << c << c + QPointF(side * 24, -15) << c + QPointF(side * 24, 15);
            bow.addPolygon(wing);
            bow.closeSubpath();
        }
        fillShape(p, bow.simplified(), color);
        QPainterPath knot;
        knot.addEllipse(c, 7, 7);
        fillShape(p, knot, color.darker(120));
    }
}

void paintParts(QPainter& p, const Character& c, const Expression& expression, const Pose& pose, bool shadow)
{
    // Talking: a little (lip sync), half or wide open.
    Expression e = expression;
    const double openness = std::clamp(pose.mouthOpen, 0.0, 1.0);
    if (openness > 0.1)
        e.mouth = MouthState::OpenO;
    const CharacterDesign& d = c.design;
    const Layout L = layoutFor(d);

    if (shadow) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 50));
        p.drawEllipse(QPointF(pose.bodyOffset.x(), 2), L.hipW * 0.85, 9);
    }

    p.save();
    p.translate(pose.bodyOffset);

    auto withHeadTransform = [&](auto&& draw) {
        p.save();
        p.translate(L.neckPivot());
        p.rotate(pose.headTilt);
        p.translate(-L.neckPivot());
        draw();
        p.restore();
    };

    withHeadTransform([&] { drawBackHair(p, L, d); });
    drawLegsAndBottom(p, L, d, pose);
    drawShoes(p, L, d, pose);
    drawNeck(p, L, d);
    drawTop(p, L, d);
    drawSkirt(p, L, d);
    drawNecklace(p, L, d);
    drawArms(p, L, d, pose);

    withHeadTransform([&] {
        drawEars(p, L, d);
        fillShape(p, headPath(L, d), d.skin);
        drawFaceExtras(p, L, Expression{.extras = e.extras.contains(FaceExtra::Blush)
                                                       ? QList<FaceExtra>{FaceExtra::Blush}
                                                       : QList<FaceExtra>{}});
        const QPointF look(std::clamp(pose.lookX, -1.0, 1.0), std::clamp(pose.lookY, -1.0, 1.0));
        for (int side : {kLeft, kRight})
            drawEye(p, QPointF(side * L.eyeDX(), L.eyeY()), side, d, e.eyes, L.k, look, pose.blink);
        drawNose(p, L, d);
        if (isMouthShape(pose.mouthShape))
            drawTalkMouth(p, L, d, pose.mouthShape, openness > 0.1 ? openness : 0.7);
        else
            drawMouth(p, L, d, e.mouth, openness > 0.1 ? openness : 1.0);
        drawFrontHair(p, L, d);
        drawBrows(p, L, d, e.brows);
        drawAccessoriesOnHead(p, L, d);
        Expression overlays = e;
        overlays.extras.removeAll(FaceExtra::Blush);
        drawFaceExtras(p, L, overlays);
    });

    p.restore();
}

void paintPlaceholder(QPainter& p, const QRectF& r)
{
    p.setPen(QPen(QColor(200, 80, 80), 3, Qt::DashLine));
    p.setBrush(QColor(200, 80, 80, 30));
    p.drawRect(r);
    p.setPen(roundPen(QColor(200, 80, 80), 3));
    p.drawLine(r.topLeft(), r.bottomRight());
    p.drawLine(r.topRight(), r.bottomLeft());
}

QImage resolve(const ImageResolver& images, const QString& assetId)
{
    return images ? images(assetId) : QImage();
}

void paintImageLayers(QPainter& p, const Character& c, const Pose& pose, const ImageResolver& images, bool shadow)
{
    if (shadow && !c.layers.isEmpty()) {
        const QRectF b = characterBounds(c, images);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 50));
        p.drawEllipse(QPointF(pose.bodyOffset.x(), 2), std::min(b.width() * 0.4, 120.0), 9);
    }
    p.save();
    p.translate(pose.bodyOffset);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    for (const ImageLayer& layer : c.layers) {
        const QImage img = resolve(images, layer.assetId);
        const QRectF r = imageLayerRect(layer, img);
        if (img.isNull())
            paintPlaceholder(p, r);
        else
            p.drawImage(r, img);
    }
    p.restore();
}

} // namespace

QRectF imageLayerRect(const ImageLayer& layer, const QImage& image)
{
    const double h = kStandardHeight * layer.scale;
    const double aspect = (image.isNull() || image.height() == 0) ? 0.6 : double(image.width()) / image.height();
    const double w = h * aspect;
    return QRectF(layer.offsetX - w / 2, layer.offsetY - h, w, h);
}

QRectF characterBounds(const Character& c, const ImageResolver& images)
{
    if (c.isPictureCharacter())
        return picturesBounds(c, images);
    if (c.kind == CharacterKind::Image) {
        QRectF bounds;
        for (const ImageLayer& layer : c.layers)
            bounds = bounds.united(imageLayerRect(layer, resolve(images, layer.assetId)));
        if (bounds.isEmpty())
            bounds = QRectF(-120, -kStandardHeight, 240, kStandardHeight);
        return bounds.adjusted(-12, -12, 12, 16);
    }
    const Layout L = layoutFor(c.design);
    const double top = L.headTop() - 58;
    return QRectF(-178, top, 356, -top + 20);
}

void paintCharacter(QPainter& painter, const Character& character, const Expression& expression, const Pose& pose,
                    const ImageResolver& images, bool groundShadow)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (character.isPictureCharacter())
        paintPictures(painter, character, expression, pose, images, groundShadow);
    else if (character.kind == CharacterKind::Image)
        paintImageLayers(painter, character, pose, images, groundShadow);
    else
        paintParts(painter, character, expression, pose, groundShadow);
    painter.restore();
}

void paintCharacterFitted(QPainter& painter, const QRectF& target, const Character& character,
                          const Expression& expression, const Pose& pose, const ImageResolver& images,
                          bool groundShadow)
{
    const QRectF b = characterBounds(character, images);
    if (b.isEmpty() || target.isEmpty())
        return;
    const double scale = std::min(target.width() / b.width(), target.height() / b.height());
    painter.save();
    painter.translate(target.center());
    painter.scale(scale, scale);
    painter.translate(-b.center());
    paintCharacter(painter, character, expression, pose, images, groundShadow);
    painter.restore();
}

QImage renderCharacter(const Character& character, const QSize& size, const Expression& expression, const Pose& pose,
                       const ImageResolver& images, const QColor& background)
{
    QImage image(size.expandedTo(QSize(1, 1)), QImage::Format_ARGB32_Premultiplied);
    image.fill(background);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    paintCharacterFitted(painter, QRectF(QPointF(0, 0), QSizeF(size)), character, expression, pose, images);
    painter.end();
    return image;
}

// --- Bones -------------------------------------------------------------------

namespace {

int limbSide(LimbId limb) { return (limb == LimbId::LeftArm || limb == LimbId::LeftLeg) ? kLeft : kRight; }
bool isArm(LimbId limb) { return limb == LimbId::LeftArm || limb == LimbId::RightArm; }

/// Angle (degrees) of a direction in the limb's own convention: 0 = down,
/// positive = outwards on its side (see limbDir).
double limbAngleOf(const QPointF& v, int side) { return qRadiansToDegrees(std::atan2(side * v.x(), v.y())); }

double wrapDegrees(double a)
{
    while (a > 180)
        a -= 360;
    while (a <= -180)
        a += 360;
    return a;
}

} // namespace

QPointF handPoint(const Character& c, const Pose& pose, bool right, const ImageResolver& images)
{
    if (c.kind == CharacterKind::Parts)
        return limbPoints(c, pose, right ? LimbId::RightArm : LimbId::LeftArm).end;
    if (c.isPictureCharacter())
        return pictureHandPoint(c, pose, right, images);
    const QRectF b = characterBounds(c, images);
    return QPointF(right ? b.right() - b.width() * 0.1 : b.left() + b.width() * 0.1, b.top() + b.height() * 0.55) +
           pose.bodyOffset;
}

LimbPoints limbPoints(const Character& character, const Pose& pose, LimbId limb)
{
    if (character.kind != CharacterKind::Parts)
        return {};
    const Layout L = layoutFor(character.design);
    const int side = limbSide(limb);
    const Limb l = isArm(limb) ? armFor(L, pose, side) : legFor(L, pose, side);
    return {l.root + pose.bodyOffset, l.joint + pose.bodyOffset, l.end + pose.bodyOffset};
}

Pose solveLimbIK(const Character& character, const Pose& pose, LimbId limb, const QPointF& target)
{
    if (character.kind != CharacterKind::Parts)
        return pose;
    const Layout L = layoutFor(character.design);
    const int side = limbSide(limb);
    const bool arm = isArm(limb);
    const double upper = arm ? kUpperArm : L.legLength / 2;
    const double lower = arm ? kForearm : L.legLength / 2;
    const double baseRoot = arm ? 10.0 : 2.0;  // same offsets as armFor / legFor
    const double baseJoint = arm ? 4.0 : -2.0;

    const QPointF root = limbPoints(character, pose, limb).root;
    QPointF toTarget = target - root;
    double d = std::hypot(toTarget.x(), toTarget.y());
    const double minReach = std::abs(upper - lower) + 0.01;
    const double maxReach = upper + lower - 0.01;
    if (d < 1e-6)
        toTarget = QPointF(0, 1), d = minReach;
    const double reach = std::clamp(d, minReach, maxReach);
    const double targetAngle = limbAngleOf(toTarget, side);
    const double cosA = std::clamp((upper * upper + reach * reach - lower * lower) / (2 * upper * reach), -1.0, 1.0);
    const double alpha = qRadiansToDegrees(std::acos(cosA));

    auto solutionFor = [&](double bend) {
        const double a1 = targetAngle + bend * alpha;
        const QPointF joint = root + limbDir(a1, side) * upper;
        const QPointF endTarget = root + toTarget / d * reach;
        const double a2 = limbAngleOf(endTarget - joint, side) - a1;
        Pose out = pose;
        const double rootValue = wrapDegrees(a1 - baseRoot);
        const double jointValue = wrapDegrees(a2 - baseJoint);
        if (arm) {
            (side == kLeft ? out.leftShoulder : out.rightShoulder) = rootValue;
            (side == kLeft ? out.leftElbow : out.rightElbow) = jointValue;
        } else {
            (side == kLeft ? out.leftHip : out.rightHip) = rootValue;
            (side == kLeft ? out.leftKnee : out.rightKnee) = jointValue;
        }
        return out;
    };
    auto distance = [&](const Pose& a) {
        if (arm)
            return std::abs(wrapDegrees(a.leftShoulder - pose.leftShoulder)) +
                   std::abs(wrapDegrees(a.rightShoulder - pose.rightShoulder)) +
                   std::abs(wrapDegrees(a.leftElbow - pose.leftElbow)) +
                   std::abs(wrapDegrees(a.rightElbow - pose.rightElbow));
        return std::abs(wrapDegrees(a.leftHip - pose.leftHip)) + std::abs(wrapDegrees(a.rightHip - pose.rightHip)) +
               std::abs(wrapDegrees(a.leftKnee - pose.leftKnee)) + std::abs(wrapDegrees(a.rightKnee - pose.rightKnee));
    };
    const Pose a = solutionFor(+1);
    const Pose b = solutionFor(-1);
    return distance(a) <= distance(b) ? a : b;
}

} // namespace cf::character

