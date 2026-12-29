/**
 * @file	    Result.hpp
 * @author	    yc.jeon (Eskeptor)
 * @version     1.0.0
 * @date        2026.12.29
 */

#pragma once

#include <concepts>
#include <optional>
#include <utility>
#include <variant>

namespace esk::modubus
{
    template <typename T, typename E>
    class CResult
    {
    public:
        using Value = T;
        using Error = E;

        CResult(T cValue)
            : m_Storage(std::move(cValue))
        {
        }

        CResult(E cError)
            : m_Storage(std::move(cError))
        {
        }

        static CResult Success(T cValue)
        {
            return CResult(std::move(cValue));
        }

        static CResult Failure(E cError)
        {
            return CResult(std::move(cError));
        }

        bool HasValue() const noexcept
        {
            return std::holds_alternative<T>(m_Storage);
        }

        explicit operator bool() const noexcept
        {
            return HasValue();
        }

        const T& GetValue() const&
        {
            return std::get<T>(m_Storage);
        }

        T& GetValue() &
        {
            return std::get<T>(m_Storage);
        }

        T&& GetValue() &&
        {
            return std::get<T>(std::move(m_Storage));
        }

        const E& GetError() const&
        {
            return std::get<E>(m_Storage);
        }

        E& GetError() &
        {
            return std::get<E>(m_Storage);
        }

    private:
        std::variant<T, E> m_Storage;
    };

    template <typename E>
    class CResult<void, E>
    {
    public:
        CResult() = default;
        CResult(E cError
            : m_Error(std::move(cError))
        {

        }

        static CResult Success()
        {
            return CResult{};
        }

        static CResult Failure(E cError)
        {
            return CResult(std::move(cError));
        }

        bool HasValue() const noexcept
        {
            return !m_Error.has_value();
        }

        explicit operator bool() const noexcept
        {
            return HasValue();
        }

        const E& GetError() const&
        {
            return *m_Error;
        }

    private:
        std::optional<E> m_Error;
    };

} // namespace modubus
