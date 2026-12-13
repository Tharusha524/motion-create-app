#include "ui/workspaces/CharacterStudioWorkspace.h"

#include "core/assets/AssetImageCache.h"
#include "core/assets/AssetManager.h"
#include "core/character/CharacterLibrary.h"
#include "core/character/CharacterPictures.h"
#include "core/character/CharacterRenderer.h"
#include "core/project/Project.h"
#include "core/scene/SceneLibrary.h"
#include "core/settings/AppSettings.h"
#include "core/util/FileUtils.h"
#include "ui/Icons.h"
#include "ui/character/CharacterCanvas.h"
#include "ui/character/CharacterEditorPanel.h"
#include "ui/dialogs/AssetPickerDialog.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QUuid>
#include <QVBoxLayout>

namespace cf::ui {

using namespace character;

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
const QSize kThumbSize(48, 64);

struct PosePreset {
    const char* label;
    Pose pose;
};

QList<PosePreset> posePresets()
{
    Pose wave;
    wave.rightShoulder = 90;
    wave.rightElbow = 66;
    wave.headTilt = -5;
    Pose cheer;
    cheer.leftShoulder = cheer.rightShoulder = 140;
    cheer.leftElbow = cheer.rightElbow = 12;
    Pose hips;
    hips.leftShoulder = hips.rightShoulder = 35;
    hips.leftElbow = hips.rightElbow = -100;
    Pose think;
    think.headTilt = 9;
    think.rightShoulder = 20;
    think.rightElbow = 120;
    Pose step;
    step.leftHip = 18;
    step.leftKnee = -22;
    step.rightShoulder = -8;
    step.leftShoulder = 14;
    return {{QT_TRANSLATE_NOOP("CharacterStudio", "Standing"), Pose{}},
            {QT_TRANSLATE_NOOP("CharacterStudio", "Waving"), wave},
            {QT_TRANSLATE_NOOP("CharacterStudio", "Cheering"), cheer},
            {QT_TRANSLATE_NOOP("CharacterStudio", "Hands on hips"), hips},
            {QT_TRANSLATE_NOOP("CharacterStudio", "Thinking"), think},
            {QT_TRANSLATE_NOOP("CharacterStudio", "Stepping"), step}};
}

} // namespace

CharacterStudioWorkspace::CharacterStudioWorkspace(QWidget* parent)
    : Workspace(QStringLiteral("character"), tr("Character Studio"), loadIcon(QStringLiteral("character")), parent)
{
    m_stack = new QStackedWidget(this);

    auto* emptyPage = new QWidget(m_stack);
    {
        auto* l = new QVBoxLayout(emptyPage);
        l->setContentsMargins(40, 32, 40, 32);
        auto* title = new QLabel(tr("Character Studio"), emptyPage);
        title->setObjectName(QStringLiteral("Heading"));
        l->addWidget(title);
        auto* text = new QLabel(tr("Open or create a project to design its characters. Build characters from "
                                   "ready-made cartoon parts, or from your own PNG and SVG artwork."),
                                emptyPage);
        text->setObjectName(QStringLiteral("Muted"));
        text->setWordWrap(true);
        l->addWidget(text);
        l->addStretch();
    }
    m_stack->addWidget(emptyPage);

    auto* studio = new QWidget(m_stack);
    auto* studioLayout = new QHBoxLayout(studio);
    studioLayout->setContentsMargins(12, 12, 12, 12);
    auto* splitter = new QSplitter(Qt::Horizontal, studio);
    splitter->addWidget(buildLibraryPanel(splitter));
    splitter->addWidget(buildCenter(splitter));
    m_editor = new CharacterEditorPanel(splitter);
    m_editor->setMinimumWidth(360);
    splitter->addWidget(m_editor);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    splitter->setSizes({300, 560, 400});
    studioLayout->addWidget(splitter);
    m_stack->addWidget(studio);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_stack);

    connect(m_editor, &CharacterEditorPanel::editRequested, this, &CharacterStudioWorkspace::applyEdit);
    connect(m_editor, &CharacterEditorPanel::expressionPreviewRequested, this,
            &CharacterStudioWorkspace::showPreviewExpression);
    connect(m_editor, &CharacterEditorPanel::addLayersRequested, this, &CharacterStudioWorkspace::onAddLayers);

    setProject(nullptr);
}

