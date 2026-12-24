#pragma once

// StringBuilder.hpp — minimal chained string builder for C++14 (no
// std::format): appends strings, chars, and arithmetic values.

#include <cstddef>
#include <locale>
#include <sstream>
#include <string>
#include <type_traits>

namespace bbcore {
namespace common {

class StringBuilder {
public:
    StringBuilder() = default;

    StringBuilder& append(const std::string& text) {
        m_buffer += text;
        return *this;
    }

    StringBuilder& append(const char* text) {
        if (text != nullptr) {
            m_buffer += text;
        }
        return *this;
    }

    StringBuilder& append(char ch) {
        m_buffer.push_back(ch);
        return *this;
    }

    template <typename T,
              typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
    StringBuilder& append(T value) {
        std::ostringstream out;
        // Pin the classic locale so a comma decimal separator in the global
        // locale cannot change the rendered text.
        out.imbue(std::locale::classic());
        out << value;
        m_buffer += out.str();
        return *this;
    }

    template <typename T>
    StringBuilder& appendLine(const T& value) {
        append(value);
        return appendLine();
    }

    StringBuilder& appendLine() {
        m_buffer.push_back('\n');
        return *this;
    }

    void clear() noexcept { m_buffer.clear(); }

    std::size_t size() const noexcept { return m_buffer.size(); }

    bool empty() const noexcept { return m_buffer.empty(); }

    const std::string& str() const noexcept { return m_buffer; }

    // Moves the accumulated text out and leaves the builder empty.
    std::string take() {
        std::string out;
        out.swap(m_buffer);
        return out;
    }

private:
    std::string m_buffer;
};

}  // namespace common
}  // namespace bbcore
