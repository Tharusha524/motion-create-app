#include "ui/audio/AudioTimelineWidget.h"

#include "core/audio/AudioCache.h"
#include "core/audio/AudioMixer.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace cf::ui {

namespace {
constexpr double kMinPpf = 0.2;
constexpr double kMaxPpf = 60.0;
constexpr int kScrollBarHeight = 14;
const QColor kClipColor(0x3F, 0x8E, 0x7A);
const QColor kSelectedClipColor(0x4F, 0x8C, 0xFF);
} // namespace

AudioTimelineWidget::AudioTimelineWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("AudioTimeline"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumHeight(kRulerHeight + kTrackHeight + kScrollBarHeight + 4);
    m_hBar = new QScrollBar(Qt::Horizontal, this);
    connect(m_hBar, &QScrollBar::valueChanged, this, [this] { update(); });
}

void AudioTimelineWidget::setScene(const std::optional<scene::Scene>& scene)
{
    const bool newScene = !scene || !m_scene || scene->id != m_scene->id;
    m_scene = scene;
    if (m_drag == Drag::Move || m_drag == Drag::TrimStart || m_drag == Drag::TrimEnd)
        m_drag = Drag::None;
    // Drop a selection that no longer exists.
    if (m_scene) {
        int t = -1;
        if (!m_clip.isEmpty() && !m_scene->audio.clip(m_clip, &t))
            m_clip.clear();
        const bool trackExists = std::any_of(m_scene->audio.tracks.cbegin(), m_scene->audio.tracks.cend(),
                                             [this](const audio::AudioTrack& tr) { return tr.id == m_track; });
        if (!trackExists)
            m_track = m_scene->audio.tracks.isEmpty() ? QString() : m_scene->audio.tracks.first().id;
    } else {
        m_clip.clear();
        m_track.clear();
    }
    if (newScene)
        m_frame = 0;
    setMinimumHeight(kRulerHeight + kTrackHeight * std::max<qsizetype>(1, m_scene ? m_scene->audio.tracks.size() : 1) +
                     kScrollBarHeight + 4);
    updateScrollBar();
    update();
}

void AudioTimelineWidget::setFps(double fps)
{
    m_fps = std::max(1.0, fps);
    update();
}

void AudioTimelineWidget::setCurrentFrame(int frame)
{
    const int f = std::max(0, frame);
    if (f == m_frame)
        return;
    m_frame = f;
    const double x = xForFrame(f);
    if (x < kHeaderWidth)
        m_hBar->setValue(m_hBar->value() - int(kHeaderWidth - x) - 20);
    else if (x > width() - 10)
        m_hBar->setValue(m_hBar->value() + int(x - width()) + 40);
    update();
    emit currentFrameChanged(m_frame);
}

void AudioTimelineWidget::setSelection(const QString& trackId, const QString& clipId)
{
    if (trackId == m_track && clipId == m_clip)
        return;
    m_track = trackId;
    m_clip = clipId;
    update();
    emit selectionChanged(m_track, m_clip);
}

void AudioTimelineWidget::setPixelsPerFrame(double ppf)
{
    m_ppf = std::clamp(ppf, kMinPpf, kMaxPpf);
    updateScrollBar();
    update();
}

void AudioTimelineWidget::zoomToFit()
{
    const double available = std::max(100, width() - kHeaderWidth - 20);
    setPixelsPerFrame(available / std::max(1, timelineFrames()));
    m_hBar->setValue(0);
}

int AudioTimelineWidget::timelineFrames() const
{
    if (!m_scene)
        return 1;
    return std::max({1, m_scene->animation.durationFrames, m_scene->audio.endFrame(m_fps)});
}

void AudioTimelineWidget::updateScrollBar()
{
    const int content = int(timelineFrames() * m_ppf) + 60;
    const int view = std::max(1, width() - kHeaderWidth);
    m_hBar->setRange(0, std::max(0, content - view));
    m_hBar->setPageStep(view);
    m_hBar->setGeometry(kHeaderWidth, height() - kScrollBarHeight, width() - kHeaderWidth, kScrollBarHeight);
}

void AudioTimelineWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateScrollBar();
}

double AudioTimelineWidget::xForFrame(double frame) const { return kHeaderWidth + 8 + frame * m_ppf - m_hBar->value(); }

