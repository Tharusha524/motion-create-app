#include "core/character/CharacterRig.h"

#include <QCache>
#include <QCoreApplication>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace cf::character {

namespace {

double length(const QPointF& v) { return std::hypot(v.x(), v.y()); }

/// Distance from p to the segment a–b.
double segmentDistance(const QPointF& p, const QPointF& a, const QPointF& b)
{
    const QPointF ab = b - a;
    const double len2 = ab.x() * ab.x() + ab.y() * ab.y();
    double t = len2 > 1e-9 ? ((p.x() - a.x()) * ab.x() + (p.y() - a.y()) * ab.y()) / len2 : 0.0;
    t = std::clamp(t, 0.0, 1.0);
    return length(p - (a + ab * t));
}

QTransform rotateAbout(const QPointF& c, double degrees)
{
    QTransform t;
    t.translate(c.x(), c.y());
    t.rotate(degrees);
    t.translate(-c.x(), -c.y());
    return t;
}

/// Angle (degrees, as QTransform::rotate turns) from v0 to v1.
double angleBetween(const QPointF& v0, const QPointF& v1)
{
    return qRadiansToDegrees(std::atan2(v1.y(), v1.x()) - std::atan2(v0.y(), v0.x()));
}

/// How far the picture reaches to the nearer side of the segment's middle:
/// about half a limb's thickness.
double sideReach(const QImage& img, const QPointF& a, const QPointF& b, double limit)
{
    const QPointF mid = (a + b) / 2;
    const QPointF d = b - a;
    const double len = length(d);
    if (len < 1)
        return limit;
    const QPointF n(-d.y() / len, d.x() / len);
    double best = limit;
    for (int sign : {-1, 1}) {
        double r = 0;
        for (; r < limit; r += 1) {
            const QPointF q = mid + n * (sign * r);
            const int x = int(q.x()), y = int(q.y());
            if (x < 0 || y < 0 || x >= img.width() || y >= img.height() || qAlpha(img.pixel(x, y)) < 128)
                break;
        }
        best = std::min(best, r);
    }
    return best;
}

double median(std::vector<double> v)
{
    std::sort(v.begin(), v.end());
    return v.empty() ? 0.0 : v[v.size() / 2];
}

constexpr quint16 bit(Bone b) { return quint16(1u << int(b)); }

/// Which region (body, or one of the four limbs) each pixel belongs to
/// (a NaN point in a seed line is a gap):
/// the regions grow from lines along the bones at the same time, and
/// stepping across a colour edge (an outline) costs much more than
/// stepping inside one colour, so regions meet at the picture's outlines.
/// Each region's weight for a place multiplies the cost of stepping there
/// (0 = it cannot go there), so limbs pay more beyond their usual
/// thickness. -1 = not reached.
std::vector<qint8> growRegions(const QImage& img, const QList<QList<QPointF>>& seedLines,
                               const QList<std::function<float(const QPointF&)>>& weight,
                               const std::vector<qint8>& preset)
{
    const int w = img.width(), h = img.height();
    std::vector<qint8> label(size_t(w) * h, -1);
    std::vector<float> cost(size_t(w) * h, std::numeric_limits<float>::max());
    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> queue;
    auto opaque = [&](int x, int y) { return qAlpha(reinterpret_cast<const QRgb*>(img.constScanLine(y))[x]) > 8; };
    // Places already known to belong to a region start there.
    for (size_t at = 0; at < preset.size(); ++at) {
        if (preset[at] >= 0) {
            cost[at] = 0;
            label[at] = preset[at];
            queue.push({0.f, int(at)});
        }
    }
    for (int r = 0; r < seedLines.size(); ++r) {
        const QList<QPointF>& line = seedLines.at(r);
        for (int i = 0; i + 1 < line.size(); ++i) {
            const QPointF a = line.at(i), b = line.at(i + 1);
            if (std::isnan(a.x()) || std::isnan(b.x()))
                continue; // a gap
            const int steps = std::max(1, int(std::ceil(length(b - a))));
            for (int k = 0; k <= steps; ++k) {
                const QPointF q = a + (b - a) * (double(k) / steps);
                const int x = int(q.x()), y = int(q.y());
                if (x < 0 || y < 0 || x >= w || y >= h || !opaque(x, y))
                    continue;
                const size_t at = size_t(y) * w + x;
                if (cost[at] > 0) {
                    cost[at] = 0;
                    label[at] = qint8(r);
                    queue.push({0.f, int(at)});
                }
            }
        }
    }
    const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    while (!queue.empty()) {
        const auto [c, at] = queue.top();
        queue.pop();
        if (c > cost[size_t(at)])
            continue;
        const int x = at % w, y = at / w;
        const QRgb here = reinterpret_cast<const QRgb*>(img.constScanLine(y))[x];
        const qint8 r = label[size_t(at)];
        for (int d = 0; d < 4; ++d) {
            const int nx = x + dx[d], ny = y + dy[d];
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || !opaque(nx, ny))
                continue;
            const QRgb there = reinterpret_cast<const QRgb*>(img.constScanLine(ny))[nx];
            const int diff = std::max({std::abs(qRed(here) - qRed(there)), std::abs(qGreen(here) - qGreen(there)),
                                       std::abs(qBlue(here) - qBlue(there))});
            const size_t n = size_t(ny) * w + nx;
            const float k = weight.at(r)(QPointF(nx + 0.5, ny + 0.5));
            if (k <= 0)
                continue;
            const float next = c + (1.f + 0.3f * float(diff)) * k;
            if (next >= cost[n])
                continue;
            cost[n] = next;
            label[n] = r;
            queue.push({next, int(n)});
        }
    }
    return label;
}

} // namespace

QString rigJointName(int joint, int facing)
{
    const bool side = facing != 0;
    switch (joint) {
    case kNeck: return QCoreApplication::translate("Rig", "Neck (where the head turns)");
    case kLeftShoulder: return side ? QCoreApplication::translate("Rig", "Far shoulder") : QCoreApplication::translate("Rig", "Left shoulder");
    case kLeftElbow: return side ? QCoreApplication::translate("Rig", "Far elbow") : QCoreApplication::translate("Rig", "Left elbow");
    case kLeftHand: return side ? QCoreApplication::translate("Rig", "Far hand") : QCoreApplication::translate("Rig", "Left hand");
    case kRightShoulder: return side ? QCoreApplication::translate("Rig", "Near shoulder") : QCoreApplication::translate("Rig", "Right shoulder");
    case kRightElbow: return side ? QCoreApplication::translate("Rig", "Near elbow") : QCoreApplication::translate("Rig", "Right elbow");
    case kRightHand: return side ? QCoreApplication::translate("Rig", "Near hand") : QCoreApplication::translate("Rig", "Right hand");
    case kLeftHip: return side ? QCoreApplication::translate("Rig", "Far hip") : QCoreApplication::translate("Rig", "Left hip");
    case kLeftKnee: return side ? QCoreApplication::translate("Rig", "Far knee") : QCoreApplication::translate("Rig", "Left knee");
    case kLeftFoot: return side ? QCoreApplication::translate("Rig", "Far foot") : QCoreApplication::translate("Rig", "Left foot");
    case kRightHip: return side ? QCoreApplication::translate("Rig", "Near hip") : QCoreApplication::translate("Rig", "Right hip");
    case kRightKnee: return side ? QCoreApplication::translate("Rig", "Near knee") : QCoreApplication::translate("Rig", "Right knee");
    case kRightFoot: return side ? QCoreApplication::translate("Rig", "Near foot") : QCoreApplication::translate("Rig", "Right foot");
    default: return {};
    }
}

