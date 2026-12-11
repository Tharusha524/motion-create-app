#include "ui/character/CharacterEditorPanel.h"

#include "ui/Icons.h"
#include "ui/character/ColorSwatchRow.h"
#include "ui/character/EnumCombo.h"
#include "ui/character/ExpressionEditorDialog.h"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace cf::ui {

using namespace character;

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kMergeLayerX = 10;
constexpr int kMergeLayerY = 11;
constexpr int kMergeLayerScale = 12;

QFormLayout* makeForm(QWidget* page)
{
    auto* form = new QFormLayout(page);
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    form->setVerticalSpacing(10);
    return form;
}

QWidget* scrollable(QWidget* content)
{
    auto* scroll = new QScrollArea();
    scroll->setWidget(content);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return scroll;
}

} // namespace

CharacterEditorPanel::CharacterEditorPanel(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("CharacterEditorPanel"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("CharacterEditorTabs"));
    m_partsTabs[0] = m_tabs->addTab(scrollable(buildBodyTab()), tr("Body"));
    m_partsTabs[1] = m_tabs->addTab(scrollable(buildFaceTab()), tr("Face"));
    m_partsTabs[2] = m_tabs->addTab(scrollable(buildStyleTab()), tr("Hair && Clothes"));
    m_partsTabs[3] = m_tabs->addTab(scrollable(buildAccessoriesTab()), tr("Extras"));
    m_expressionsTab = m_tabs->addTab(buildExpressionsTab(), tr("Expressions"));
    m_layersTab = m_tabs->addTab(buildLayersTab(), tr("Layers"));
    layout->addWidget(m_tabs, 1);

    m_randomize = new QPushButton(tr("Randomize Look"), this);
    m_randomize->setObjectName(QStringLiteral("RandomizeButton"));
    m_randomize->setToolTip(tr("Pick random parts and colours (undo with Ctrl+Z)"));
    connect(m_randomize, &QPushButton::clicked, this, &CharacterEditorPanel::randomize);
    layout->addWidget(m_randomize);

    setCharacter(std::nullopt);
}

// --------------------------------------------------------------------------
// Building
// --------------------------------------------------------------------------

template <typename E>
void CharacterEditorPanel::addEnumRow(QFormLayout* form, const QString& label, const QString& objectName,
                                      E CharacterDesign::*member)
{
    QComboBox* combo = makeEnumCombo<E>(form->parentWidget(), objectName);
    connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, member, label] {
        if (m_updating)
            return;
        const E value = enumComboValue<E>(combo);
        edit([&](Character& c) { c.design.*member = value; }, tr("Change %1").arg(label.toLower()));
    });
    m_refreshers << [this, combo, member] {
        if (m_character)
            setEnumCombo(combo, m_character->design.*member);
    };
    form->addRow(label, combo);
}

void CharacterEditorPanel::addColorRow(QFormLayout* form, const QString& label, const QString& objectName,
                                       const QList<QColor>& palette, QColor CharacterDesign::*member)
{
    auto* row = new ColorSwatchRow(palette, label, form->parentWidget());
    row->setObjectName(objectName);
    connect(row, &ColorSwatchRow::colorPicked, this, [this, member, label](const QColor& color) {
        if (m_updating)
            return;
        edit([&](Character& c) { c.design.*member = color; }, tr("Change %1").arg(label.toLower()));
    });
    m_refreshers << [this, row, member] {
        if (m_character)
            row->setColor(m_character->design.*member);
    };
    form->addRow(label, row);
}

QWidget* CharacterEditorPanel::buildBodyTab()
{
    auto* page = new QWidget();
    QFormLayout* form = makeForm(page);
    addEnumRow(form, tr("Head"), QStringLiteral("HeadCombo"), &CharacterDesign::head);
    addEnumRow(form, tr("Body"), QStringLiteral("BodyCombo"), &CharacterDesign::body);
    addEnumRow(form, tr("Legs"), QStringLiteral("LegsCombo"), &CharacterDesign::legs);
    addEnumRow(form, tr("Hands"), QStringLiteral("HandsCombo"), &CharacterDesign::hands);
    addColorRow(form, tr("Skin colour"), QStringLiteral("SkinColor"), skinPalette(), &CharacterDesign::skin);
    return page;
}