QWidget* CharacterStudioWorkspace::buildLibraryPanel(QWidget* parent)
{
    auto* panel = new QWidget(parent);
    panel->setMinimumWidth(290);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 8, 0);

    auto* newRow = new QHBoxLayout();
    auto* create = new QPushButton(loadIcon(QStringLiteral("plus")), tr("New Character"), panel);
    create->setObjectName(QStringLiteral("NewCharacterButton"));
    create->setProperty("accent", true);
    create->setToolTip(tr("Create a character from cartoon parts"));
    connect(create, &QPushButton::clicked, this, [this] { createPartsCharacter(); });
    auto* fromImages = new QPushButton(loadIcon(QStringLiteral("file-image")), tr("From Images…"), panel);
    fromImages->setObjectName(QStringLiteral("NewImageCharacterButton"));
    fromImages->setToolTip(tr("Create a character from your own PNG or SVG artwork"));
    connect(fromImages, &QPushButton::clicked, this, &CharacterStudioWorkspace::onNewFromImages);
    newRow->addWidget(create);
    newRow->addWidget(fromImages);
    layout->addLayout(newRow);
    auto* fromPictures = new QPushButton(loadIcon(QStringLiteral("file-image")), tr("Picture Character…"), panel);
    fromPictures->setObjectName(QStringLiteral("NewPictureCharacterButton"));
    fromPictures->setToolTip(tr("Make a character from pictures of it in different poses and faces (for example made "
                                "by an AI image maker); it moves by changing pictures"));
    connect(fromPictures, &QPushButton::clicked, this, &CharacterStudioWorkspace::openNewPictureCharacter);
    layout->addWidget(fromPictures);

    m_search = new QLineEdit(panel);
    m_search->setPlaceholderText(tr("Search characters…"));
    m_search->setClearButtonEnabled(true);
    connect(m_search, &QLineEdit::textChanged, this, &CharacterStudioWorkspace::reloadList);
    layout->addWidget(m_search);

    m_categoryFilter = new QComboBox(panel);
    m_categoryFilter->setObjectName(QStringLiteral("CategoryFilter"));
    connect(m_categoryFilter, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_updating)
            reloadList();
    });
    layout->addWidget(m_categoryFilter);

    m_list = new QListWidget(panel);
    m_list->setObjectName(QStringLiteral("CharacterList"));
    m_list->setIconSize(kThumbSize);
    m_list->setSpacing(2);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (m_updating)
            return;
        m_currentId = item ? item->data(kIdRole).toString() : QString();
        m_previewExpressionId.clear();
        refreshCurrent();
    });
    layout->addWidget(m_list, 1);

    m_countLabel = new QLabel(panel);
    m_countLabel->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(m_countLabel);

    auto* row1 = new QHBoxLayout();
    m_duplicate = new QPushButton(tr("Duplicate"), panel);
    connect(m_duplicate, &QPushButton::clicked, this, &CharacterStudioWorkspace::onDuplicate);
    m_delete = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Delete"), panel);
    connect(m_delete, &QPushButton::clicked, this, &CharacterStudioWorkspace::onDelete);
    row1->addWidget(m_duplicate);
    row1->addWidget(m_delete);
    layout->addLayout(row1);
    m_editPictures = new QPushButton(tr("Edit Pictures…"), panel);
    m_editPictures->setObjectName(QStringLiteral("EditPicturesButton"));
    m_editPictures->setToolTip(tr("Add or change the pictures of this picture character and its face marks"));
    connect(m_editPictures, &QPushButton::clicked, this, &CharacterStudioWorkspace::openEditPictures);
    m_editPictures->hide();
    layout->addWidget(m_editPictures);

    auto* row2 = new QHBoxLayout();
    auto* import = new QPushButton(loadIcon(QStringLiteral("import")), tr("Import…"), panel);
    import->setToolTip(tr("Add a character exported from another project (.cfchar)"));
    connect(import, &QPushButton::clicked, this, &CharacterStudioWorkspace::onImport);
    m_export = new QPushButton(tr("Export…"), panel);
    m_export->setToolTip(tr("Save the selected character as a .cfchar file to reuse it in other projects"));
    connect(m_export, &QPushButton::clicked, this, &CharacterStudioWorkspace::onExport);
    row2->addWidget(import);
    row2->addWidget(m_export);
    layout->addLayout(row2);
    return panel;
}