QList<QPointF> jointPixels(const CharacterPicture& picture, const QSize& imageSize)
{
    QList<QPointF> out;
    for (const QPointF& j : picture.joints)
        out << QPointF(j.x() * imageSize.width(), j.y() * imageSize.height());
    return out;
}

const RigLimb* RigPieces::limb(Bone upper) const
{
    for (const RigLimb& l : limbs) {
        if (l.upper == upper)
            return &l;
    }
    return nullptr;
}

const RigPiece* RigPieces::piece(Bone bone) const
{
    for (const RigPiece& p : pieces) {
        if (p.bone == bone)
            return &p;
    }
    return nullptr;
}

RigPieces cutRigPieces(const QImage& image, const QList<QPointF>& J, int facing)
{
    RigPieces out;
    if (image.isNull() || J.size() != kRigJointCount)
        return out;
    const QImage img = image.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width(), h = img.height();

    // Limb thickness: how far the picture reaches beside each limb's middle.
    const double upperArm = (length(J[kLeftShoulder] - J[kLeftElbow]) + length(J[kRightShoulder] - J[kRightElbow])) / 2;
    const double thigh = (length(J[kLeftHip] - J[kLeftKnee]) + length(J[kRightHip] - J[kRightKnee])) / 2;
    const double armLen = std::max(upperArm, 4.0), legLen = std::max(thigh, 4.0);
    const double wA = std::clamp(median({sideReach(img, J[kLeftShoulder], J[kLeftElbow], armLen),
                                         sideReach(img, J[kLeftElbow], J[kLeftHand], armLen),
                                         sideReach(img, J[kRightShoulder], J[kRightElbow], armLen),
                                         sideReach(img, J[kRightElbow], J[kRightHand], armLen)}),
                                 armLen * 0.15, armLen * 0.5);
    const double wL = std::clamp(median({sideReach(img, J[kLeftHip], J[kLeftKnee], legLen),
                                         sideReach(img, J[kLeftKnee], J[kLeftFoot], legLen),
                                         sideReach(img, J[kRightHip], J[kRightKnee], legLen),
                                         sideReach(img, J[kRightKnee], J[kRightFoot], legLen)}),
                                 legLen * 0.15, legLen * 0.5);
    out.armWidth = wA;
    out.legWidth = wL;

    struct Limb {
        Bone upper, lower;
        QPointF root, joint, end, endReach;
        double width, endRadius;
    };
    auto reach = [](const QPointF& from, const QPointF& to, double by) {
        const QPointF d = to - from;
        const double len = length(d);
        return len > 1e-6 ? to + d / len * by : to;
    };
    const Limb limbs[4] = {
        {Bone::LeftUpperArm, Bone::LeftForearm, J[kLeftShoulder], J[kLeftElbow], J[kLeftHand],
         reach(J[kLeftElbow], J[kLeftHand], wA * 1.2), wA * 1.3, wA * 2.0},
        {Bone::RightUpperArm, Bone::RightForearm, J[kRightShoulder], J[kRightElbow], J[kRightHand],
         reach(J[kRightElbow], J[kRightHand], wA * 1.2), wA * 1.3, wA * 2.0},
        {Bone::LeftThigh, Bone::LeftShin, J[kLeftHip], J[kLeftKnee], J[kLeftFoot], J[kLeftFoot], wL * 1.3, wL * 2.0},
        {Bone::RightThigh, Bone::RightShin, J[kRightHip], J[kRightKnee], J[kRightFoot], J[kRightFoot], wL * 1.3,
         wL * 2.0},
    };
    const double neckRadius = facing == 0 ? std::max(length(J[kLeftShoulder] - J[kRightShoulder]) * 0.18, wA)
                                          : wA * 1.5;

    // From the side the far arm or leg is often hidden behind the near one:
    // its joints are clicked on the same places. It then gets no pixels of
    // its own; a darker copy of the near one is drawn behind the body.
    auto sameAs = [&](const Limb& far, const Limb& nearLimb, double tolerance) {
        return length(far.root - nearLimb.root) <= tolerance && length(far.joint - nearLimb.joint) <= tolerance &&
               length(far.end - nearLimb.end) <= tolerance;
    };
    const bool farArmHidden = facing != 0 && sameAs(limbs[0], limbs[1], std::max(wA, armLen * 0.12));
    const bool farLegHidden = facing != 0 && sameAs(limbs[2], limbs[3], std::max(wL, legLen * 0.12));

    // Regions: 0–3 the limbs, 4 the body (the head is the body above the
    // neck). Limb lines start a little away from the body.
    QList<QList<QPointF>> seeds;
    QList<std::function<float(const QPointF&)>> allowed;
    for (int i = 0; i < 4; ++i) {
        const Limb& l = limbs[i];
        if ((i == 0 && farArmHidden) || (i == 2 && farLegHidden)) {
            seeds << QList<QPointF>{};
            allowed << [](const QPointF&) { return 0.f; };
            continue;
        }
        const bool leg = i >= 2;
        seeds << QList<QPointF>{l.root + (l.joint - l.root) * (leg ? 0.4 : 0.25), l.joint, l.end};
        allowed << [l](const QPointF& p) {
            const double d = std::min(segmentDistance(p, l.root, l.joint), segmentDistance(p, l.joint, l.endReach));
            const double e = length(p - l.end);
            if (d <= l.width || e <= l.endRadius * 0.6)
                return 1.f;
            return (d <= l.width * 1.7 || e <= l.endRadius) ? 4.f : 0.f;
        };
    }
    const QPointF midHip = (J[kLeftHip] + J[kRightHip]) / 2;
    {
        // The body line, without the parts that lie under an arm or leg
        // (from the side the arm hangs over the middle of the body).
        const QPointF a = J[kNeck] + (midHip - J[kNeck]) * 0.15, b = midHip - (midHip - J[kNeck]) * 0.1;
        QList<QPointF> line;
        const int steps = std::max(2, int(length(b - a)));
        for (int k = 0; k <= steps; ++k) {
            const QPointF q = a + (b - a) * (double(k) / steps);
            bool underLimb = false;
            for (int i = 0; i < 4 && !underLimb; ++i) {
                const Limb& l = limbs[i];
                underLimb = std::min(segmentDistance(q, l.root, l.joint), segmentDistance(q, l.joint, l.endReach)) <=
                                l.width * 0.7 ||
                            length(q - l.end) <= l.endRadius * 0.4;
            }
            if (!underLimb) // single points, kept apart by a gap mark
                line << q << q << QPointF(qQNaN(), qQNaN());
        }
        if (line.isEmpty())
            line << a << b;
        seeds << line;
    }
    // Below the hips the body does not reach into the legs (it would creep
    // down their outlines).
    const double pelvis = std::max(J[kLeftHip].y(), J[kRightHip].y()) + wL * 0.8;
    // An arm held out (T-pose, TD-046): the body ends at that shoulder.
    double outerLeft = -1e9, outerRight = 1e9;
    if (facing == 0) {
        auto heldOut = [&](int shoulder, int elbow, int side) {
            const QPointF v = J[elbow] - J[shoulder];
            return qRadiansToDegrees(std::atan2(side * v.x(), v.y())) > 35.0;
        };
        if (heldOut(kLeftShoulder, kLeftElbow, -1))
            outerLeft = J[kLeftShoulder].x() - wA * 0.2;
        if (heldOut(kRightShoulder, kRightElbow, 1))
            outerRight = J[kRightShoulder].x() + wA * 0.2;
    }
    auto beyondShoulders = [outerLeft, outerRight](const QPointF& p) {
        return p.x() < outerLeft || p.x() > outerRight;
    };
    allowed << [&limbs, pelvis, beyondShoulders](const QPointF& p) {
        if (beyondShoulders(p))
            return 0.f;
        if (p.y() <= pelvis)
            return 1.f;
        for (int i = 2; i < 4; ++i) {
            const Limb& l = limbs[i];
            if (std::min(segmentDistance(p, l.root, l.joint), segmentDistance(p, l.joint, l.endReach)) <=
                l.width * 1.7)
                return 0.f;
        }
        return 1.f;
    };
    // A part's line does not start on an arm (a hand resting on the hip
    // would otherwise go with the leg or the body); arms win.
    for (int r = 0; r < seeds.size(); ++r) {
        QList<QPointF> kept;
        const QList<QPointF>& line = seeds.at(r);
        for (int i = 0; i + 1 < line.size(); ++i) {
            const QPointF a = line.at(i), b = line.at(i + 1);
            if (std::isnan(a.x()) || std::isnan(b.x()))
                continue;
            const int steps = std::max(1, int(std::ceil(length(b - a))));
            for (int k = 0; k <= steps; ++k) {
                const QPointF q = a + (b - a) * (double(k) / steps);
                bool onOther = false;
                for (int o = 0; o < 2 && !onOther; ++o) {
                    if (o == r || seeds.at(o).isEmpty())
                        continue;
                    const Limb& l = limbs[o];
                    onOther = std::min(segmentDistance(q, l.root, l.joint), segmentDistance(q, l.joint, l.endReach)) <=
                                  l.width * 0.7 ||
                              length(q - l.end) <= l.endRadius * 0.5;
                }
                if (!onOther)
                    kept << q << q << QPointF(qQNaN(), qQNaN());
            }
        }
        if (!kept.isEmpty())
            seeds[r] = kept;
    }
    // Each arm first takes what lies inside its own outline: from its line,
    // through neighbouring pixels of about the same colour (sleeve, hand),
    // within its reach. Then everything else between the neck and the hips
    // that is not on an arm or leg starts as body, so the body keeps what
    // lies beside or behind an arm (the back from the side, a belt under a
    // hand).
    std::vector<qint8> preset(size_t(w) * h, -1);
    auto colourStep = [&](size_t a, size_t b) {
        const QRgb p = reinterpret_cast<const QRgb*>(img.constScanLine(int(a / w)))[a % w];
        const QRgb q = reinterpret_cast<const QRgb*>(img.constScanLine(int(b / w)))[b % w];
        return std::max({std::abs(qRed(p) - qRed(q)), std::abs(qGreen(p) - qGreen(q)), std::abs(qBlue(p) - qBlue(q))});
    };
    bool armFlooded[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
        if (seeds.at(i).isEmpty())
            continue;
        std::vector<int> todo, taken;
        const QList<QPointF>& line = seeds.at(i);
        for (int s = 0; s + 1 < line.size(); ++s) {
            const QPointF a = line.at(s), b = line.at(s + 1);
            if (std::isnan(a.x()) || std::isnan(b.x()))
                continue;
            const int steps = std::max(1, int(std::ceil(length(b - a))));
            for (int k = 0; k <= steps; ++k) {
                const QPointF q = a + (b - a) * (double(k) / steps);
                const int x = int(q.x()), y = int(q.y());
                if (x >= 0 && y >= 0 && x < w && y < h && qAlpha(img.pixel(x, y)) > 8 &&
                    preset[size_t(y) * w + x] < 0) {
                    preset[size_t(y) * w + x] = qint8(i);
                    todo.push_back(y * w + x);
                }
            }
        }
        // Within the arm's usual thickness and hand, and not at the shoulder
        // (where sleeve and shirt are often one piece of cloth).
        const Limb& arm = limbs[i];
        auto inArm = [&](const QPointF& p) {
            const double d =
                std::min(segmentDistance(p, arm.root, arm.joint), segmentDistance(p, arm.joint, arm.endReach));
            return (d <= arm.width || length(p - arm.end) <= arm.endRadius * 0.7) && length(p - arm.root) > wA;
        };
        size_t zone = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x)
                zone += (qAlpha(img.pixel(x, y)) > 8 && inArm(QPointF(x + 0.5, y + 0.5))) ? 1 : 0;
        }
        taken = todo;
        while (!todo.empty()) {
            const int at = todo.back();
            todo.pop_back();
            const int x = at % w, y = at / w;
            const int nb[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
            for (const auto& n : nb) {
                if (n[0] < 0 || n[1] < 0 || n[0] >= w || n[1] >= h)
                    continue;
                const size_t m = size_t(n[1]) * w + n[0];
                if (preset[m] >= 0 || qAlpha(img.pixel(n[0], n[1])) <= 8 || colourStep(size_t(at), m) > 28 ||
                    !inArm(QPointF(n[0] + 0.5, n[1] + 0.5)))
                    continue;
                preset[m] = qint8(i);
                todo.push_back(int(m));
                taken.push_back(int(m));
            }
        }
        // The fill cannot spill far: it stays within the arm's usual
        // thickness and away from the shoulder. An arm held out on its own
        // (T-pose) fills nearly all of that, rightly.
        (void)zone;
        armFlooded[i] = !taken.empty();
    }
    // Near an arm's own area (its outline around it) is not body for sure.
    std::vector<char> nearArm(size_t(w) * h, 0);
    {
        const int r = std::max(3, int(std::lround(wA * 0.4)));
        std::vector<char> rows(size_t(w) * h, 0);
        for (int y = 0; y < h; ++y) {
            int last = -1000000;
            for (int x = 0; x < w; ++x) {
                if (preset[size_t(y) * w + x] == 0 || preset[size_t(y) * w + x] == 1)
                    last = x;
                rows[size_t(y) * w + x] = x - last <= r;
            }
            last = 1000000;
            for (int x = w - 1; x >= 0; --x) {
                if (preset[size_t(y) * w + x] == 0 || preset[size_t(y) * w + x] == 1)
                    last = x;
                rows[size_t(y) * w + x] |= last - x <= r;
            }
        }
        for (int x = 0; x < w; ++x) {
            int last = -1000000;
            for (int y = 0; y < h; ++y) {
                if (rows[size_t(y) * w + x])
                    last = y;
                nearArm[size_t(y) * w + x] = y - last <= r;
            }
            last = 1000000;
            for (int y = h - 1; y >= 0; --y) {
                if (rows[size_t(y) * w + x])
                    last = y;
                nearArm[size_t(y) * w + x] |= last - y <= r;
            }
        }
    }
    {
        const double top = J[kNeck].y() + wA * 0.5;
        const double bottom = std::min(J[kLeftHip].y(), J[kRightHip].y()) - wL * 0.3;
        for (int y = std::max(0, int(top)); y < std::min(h, int(bottom)); ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t at = size_t(y) * w + x;
                if (preset[at] >= 0 || nearArm[at] || qAlpha(img.pixel(x, y)) <= 8 ||
                    beyondShoulders(QPointF(x + 0.5, y + 0.5)))
                    continue;
                const QPointF p(x + 0.5, y + 0.5);
                bool onLimb = false;
                for (int i = 0; i < 4 && !onLimb; ++i) {
                    if (seeds.at(i).isEmpty())
                        continue;
                    const Limb& l = limbs[i];
                    const double near = (i < 2 && !armFlooded[i]) ? 1.3 : 0.7;
                    onLimb = std::min(segmentDistance(p, l.root, l.joint), segmentDistance(p, l.joint, l.endReach)) <=
                                 l.width * near ||
                             length(p - l.end) <= l.endRadius * (i < 2 ? 0.6 : 0.4);
                }
                if (!onLimb)
                    preset[at] = 4;
            }
        }
    }
    std::vector<qint8> region = growRegions(img, seeds, allowed, preset);
    // Smooth the borders: each pixel takes the region most of its
    // neighbours have (no jagged cuts or thin strips left behind).
    {
        const int r = std::clamp(int(std::lround(wA * 0.25)), 2, 4);
        std::vector<qint8> smooth = region;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const size_t at = size_t(y) * w + x;
                if (region[at] < 0)
                    continue;
                int counts[5] = {0, 0, 0, 0, 0};
                for (int yy = std::max(0, y - r); yy <= std::min(h - 1, y + r); ++yy) {
                    for (int xx = std::max(0, x - r); xx <= std::min(w - 1, x + r); ++xx) {
                        const qint8 v = region[size_t(yy) * w + xx];
                        if (v >= 0)
                            ++counts[v];
                    }
                }
                smooth[at] = qint8(std::max_element(counts, counts + 5) - counts);
            }
        }
        region.swap(smooth);
    }

    std::vector<quint16> mask(size_t(w) * h, 0);
    for (int y = 0; y < h; ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            if (qAlpha(line[x]) <= 8)
                continue;
            const QPointF p(x + 0.5, y + 0.5);
            Bone bone = Bone::Torso;
            const int r = region[size_t(y) * w + x];
            if (r >= 0 && r < 4) {
                const Limb& l = limbs[r];
                bone = segmentDistance(p, l.root, l.joint) < segmentDistance(p, l.joint, l.endReach) ? l.upper
                                                                                                    : l.lower;
            } else if (r < 0) {
                // Not joined to the rest: the nearest limb close by, else the body.
                double best = 1.0;
                for (const Limb& l : limbs) {
                    const double du = segmentDistance(p, l.root, l.joint);
                    const double dl = segmentDistance(p, l.joint, l.endReach);
                    const double score = std::min(std::min(du, dl) / l.width, length(p - l.end) / l.endRadius);
                    if (score <= best) {
                        best = score;
                        bone = du < dl ? l.upper : l.lower;
                    }
                }
            }
            if (bone == Bone::Torso && p.y() < J[kNeck].y())
                bone = Bone::Head;
            quint16 m = bit(bone);
            // Round areas around the joints belong to both parts.
            auto share = [&](const QPointF& c, double r, Bone a, Bone b) {
                if ((m & (bit(a) | bit(b))) && length(p - c) <= r)
                    m |= bit(a) | bit(b);
            };
            share(J[kNeck], neckRadius, Bone::Torso, Bone::Head);
            // At a shoulder the body keeps only what lies on its own side:
            // an arm held out (T-pose) leaves no stub of sleeve when lowered.
            auto shareShoulder = [&](const QPointF& c, Bone arm, int side) {
                if (!(m & (bit(Bone::Torso) | bit(arm))) || length(p - c) > wA * 1.15)
                    return;
                m |= bit(arm);
                if (facing != 0 || (p.x() - c.x()) * side <= wA * 0.2)
                    m |= bit(Bone::Torso);
                else
                    m &= quint16(~bit(Bone::Torso));
            };
            shareShoulder(J[kLeftShoulder], Bone::LeftUpperArm, -1);
            shareShoulder(J[kRightShoulder], Bone::RightUpperArm, 1);
            share(J[kLeftElbow], wA * 1.05, Bone::LeftUpperArm, Bone::LeftForearm);
            share(J[kRightElbow], wA * 1.05, Bone::RightUpperArm, Bone::RightForearm);
            share(J[kLeftHip], wL * 1.15, Bone::Torso, Bone::LeftThigh);
            share(J[kRightHip], wL * 1.15, Bone::Torso, Bone::RightThigh);
            share(J[kLeftKnee], wL * 1.05, Bone::LeftThigh, Bone::LeftShin);
            share(J[kRightKnee], wL * 1.05, Bone::RightThigh, Bone::RightShin);
            mask[size_t(y) * w + x] = m;
        }
    }

    // Thin scraps the body got from an arm's edge (a line along an arm held
    // out, a few pixels) are dropped: the arm piece has them.
    {
        const quint16 armBits = bit(Bone::LeftUpperArm) | bit(Bone::LeftForearm) | bit(Bone::RightUpperArm) |
                                bit(Bone::RightForearm);
        const quint16 limbBits = armBits | bit(Bone::LeftThigh) | bit(Bone::RightThigh) | bit(Bone::LeftShin) |
                                 bit(Bone::RightShin);
        std::vector<quint16> cleaned = mask;
        const int r = 3;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const quint16 m = mask[size_t(y) * w + x];
                if (!(m & bit(Bone::Torso)) || (m & limbBits))
                    continue;
                int body = 0, near = 0;
                for (int yy = std::max(0, y - r); yy <= std::min(h - 1, y + r); ++yy) {
                    for (int xx = std::max(0, x - r); xx <= std::min(w - 1, x + r); ++xx) {
                        const quint16 n = mask[size_t(yy) * w + xx];
                        body += (n & bit(Bone::Torso)) ? 1 : 0;
                        near += (n & armBits) ? 1 : 0;
                    }
                }
                // Mostly arm around it and little body: a scrap.
                if (near > 0 && body < (2 * r + 1) * (2 * r + 1) / 3)
                    cleaned[size_t(y) * w + x] = quint16(m & ~bit(Bone::Torso));
            }
        }
        mask.swap(cleaned);
    }

    // The body behind an arm or hand that lay over it: filled in from the
    // body on both sides, along the row or else along the column.
    QImage torso = img;
    const int span = int(std::ceil(wA * 5));
    const quint16 arms = bit(Bone::LeftUpperArm) | bit(Bone::LeftForearm) | bit(Bone::RightUpperArm) |
                         bit(Bone::RightForearm);
    constexpr quint16 kFilled = quint16(1u << 15);
    const quint16 thighs = bit(Bone::LeftThigh) | bit(Bone::RightThigh);
    // Along a column the thighs count as body too (from the side an arm
    // hangs over the hip).
    bool columns = false;
    auto isBody = [&](int x, int y) {
        const quint16 m = mask[size_t(y) * w + x];
        return (m & bit(Bone::Torso)) != 0 || (columns && (m & thighs) && !(m & arms));
    };
    // The cloth colour a little inside the body, past its outline: the
    // middle (by brightness) of the body pixels 3–12 steps further in.
    const int deep = std::max(12, int(std::lround(wA * 0.6)));
    auto sample = [&](int x, int y, int sx, int sy) {
        std::vector<QRgb> found;
        for (int i = 1; i <= deep; ++i) {
            const int nx = x + sx * i, ny = y + sy * i;
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || !isBody(nx, ny))
                break;
            if (i >= 3)
                found.push_back(reinterpret_cast<const QRgb*>(img.constScanLine(ny))[nx]);
        }
        if (found.empty())
            return QColor::fromRgba(reinterpret_cast<const QRgb*>(img.constScanLine(y))[x]);
        std::sort(found.begin(), found.end(), [](QRgb a, QRgb b) { return qGray(a) < qGray(b); });
        return QColor::fromRgba(found[found.size() / 2]);
    };
    const double armReach = std::max(length(J[kLeftShoulder] - J[kLeftElbow]) + length(J[kLeftElbow] - J[kLeftHand]),
                                     length(J[kRightShoulder] - J[kRightElbow]) +
                                         length(J[kRightElbow] - J[kRightHand]));
    const int columnSpan = std::max(span, int(std::ceil(armReach * 1.2)));
    auto fill = [&](int x, int y, int sx, int sy, int limit = 0) {
        const int reach = limit > 0 ? limit : sy != 0 ? columnSpan : span;
        int a = -1, b = -1; // steps to the body before and after
        for (int k = 1; k <= reach && a < 0; ++k) {
            const int px = x - sx * k, py = y - sy * k;
            if (px < 0 || py < 0 || px >= w || py >= h)
                break;
            a = isBody(px, py) ? k : -1;
        }
        for (int k = 1; k <= reach && b < 0; ++k) {
            const int px = x + sx * k, py = y + sy * k;
            if (px < 0 || py < 0 || px >= w || py >= h)
                break;
            b = isBody(px, py) ? k : -1;
        }
        if (a < 0 || b < 0)
            return false;
        const QColor ca = sample(x - sx * a, y - sy * a, -sx, -sy), cb = sample(x + sx * b, y + sy * b, sx, sy);
        // Across a row the two sides are usually the same cloth: blend.
        // Down a column they are often different (shirt above, trousers
        // below): take the nearer one.
        const double t = sx != 0 ? double(a) / double(a + b) : (a <= b ? 0.0 : 1.0);
        reinterpret_cast<QRgb*>(torso.scanLine(y))[x] =
            qRgba(int(ca.red() + (cb.red() - ca.red()) * t), int(ca.green() + (cb.green() - ca.green()) * t),
                  int(ca.blue() + (cb.blue() - ca.blue()) * t), 255);
        mask[size_t(y) * w + x] |= kFilled;
        return true;
    };
    std::vector<char> rowFilled(size_t(w) * h, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const quint16 m = mask[size_t(y) * w + x];
            if (!(m & bit(Bone::Torso)) && (m & arms))
                rowFilled[size_t(y) * w + x] = fill(x, y, 1, 0) ? 1 : 0;
        }
    }
    columns = true;
    // Only over the body: there is body to the left and right too (an arm
    // hanging beside the body is not filled in).
    auto between = [&](int x, int y) {
        bool left = false, right = false;
        for (int k = 1; k <= columnSpan && !left && x - k >= 0; ++k)
            left = isBody(x - k, y);
        for (int k = 1; k <= columnSpan && !right && x + k < w; ++k)
            right = isBody(x + k, y);
        return left && right;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const quint16 m = mask[size_t(y) * w + x];
            if ((m & bit(Bone::Torso)) || !(m & arms) || rowFilled[size_t(y) * w + x])
                continue;
            // Over the body, or a short gap (where a hand lay on the hip).
            if (!(between(x, y) && fill(x, y, 0, 1)))
                fill(x, y, 0, 1, int(std::ceil(wA * 1.5)));
        }
    }
    // Soften the filled-in places so rows and columns do not show as stripes.
    for (int pass = 0; pass < 2; ++pass) {
        const QImage before = torso;
        const int r = 3;
        for (int y = 0; y < h; ++y) {
            auto* line = reinterpret_cast<QRgb*>(torso.scanLine(y));
            for (int x = 0; x < w; ++x) {
                if (!(mask[size_t(y) * w + x] & kFilled))
                    continue;
                int sr = 0, sg = 0, sb = 0, n = 0;
                for (int yy = std::max(0, y - r); yy <= std::min(h - 1, y + r); ++yy) {
                    const auto* b = reinterpret_cast<const QRgb*>(before.constScanLine(yy));
                    for (int xx = std::max(0, x - r); xx <= std::min(w - 1, x + r); ++xx) {
                        if (!(mask[size_t(yy) * w + xx] & kFilled))
                            continue;
                        sr += qRed(b[xx]);
                        sg += qGreen(b[xx]);
                        sb += qBlue(b[xx]);
                        ++n;
                    }
                }
                if (n > 0)
                    line[x] = qRgba(sr / n, sg / n, sb / n, 255);
            }
        }
    }

    for (int b = 0; b < kBoneCount; ++b) {
        const Bone bone = Bone(b);
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y) {
            const quint16* row = mask.data() + size_t(y) * w;
            for (int x = 0; x < w; ++x) {
                const bool in = (row[x] & bit(bone)) || (bone == Bone::Torso && (row[x] & kFilled));
                if (in) {
                    x0 = std::min(x0, x);
                    x1 = std::max(x1, x);
                    y0 = std::min(y0, y);
                    y1 = std::max(y1, y);
                }
            }
        }
        if (x1 < 0)
            continue;
        RigPiece piece;
        piece.bone = bone;
        piece.topLeft = QPoint(x0, y0);
        piece.image = QImage(x1 - x0 + 1, y1 - y0 + 1, QImage::Format_ARGB32);
        piece.image.fill(Qt::transparent);
        const QImage& src = bone == Bone::Torso ? torso : img;
        for (int y = y0; y <= y1; ++y) {
            const quint16* row = mask.data() + size_t(y) * w;
            const auto* s = reinterpret_cast<const QRgb*>(src.constScanLine(y));
            auto* d = reinterpret_cast<QRgb*>(piece.image.scanLine(y - y0));
            for (int x = x0; x <= x1; ++x) {
                if ((row[x] & bit(bone)) || (bone == Bone::Torso && (row[x] & kFilled)))
                    d[x - x0] = s[x];
            }
        }
        out.pieces << piece;
    }
    // Hidden far limbs: a darker copy of the near ones.
    auto copyDarker = [&](Bone from, Bone to) {
        const RigPiece* src = out.piece(from);
        if (!src)
            return;
        RigPiece copy = *src;
        copy.bone = to;
        copy.image = src->image.copy();
        for (int y = 0; y < copy.image.height(); ++y) {
            auto* d = reinterpret_cast<QRgb*>(copy.image.scanLine(y));
            for (int x = 0; x < copy.image.width(); ++x)
                d[x] = qRgba(qRed(d[x]) * 4 / 5, qGreen(d[x]) * 4 / 5, qBlue(d[x]) * 4 / 5, qAlpha(d[x]));
        }
        out.pieces << copy;
    };
    if (farArmHidden) {
        copyDarker(Bone::RightUpperArm, Bone::LeftUpperArm);
        copyDarker(Bone::RightForearm, Bone::LeftForearm);
    }
    if (farLegHidden) {
        copyDarker(Bone::RightThigh, Bone::LeftThigh);
        copyDarker(Bone::RightShin, Bone::LeftShin);
    }
    // Each arm and leg also as one picture, for bending smoothly (TD-045).
    struct Pair {
        Bone upper, lower;
        int root, joint, end;
        double width;
    };
    for (const Pair& pr : {Pair{Bone::LeftUpperArm, Bone::LeftForearm, kLeftShoulder, kLeftElbow, kLeftHand, wA},
                           Pair{Bone::RightUpperArm, Bone::RightForearm, kRightShoulder, kRightElbow, kRightHand, wA},
                           Pair{Bone::LeftThigh, Bone::LeftShin, kLeftHip, kLeftKnee, kLeftFoot, wL},
                           Pair{Bone::RightThigh, Bone::RightShin, kRightHip, kRightKnee, kRightFoot, wL}}) {
        const RigPiece* a = out.piece(pr.upper);
        const RigPiece* b = out.piece(pr.lower);
        if (!a || !b)
            continue;
        const QRect area = QRect(a->topLeft, a->image.size()).united(QRect(b->topLeft, b->image.size()));
        RigLimb limb;
        limb.upper = pr.upper;
        limb.lower = pr.lower;
        limb.topLeft = area.topLeft();
        limb.image = QImage(area.size(), QImage::Format_ARGB32_Premultiplied);
        limb.image.fill(Qt::transparent);
        QPainter lp(&limb.image);
        lp.setCompositionMode(QPainter::CompositionMode_Source);
        lp.drawImage(a->topLeft - area.topLeft(), a->image);
        lp.setCompositionMode(QPainter::CompositionMode_SourceOver);
        lp.drawImage(b->topLeft - area.topLeft(), b->image);
        lp.end();
        limb.root = J[pr.root];
        limb.joint = J[pr.joint];
        limb.end = J[pr.end];
        limb.width = pr.width;
        out.limbs << limb;
    }
    return out;
}