QWidget* CharacterEditorPanel::buildFaceTab()
{
    auto* page = new QWidget();
    QFormLayout* form = makeForm(page);
    addEnumRow(form, tr("Eyes"), QStringLiteral("EyesCombo"), &CharacterDesign::eyes);
    addColorRow(form, tr("Eye colour"), QStringLiteral("EyeColor"), eyePalette(), &CharacterDesign::eyeColor);
    addEnumRow(form, tr("Eyebrows"), QStringLiteral("BrowsCombo"), &CharacterDesign::brows);
    addEnumRow(form, tr("Nose"), QStringLiteral("NoseCombo"), &CharacterDesign::nose);
    addEnumRow(form, tr("Mouth"), QStringLiteral("MouthCombo"), &CharacterDesign::mouth);
    return page;
}

QWidget* CharacterEditorPanel::buildStyleTab()
{
    auto* page = new QWidget();
    QFormLayout* form = makeForm(page);
    addEnumRow(form, tr("Hair"), QStringLiteral("HairCombo"), &CharacterDesign::hair);
    addColorRow(form, tr("Hair colour"), QStringLiteral("HairColor"), hairPalette(), &CharacterDesign::hairColor);
    addEnumRow(form, tr("Top"), QStringLiteral("TopCombo"), &CharacterDesign::top);
    addColorRow(form, tr("Top colour"), QStringLiteral("TopColor"), clothingPalette(), &CharacterDesign::topColor);
    addEnumRow(form, tr("Bottom"), QStringLiteral("BottomCombo"), &CharacterDesign::bottom);
    addColorRow(form, tr("Bottom colour"), QStringLiteral("BottomColor"), clothingPalette(),
                &CharacterDesign::bottomColor);
    addEnumRow(form, tr("Shoes"), QStringLiteral("ShoesCombo"), &CharacterDesign::shoes);
    addColorRow(form, tr("Shoe colour"), QStringLiteral("ShoeColor"), clothingPalette(), &CharacterDesign::shoeColor);
    return page;
}

QWidget* CharacterEditorPanel::buildAccessoriesTab()
{
    auto* page = new QWidget();
    QFormLayout* form = makeForm(page);
    auto* boxes = new QVBoxLayout();
    for (const auto& entry : enumEntries<Accessory>()) {
        auto* box = new QCheckBox(entry.label, page);
        box->setObjectName(QStringLiteral("Accessory_") + entry.id);
        const Accessory value = entry.value;
        const QString label = entry.label;
        connect(box, &QCheckBox::toggled, this, [this, value, label](bool on) {
            if (m_updating)
                return;
            edit([&](Character& c) { c.design.setAccessory(value, on); },
                 on ? tr("Add %1").arg(label.toLower()) : tr("Remove %1").arg(label.toLower()));
        });
        m_refreshers << [this, box, value] {
            if (m_character)
                box->setChecked(m_character->design.has(value));
        };
        boxes->addWidget(box);
    }
    form->addRow(tr("Accessories"), boxes);
    addColorRow(form, tr("Accessory colour"), QStringLiteral("AccessoryColor"), clothingPalette(),
                &CharacterDesign::accessoryColor);
    return page;
}