QWidget* CharacterStudioWorkspace::buildCenter(QWidget* parent)
{
    auto* center = new QWidget(parent);
    auto* layout = new QVBoxLayout(center);
    layout->setContentsMargins(8, 0, 8, 0);

    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    m_name = new QLineEdit(center);
    m_name->setObjectName(QStringLiteral("CharacterName"));
    m_name->setMaxLength(kMaxNameLength);
    connect(m_name, &QLineEdit::editingFinished, this, [this] {
        const Character* c = current();
        if (m_updating || !c)
            return;
        const QString name = m_name->text().trimmed();
        if (name.isEmpty() || name == c->name) {
            m_name->setText(c->name);
            return;
        }
        Character after = *c;
        after.name = name;
        applyEdit(after, tr("Rename character"), -1);
    });
    form->addRow(tr("Name"), m_name);

    m_category = new QComboBox(center);
    m_category->setObjectName(QStringLiteral("CharacterCategory"));
    m_category->setEditable(true);
    m_category->setMinimumWidth(260);
    m_category->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_category->setInsertPolicy(QComboBox::NoInsert);
    m_category->lineEdit()->setMaxLength(kMaxCategoryLength);
    m_category->lineEdit()->setPlaceholderText(tr("e.g. Heroes, Animals (optional)"));
    auto applyCategory = [this] {
        const Character* c = current();
        if (m_updating || !c)
            return;
        const QString category = m_category->currentText().trimmed();
        if (category == c->category)
            return;
        Character after = *c;
        after.category = category;
        applyEdit(after, tr("Change category"), -1);
    };
    connect(m_category->lineEdit(), &QLineEdit::editingFinished, this, applyCategory);
    connect(m_category, &QComboBox::activated, this, applyCategory);
    form->addRow(tr("Category"), m_category);
    layout->addLayout(form);

    m_canvas = new CharacterCanvas(center);
    m_canvas->setPlaceholderText(tr("No character selected.\n\nClick \"New Character\" to build one from cartoon "
                                    "parts, or \"From Images…\" to use your own artwork."));
    layout->addWidget(m_canvas, 1);

    m_missingImages = new QLabel(center);
    m_missingImages->setObjectName(QStringLiteral("ErrorText"));
    m_missingImages->setWordWrap(true);
    m_missingImages->hide();
    layout->addWidget(m_missingImages);

    auto* previewRow = new QHBoxLayout();
    previewRow->addWidget(new QLabel(tr("Preview:"), center));
    m_previewExpression = new QComboBox(center);
    m_previewExpression->setObjectName(QStringLiteral("PreviewExpression"));
    m_previewExpression->setToolTip(tr("Expression shown in the preview"));
    m_previewExpression->setMinimumContentsLength(12);
    m_previewExpression->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    connect(m_previewExpression, &QComboBox::currentIndexChanged, this, [this] {
        if (m_updating)
            return;
        m_previewExpressionId = m_previewExpression->currentData().toString();
        if (const Character* c = current())
            m_canvas->setExpression(c->expression(m_previewExpressionId));
        m_editor->selectExpression(m_previewExpressionId);
    });
    previewRow->addWidget(m_previewExpression);
    m_previewPose = new QComboBox(center);
    m_previewPose->setObjectName(QStringLiteral("PreviewPose"));
    m_previewPose->setToolTip(tr("Try the character in a few poses. Poses are animated in Animation Studio "
                                 "(Phase 4); this preview is not saved."));
    for (const PosePreset& preset : posePresets())
        m_previewPose->addItem(QCoreApplication::translate("CharacterStudio", preset.label));
    connect(m_previewPose, &QComboBox::currentIndexChanged, this, [this](int i) {
        const auto presets = posePresets();
        m_canvas->setPose(i >= 0 && i < presets.size() ? presets.at(i).pose : Pose{});
    });
    previewRow->addWidget(m_previewPose);
    previewRow->addStretch();
    layout->addLayout(previewRow);
    return center;
}