namespace {

/// The affine transform that maps triangle a onto triangle b.
QTransform triangleMap(const QPointF a[3], const QPointF b[3])
{
    const double x1 = a[1].x() - a[0].x(), y1 = a[1].y() - a[0].y();
    const double x2 = a[2].x() - a[0].x(), y2 = a[2].y() - a[0].y();
    const double det = x1 * y2 - x2 * y1;
    if (std::abs(det) < 1e-9)
        return QTransform::fromTranslate(b[0].x() - a[0].x(), b[0].y() - a[0].y());
    const double u1 = b[1].x() - b[0].x(), v1 = b[1].y() - b[0].y();
    const double u2 = b[2].x() - b[0].x(), v2 = b[2].y() - b[0].y();
    // [m11 m21; m12 m22] * (x, y) = (u, v)
    const double m11 = (u1 * y2 - u2 * y1) / det, m21 = (u2 * x1 - u1 * x2) / det;
    const double m12 = (v1 * y2 - v2 * y1) / det, m22 = (v2 * x1 - v1 * x2) / det;
    const double dx = b[0].x() - (m11 * a[0].x() + m21 * a[0].y());
    const double dy = b[0].y() - (m12 * a[0].x() + m22 * a[0].y());
    return QTransform(m11, m12, m21, m22, dx, dy);
}

/// Draws an arm or leg bent smoothly at its middle joint: rigid on each
/// side of the line that halves the joint's angle, and through a mesh
/// around the joint whose points move with a blend of the two parts.
void paintLimb(QPainter& p, const RigLimb& l, const QTransform& upper, const QTransform& lower,
               const QTransform& toScreen)
{
    const QPointF du = l.root - l.joint, dl = l.end - l.joint;
    const double lu = std::hypot(du.x(), du.y()), ll = std::hypot(dl.x(), dl.y());
    // Not bent (the two parts move together): one picture is enough.
    const QTransform relative = lower * upper.inverted();
    const bool straight = std::abs(relative.m11() - 1) < 1e-4 && std::abs(relative.m12()) < 1e-4 &&
                          std::abs(relative.dx()) < 0.05 && std::abs(relative.dy()) < 0.05;
    if (lu < 1 || ll < 1 || straight) {
        p.setWorldTransform(upper * toScreen);
        p.drawImage(l.topLeft, l.image);
        return;
    }
    // The line halving the joint's angle; its normal points to the lower side.
    QPointF bis = du / lu + dl / ll;
    if (std::hypot(bis.x(), bis.y()) < 1e-6)
        bis = QPointF(-du.y() / lu, du.x() / lu); // straight limb: across it
    bis /= std::hypot(bis.x(), bis.y());
    QPointF normal(-bis.y(), bis.x());
    if (normal.x() * dl.x() + normal.y() * dl.y() < 0)
        normal = -normal;
    const double band = l.width * 1.1;
    const double R = std::max(l.width * 2.6, band * 2.0);
    const double big = (l.image.width() + l.image.height()) * 2.0 + 1000;
    const QRectF square(l.joint.x() - R, l.joint.y() - R, 2 * R, 2 * R);
    QPainterPath around;
    around.addRect(square);
    const QPointF along = bis * big, across = normal * big;
    auto halfPlane = [&](double sign) {
        QPainterPath h;
        h.addPolygon(QPolygonF{l.joint + along, l.joint + along + across * sign, l.joint - along + across * sign,
                               l.joint - along});
        h.closeSubpath();
        return h.subtracted(around);
    };
    // Rigid parts, away from the joint.
    p.setWorldTransform(upper * toScreen);
    p.setClipPath(halfPlane(-1.0));
    p.drawImage(l.topLeft, l.image);
    p.setWorldTransform(lower * toScreen);
    p.setClipPath(halfPlane(1.0));
    p.drawImage(l.topLeft, l.image);
    p.setClipping(false);
    // Around the joint: a mesh.
    constexpr int n = 6;
    QPointF src[n + 1][n + 1], dst[n + 1][n + 1];
    for (int i = 0; i <= n; ++i) {
        for (int j = 0; j <= n; ++j) {
            const QPointF v(square.left() + square.width() * j / n, square.top() + square.height() * i / n);
            const double s = (v.x() - l.joint.x()) * normal.x() + (v.y() - l.joint.y()) * normal.y();
            const double t = std::clamp((s + band) / (2 * band), 0.0, 1.0);
            const double w = t * t * (3 - 2 * t);
            src[i][j] = v;
            dst[i][j] = upper.map(v) * (1 - w) + lower.map(v) * w;
        }
    }
    const QRectF imageRect(l.topLeft, l.image.size());
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            const QRectF cell(src[i][j], src[i + 1][j + 1]);
            if (!cell.intersects(imageRect))
                continue;
            for (int k = 0; k < 2; ++k) {
                const QPointF a[3] = {src[i][j], k == 0 ? src[i][j + 1] : src[i + 1][j + 1], src[i + 1][k == 0 ? j + 1 : j]};
                const QPointF b[3] = {dst[i][j], k == 0 ? dst[i][j + 1] : dst[i + 1][j + 1], dst[i + 1][k == 0 ? j + 1 : j]};
                // Each triangle a little bigger, so no hairline shows between them.
                const QPointF c = (a[0] + a[1] + a[2]) / 3.0;
                QPolygonF tri;
                for (const QPointF& q : a)
                    tri << c + (q - c) * 1.04;
                p.setWorldTransform(triangleMap(a, b) * toScreen);
                QPainterPath clip;
                clip.addPolygon(tri);
                p.setClipPath(clip);
                // A few pixels more than the triangle, so smoothing at the
                // edge of the piece drawn does not fade the triangle's edge.
                const QRectF part = tri.boundingRect().adjusted(-3, -3, 3, 3).intersected(imageRect).toAlignedRect();
                p.drawImage(part, l.image, part.translated(-l.topLeft));
            }
        }
    }
    p.setClipping(false);
}

} // namespace