QWidget* CharacterEditorPanel::buildExpressionsTab()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    auto* hint = new QLabel(tr("Click an expression to preview it. Built-in expressions work for every character; "
                               "create your own from any of them."),
                            page);
    hint->setWordWrap(true);
    hint->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(hint);

    m_expressions = new QListWidget(page);
    m_expressions->setObjectName(QStringLiteral("ExpressionList"));
    connect(m_expressions, &QListWidget::currentItemChanged, this, [this] {
        const QString id = selectedExpressionId();
        const bool custom = !id.isEmpty() && !isBuiltInExpressionId(id);
        m_editExpression->setEnabled(custom);
        m_deleteExpression->setEnabled(custom);
        m_defaultExpression->setEnabled(m_character && !id.isEmpty() && id != m_character->defaultExpressionId);
        if (!m_updating && !id.isEmpty())
            emit expressionPreviewRequested(id);
    });
    connect(m_expressions, &QListWidget::itemDoubleClicked, this, [this] {
        // Deferred: editing rebuilds this list, which must not happen inside its own signal.
        if (!isBuiltInExpressionId(selectedExpressionId()))
            QTimer::singleShot(0, this, &CharacterEditorPanel::editExpression);
    });
    layout->addWidget(m_expressions, 1);

    auto* row1 = new QHBoxLayout();
    auto* create = new QPushButton(loadIcon(QStringLiteral("plus")), tr("New…"), page);
    create->setToolTip(tr("Create a custom expression based on the selected one"));
    connect(create, &QPushButton::clicked, this, &CharacterEditorPanel::newExpression);
    m_editExpression = new QPushButton(tr("Edit…"), page);
    connect(m_editExpression, &QPushButton::clicked, this, &CharacterEditorPanel::editExpression);
    m_deleteExpression = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Delete"), page);
    connect(m_deleteExpression, &QPushButton::clicked, this, &CharacterEditorPanel::deleteExpression);
    row1->addWidget(create);
    row1->addWidget(m_editExpression);
    row1->addWidget(m_deleteExpression);
    layout->addLayout(row1);

    m_defaultExpression = new QPushButton(tr("Use as Default Expression"), page);
    m_defaultExpression->setToolTip(tr("The expression used when this character is placed in a scene"));
    connect(m_defaultExpression, &QPushButton::clicked, this, &CharacterEditorPanel::setDefaultExpression);
    layout->addWidget(m_defaultExpression);
    return page;
}

QWidget* CharacterEditorPanel::buildLayersTab()
{
    auto* page = new QWidget();
    auto* layout = new QVBoxLayout(page);
    auto* hint = new QLabel(tr("Layers are drawn from top to bottom: the last layer is in front. Position 0, 0 "
                               "is the ground point under the character."),
                            page);
    hint->setWordWrap(true);
    hint->setObjectName(QStringLiteral("Muted"));
    layout->addWidget(hint);

    m_layers = new QListWidget(page);
    m_layers->setObjectName(QStringLiteral("LayerList"));
    connect(m_layers, &QListWidget::currentRowChanged, this, [this] { refreshLayerFields(); });
    layout->addWidget(m_layers, 1);

    auto* buttons = new QHBoxLayout();
    auto* add = new QPushButton(loadIcon(QStringLiteral("plus")), tr("Add Images…"), page);
    add->setObjectName(QStringLiteral("AddLayerButton"));
    connect(add, &QPushButton::clicked, this, &CharacterEditorPanel::addLayersRequested);
    m_layerUp = new QPushButton(loadIcon(QStringLiteral("chevron-up")), QString(), page);
    m_layerUp->setToolTip(tr("Move layer backward"));
    connect(m_layerUp, &QPushButton::clicked, this, [this] { moveLayer(-1); });
    m_layerDown = new QPushButton(loadIcon(QStringLiteral("chevron-down")), QString(), page);
    m_layerDown->setToolTip(tr("Move layer forward"));
    connect(m_layerDown, &QPushButton::clicked, this, [this] { moveLayer(1); });
    m_layerRemove = new QPushButton(loadIcon(QStringLiteral("trash")), tr("Remove"), page);
    connect(m_layerRemove, &QPushButton::clicked, this, &CharacterEditorPanel::removeLayer);
    buttons->addWidget(add);
    buttons->addWidget(m_layerUp);
    buttons->addWidget(m_layerDown);
    buttons->addWidget(m_layerRemove);
    layout->addLayout(buttons);

    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    m_layerName = new QLineEdit(page);
    m_layerName->setMaxLength(60);
    connect(m_layerName, &QLineEdit::editingFinished, this, [this] {
        const int i = currentLayer();
        if (m_updating || i < 0 || m_layerName->text().trimmed().isEmpty() ||
            m_layerName->text().trimmed() == m_character->layers.at(i).name)
            return;
        const QString name = m_layerName->text().trimmed();
        edit([&](Character& c) { c.layers[i].name = name; }, tr("Rename layer"));
    });
    form->addRow(tr("Name"), m_layerName);

    auto makeSpin = [&](double min, double max, double step, const QString& suffix, int mergeKey,
                        std::function<void(ImageLayer&, double)> apply) {
        auto* spin = new QDoubleSpinBox(page);
        spin->setRange(min, max);
        spin->setSingleStep(step);
        spin->setDecimals(0);
        spin->setSuffix(suffix);
        spin->setMinimumWidth(110);
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this, mergeKey, apply](double v) {
            const int i = currentLayer();
            if (m_updating || i < 0)
                return;
            edit([&](Character& c) { apply(c.layers[i], v); }, tr("Adjust layer"), mergeKey);
        });
        return spin;
    };
    m_layerX = makeSpin(-kMaxLayerOffset, kMaxLayerOffset, 5, QString(), kMergeLayerX,
                        [](ImageLayer& l, double v) { l.offsetX = v; });
    m_layerY = makeSpin(-kMaxLayerOffset, kMaxLayerOffset, 5, QString(), kMergeLayerY,
                        [](ImageLayer& l, double v) { l.offsetY = v; });
    m_layerScale = makeSpin(kMinLayerScale * 100, kMaxLayerScale * 100, 5, QStringLiteral(" %"), kMergeLayerScale,
                            [](ImageLayer& l, double v) { l.scale = v / 100.0; });
    m_layerScale->setToolTip(tr("100 % = standard character height"));
    form->addRow(tr("Left / right"), m_layerX);
    form->addRow(tr("Up / down"), m_layerY);
    form->addRow(tr("Size"), m_layerScale);
    layout->addLayout(form);
    return page;
}

