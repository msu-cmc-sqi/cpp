#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using ll = long long;

class TokenBuffer
{
public:
    // Конструктор
    TokenBuffer() noexcept : m_data(nullptr), m_size(0) {};
    explicit TokenBuffer(std::size_t size) : m_size(size)
    {
        if (m_size > 0)
        {
            m_data = new int[m_size];
        }
        else
        {
            m_data = nullptr;
        }
    }
    // Деструктор
    ~TokenBuffer()
    {
        if (m_data)
            delete[] m_data;
    }
    // Конструктор копирования
    TokenBuffer(const TokenBuffer &other) : m_size(other.m_size)
    {
        if (m_size > 0)
        {
            m_data = new int[m_size];
            std::copy(other.m_data, other.m_data + m_size, m_data);
        }
        else
        {
            m_data = nullptr;
        }
    }
    // Оператор копирующего присваивания
    TokenBuffer &operator=(const TokenBuffer &other)
    {
        if (this != &other)
        {
            TokenBuffer temp(other);
            std::swap(m_data, temp.m_data);
            std::swap(m_size, temp.m_size);
        }
        return *this;
    }
    // Конструктор перемещения
    TokenBuffer(TokenBuffer &&other) noexcept : m_data(other.m_data), m_size(other.m_size)
    {
        other.m_data = nullptr;
        other.m_size = 0;
    }
    // Оператор перемещающего присваивания
    TokenBuffer &operator=(TokenBuffer &&other) noexcept
    {
        if (this != &other)
        {
            delete[] m_data;
            m_data = other.m_data;
            m_size = other.m_size;
            other.m_data = nullptr;
            other.m_size = 0;
        }
        return *this;
    }

    std::size_t size() const noexcept
    {
        return m_size;
    }
    int *data() noexcept
    {
        return m_data;
    }
    const int *data() const noexcept
    {
        return m_data;
    }
    int &operator[](std::size_t index) noexcept
    {
        return m_data[index];
    }
    const int &operator[](std::size_t index) const noexcept{
        return m_data[index];
    }

private:
    int *m_data;
    std::size_t m_size;
};

int main()
{
    return 0;
}