RigPieces rigPiecesFor(const QImage& image, const CharacterPicture& picture)
{
    static QMutex mutex;
    static QCache<QString, RigPieces> cache(256 * 1024); // KB
    QString key = QString::number(image.cacheKey()) + QLatin1Char('/') + QString::number(picture.facing);
    for (const QPointF& j : picture.joints)
        key += QStringLiteral("/%1,%2").arg(j.x(), 0, 'f', 5).arg(j.y(), 0, 'f', 5);
    {
        QMutexLocker lock(&mutex);
        if (const RigPieces* found = cache.object(key))
            return *found;
    }
    RigPieces pieces = cutRigPieces(image, jointPixels(picture, image.size()), picture.facing);
    qint64 bytes = 0;
    for (const RigPiece& p : pieces.pieces)
        bytes += p.image.sizeInBytes();
    QMutexLocker lock(&mutex);
    cache.insert(key, new RigPieces(pieces), int(std::max<qint64>(1, bytes / 1024)));
    return pieces;
}

std::array<QTransform, kBoneCount> boneTransforms(const QList<QPointF>& J, int facing, const Pose& pose,
                                                  const QPointF& offset)
{
    std::array<QTransform, kBoneCount> t;
    const QTransform move = QTransform::fromTranslate(offset.x(), offset.y());
    t.fill(move);
    if (J.size() != kRigJointCount)
        return t;
    // Turns as the app's own characters bend (see armFor / legFor): from
    // the front a positive angle moves a limb outward; from the side a
    // positive shoulder or hip moves it forward, a negative elbow bends
    // the forearm forward and a negative knee bends the shin back.
    const double f = facing > 0 ? 1.0 : -1.0;
    auto upperTurn = [&](double angle, int side) { return facing == 0 ? -side * angle : -f * angle; };
    auto elbowTurn = [&](double angle, int side) { return facing == 0 ? -side * angle : f * angle; };
    auto kneeTurn = [&](double angle, int side) { return facing == 0 ? -side * angle : -f * angle; };

    t[int(Bone::Head)] = rotateAbout(J[kNeck], pose.headTilt) * move;

    struct Arm {
        Bone upper, lower;
        int shoulder, elbow, side;
        double a1, a2;
    };
    for (const Arm& a : {Arm{Bone::LeftUpperArm, Bone::LeftForearm, kLeftShoulder, kLeftElbow, -1, pose.leftShoulder,
                             pose.leftElbow},
                         Arm{Bone::RightUpperArm, Bone::RightForearm, kRightShoulder, kRightElbow, 1,
                             pose.rightShoulder, pose.rightElbow}}) {
        // An arm drawn held out (a T-pose picture) hangs down when the pose
        // says nothing: the turn counts from a hanging arm, about 10° out
        // like the app's own characters (TD-046).
        double drawn = 0;
        if (facing == 0) {
            const QPointF v = J[a.elbow] - J[a.shoulder];
            drawn = qRadiansToDegrees(std::atan2(a.side * v.x(), v.y()));
        }
        const double rest = drawn > 35.0 ? drawn - 10.0 : 0.0;
        const QTransform upper = rotateAbout(J[a.shoulder], upperTurn(a.a1 - rest, a.side)) * move;
        t[int(a.upper)] = upper;
        t[int(a.lower)] = rotateAbout(J[a.elbow], elbowTurn(a.a2, a.side)) * upper;
    }

    struct Leg {
        Bone upper, lower;
        int hip, knee, foot, side;
        double a1, a2;
    };
    for (const Leg& l : {Leg{Bone::LeftThigh, Bone::LeftShin, kLeftHip, kLeftKnee, kLeftFoot, -1, pose.leftHip,
                             pose.leftKnee},
                         Leg{Bone::RightThigh, Bone::RightShin, kRightHip, kRightKnee, kRightFoot, 1, pose.rightHip,
                             pose.rightKnee}}) {
        const QTransform thighTurn = rotateAbout(J[l.hip], upperTurn(l.a1, l.side));
        const QTransform shinTurn = rotateAbout(J[l.knee], kneeTurn(l.a2, l.side)) * thighTurn;
        if (offset.y() <= 0.5) {
            // Not lowered: the legs move with the body (a hop lifts them).
            t[int(l.upper)] = thighTurn * move;
            t[int(l.lower)] = shinTurn * move;
            continue;
        }
        // Lowered: the foot stays on the ground and the knee bends.
        const QPointF hip = J[l.hip], knee = J[l.knee], foot = J[l.foot];
        const double l1 = length(knee - hip), l2 = length(foot - knee);
        const QPointF hip2 = hip + offset;
        const QPointF target = shinTurn.map(foot) + QPointF(offset.x(), 0);
        QPointF toTarget = target - hip2;
        double d = length(toTarget);
        if (l1 < 1 || l2 < 1 || d < 1e-6) {
            t[int(l.upper)] = thighTurn * move;
            t[int(l.lower)] = shinTurn * move;
            continue;
        }
        const QPointF u = toTarget / d;
        d = std::clamp(d, std::abs(l1 - l2) + 0.5, l1 + l2 - 0.01);
        const double along = (l1 * l1 - l2 * l2 + d * d) / (2 * d);
        const double across = std::sqrt(std::max(0.0, l1 * l1 - along * along));
        QPointF n(-u.y(), u.x());
        // Knees bend outward from the front, forward from the side.
        const double bendSide = facing == 0 ? l.side : f;
        if (n.x() * bendSide < 0)
            n = -n;
        const QPointF knee2 = hip2 + u * along + n * across;
        const QPointF foot2 = hip2 + u * d;
        t[int(l.upper)] = rotateAbout(hip, angleBetween(knee - hip, knee2 - hip2)) *
                          QTransform::fromTranslate(hip2.x() - hip.x(), hip2.y() - hip.y());
        t[int(l.lower)] = rotateAbout(knee, angleBetween(foot - knee, foot2 - knee2)) *
                          QTransform::fromTranslate(knee2.x() - knee.x(), knee2.y() - knee.y());
    }
    return t;
}