// --------------------------------------------------------------------------
// State
// --------------------------------------------------------------------------

void CharacterEditorPanel::setCharacter(const std::optional<Character>& character)
{
    const bool kindChanged = !m_character || !character || m_character->kind != character->kind ||
                             m_character->id != character->id;
    m_character = character;
    m_updating = true;
    setEnabled(character.has_value());

    const bool parts = !character || character->kind == CharacterKind::Parts;
    for (int tab : m_partsTabs)
        m_tabs->setTabVisible(tab, parts);
    m_tabs->setTabVisible(m_expressionsTab, parts);
    m_tabs->setTabVisible(m_layersTab, !parts);
    m_randomize->setVisible(parts);
    if (kindChanged)
        m_tabs->setCurrentIndex(parts ? m_partsTabs[0] : m_layersTab);

    for (const auto& refresh : std::as_const(m_refreshers))
        refresh();
    refreshExpressions();
    refreshLayers();
    m_updating = false;
}

void CharacterEditorPanel::edit(const std::function<void(Character&)>& change, const QString& undoText, int mergeKey)
{
    if (!m_character)
        return;
    Character after = *m_character;
    change(after);
    emit editRequested(after, undoText, mergeKey);
}

QString CharacterEditorPanel::selectedExpressionId() const
{
    const QListWidgetItem* item = m_expressions->currentItem();
    return item ? item->data(kIdRole).toString() : QString();
}

void CharacterEditorPanel::selectExpression(const QString& id)
{
    for (int i = 0; i < m_expressions->count(); ++i) {
        if (m_expressions->item(i)->data(kIdRole).toString() == id) {
            m_expressions->setCurrentRow(i);
            return;
        }
    }
}

void CharacterEditorPanel::refreshExpressions()
{
    const QString previous = selectedExpressionId();
    const bool wasUpdating = m_updating;
    m_updating = true;
    m_expressions->clear();
    if (m_character) {
        for (const Expression& e : m_character->allExpressions()) {
            QString text = e.name;
            if (!e.builtIn)
                text += tr("  (custom)");
            if (e.id == m_character->defaultExpressionId)
                text += tr("  ★ default");
            auto* item = new QListWidgetItem(text, m_expressions);
            item->setData(kIdRole, e.id);
        }
        selectExpression(previous.isEmpty() ? m_character->defaultExpressionId : previous);
        if (!m_expressions->currentItem())
            m_expressions->setCurrentRow(0);
    }
    m_updating = wasUpdating;
}

