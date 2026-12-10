#pragma once

#include <QString>

#include <optional>
#include <utility>

namespace cf {

/// Outcome of an operation that produces no value.
///
/// A failed Status always carries a message written for the end user
/// (what went wrong and, where possible, what to do about it).
class [[nodiscard]] Status {
public:
    Status() = default;

    static Status success() { return {}; }

    static Status failure(QString message)
    {
        Status s;
        s.m_ok = false;
        s.m_error = message.isEmpty() ? QStringLiteral("Unknown error.") : std::move(message);
        return s;
    }

    bool ok() const noexcept { return m_ok; }
    const QString& error() const noexcept { return m_error; }

private:
    bool m_ok = true;
    QString m_error;
};

/// Either a value of type T or a failure Status.
template <typename T>
class [[nodiscard]] Result {
public:
    Result(T value) : m_value(std::move(value)) {}

    Result(Status failure) : m_status(std::move(failure))
    {
        if (m_status.ok())
            m_status = Status::failure(QStringLiteral("Internal error: result has no value."));
    }

    static Result failure(QString message) { return Result(Status::failure(std::move(message))); }

    bool ok() const noexcept { return m_value.has_value(); }

    T& value() & { return *m_value; }
    const T& value() const& { return *m_value; }
    T&& value() && { return std::move(*m_value); }

    QString error() const { return m_status.error(); }
    Status status() const { return ok() ? Status::success() : m_status; }

private:
    std::optional<T> m_value;
    Status m_status;
};

} // namespace cf
