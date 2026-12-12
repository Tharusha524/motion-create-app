#pragma once

#include "model3d/Model.h"

#include <QImage>
#include <QSize>
#include <QString>

namespace cf::model3d {

/// How the surfaces are coloured.
enum class Style {
    Toon, ///< Cartoon: two or three flat shades (default)
    Soft, ///< Smooth light and shade
    Flat, ///< Just the colours, no shading
};

QString toString(Style style);
Style styleFromString(const QString& id); ///< Unknown = Toon
QString displayName(Style style);
QList<Style> allStyles();

struct RenderOptions {
    double yaw = 0.0;   ///< Degrees: turns the model round its upright axis (0 = front)
    double pitch = 0.0; ///< Degrees: seen from above (+) or below (−)
    int clip = -1;      ///< Motion index, -1 = rest pose
    double seconds = 0; ///< Time in the motion (it loops)
    Style style = Style::Toon;
    bool outline = true; ///< Dark cartoon outline around and inside the shape
    /// Extra room around the frame on every side, as a fraction of the
    /// frame's size: arms and legs that move beyond the rest pose still
    /// show. The picture is then (1 + 2·margin) times the frame.
    double margin = 0.0;
};

/// Draws the model into a transparent picture of the given size. The model
/// is framed the same way whatever its turn or motion (see Framing): its
/// upright axis in the middle, standing on the bottom edge of the frame
/// (the picture less its margin). The camera is
/// orthographic (no perspective), light comes from the upper left.
/// Thread-safe: reads the model only.
QImage renderModel(const Model& model, const RenderOptions& options, const QSize& size);

} // namespace cf::model3d