double AudioTimelineWidget::frameAtX(double x) const { return (x - kHeaderWidth - 8 + m_hBar->value()) / m_ppf; }

int AudioTimelineWidget::trackAtY(double y) const
{
    if (!m_scene || y < kRulerHeight)
        return -1;
    const int t = int((y - kRulerHeight) / kTrackHeight);
    return t < m_scene->audio.tracks.size() ? t : -1;
}

double AudioTimelineWidget::trackCenterY(int track) const { return kRulerHeight + (track + 0.5) * kTrackHeight; }

QRectF AudioTimelineWidget::clipRect(const QString& clipId) const
{
    if (!m_scene)
        return {};
    int t = -1;
    const audio::AudioClip* c = m_scene->audio.clip(clipId, &t);
    if (!c)
        return {};
    const double x0 = xForFrame(c->startFrame);
    const double x1 = xForFrame(c->startFrame + c->lengthMs * m_fps / 1000.0);
    return QRectF(x0, kRulerHeight + t * kTrackHeight + 4, std::max(3.0, x1 - x0), kTrackHeight - 8);
}

std::optional<std::pair<const audio::AudioClip*, int>> AudioTimelineWidget::clipAt(const QPointF& pos,
                                                                                    QString* trackId) const
{
    const int t = trackAtY(pos.y());
    if (t < 0 || pos.x() < kHeaderWidth)
        return std::nullopt;
    const audio::AudioTrack& track = m_scene->audio.tracks.at(t);
    if (trackId)
        *trackId = track.id;
    // Topmost (last) clip wins where clips overlap.
    for (auto it = track.clips.crbegin(); it != track.clips.crend(); ++it) {
        const QRectF r = clipRect(it->id);
        if (r.adjusted(-2, 0, 2, 0).contains(pos)) {
            int edge = 0;
            if (pos.x() <= r.left() + kEdgeGrip)
                edge = -1;
            else if (pos.x() >= r.right() - kEdgeGrip)
                edge = 1;
            return std::make_pair(&*it, edge);
        }
    }
    return std::nullopt;
}

// --------------------------------------------------------------------------
// Painting
// --------------------------------------------------------------------------

void AudioTimelineWidget::drawClip(QPainter& p, const audio::AudioClip& clip, const QRectF& rect, bool selected) const
{
    const QColor base = selected ? kSelectedClipColor : kClipColor;
    QPainterPath shape;
    shape.addRoundedRect(rect, 4, 4);
    if (clip.isPlaceholder()) {
        // A line still to be recorded: dashed outline, no waveform.
        p.fillPath(shape, QColor(base.red(), base.green(), base.blue(), 45));
        p.setPen(QPen(selected ? base.lighter(150) : base, selected ? 2 : 1, Qt::DashLine));
        p.drawPath(shape);
        p.save();
        p.setClipPath(shape);
        p.setPen(Qt::white);
        p.drawText(rect.adjusted(6, 2, -4, 0), Qt::AlignTop | Qt::AlignLeft, clip.name);
        p.setPen(base.lighter(140));
        p.drawText(rect.adjusted(6, 0, -4, -3), Qt::AlignBottom | Qt::AlignLeft,
                   tr("No sound yet: select it, then Speak or Record"));
        p.restore();
        return;
    }
    p.fillPath(shape, clip.muted ? base.darker(220) : base.darker(160));
    p.setPen(QPen(selected ? base.lighter(150) : base, selected ? 2 : 1));
    p.drawPath(shape);

    // Waveform: each column shows the loudest part of the sound it covers,
    // scaled by the clip's volume and fades.
    const std::vector<float>* peaks = m_peaks ? m_peaks(clip.assetId) : nullptr;
    const double mid = rect.center().y();
    const double half = rect.height() / 2 - 3;
    p.save();
    p.setClipPath(shape);
    if (peaks && !peaks->empty()) {
        p.setPen(clip.muted ? base.lighter(110) : base.lighter(170));
        const double msPerPixel = 1000.0 / (m_fps * m_ppf);
        const int left = std::max(int(rect.left()), kHeaderWidth);
        const int right = std::min(int(rect.right()), width());
        const qint64 peakCount = qint64(peaks->size() / 2);
        for (int x = left; x < right; ++x) {
            const double ms0 = (x - rect.left()) * msPerPixel;
            const double ms1 = ms0 + msPerPixel;
            const qint64 p0 = qint64((clip.inMs + ms0) / 10.0);
            const qint64 p1 = std::max(p0 + 1, qint64((clip.inMs + ms1) / 10.0));
            if (p0 >= peakCount)
                break;
            float lo = 0.0f;
            float hi = 0.0f;
            for (qint64 i = p0; i < std::min(p1, peakCount); ++i) {
                lo = std::min(lo, (*peaks)[size_t(i) * 2]);
                hi = std::max(hi, (*peaks)[size_t(i) * 2 + 1]);
            }
            const double gain = std::min(1.5, audio::clipGainAt(clip, qint64(ms0)) + (clip.muted ? clip.volume : 0));
            p.drawLine(QPointF(x, mid - hi * half * gain), QPointF(x, mid - lo * half * gain));
        }
    } else {
        p.setPen(base.lighter(140));
        p.drawText(rect.adjusted(6, 0, -4, 0), Qt::AlignVCenter | Qt::AlignLeft, tr("Loading sound…"));
    }
    // Fade ramps.
    p.setPen(QPen(QColor(255, 255, 255, 140), 1, Qt::DashLine));
    const double pxPerMs = m_fps * m_ppf / 1000.0;
    if (clip.fadeInMs > 0)
        p.drawLine(QPointF(rect.left(), rect.bottom()), QPointF(rect.left() + clip.fadeInMs * pxPerMs, rect.top()));
    if (clip.fadeOutMs > 0)
        p.drawLine(QPointF(rect.right() - clip.fadeOutMs * pxPerMs, rect.top()), QPointF(rect.right(), rect.bottom()));
    p.setPen(Qt::white);
    QString label = clip.name;
    if (clip.muted)
        label += tr(" (muted)");
    p.drawText(rect.adjusted(6, 2, -4, 0), Qt::AlignTop | Qt::AlignLeft, label);
    p.restore();
}

void AudioTimelineWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    const QPalette pal = palette();
    p.fillRect(rect(), pal.color(QPalette::Base));
    if (!m_scene) {
        p.setPen(pal.color(QPalette::PlaceholderText));
        p.drawText(rect(), Qt::AlignCenter, tr("No scene"));
        return;
    }
    p.setRenderHint(QPainter::Antialiasing, true);
    const int tracks = int(m_scene->audio.tracks.size());
    const int end = m_scene->animation.durationFrames;

    // Area after the end of the scene (sound there is not heard).
    const double endX = xForFrame(end);
    if (endX < width())
        p.fillRect(QRectF(endX, kRulerHeight, width() - endX, height() - kRulerHeight), QColor(0, 0, 0, 60));

    // Track rows.
    for (int t = 0; t < tracks; ++t) {
        const QRectF row(0, kRulerHeight + t * kTrackHeight, width(), kTrackHeight);
        if (t % 2)
            p.fillRect(row, pal.color(QPalette::AlternateBase));
        p.setPen(pal.color(QPalette::Mid));
        p.drawLine(row.bottomLeft(), row.bottomRight());
    }
    p.save();
    p.setClipRect(QRect(kHeaderWidth, kRulerHeight, width() - kHeaderWidth, height() - kRulerHeight - kScrollBarHeight));
    for (int t = 0; t < tracks; ++t) {
        const audio::AudioTrack& track = m_scene->audio.tracks.at(t);
        for (const audio::AudioClip& c : track.clips) {
            if (m_drag != Drag::None && m_drag != Drag::Scrub && c.id == m_dragPreview.id)
                continue; // drawn at its preview place below
            drawClip(p, c, clipRect(c.id), c.id == m_clip);
        }
    }
    if (m_drag != Drag::None && m_drag != Drag::Scrub) {
        int t = 0;
        for (int i = 0; i < tracks; ++i) {
            if (m_scene->audio.tracks.at(i).id == m_dragPreviewTrack)
                t = i;
        }
        const double x0 = xForFrame(m_dragPreview.startFrame);
        const double x1 = xForFrame(m_dragPreview.startFrame + m_dragPreview.lengthMs * m_fps / 1000.0);
        drawClip(p, m_dragPreview, QRectF(x0, kRulerHeight + t * kTrackHeight + 4, std::max(3.0, x1 - x0),
                                          kTrackHeight - 8),
                 true);
    }
    p.restore();

    // Track headers.
    for (int t = 0; t < tracks; ++t) {
        const audio::AudioTrack& track = m_scene->audio.tracks.at(t);
        const QRectF header(0, kRulerHeight + t * kTrackHeight, kHeaderWidth, kTrackHeight);
        p.fillRect(header, track.id == m_track ? pal.color(QPalette::Highlight).darker(130) : pal.color(QPalette::Window));
        p.setPen(pal.color(QPalette::WindowText));
        p.drawText(header.adjusted(10, 6, -6, -6), Qt::AlignTop | Qt::AlignLeft, track.name);
        p.setPen(pal.color(QPalette::PlaceholderText));
        QString info = tr("%1 %").arg(int(std::lround(track.volume * 100)));
        if (track.muted)
            info = tr("Muted");
        p.drawText(header.adjusted(10, 6, -6, -6), Qt::AlignBottom | Qt::AlignLeft, info);
        p.setPen(pal.color(QPalette::Mid));
        p.drawLine(header.topRight(), header.bottomRight());
    }
    if (tracks == 0) {
        p.setPen(pal.color(QPalette::PlaceholderText));
        p.drawText(QRect(kHeaderWidth, kRulerHeight, width() - kHeaderWidth, kTrackHeight), Qt::AlignCenter,
                   tr("No sound yet: add a sound from the list or record one."));
    }

    // Ruler.
    const QRectF ruler(0, 0, width(), kRulerHeight);
    p.fillRect(ruler, pal.color(QPalette::Window));
    p.setPen(pal.color(QPalette::Mid));
    p.drawLine(ruler.bottomLeft(), ruler.bottomRight());
    const double framesPerLabel = std::max(1.0, std::ceil(70.0 / m_ppf / m_fps)) * m_fps; // whole seconds
    const int first = std::max(0, int(frameAtX(kHeaderWidth) / framesPerLabel)) * int(framesPerLabel);
    p.setPen(pal.color(QPalette::WindowText));
    for (double f = first; xForFrame(f) < width(); f += framesPerLabel) {
        const double x = xForFrame(f);
        if (x < kHeaderWidth)
            continue;
        p.drawLine(QPointF(x, kRulerHeight - 6), QPointF(x, kRulerHeight));
        const int seconds = int(std::lround(f / m_fps));
        p.drawText(QPointF(x + 3, kRulerHeight - 8),
                   QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0')));
    }

    // Playhead.
    const double px = xForFrame(m_frame);
    if (px >= kHeaderWidth) {
        p.setPen(QPen(QColor(0xFF, 0x5A, 0x5F), 2));
        p.drawLine(QPointF(px, 0), QPointF(px, height() - kScrollBarHeight));
    }
}