// --------------------------------------------------------------------------
// Project
// --------------------------------------------------------------------------

void CharacterStudioWorkspace::setProject(Project* project)
{
    if (m_project)
        disconnect(&m_project->characters(), nullptr, this, nullptr);
    m_project = project;
    m_currentId.clear();
    m_previewExpressionId.clear();
    m_thumbnails.clear();
    m_tourHidden.clear();
    m_tourPreview.reset();
    m_stack->setCurrentIndex(project ? 1 : 0);
    m_canvas->setImageResolver(resolver());

    if (project) {
        CharacterLibrary& lib = project->characters();
        connect(&lib, &CharacterLibrary::characterAdded, this, [this] { reloadList(); });
        connect(&lib, &CharacterLibrary::characterRemoved, this, [this] { reloadList(); });
        connect(&lib, &CharacterLibrary::libraryReset, this, [this] { reloadList(); });
        connect(&lib, &CharacterLibrary::characterChanged, this, [this](const QString& id) {
            reloadList();
            if (id == m_currentId)
                refreshCurrent();
        });
    }
    reloadList();
}

character::ImageResolver CharacterStudioWorkspace::resolver() const
{
    QPointer<Project> project = m_project;
    return [project](const QString& assetId) { return project ? project->assetImages().image(assetId) : QImage(); };
}

const Character* CharacterStudioWorkspace::current() const
{
    return (m_project && !m_currentId.isEmpty()) ? m_project->characters().find(m_currentId) : nullptr;
}

QString CharacterStudioWorkspace::currentCharacterId() const { return current() ? m_currentId : QString(); }

int CharacterStudioWorkspace::visibleCharacterCount() const { return m_list->count(); }

void CharacterStudioWorkspace::selectCharacter(const QString& id)
{
    for (int i = 0; i < m_list->count(); ++i) {
        if (m_list->item(i)->data(kIdRole).toString() == id) {
            m_list->setCurrentRow(i);
            return;
        }
    }
    // Not visible with the current filter: clear the filter and retry.
    if (m_project && m_project->characters().contains(id) &&
        (!m_search->text().isEmpty() || m_categoryFilter->currentIndex() > 0)) {
        m_updating = true;
        m_search->clear();
        m_categoryFilter->setCurrentIndex(0);
        m_updating = false;
        reloadList();
        selectCharacter(id);
    }
}

// --------------------------------------------------------------------------
// List
// --------------------------------------------------------------------------

void CharacterStudioWorkspace::updateThumbnail(const QString& id)
{
    Q_UNUSED(id)
    reloadList();
}

