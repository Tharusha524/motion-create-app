#include "ui/tour/TourOverlay.h"

#include <QEasingCurve>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace cf::ui {

namespace {

constexpr int kRippleMs = 450;
constexpr int kFrameMs = 16;

} // namespace

TourOverlay::TourOverlay(QWidget* window)
    : QWidget(window)
    , m_window(window)
{
    setObjectName(QStringLiteral("TourOverlay"));
    setAttribute(Qt::WA_NoSystemBackground);
    setFocusPolicy(Qt::StrongFocus);
    setGeometry(window->rect());
    window->installEventFilter(this);
    m_cursor = QPoint(width() / 2, height() / 2);

    m_panel = new QFrame(this);
    m_panel->setObjectName(QStringLiteral("TourPanel"));
    m_panel->setStyleSheet(QStringLiteral(
        "#TourPanel { background: rgba(24, 28, 40, 235); border: 1px solid #4F8CFF; border-radius: 10px; }"
        "#TourPanel QLabel { color: #F2F5FA; background: transparent; }"
        "#TourTitle { font-weight: 600; font-size: 11pt; }"
        "#TourPanel QPushButton { padding: 4px 12px; }"));
    auto* layout = new QHBoxLayout(m_panel);
    layout->setContentsMargins(16, 10, 12, 10);
    auto* texts = new QVBoxLayout;
    m_title = new QLabel(m_panel);
    m_title->setObjectName(QStringLiteral("TourTitle"));
    m_text = new QLabel(m_panel);
    m_text->setObjectName(QStringLiteral("TourText"));
    m_text->setWordWrap(true);
    texts->addWidget(m_title);
    texts->addWidget(m_text);
    layout->addLayout(texts, 1);
    m_faster = new QPushButton(tr("Faster"), m_panel);
    m_faster->setObjectName(QStringLiteral("TourFaster"));
    m_faster->setToolTip(tr("Play the tour 2× or 4× as fast"));
    connect(m_faster, &QPushButton::clicked, this, [this] { setSpeed(m_speed >= 4.0 ? 1.0 : m_speed * 2); });
    m_skip = new QPushButton(tr("Skip to end"), m_panel);
    m_skip->setObjectName(QStringLiteral("TourSkip"));
    m_skip->setToolTip(tr("Everything is already built; this only stops the tour (Esc)"));
    connect(m_skip, &QPushButton::clicked, this, &TourOverlay::skip);
    layout->addWidget(m_faster);
    layout->addWidget(m_skip);
    m_panel->hide();

    m_timer.setInterval(kFrameMs);
    connect(&m_timer, &QTimer::timeout, this, &TourOverlay::tick);
    hide();
}

TourOverlay::~TourOverlay()
{
    if (m_window)
        m_window->removeEventFilter(this);
}

void TourOverlay::add(Step step) { m_steps << std::move(step); }

void TourOverlay::moveTo(Target target, int ms)
{
    Step s;
    s.kind = Step::Kind::Move;
    s.target = std::move(target);
    s.ms = ms;
    add(std::move(s));
}

void TourOverlay::click(std::function<void()> action)
{
    Step s;
    s.kind = Step::Kind::Click;
    s.action = std::move(action);
    s.ms = 260;
    add(std::move(s));
}

void TourOverlay::press()
{
    Step s;
    s.kind = Step::Kind::Press;
    s.ms = 180;
    add(std::move(s));
}

void TourOverlay::release(std::function<void()> action)
{
    Step s;
    s.kind = Step::Kind::Release;
    s.action = std::move(action);
    s.ms = 220;
    add(std::move(s));
}

void TourOverlay::caption(const QString& title, const QString& text)
{
    Step s;
    s.kind = Step::Kind::Caption;
    s.title = title;
    s.text = text;
    add(std::move(s));
}

void TourOverlay::wait(int ms)
{
    Step s;
    s.kind = Step::Kind::Wait;
    s.ms = ms;
    add(std::move(s));
}

void TourOverlay::run(std::function<void()> action)
{
    Step s;
    s.kind = Step::Kind::Run;
    s.action = std::move(action);
    add(std::move(s));
}

TourOverlay::Target TourOverlay::centreOf(QWidget* widget) const
{
    return pointIn(widget, [w = QPointer<QWidget>(widget)] { return w ? w->rect().center() : QPoint(); });
}

TourOverlay::Target TourOverlay::pointIn(QWidget* widget, std::function<QPoint()> local) const
{
    return [this, w = QPointer<QWidget>(widget), local = std::move(local)]() -> QPoint {
        if (!w || !m_window || !w->isVisible())
            return m_cursor;
        return mapFrom(m_window, w->mapTo(m_window, local()));
    };
}

QString TourOverlay::captionTitle() const { return m_title->text(); }
QString TourOverlay::captionText() const { return m_text->text(); }

int TourOverlay::scaled(int ms) const { return std::max(0, int(ms / m_speed)); }

void TourOverlay::setSpeed(double speed)
{
    m_speed = std::clamp(speed, 0.25, 64.0);
    m_faster->setText(m_speed <= 1.0 ? tr("Faster") : tr("Faster (%1×)").arg(m_speed, 0, 'g', 2));
}

void TourOverlay::start()
{
    if (m_running || !m_window)
        return;
    m_running = true;
    m_index = -1;
    setGeometry(m_window->rect());
    m_panel->show();
    show();
    raise();
    setFocus();
    m_timer.start();
    next();
}

