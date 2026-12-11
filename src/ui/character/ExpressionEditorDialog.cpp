#include "ui/character/ExpressionEditorDialog.h"

#include "ui/character/CharacterCanvas.h"
#include "ui/character/EnumCombo.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

namespace cf::ui {

using namespace character;

ExpressionEditorDialog::ExpressionEditorDialog(const Character& character, const Expression& initial, QWidget* parent)
    : QDialog(parent)
    , m_base(initial)
{
    setWindowTitle(tr("Expression"));
    setObjectName(QStringLiteral("ExpressionEditorDialog"));

    auto* root = new QHBoxLayout(this);
    auto* left = new QVBoxLayout();
    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);

    m_name = new QLineEdit(initial.name, this);
    m_name->setMaxLength(60);
    m_name->setMinimumWidth(200);
    form->addRow(tr("Name"), m_name);

    m_eyes = makeEnumCombo<EyeState>(this, QStringLiteral("ExpressionEyes"));
    setEnumCombo(m_eyes, initial.eyes);
    form->addRow(tr("Eyes"), m_eyes);
    m_brows = makeEnumCombo<BrowState>(this, QStringLiteral("ExpressionBrows"));
    setEnumCombo(m_brows, initial.brows);
    form->addRow(tr("Eyebrows"), m_brows);
    m_mouth = makeEnumCombo<MouthState>(this, QStringLiteral("ExpressionMouth"));
    setEnumCombo(m_mouth, initial.mouth);
    form->addRow(tr("Mouth"), m_mouth);

    auto* extras = new QVBoxLayout();
    for (const auto& e : enumEntries<FaceExtra>()) {
        auto* box = new QCheckBox(e.label, this);
        box->setChecked(initial.has(e.value));
        connect(box, &QCheckBox::toggled, this, &ExpressionEditorDialog::updatePreview);
        extras->addWidget(box);
        m_extras.insert(e.value, box);
    }
    form->addRow(tr("Extras"), extras);
    left->addLayout(form);

    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("ErrorText"));
    m_error->hide();
    left->addWidget(m_error);
    left->addStretch();

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ExpressionEditorDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ExpressionEditorDialog::reject);
    left->addWidget(buttons);
    root->addLayout(left);

    m_preview = new CharacterCanvas(this);
    m_preview->setMinimumSize(240, 300);
    m_preview->setCharacter(character);
    root->addWidget(m_preview, 1);

    for (QComboBox* c : {m_eyes, m_brows, m_mouth})
        connect(c, &QComboBox::currentIndexChanged, this, &ExpressionEditorDialog::updatePreview);
    updatePreview();
}

Expression ExpressionEditorDialog::expression() const
{
    Expression e = m_base;
    e.name = m_name->text().trimmed();
    e.eyes = enumComboValue<EyeState>(m_eyes);
    e.brows = enumComboValue<BrowState>(m_brows);
    e.mouth = enumComboValue<MouthState>(m_mouth);
    e.extras.clear();
    for (auto it = m_extras.constBegin(); it != m_extras.constEnd(); ++it) {
        if (it.value()->isChecked())
            e.extras << it.key();
    }
    return e;
}

void ExpressionEditorDialog::updatePreview() { m_preview->setExpression(expression()); }

void ExpressionEditorDialog::accept()
{
    if (m_name->text().trimmed().isEmpty()) {
        m_error->setText(tr("Please give the expression a name."));
        m_error->show();
        return;
    }
    QDialog::accept();
}

} // namespace cf::ui