// --------------------------------------------------------------------------
// Mouse and keys
// --------------------------------------------------------------------------

void AudioTimelineWidget::mousePressEvent(QMouseEvent* event)
{
    setFocus(Qt::MouseFocusReason);
    if (!m_scene || event->button() != Qt::LeftButton)
        return;
    const QPointF pos = event->position();
    m_pressPos = pos;
    if (pos.y() < kRulerHeight) {
        if (pos.x() >= kHeaderWidth) {
            m_drag = Drag::Scrub;
            setCurrentFrame(int(std::lround(std::max(0.0, frameAtX(pos.x())))));
        }
        return;
    }
    QString trackId;
    if (auto hit = clipAt(pos, &trackId)) {
        const auto [clip, edge] = *hit;
        setSelection(trackId, clip->id);
        m_dragOriginal = *clip;
        m_dragTrack = trackId;
        m_dragPreview = *clip;
        m_dragPreviewTrack = trackId;
        m_drag = edge < 0 ? Drag::TrimStart : edge > 0 ? Drag::TrimEnd : Drag::Move;
        return;
    }
    const int t = trackAtY(pos.y());
    if (t >= 0)
        setSelection(m_scene->audio.tracks.at(t).id, QString());
}

void AudioTimelineWidget::mouseMoveEvent(QMouseEvent* event)
{
    const QPointF pos = event->position();
    if (m_drag == Drag::None) {
        QString track;
        const auto hit = m_scene ? clipAt(pos, &track) : std::nullopt;
        setCursor(hit && hit->second != 0 ? Qt::SizeHorCursor : hit ? Qt::OpenHandCursor : Qt::ArrowCursor);
        return;
    }
    if (m_drag == Drag::Scrub) {
        setCurrentFrame(int(std::lround(std::max(0.0, frameAtX(pos.x())))));
        return;
    }
    const int deltaFrames = int(std::lround((pos.x() - m_pressPos.x()) / m_ppf));
    const audio::AudioClip& o = m_dragOriginal;
    audio::AudioClip c = o;
    if (m_drag == Drag::Move) {
        c.startFrame = std::max(0, o.startFrame + deltaFrames);
        // Snap to the playhead.
        if (std::abs(xForFrame(c.startFrame) - xForFrame(m_frame)) < 6)
            c.startFrame = m_frame;
        const int t = trackAtY(pos.y());
        m_dragPreviewTrack = t >= 0 ? m_scene->audio.tracks.at(t).id : m_dragTrack;
    } else if (m_drag == Drag::TrimStart) {
        // Moving the left edge: later start, shorter clip, more skipped.
        const qint64 deltaMs = qint64(std::llround(deltaFrames * 1000.0 / m_fps));
        const qint64 minDelta = std::max(-o.inMs, qint64(std::llround(-o.startFrame * 1000.0 / m_fps)));
        const qint64 d = std::clamp(deltaMs, minDelta, o.lengthMs - 50);
        c.inMs = o.inMs + d;
        c.lengthMs = o.lengthMs - d;
        c.startFrame = o.startFrame + int(std::lround(d * m_fps / 1000.0));
        c.fadeInMs = std::min(c.fadeInMs, c.lengthMs - c.fadeOutMs);
    } else if (m_drag == Drag::TrimEnd) {
        const qint64 deltaMs = qint64(std::llround((pos.x() - m_pressPos.x()) / m_ppf * 1000.0 / m_fps));
        c.lengthMs = std::max<qint64>(50, o.lengthMs + deltaMs);
        c.fadeOutMs = std::min(c.fadeOutMs, c.lengthMs - c.fadeInMs);
    }
    m_dragPreview = c;
    update();
}