void CharacterStudioWorkspace::reloadList()
{
    if (m_updating)
        return;
    m_updating = true;

    // Category filter
    const QString selectedCategory = m_categoryFilter->currentData().toString();
    m_categoryFilter->clear();
    m_categoryFilter->addItem(tr("All categories"), QString());
    QStringList categories;
    if (m_project)
        categories = m_project->characters().categories();
    for (const QString& c : categories)
        m_categoryFilter->addItem(c, c);
    const int filterIndex = m_categoryFilter->findData(selectedCategory);
    m_categoryFilter->setCurrentIndex(filterIndex >= 0 ? filterIndex : 0);

    // Category suggestions in the editor
    const QString typed = m_category->currentText();
    m_category->clear();
    m_category->addItems(categories);
    m_category->setCurrentText(typed);

    m_list->clear();
    QListWidgetItem* toSelect = nullptr;
    if (m_project) {
        const QList<Character> chars =
            m_project->characters().search(m_search->text(), m_categoryFilter->currentData().toString());
        const ImageResolver images = resolver();
        const qreal dpr = devicePixelRatioF();
        for (const Character& c : chars) {
            if (m_tourHidden.contains(c.id))
                continue;
            const QString key = c.id + c.modifiedUtc.toString(Qt::ISODateWithMs);
            auto it = m_thumbnails.find(key);
            if (m_tourPreview && m_tourPreview->id == c.id) {
                QImage img = renderCharacter(*m_tourPreview, kThumbSize * dpr, c.defaultExpression(), {}, images);
                img.setDevicePixelRatio(dpr);
                it = m_thumbnails.insert(QStringLiteral("tour:") + c.id, QIcon(QPixmap::fromImage(img)));
            } else if (it == m_thumbnails.end()) {
                QImage img = renderCharacter(c, kThumbSize * dpr, c.defaultExpression(), {}, images);
                img.setDevicePixelRatio(dpr);
                it = m_thumbnails.insert(key, QIcon(QPixmap::fromImage(img)));
            }
            const QString text = c.category.isEmpty() ? c.name : QStringLiteral("%1\n%2").arg(c.name, c.category);
            auto* item = new QListWidgetItem(it.value(), text, m_list);
            item->setData(kIdRole, c.id);
            item->setToolTip(c.kind == CharacterKind::Image ? tr("%1 (from images)").arg(c.name) : c.name);
            if (c.id == m_currentId)
                toSelect = item;
        }
        const int total = m_project->characters().count();
        m_countLabel->setText(m_list->count() == total
                                  ? tr("%n character(s)", nullptr, total)
                                  : tr("%1 of %n character(s)", nullptr, total).arg(m_list->count()));
    } else {
        m_countLabel->clear();
    }
    if (m_thumbnails.size() > 4 * std::max(16, int(m_list->count())))
        m_thumbnails.clear(); // drop stale versions now and then

    if (!toSelect && m_list->count() > 0 && (m_currentId.isEmpty() || !current()))
        toSelect = m_list->item(0);
    if (toSelect) {
        m_list->setCurrentItem(toSelect);
        m_currentId = toSelect->data(kIdRole).toString();
    } else if (!current()) {
        m_currentId.clear();
    }
    m_updating = false;
    refreshCurrent();
}

void CharacterStudioWorkspace::setTourHidden(const QSet<QString>& characterIds)
{
    if (characterIds == m_tourHidden)
        return;
    m_tourHidden = characterIds;
    reloadList();
}

void CharacterStudioWorkspace::setTourPreview(const std::optional<Character>& preview)
{
    m_tourPreview = preview;
    reloadList();
}

void CharacterStudioWorkspace::refreshCurrent()
{
    const Character* c = current();
    Character tourCopy;
    if (c && m_tourPreview && m_tourPreview->id == c->id) {
        tourCopy = *m_tourPreview;
        c = &tourCopy;
    }
    m_updating = true;
    m_duplicate->setEnabled(c);
    m_delete->setEnabled(c);
    m_export->setEnabled(c);
    m_name->setEnabled(c);
    m_category->setEnabled(c);
    m_previewExpression->setEnabled(c && (c->kind == CharacterKind::Parts || c->isPictureCharacter()));
    m_previewPose->setEnabled(c && (c->kind == CharacterKind::Parts || c->isPictureCharacter()));
    m_editPictures->setVisible(c && c->isPictureCharacter());

    if (!c) {
        m_name->clear();
        m_category->setCurrentText(QString());
        m_previewExpression->clear();
        m_canvas->setCharacter(std::nullopt);
        m_editor->setCharacter(std::nullopt);
        m_missingImages->hide();
        m_updating = false;
        return;
    }

    if (!m_name->hasFocus())
        m_name->setText(c->name);
    if (!m_category->lineEdit()->hasFocus())
        m_category->setCurrentText(c->category);

    if (m_previewExpressionId.isEmpty() || c->expression(m_previewExpressionId).id != m_previewExpressionId)
        m_previewExpressionId = c->defaultExpressionId;
    m_previewExpression->clear();
    for (const Expression& e : c->allExpressions())
        m_previewExpression->addItem(e.name, e.id);
    m_previewExpression->setCurrentIndex(m_previewExpression->findData(m_previewExpressionId));

    m_canvas->setCharacter(*c);
    m_canvas->setExpression(c->expression(m_previewExpressionId));
    m_editor->setCharacter(*c);
    m_editor->selectExpression(m_previewExpressionId);

    int missing = 0;
    if (c->kind == CharacterKind::Image && m_project) {
        for (const QString& id : c->imageAssetIds()) {
            if (m_project->assetImages().image(id).isNull())
                ++missing;
        }
    }
    m_missingImages->setText(tr("%n layer image(s) could not be found in the Asset Library. They are shown as red "
                                "placeholders. Remove the layer or restore the image.",
                                nullptr, missing));
    m_missingImages->setVisible(missing > 0);
    m_updating = false;
}

