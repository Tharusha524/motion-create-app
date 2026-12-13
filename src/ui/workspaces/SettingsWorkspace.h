#pragma once

#include "ui/workspaces/Workspace.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace cf {
class AppSettings;
}

namespace cf::ui {

class OnlineAiPanel;
class StoryWriterService;
class VoiceService;

/// Application preferences. Every change is applied and saved immediately.
class SettingsWorkspace : public Workspace {
    Q_OBJECT

public:
    /// voices and writer may be null (no Voices / AI story writer section).
    explicit SettingsWorkspace(AppSettings& settings, VoiceService* voices = nullptr, QWidget* parent = nullptr,
                               StoryWriterService* writer = nullptr);
    void activated() override;

private:
    void loadFromSettings();
    void saveDefaultVideo();
    void refreshFfmpegStatus();

    AppSettings& m_settings;
    QComboBox* m_theme = nullptr;
    QComboBox* m_level = nullptr;
    QSpinBox* m_autosave = nullptr;
    QLineEdit* m_projectsDir = nullptr;
    QSpinBox* m_width = nullptr;
    QSpinBox* m_height = nullptr;
    QSpinBox* m_fps = nullptr;
    QLabel* m_videoError = nullptr;
    QLabel* m_settingsFile = nullptr;
    QLineEdit* m_ffmpegPath = nullptr;
    QLabel* m_ffmpegStatus = nullptr;
    OnlineAiPanel* m_online = nullptr;
    bool m_loading = false;
};

} // namespace cf::ui
