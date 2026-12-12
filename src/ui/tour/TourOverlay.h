#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <functional>

class QLabel;
class QPushButton;
class QFrame;

namespace cf::ui {

/// A "watch it being made" layer over a window (TD-034): a pretend mouse
/// cursor that moves to buttons and lists, clicks and drags, with a caption
/// saying what is happening. Steps run one after another; the window below
/// is changed by the steps' actions.
///
/// While the tour runs it covers the window and swallows mouse clicks, so
/// the user cannot change things half-way; Faster, Skip to end and Esc
/// still work. Skip runs every remaining action at once, so the window ends
/// in the same state as when the tour plays to the end.
class TourOverlay : public QWidget {
    Q_OBJECT

public:
    /// Where to move: a point in the overlay's coordinates, worked out when
    /// the step starts (so it follows layout changes).
    using Target = std::function<QPoint()>;

    explicit TourOverlay(QWidget* window);
    ~TourOverlay() override;

    // Building the script (before start()).
    void moveTo(Target target, int ms = 650);
    void click(std::function<void()> action = {});
    void press();                                   ///< Mouse button down (drag starts)
    void release(std::function<void()> action = {}); ///< Mouse button up (drop)
    void caption(const QString& title, const QString& text = {});
    void wait(int ms);
    void run(std::function<void()> action);

    void start();
    void skip();
    /// 1, 2 or 4 times as fast.
    void setSpeed(double speed);
    double speed() const { return m_speed; }
    bool isRunning() const { return m_running; }
    int remainingSteps() const { return int(m_steps.size()) - m_index; }

    /// Helpers for targets: the centre of a widget, or a point inside it.
    Target centreOf(QWidget* widget) const;
    Target pointIn(QWidget* widget, std::function<QPoint()> local) const;

    QPoint cursorPos() const { return m_cursor; }
    QString captionTitle() const;
    QString captionText() const;

signals:
    void finished();

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    struct Step {
        enum class Kind { Move, Click, Press, Release, Caption, Wait, Run } kind = Kind::Wait;
        Target target;
        std::function<void()> action;
        QString title, text;
        int ms = 0;
    };
    void add(Step step);
    void next();
    void tick();
    void finish();
    int scaled(int ms) const;

    QPointer<QWidget> m_window;
    QList<Step> m_steps;
    int m_index = 0;
    bool m_running = false;
    double m_speed = 1.0;

    QTimer m_timer;          ///< Animation frames
    QElapsedTimer m_clock;   ///< Time in the current step
    int m_stepMs = 0;
    QPoint m_from, m_to, m_cursor;
    bool m_pressed = false;
    struct Ripple {
        QPoint at;
        QElapsedTimer age;
    };
    QList<Ripple> m_ripples;

    QFrame* m_panel = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_text = nullptr;
    QPushButton* m_faster = nullptr;
    QPushButton* m_skip = nullptr;
};

} // namespace cf::ui
