#pragma once

#include <QString>
#include <QUndoCommand>

/// Generic undo commands for document libraries (characters, scenes, …).
///
/// Library must provide insertRaw(const Doc&), removeRaw(const QString& id)
/// and replaceRaw(const Doc&). Doc must have a QString id member.
/// Commands store complete documents, which keeps undo simple and exact.
namespace cf::document {

template <typename Library, typename Doc>
class AddCommand : public QUndoCommand {
public:
    AddCommand(Library& lib, Doc doc, const QString& text)
        : m_lib(lib)
        , m_doc(std::move(doc))
    {
        setText(text);
    }
    void redo() override { m_lib.insertRaw(m_doc); }
    void undo() override { m_lib.removeRaw(m_doc.id); }

private:
    Library& m_lib;
    Doc m_doc;
};

template <typename Library, typename Doc>
class RemoveCommand : public QUndoCommand {
public:
    RemoveCommand(Library& lib, Doc doc, const QString& text)
        : m_lib(lib)
        , m_doc(std::move(doc))
    {
        setText(text);
    }
    void redo() override { m_lib.removeRaw(m_doc.id); }
    void undo() override { m_lib.insertRaw(m_doc); }

private:
    Library& m_lib;
    Doc m_doc;
};

/// Replaces a document. Consecutive updates of the same document with the
/// same merge key (>= 0) merge into one undo step.
template <typename Library, typename Doc>
class UpdateCommand : public QUndoCommand {
public:
    UpdateCommand(Library& lib, Doc before, Doc after, const QString& text, int commandIdBase, int mergeKey)
        : m_lib(lib)
        , m_before(std::move(before))
        , m_after(std::move(after))
        , m_id(mergeKey < 0 ? -1 : commandIdBase + mergeKey)
    {
        setText(text);
    }
    void redo() override { m_lib.replaceRaw(m_after); }
    void undo() override { m_lib.replaceRaw(m_before); }
    int id() const override { return m_id; }
    bool mergeWith(const QUndoCommand* other) override
    {
        const auto* o = static_cast<const UpdateCommand*>(other);
        if (o->m_after.id != m_after.id)
            return false;
        m_after = o->m_after;
        return true;
    }

private:
    Library& m_lib;
    Doc m_before;
    Doc m_after;
    int m_id;
};

} // namespace cf::document