void CharacterEditorPanel::refreshLayers()
{
    const int previous = m_layers->currentRow();
    const bool wasUpdating = m_updating;
    m_updating = true;
    m_layers->clear();
    if (m_character) {
        for (const ImageLayer& l : m_character->layers)
            m_layers->addItem(l.name.isEmpty() ? tr("Layer") : l.name);
        if (m_layers->count() > 0)
            m_layers->setCurrentRow(std::clamp(previous, 0, int(m_layers->count()) - 1));
    }
    m_updating = wasUpdating;
    refreshLayerFields();
}

int CharacterEditorPanel::currentLayer() const
{
    const int i = m_layers->currentRow();
    return (m_character && i >= 0 && i < m_character->layers.size()) ? i : -1;
}

void CharacterEditorPanel::refreshLayerFields()
{
    const int i = currentLayer();
    const bool wasUpdating = m_updating;
    m_updating = true;
    for (QWidget* w : std::initializer_list<QWidget*>{m_layerName, m_layerX, m_layerY, m_layerScale, m_layerRemove})
        w->setEnabled(i >= 0);
    m_layerUp->setEnabled(i > 0);
    m_layerDown->setEnabled(i >= 0 && i < m_character->layers.size() - 1);
    if (i >= 0) {
        const ImageLayer& l = m_character->layers.at(i);
        m_layerName->setText(l.name);
        m_layerX->setValue(l.offsetX);
        m_layerY->setValue(l.offsetY);
        m_layerScale->setValue(l.scale * 100.0);
    } else {
        m_layerName->clear();
    }
    m_updating = wasUpdating;
}

// --------------------------------------------------------------------------
// Actions
// --------------------------------------------------------------------------

void CharacterEditorPanel::randomize()
{
    if (!m_character || m_character->kind != CharacterKind::Parts)
        return;
    edit([](Character& c) { randomizeDesign(c.design, *QRandomGenerator::global()); }, tr("Randomize look"));
}

void CharacterEditorPanel::newExpression()
{
    if (!m_character)
        return;
    const Expression base = m_character->expression(selectedExpressionId());
    ExpressionEditorDialog dialog(*m_character, makeCustomExpression(base, tr("%1 (custom)").arg(base.name)), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Expression e = dialog.expression();
    edit([&](Character& c) { c.customExpressions << e; }, tr("Add expression \"%1\"").arg(e.name));
    selectExpression(e.id);
}

void CharacterEditorPanel::editExpression()
{
    const QString id = selectedExpressionId();
    if (!m_character || isBuiltInExpressionId(id))
        return;
    ExpressionEditorDialog dialog(*m_character, m_character->expression(id), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const Expression e = dialog.expression();
    edit(
        [&](Character& c) {
            for (Expression& x : c.customExpressions) {
                if (x.id == id)
                    x = e;
            }
        },
        tr("Edit expression \"%1\"").arg(e.name));
    emit expressionPreviewRequested(id);
}

void CharacterEditorPanel::deleteExpression()
{
    const QString id = selectedExpressionId();
    if (!m_character || isBuiltInExpressionId(id))
        return;
    const QString name = m_character->expression(id).name;
    edit(
        [&](Character& c) {
            c.customExpressions.removeIf([&](const Expression& e) { return e.id == id; });
            if (c.defaultExpressionId == id)
                c.defaultExpressionId = QStringLiteral("neutral");
        },
        tr("Delete expression \"%1\"").arg(name));
}

void CharacterEditorPanel::setDefaultExpression()
{
    const QString id = selectedExpressionId();
    if (!m_character || id.isEmpty())
        return;
    edit([&](Character& c) { c.defaultExpressionId = id; }, tr("Set default expression"));
}

void CharacterEditorPanel::moveLayer(int delta)
{
    const int i = currentLayer();
    const int j = i + delta;
    if (i < 0 || j < 0 || j >= m_character->layers.size())
        return;
    edit([&](Character& c) { c.layers.swapItemsAt(i, j); }, tr("Reorder layers"));
    m_layers->setCurrentRow(j);
}

void CharacterEditorPanel::removeLayer()
{
    const int i = currentLayer();
    if (i < 0)
        return;
    edit([&](Character& c) { c.layers.removeAt(i); }, tr("Remove layer"));
}

} // namespace cf::ui