void AudioTimelineWidget::mouseReleaseEvent(QMouseEvent*)
{
    const Drag drag = m_drag;
    m_drag = Drag::None;
    const audio::AudioClip c = m_dragPreview;
    const audio::AudioClip& o = m_dragOriginal;
    if (drag == Drag::Move && (c.startFrame != o.startFrame || m_dragPreviewTrack != m_dragTrack))
        emit clipMoved(c.id, m_dragPreviewTrack, c.startFrame);
    else if ((drag == Drag::TrimStart || drag == Drag::TrimEnd) && (c.inMs != o.inMs || c.lengthMs != o.lengthMs))
        emit clipTrimmed(c.id, c.startFrame, c.inMs, c.lengthMs);
    update();
}

void AudioTimelineWidget::wheelEvent(QWheelEvent* event)
{
    if (event->modifiers() & Qt::ControlModifier) {
        const double anchor = frameAtX(event->position().x());
        setPixelsPerFrame(m_ppf * std::pow(1.0015, event->angleDelta().y()));
        m_hBar->setValue(int(kHeaderWidth + 8 + anchor * m_ppf - event->position().x()));
    } else {
        m_hBar->setValue(m_hBar->value() - event->angleDelta().y() - event->angleDelta().x());
    }
    event->accept();
}

void AudioTimelineWidget::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        if (!m_clip.isEmpty())
            emit deleteRequested(m_clip);
        return;
    case Qt::Key_Space: emit playToggleRequested(); return;
    case Qt::Key_Home: setCurrentFrame(0); return;
    case Qt::Key_Left: setCurrentFrame(m_frame - (event->modifiers() & Qt::ShiftModifier ? 10 : 1)); return;
    case Qt::Key_Right: setCurrentFrame(m_frame + (event->modifiers() & Qt::ShiftModifier ? 10 : 1)); return;
    default: QWidget::keyPressEvent(event);
    }
}

} // namespace cf::ui