void TourOverlay::skip()
{
    if (!m_running)
        return;
    // Run what is left so the window ends as if the tour had played out.
    // A click or drop in progress has not run its action yet (it runs when
    // the step ends); a Run step already has.
    const int first = std::max(0, m_index);
    for (int i = first; i < m_steps.size(); ++i) {
        const Step& s = m_steps.at(i);
        const bool endAction = s.kind == Step::Kind::Click || s.kind == Step::Kind::Release;
        if (i == m_index && !endAction)
            continue;
        if (s.action && (endAction || s.kind == Step::Kind::Run))
            s.action();
    }
    m_index = int(m_steps.size());
    finish();
}

void TourOverlay::next()
{
    if (!m_running)
        return;
    while (++m_index < m_steps.size()) {
        Step& s = m_steps[m_index];
        m_stepMs = scaled(s.ms);
        m_clock.start();
        switch (s.kind) {
        case Step::Kind::Move:
            m_from = m_cursor;
            m_to = s.target ? s.target() : m_cursor;
            update();
            return;
        case Step::Kind::Click:
            m_ripples << Ripple{m_cursor, {}};
            m_ripples.last().age.start();
            m_pressed = true;
            update();
            return; // the action runs when the click ends (tick)
        case Step::Kind::Press:
            m_pressed = true;
            update();
            return;
        case Step::Kind::Release:
            update();
            return; // action at the end of the step
        case Step::Kind::Caption:
            m_title->setText(s.title);
            m_text->setText(s.text);
            m_text->setVisible(!s.text.isEmpty());
            m_panel->adjustSize();
            continue;
        case Step::Kind::Wait:
            return;
        case Step::Kind::Run:
            if (s.action)
                s.action();
            if (!m_running)
                return;
            raise();
            continue;
        }
    }
    finish();
}

void TourOverlay::tick()
{
    // Old ripples fade out.
    m_ripples.erase(std::remove_if(m_ripples.begin(), m_ripples.end(),
                                   [](const Ripple& r) { return r.age.elapsed() > kRippleMs; }),
                    m_ripples.end());
    if (!m_running || m_index < 0 || m_index >= m_steps.size()) {
        update();
        return;
    }
    const Step& s = m_steps.at(m_index);
    const qint64 t = m_clock.elapsed();
    if (s.kind == Step::Kind::Move) {
        const double p = m_stepMs <= 0 ? 1.0 : std::min(1.0, double(t) / m_stepMs);
        const double e = QEasingCurve(QEasingCurve::InOutCubic).valueForProgress(p);
        m_cursor = m_from + (m_to - m_from) * e;
    }
    update();
    if (t < m_stepMs)
        return;
    if (s.kind == Step::Kind::Click || s.kind == Step::Kind::Release) {
        m_pressed = false;
        if (s.kind == Step::Kind::Release) {
            m_ripples << Ripple{m_cursor, {}};
            m_ripples.last().age.start();
        }
        if (s.action)
            s.action();
        if (!m_running)
            return;
        raise();
    }
    next();
}

void TourOverlay::finish()
{
    if (!m_running)
        return;
    m_running = false;
    m_timer.stop();
    m_pressed = false;
    hide();
    emit finished();
}

bool TourOverlay::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_window && (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        setGeometry(m_window->rect());
    return QWidget::eventFilter(watched, event);
}

void TourOverlay::mousePressEvent(QMouseEvent* event) { event->accept(); }
void TourOverlay::mouseReleaseEvent(QMouseEvent* event) { event->accept(); }
void TourOverlay::mouseDoubleClickEvent(QMouseEvent* event) { event->accept(); }
void TourOverlay::wheelEvent(QWheelEvent* event) { event->accept(); }

void TourOverlay::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
        skip();
    event->accept();
}

void TourOverlay::paintEvent(QPaintEvent*)
{
    // Caption panel: bottom centre.
    const int panelW = std::min(width() - 40, 640);
    m_panel->setFixedWidth(panelW);
    m_panel->move((width() - panelW) / 2, height() - m_panel->sizeHint().height() - 28);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (const Ripple& r : m_ripples) {
        const double k = std::min(1.0, r.age.elapsed() / double(kRippleMs));
        QColor c(79, 140, 255);
        c.setAlphaF(float(0.8 * (1 - k)));
        p.setPen(QPen(c, 3));
        p.setBrush(Qt::NoBrush);
        const double radius = 8 + 26 * k;
        p.drawEllipse(QPointF(r.at), radius, radius);
    }
    // An arrow cursor, a little larger than the real one, with a shadow.
    const double scale = m_pressed ? 1.15 : 1.3;
    QPainterPath arrow;
    arrow.moveTo(0, 0);
    arrow.lineTo(0, 17);
    arrow.lineTo(4.2, 13.2);
    arrow.lineTo(7.2, 20);
    arrow.lineTo(10, 18.8);
    arrow.lineTo(7.1, 12.2);
    arrow.lineTo(12.5, 12.2);
    arrow.closeSubpath();
    p.save();
    p.translate(m_cursor + QPoint(2, 3));
    p.scale(scale, scale);
    p.fillPath(arrow, QColor(0, 0, 0, 90));
    p.restore();
    p.save();
    p.translate(m_cursor);
    p.scale(scale, scale);
    p.setPen(QPen(QColor(20, 22, 30), 1.2));
    p.setBrush(m_pressed ? QColor(205, 222, 255) : Qt::white);
    p.drawPath(arrow);
    p.restore();
}

} // namespace cf::ui