void paintRigged(QPainter& p, const QImage& image, const CharacterPicture& picture, const QRectF& rect,
                 const Pose& pose, const std::function<void()>& drawFace)
{
    if (image.isNull() || rect.isEmpty())
        return;
    const RigPieces pieces = rigPiecesFor(image, picture);
    const double sx = rect.width() / image.width(), sy = rect.height() / image.height();
    // Picture pixels to character units.
    const QTransform toUnits(sx, 0, 0, sy, rect.left(), rect.top());
    const QPointF offset(pose.bodyOffset.x() / sx, pose.bodyOffset.y() / sy);
    const QList<QPointF> joints = jointPixels(picture, image.size());
    const std::array<QTransform, kBoneCount> t = boneTransforms(joints, picture.facing, pose, offset);
    const QTransform base = p.worldTransform();

    auto draw = [&](Bone bone) {
        // An arm or leg in one go, bending smoothly at its middle joint.
        if (const RigLimb* limb = pieces.limb(bone)) {
            paintLimb(p, *limb, t[int(limb->upper)], t[int(limb->lower)], toUnits * base);
            return;
        }
        for (const RigLimb& l : pieces.limbs) {
            if (l.lower == bone)
                return; // drawn with its upper part
        }
        const RigPiece* piece = pieces.piece(bone);
        if (!piece)
            return;
        p.setWorldTransform(t[int(bone)] * toUnits * base);
        p.drawImage(piece->topLeft, piece->image);
    };
    auto drawHead = [&] {
        draw(Bone::Head);
        if (drawFace) {
            p.setWorldTransform(toUnits.inverted() * t[int(Bone::Head)] * toUnits * base);
            drawFace();
        }
    };

    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    if (picture.facing == 0) {
        for (Bone b : {Bone::LeftShin, Bone::RightShin, Bone::LeftThigh, Bone::RightThigh, Bone::Torso})
            draw(b);
        drawHead();
        for (Bone b : {Bone::LeftUpperArm, Bone::LeftForearm, Bone::RightUpperArm, Bone::RightForearm})
            draw(b);
    } else {
        // From the side: the far arm and leg behind the body, the near
        // ones in front.
        for (Bone b : {Bone::LeftShin, Bone::LeftThigh, Bone::LeftUpperArm, Bone::LeftForearm, Bone::Torso,
                       Bone::RightShin, Bone::RightThigh})
            draw(b);
        drawHead();
        for (Bone b : {Bone::RightUpperArm, Bone::RightForearm})
            draw(b);
    }
    p.setWorldTransform(base);
    p.restore();
}

