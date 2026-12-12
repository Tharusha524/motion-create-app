#include "core/assets/AssetRecord.h"

namespace cf {

QString toString(AssetCategory category)
{
    switch (category) {
    case AssetCategory::Image: return QStringLiteral("image");
    case AssetCategory::Vector: return QStringLiteral("vector");
    case AssetCategory::Audio: return QStringLiteral("audio");
    case AssetCategory::Video: return QStringLiteral("video");
    case AssetCategory::Model: return QStringLiteral("model");
    }
    return QStringLiteral("image");
}

QString displayName(AssetCategory category)
{
    switch (category) {
    case AssetCategory::Image: return QStringLiteral("Image");
    case AssetCategory::Vector: return QStringLiteral("Vector image");
    case AssetCategory::Audio: return QStringLiteral("Audio");
    case AssetCategory::Video: return QStringLiteral("Video");
    case AssetCategory::Model: return QStringLiteral("3D model");
    }
    return QStringLiteral("Image");
}

std::optional<AssetCategory> categoryFromString(const QString& id)
{
    for (AssetCategory c : allAssetCategories()) {
        if (toString(c) == id)
            return c;
    }
    return std::nullopt;
}

QList<AssetCategory> allAssetCategories()
{
    return {AssetCategory::Image, AssetCategory::Vector, AssetCategory::Audio, AssetCategory::Video,
            AssetCategory::Model};
}

} // namespace cf