void CharacterStudioWorkspace::showPreviewExpression(const QString& id)
{
    const Character* c = current();
    if (!c || m_updating)
        return;
    m_previewExpressionId = id;
    m_canvas->setExpression(c->expression(id));
    m_updating = true;
    m_previewExpression->setCurrentIndex(m_previewExpression->findData(id));
    m_updating = false;
}

// --------------------------------------------------------------------------
// Edits
// --------------------------------------------------------------------------

void CharacterStudioWorkspace::applyEdit(const Character& after, const QString& undoText, int mergeKey)
{
    if (!m_project)
        return;
    if (auto st = m_project->characters().update(after, undoText, mergeKey); !st.ok()) {
        QMessageBox::warning(this, tr("Character Studio"), st.error());
        refreshCurrent(); // show the unchanged values again
    }
}

QString CharacterStudioWorkspace::createPartsCharacter(const QString& name)
{
    if (!m_project)
        return {};
    CharacterLibrary& lib = m_project->characters();
    Character c = makeCharacter(lib.uniqueName(name.isEmpty() ? tr("New character") : name));
    auto id = lib.add(c, tr("New character"));
    if (!id.ok()) {
        QMessageBox::warning(this, tr("New Character"), id.error());
        return {};
    }
    selectCharacter(id.value());
    m_name->setFocus();
    m_name->selectAll();
    emit statusMessage(tr("Created \"%1\". Choose parts and colours on the right.").arg(c.name));
    return id.value();
}

QString CharacterStudioWorkspace::createImageCharacter(const QStringList& assetIds, const QString& name)
{
    if (!m_project || assetIds.isEmpty())
        return {};
    QString base = name;
    Character c = makeCharacter(QStringLiteral("x"), CharacterKind::Image);
    for (const QString& id : assetIds) {
        auto record = m_project->assets().find(id);
        const QString layerName = (record.ok() && record.value()) ? record.value()->name : tr("Layer");
        if (base.isEmpty())
            base = layerName;
        c.layers << ImageLayer{id, layerName, 0, 0, 1.0};
    }
    c.name = m_project->characters().uniqueName(base.isEmpty() ? tr("New character") : base);
    auto id = m_project->characters().add(c, tr("New character from images"));
    if (!id.ok()) {
        QMessageBox::warning(this, tr("New Character"), id.error());
        return {};
    }
    selectCharacter(id.value());
    return id.value();
}

bool CharacterStudioWorkspace::addLayers(const QStringList& assetIds)
{
    const Character* c = current();
    if (!c || c->kind != CharacterKind::Image || assetIds.isEmpty())
        return false;
    Character after = *c;
    for (const QString& id : assetIds) {
        auto record = m_project->assets().find(id);
        after.layers << ImageLayer{id, (record.ok() && record.value()) ? record.value()->name : tr("Layer"), 0, 0,
                                   1.0};
    }
    if (auto st = m_project->characters().update(after, tr("Add layers")); !st.ok()) {
        QMessageBox::warning(this, tr("Add Images"), st.error());
        return false;
    }
    m_editor->layerList()->setCurrentRow(int(after.layers.size()) - 1);
    return true;
}

