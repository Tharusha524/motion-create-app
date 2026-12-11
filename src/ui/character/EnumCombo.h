#pragma once

#include "core/character/CharacterTypes.h"

#include <QComboBox>

/// Helpers for combo boxes that list the values of a character option enum.
namespace cf::ui {

template <typename E>
QComboBox* makeEnumCombo(QWidget* parent, const QString& objectName)
{
    auto* combo = new QComboBox(parent);
    combo->setObjectName(objectName);
    for (const auto& e : character::enumEntries<E>())
        combo->addItem(e.label, e.id);
    return combo;
}

template <typename E>
void setEnumCombo(QComboBox* combo, E value)
{
    combo->setCurrentIndex(combo->findData(character::enumId(value)));
}

template <typename E>
E enumComboValue(const QComboBox* combo)
{
    return character::enumFromId<E>(combo->currentData().toString(), character::enumEntries<E>().constFirst().value);
}

} // namespace cf::ui
