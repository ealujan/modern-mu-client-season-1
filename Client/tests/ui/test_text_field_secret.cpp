#include "Ui/TextField.h"

#include "Core/Wipe.h"

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

// Not with MSVC: the client's libraries are DLLs there, with their own operator new, and this one cannot take their
// blocks.
#ifndef _MSC_VER
namespace
{
constexpr std::string_view Secret = "secretsecretsecret";
// The first letters are enough to know a copy of it.
constexpr std::string_view SecretStart = Secret.substr(0, 6);
// Before each block, its size.
constexpr std::size_t Header = alignof(std::max_align_t);

bool g_watching = false;
int g_freedWithTheSecret = 0;

void Release(void* memory) noexcept
{
    if (memory == nullptr)
        return;
    auto* block = static_cast<unsigned char*>(memory) - Header;
    std::size_t size = 0;
    std::memcpy(&size, block, sizeof(size));
    if (g_watching &&
        std::string_view(static_cast<const char*>(memory), size).find(SecretStart) != std::string_view::npos)
        ++g_freedWithTheSecret;
    std::free(block);
}
} // namespace

void* operator new(std::size_t size)
{
    auto* block = static_cast<unsigned char*>(std::malloc(size + Header));
    if (block == nullptr)
        throw std::bad_alloc{};
    std::memcpy(block, &size, sizeof(size));
    return block + Header;
}

void operator delete(void* memory) noexcept
{
    Release(memory);
}

void operator delete(void* memory, std::size_t /*size*/) noexcept
{
    Release(memory);
}

namespace
{
using Client::Ui::TextField;

// ADR 0033: a password does not stay behind in the heap's freed blocks while it is typed and handed over.
TEST(TextFieldSecretTest, TypingAPasswordFreesNoCopyOfIt)
{
    TextField field(Secret.size(), true, TextField::Charset::Windows1252Xp);
    g_watching = true;

    for (const char letter : Secret)
        field.Type(std::string_view(&letter, 1));
    std::string sent = field.Encoded();
    const std::size_t size = field.Size();
    Client::Core::Wipe(sent);
    g_watching = false;

    EXPECT_EQ(size, Secret.size());
    EXPECT_EQ(g_freedWithTheSecret, 0);
}
} // namespace
#endif