namespace {

/// Adds the pictures to the project's assets (new ones as PNG files) and
/// gives the character's picture list.
Result<QList<CharacterPicture>> importPictures(Project& project, const QString& name,
                                               const QList<PictureCharacterDialog::Item>& items)
{
    QList<CharacterPicture> out;
    const QString temp = QDir(project.rootPath())
                             .filePath(QStringLiteral(".cache/pictures-") +
                                       QUuid::createUuid().toString(QUuid::Id128).left(8));
    QDir().mkpath(temp);
    Status failure = Status::success();
    for (const PictureCharacterDialog::Item& item : items) {
        if (item.role.isEmpty())
            continue;
        CharacterPicture p;
        p.role = item.role;
        p.assetId = item.assetId;
        p.scale = item.scale;
        p.offsetX = item.offsetX;
        p.offsetY = item.offsetY;
        if (item.hasFace()) {
            p.leftEye = item.leftEye;
            p.rightEye = item.rightEye;
            p.mouth = item.mouth;
        }
        if (item.isRigged()) {
            p.joints = item.joints;
            p.facing = item.facing;
        }
        if (p.assetId.isEmpty()) {
            const QString base = fs::sanitizeFileName(name + QLatin1Char(' ') + item.role.mid(item.role.indexOf(u':') + 1));
            const QString file = QDir(temp).filePath((base.isEmpty() ? QStringLiteral("picture") : base) +
                                                     QStringLiteral(".png"));
            if (!item.image.save(file, "PNG")) {
                failure = Status::failure(QObject::tr("A picture could not be saved."));
                break;
            }
            auto imported = project.assets().importFile(file);
            if (!imported.ok()) {
                failure = imported.status();
                break;
            }
            p.assetId = imported.value().record.id;
        }
        out << p;
    }
    QDir(temp).removeRecursively();
    if (!failure.ok())
        return failure;
    return out;
}

} // namespace

QString CharacterStudioWorkspace::createPictureCharacter(const QString& name,
                                                        const QList<PictureCharacterDialog::Item>& items)
{
    if (!m_project)
        return {};
    Character c = makeCharacter(QStringLiteral("x"), CharacterKind::Image);
    c.name = m_project->characters().uniqueName(name.trimmed().isEmpty() ? tr("New character") : name.trimmed());
    auto pictures = importPictures(*m_project, c.name, items);
    if (!pictures.ok()) {
        QMessageBox::warning(this, tr("Picture Character"), pictures.error());
        return {};
    }
    c.pictures = pictures.value();
    auto id = m_project->characters().add(c, tr("New picture character"));
    if (!id.ok()) {
        QMessageBox::warning(this, tr("Picture Character"), id.error());
        return {};
    }
    selectCharacter(id.value());
    emit statusMessage(tr("Made \"%1\" from %n picture(s). It changes pictures as it moves.", nullptr,
                          int(c.pictures.size()))
                           .arg(c.name));
    return id.value();
}

bool CharacterStudioWorkspace::setPictures(const QList<PictureCharacterDialog::Item>& items)
{
    const Character* c = current();
    if (!c || !m_project)
        return false;
    Character after = *c;
    auto pictures = importPictures(*m_project, after.name, items);
    if (!pictures.ok()) {
        QMessageBox::warning(this, tr("Character Pictures"), pictures.error());
        return false;
    }
    after.kind = CharacterKind::Image;
    after.pictures = pictures.value();
    if (after.pictures == c->pictures)
        return false;
    if (auto st = m_project->characters().update(after, tr("Change pictures")); !st.ok()) {
        QMessageBox::warning(this, tr("Character Pictures"), st.error());
        return false;
    }
    return true;
}

QList<PictureCharacterDialog::Item> CharacterStudioWorkspace::currentPictures() const
{
    QList<PictureCharacterDialog::Item> items;
    const Character* c = current();
    if (!c || !m_project)
        return items;
    for (const CharacterPicture& p : c->pictures) {
        PictureCharacterDialog::Item item;
        item.image = m_project->assetImages().image(p.assetId);
        item.role = p.role;
        item.assetId = p.assetId;
        auto record = m_project->assets().find(p.assetId);
        item.source = (record.ok() && record.value()) ? record.value()->name : tr("picture");
        item.leftEye = p.leftEye;
        item.rightEye = p.rightEye;
        item.mouth = p.mouth;
        item.scale = p.scale;
        item.offsetX = p.offsetX;
        item.offsetY = p.offsetY;
        item.joints = p.joints;
        item.facing = p.facing;
        items << item;
    }
    return items;
}

