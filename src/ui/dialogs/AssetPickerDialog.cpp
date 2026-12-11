#include "ui/dialogs/AssetPickerDialog.h"

#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetManager.h"
#include "core/assets/ThumbnailCache.h"
#include "core/project/Project.h"
#include "ui/Icons.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace cf::ui {

namespace {
constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kEdge = 88;

QIcon squareIcon(const QImage& img)
{
    QImage out(kEdge, kEdge, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const QImage scaled = img.scaled(kEdge, kEdge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPainter p(&out);
    p.drawImage((kEdge - scaled.width()) / 2, (kEdge - scaled.height()) / 2, scaled);
    p.end();
    return QIcon(QPixmap::fromImage(out));
}
} // namespace

AssetPickerDialog::AssetPickerDialog(Project& project, const QString& title, bool multiSelect, QWidget* parent)
    : QDialog(parent)
    , m_project(project)
{
    setWindowTitle(title);
    setObjectName(QStringLiteral("AssetPickerDialog"));
    resize(640, 480);

    auto* layout = new QVBoxLayout(this);
    auto* hint = new QLabel(tr("Choose images from this project's Asset Library (PNG, JPEG, SVG …), or import new "
                               "files. Transparent PNG or SVG files work best."),
                            this);
    hint->setWordWrap(true);
    hint->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(hint);

    m_list = new QListWidget(this);
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(QSize(kEdge, kEdge));
    m_list->setGridSize(QSize(kEdge + 36, kEdge + 40));
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setWordWrap(true);
    m_list->setSelectionMode(multiSelect ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    layout->addWidget(m_list, 1);

    m_empty = new QLabel(tr("This project has no images yet. Use \"Import Images…\" to add some."), this);
    m_empty->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(m_empty);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto* import = buttons->addButton(tr("Import Images…"), QDialogButtonBox::ActionRole);
    import->setIcon(loadIcon(QStringLiteral("import")));
    connect(import, &QPushButton::clicked, this, [this] {
        const QStringList files = QFileDialog::getOpenFileNames(
            this, tr("Import Images"), QString(),
            tr("Images (*.png *.jpg *.jpeg *.bmp *.gif *.svg);;All files (*)"));
        if (files.isEmpty())
            return;
        const QStringList errors = importAndSelect(files);
        if (!errors.isEmpty())
            QMessageBox::warning(this, tr("Import Images"), errors.join(QStringLiteral("\n\n")));
    });
    QPushButton* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setEnabled(false);
    connect(m_list, &QListWidget::itemSelectionChanged, this,
            [this, ok] { ok->setEnabled(!m_list->selectedItems().isEmpty()); });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &AssetPickerDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, this, &AssetPickerDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &AssetPickerDialog::reject);
    layout->addWidget(buttons);

    reload();
}

void AssetPickerDialog::reload(const QStringList& select)
{
    m_list->clear();
    AssetManager& assets = m_project.assets();
    auto result = assets.list();
    if (result.ok()) {
        for (const AssetRecord& record : result.value()) {
            if (record.category != AssetCategory::Image && record.category != AssetCategory::Vector)
                continue;
            if (assets.isMissing(record))
                continue;
            auto* item = new QListWidgetItem(record.name, m_list);
            item->setData(kIdRole, record.id);
            auto thumb = m_project.thumbnails().getOrCreate(record.id, assets.absolutePath(record));
            item->setIcon(thumb.ok() ? squareIcon(thumb.value()) : loadIcon(QStringLiteral("file-image")));
            if (select.contains(record.id))
                item->setSelected(true);
        }
    }
    m_empty->setVisible(m_list->count() == 0);
}

QStringList AssetPickerDialog::importAndSelect(const QStringList& files)
{
    QStringList errors;
    QStringList ids;
    for (const QString& file : files) {
        const auto category = AssetManager::categoryForFile(file);
        if (!category || (*category != AssetCategory::Image && *category != AssetCategory::Vector)) {
            errors << tr("\"%1\" is not an image.").arg(QFileInfo(file).fileName());
            continue;
        }
        auto imported = m_project.assets().importFile(file);
        if (!imported.ok()) {
            errors << imported.error();
            continue;
        }
        ids << imported.value().record.id;
        m_project.assetImages().invalidate(imported.value().record.id);
    }
    reload(ids);
    return errors;
}

QStringList AssetPickerDialog::selectedAssetIds() const
{
    QStringList ids;
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->isSelected())
            ids << m_list->item(i)->data(kIdRole).toString();
    }
    return ids;
}

} // namespace cf::ui