QList<QPointF> findTPoseJoints(const QImage& cutOut)
{
    if (cutOut.isNull() || !cutOut.hasAlphaChannel())
        return {};
    const QImage img = cutOut.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width(), h = img.height();
    auto solid = [&](int x, int y) { return qAlpha(reinterpret_cast<const QRgb*>(img.constScanLine(y))[x]) >= 128; };
    // Runs of solid pixels in a row (start, end).
    auto runs = [&](int y) {
        QList<std::pair<int, int>> out;
        int start = -1;
        for (int x = 0; x <= w; ++x) {
            const bool s = x < w && solid(x, y);
            if (s && start < 0)
                start = x;
            if (!s && start >= 0) {
                if (x - start > 1)
                    out << std::pair{start, x - 1};
                start = -1;
            }
        }
        return out;
    };
    int top = -1, bottom = -1, left = w, right = -1;
    for (int y = 0; y < h; ++y) {
        const auto r = runs(y);
        if (r.isEmpty())
            continue;
        if (top < 0)
            top = y;
        bottom = y;
        left = std::min(left, r.first().first);
        right = std::max(right, r.last().second);
    }
    if (top < 0 || bottom - top < 50)
        return {};
    const double H = bottom - top, W = right - left;
    if (W < H * 0.6)
        return {}; // not wide enough for arms held out
    // The arms: rows in the upper half that reach near both sides.
    int armTop = -1, armBottom = -1;
    for (int y = top; y < top + int(H * 0.55); ++y) {
        const auto r = runs(y);
        if (!r.isEmpty() && r.first().first <= left + W * 0.08 && r.last().second >= right - W * 0.08) {
            if (armTop < 0)
                armTop = y;
            armBottom = y;
        }
    }
    // Arms may tilt a little: also count rows reaching one side.
    if (armTop < 0)
        return {};
    const double armY = (armTop + armBottom) / 2.0;
    const double armThick = std::max(4.0, double(armBottom - armTop));
    // The body below the arms: its edges.
    const int bodyY = std::min(bottom, int(armBottom + armThick * 1.5 + H * 0.03));
    const auto bodyRuns = runs(bodyY);
    if (bodyRuns.isEmpty())
        return {};
    std::pair<int, int> body = bodyRuns.first();
    for (const auto& r : bodyRuns) {
        if (r.second - r.first > body.second - body.first)
            body = r;
    }
    const double bodyW = body.second - body.first, centre = (body.first + body.second) / 2.0;
    if (bodyW < W * 0.08 || bodyW > W * 0.7)
        return {};
    // The neck: the narrowest row between the head and the arms.
    double neckY = armTop;
    int narrowest = w;
    for (int y = top + int(H * 0.06); y < armTop; ++y) {
        const auto r = runs(y);
        if (r.isEmpty())
            continue;
        const int width = r.last().second - r.first().first;
        if (width <= narrowest) {
            narrowest = width;
            neckY = y;
        }
    }
    // The legs: from the bottom up, rows with two separate runs.
    auto legRuns = [&](int y) {
        auto r = runs(y);
        r.removeIf([&](const std::pair<int, int>& s) { return s.second - s.first < bodyW * 0.08; });
        return r;
    };
    int crotch = -1;
    for (int y = bottom - int(H * 0.05); y > bodyY; --y) {
        if (legRuns(y).size() >= 2)
            crotch = y;
        else if (crotch >= 0)
            break;
    }
    if (crotch < 0)
        return {};
    auto legCentres = [&](int y, double& l, double& r) {
        const auto rr = legRuns(y);
        if (rr.size() < 2)
            return false;
        l = (rr.first().first + rr.first().second) / 2.0;
        r = (rr.last().first + rr.last().second) / 2.0;
        return true;
    };
    double hipL = 0, hipR = 0, footL = 0, footR = 0, kneeL = 0, kneeR = 0;
    const int hipSample = std::min(bottom, crotch + int(H * 0.03));
    const int footY = bottom - int(H * 0.04);
    if (!legCentres(hipSample, hipL, hipR) || !legCentres(footY, footL, footR))
        return {};
    const double hipY = crotch - H * 0.06;
    const int kneeY = int((hipY + footY) / 2);
    if (!legCentres(kneeY, kneeL, kneeR)) {
        kneeL = (hipL + footL) / 2;
        kneeR = (hipR + footR) / 2;
    }
    // Arm centre line at a column.
    auto armCentre = [&](double x) {
        const int xi = std::clamp(int(x), 0, w - 1);
        int a = -1, b = -1;
        for (int y = std::max(0, armTop - int(armThick)); y <= std::min(h - 1, armBottom + int(armThick)); ++y) {
            if (solid(xi, y)) {
                if (a < 0)
                    a = y;
                b = y;
            }
        }
        return a < 0 ? armY : (a + b) / 2.0;
    };
    // Shoulders: where the arms meet the body's sides, a little above the
    // arm's middle line (the joint sits high in the shoulder).
    const double shoulderL = body.first + bodyW * 0.02, shoulderR = body.second - bodyW * 0.02;
    const double handL = left + W * 0.04, handR = right - W * 0.04;
    const double elbowLX = shoulderL + (handL - shoulderL) * 0.48, elbowRX = shoulderR + (handR - shoulderR) * 0.48;
    QList<QPointF> px(kRigJointCount);
    // Between the chin (the narrowest row) and the top of the arms.
    px[kNeck] = {centre, (neckY + armTop) / 2.0};
    px[kLeftShoulder] = {shoulderL, armCentre(shoulderL - bodyW * 0.1) - armThick * 0.25};
    px[kLeftElbow] = {elbowLX, armCentre(elbowLX)};
    px[kLeftHand] = {handL, armCentre(handL)};
    px[kRightShoulder] = {shoulderR, armCentre(shoulderR + bodyW * 0.1) - armThick * 0.25};
    px[kRightElbow] = {elbowRX, armCentre(elbowRX)};
    px[kRightHand] = {handR, armCentre(handR)};
    px[kLeftHip] = {hipL, hipY};
    px[kLeftKnee] = {kneeL, double(kneeY)};
    px[kLeftFoot] = {footL, double(footY)};
    px[kRightHip] = {hipR, hipY};
    px[kRightKnee] = {kneeR, double(kneeY)};
    px[kRightFoot] = {footR, double(footY)};
    QList<QPointF> out;
    for (const QPointF& p : px)
        out << QPointF(std::clamp(p.x() / w, 0.0, 1.0), std::clamp(p.y() / h, 0.0, 1.0));
    return out;
}

QRectF riggedReach(const CharacterPicture& picture, const QSize& imageSize, const QRectF& rect)
{
    if (!picture.isRigged() || imageSize.isEmpty())
        return rect;
    const QList<QPointF> J = jointPixels(picture, imageSize);
    const double sx = rect.width() / imageSize.width(), sy = rect.height() / imageSize.height();
    const double arm =
        std::max(length(J[kLeftShoulder] - J[kLeftElbow]) + length(J[kLeftElbow] - J[kLeftHand]),
                 length(J[kRightShoulder] - J[kRightElbow]) + length(J[kRightElbow] - J[kRightHand]));
    QRectF reach = rect;
    for (int s : {kLeftShoulder, kRightShoulder}) {
        const QPointF c(rect.left() + J[s].x() * sx, rect.top() + J[s].y() * sy);
        reach = reach.united(QRectF(c.x() - arm * sx, c.y() - arm * sy, 2 * arm * sx, 2 * arm * sy));
    }
    return reach;
}

} // namespace cf::character