void CharacterStudioWorkspace::openNewPictureCharacter()
{
    if (!m_project)
        return;
    PictureCharacterDialog dialog(m_project->characters().uniqueName(tr("New character")), {}, this);
    dialog.setDrawingFolder(m_settings ? m_settings->drawingDirectory() : AppSettings::builtInDrawingDirectory());
    if (m_settings)
        dialog.setOnline(m_settings->geminiSettings()); // TD-053
    if (dialog.exec() == QDialog::Accepted)
        createPictureCharacter(dialog.name(), dialog.usedItems());
}

void CharacterStudioWorkspace::openEditPictures()
{
    const Character* c = current();
    if (!c || !m_project)
        return;
    PictureCharacterDialog dialog(c->name, currentPictures(), this);
    dialog.setDrawingFolder(m_settings ? m_settings->drawingDirectory() : AppSettings::builtInDrawingDirectory());
    if (m_settings)
        dialog.setOnline(m_settings->geminiSettings()); // TD-053
    if (dialog.exec() != QDialog::Accepted)
        return;
    setPictures(dialog.usedItems());
}

void CharacterStudioWorkspace::onNewFromImages()
{
    if (!m_project)
        return;
    AssetPickerDialog picker(*m_project, tr("New Character from Images"), true, this);
    if (picker.exec() == QDialog::Accepted)
        createImageCharacter(picker.selectedAssetIds());
}

void CharacterStudioWorkspace::onAddLayers()
{
    if (!m_project)
        return;
    AssetPickerDialog picker(*m_project, tr("Add Images"), true, this);
    if (picker.exec() == QDialog::Accepted)
        addLayers(picker.selectedAssetIds());
}

void CharacterStudioWorkspace::onDuplicate()
{
    const Character* c = current();
    if (!c)
        return;
    auto id = m_project->characters().duplicate(c->id);
    if (!id.ok()) {
        QMessageBox::warning(this, tr("Duplicate Character"), id.error());
        return;
    }
    selectCharacter(id.value());
}

void CharacterStudioWorkspace::onDelete()
{
    const Character* c = current();
    if (!c)
        return;
    const QString name = c->name;
    QString message = tr("Delete \"%1\"?\n\nYou can undo this with Edit → Undo (Ctrl+Z). The character file is "
                         "removed from the project folder when you save.")
                          .arg(name);
    const QStringList scenes = m_project->scenes().scenesUsingCharacter(c->id);
    if (!scenes.isEmpty()) {
        message += tr("\n\nWarning: this character is used in %n scene(s): %1. It will show a red placeholder "
                      "there.",
                      nullptr, int(scenes.size()))
                       .arg(scenes.join(QStringLiteral(", ")));
    }
    const auto answer = QMessageBox::question(
        this, tr("Delete Character"), message,
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes)
        return;
    if (auto st = m_project->characters().remove(m_currentId); !st.ok()) {
        QMessageBox::warning(this, tr("Delete Character"), st.error());
        return;
    }
    emit statusMessage(tr("Deleted \"%1\"").arg(name));
}

void CharacterStudioWorkspace::onImport()
{
    if (!m_project)
        return;
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Import Character"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation),
        tr("CartoonForge character (*.%1)").arg(kCharacterExportExtension));
    if (file.isEmpty())
        return;
    auto id = m_project->characters().importCharacter(file, m_project->assets());
    if (!id.ok()) {
        QMessageBox::warning(this, tr("Import Character"), id.error());
        return;
    }
    selectCharacter(id.value());
    emit statusMessage(tr("Imported \"%1\"").arg(m_project->characters().find(id.value())->name));
}

void CharacterStudioWorkspace::onExport()
{
    const Character* c = current();
    if (!c)
        return;
    const QString suggested =
        QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
            .filePath(fs::sanitizeFileName(c->name) + QLatin1Char('.') + kCharacterExportExtension);
    const QString file = QFileDialog::getSaveFileName(this, tr("Export Character"), suggested,
                                                      tr("CartoonForge character (*.%1)").arg(kCharacterExportExtension));
    if (file.isEmpty())
        return;
    if (auto st = m_project->characters().exportCharacter(c->id, file, m_project->assets()); !st.ok()) {
        QMessageBox::warning(this, tr("Export Character"), st.error());
        return;
    }
    emit statusMessage(tr("Exported \"%1\" to %2").arg(c->name, QDir::toNativeSeparators(file)));
}

} // namespace cf::ui
