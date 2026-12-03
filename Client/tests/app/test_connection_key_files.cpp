#include "Session/ConnectionKeyFiles.h"

#include "Crypto/CryptoError.h"
#include "Crypto/SimpleModulus.h"
#include "Crypto/SimpleModulusKeyFile.h"

#include "support/GoldenDir.h"
#include "support/KeyFiles.h"
#include "support/SimpleModulusKeys.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

// Client::Session::LoadConnectionKeys: Enc1.dat and Dec2.dat from the data folder (CL4.4, PR B). No key file goes to
// Git (D-C7): the failing cases use an empty temporary folder or one with a file that is not a key; the loading ones,
// two files the test writes with SimpleModulusKeys.h's synthetic keys, and the golden folder. Errors are printed whole
// since they never carry a key byte; keys are compared with EXPECT_TRUE, which does not print them.
namespace
{
using Client::Crypto::CryptoError;
using Client::Crypto::CryptoErrorText;
using Client::Crypto::KeyFileMagic;
using Client::Crypto::KeyFileSize;
using Client::Crypto::KeyFileXor;
using Client::Crypto::Lanes;
using Client::Crypto::LoadDecryptionKey;
using Client::Crypto::LoadEncryptionKey;
using Client::Session::DecryptionKeyFileName;
using Client::Session::EncryptionKeyFileName;
using Client::Session::LoadConnectionKeys;
using Client::Tests::LoadKeyFile;
using Client::Tests::Pair17;
using Client::Tests::Pair18;
using Client::Tests::TemporaryFolder;

bool Says(const std::string& text, std::string_view part)
{
    return text.find(part) != std::string::npos;
}

// A file with `text`, which is not a key.
void WriteFile(const std::filesystem::path& path, std::string_view text)
{
    std::ofstream file(path, std::ios::binary);
    file << text;
}

// `count` bytes of `value`, in little endian.
void AppendLe(std::string& bytes, std::uint32_t value, int count)
{
    for (int index = 0; index < count; ++index)
    {
        bytes.push_back(static_cast<char>((value >> (8 * index)) & 0xFF));
    }
}

// `key` as a key file stores it (SimpleModulusKeyFile.h): the magic, the size and the three blocks, each u32 with its
// lane's XOR. The temporary folder deletes it.
template <typename Key> void WriteKeyFile(const std::filesystem::path& path, const Key& key)
{
    std::string bytes;
    AppendLe(bytes, KeyFileMagic, 2);
    AppendLe(bytes, static_cast<std::uint32_t>(KeyFileSize), 4);
    for (const Lanes* block : {&key.Modulus(), &key.Key(), &key.XorKey()})
    {
        for (std::size_t lane = 0; lane < block->size(); ++lane)
        {
            AppendLe(bytes, (*block)[lane] ^ KeyFileXor[lane], 4);
        }
    }
    ASSERT_EQ(bytes.size(), KeyFileSize);
    std::ofstream file(path, std::ios::binary);
    file << bytes;
    ASSERT_TRUE(file.good());
}

// Whether two keys have the same three blocks.
template <typename Key> bool SameLanes(const Key& a, const Key& b)
{
    return a.Modulus() == b.Modulus() && a.Key() == b.Key() && a.XorKey() == b.XorKey();
}

// Without a data folder there is nowhere to take them from: the error names both files and how to give it.
TEST(ConnectionKeyFilesTest, WithoutADataFolderNamesBoth)
{
    const auto loaded = LoadConnectionKeys(std::nullopt);

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_TRUE(Says(loaded.Error(), EncryptionKeyFileName)) << loaded.Error();
    EXPECT_TRUE(Says(loaded.Error(), DecryptionKeyFileName)) << loaded.Error();
    EXPECT_TRUE(Says(loaded.Error(), "--data")) << loaded.Error();
}

// A folder without the keys: the error names both, each with what happened to it.
TEST(ConnectionKeyFilesTest, AFolderWithoutThemNamesBoth)
{
    const TemporaryFolder folder("claves-vacia");

    const auto loaded = LoadConnectionKeys(folder.Path());

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_TRUE(Says(loaded.Error(), std::string("no está ") + std::string(EncryptionKeyFileName))) << loaded.Error();
    EXPECT_TRUE(Says(loaded.Error(), std::string("no está ") + std::string(DecryptionKeyFileName))) << loaded.Error();
}

// An Enc1.dat that is not a key says why it does not load, with CryptoErrorText's text, and the missing Dec2.dat is
// reported too: both problems in one message.
TEST(ConnectionKeyFilesTest, AFileThatIsNotAKeySaysWhy)
{
    const TemporaryFolder folder("claves-rota");
    WriteFile(folder.Path() / EncryptionKeyFileName, "no es una clave");

    const auto loaded = LoadConnectionKeys(folder.Path());

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_TRUE(Says(loaded.Error(), CryptoErrorText(CryptoError::InvalidKeyFile))) << loaded.Error();
    EXPECT_TRUE(Says(loaded.Error(), std::string("no está ") + std::string(DecryptionKeyFileName))) << loaded.Error();
}

// A folder with the key's name is not a file, and is not read.
TEST(ConnectionKeyFilesTest, AFolderInsteadOfAFileIsNamed)
{
    const TemporaryFolder folder("claves-carpeta");
    std::filesystem::create_directory(folder.Path() / DecryptionKeyFileName);

    const auto loaded = LoadConnectionKeys(folder.Path());

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_TRUE(Says(loaded.Error(), std::string(DecryptionKeyFileName) + " no es un archivo")) << loaded.Error();
}

// With two keys of different pairs, written when the test runs: Enc1.dat gives the encryption key and Dec2.dat the
// decryption key, each with its file's blocks. The loading path, in CI too, where the golden folder is absent.
TEST(ConnectionKeyFilesTest, LoadsEachKeyFromItsFile)
{
    const TemporaryFolder folder("claves-sinteticas");
    const auto encryption = Pair17().encryption;
    const auto decryption = Pair18().decryption;
    ASSERT_NO_FATAL_FAILURE(WriteKeyFile(folder.Path() / EncryptionKeyFileName, encryption));
    ASSERT_NO_FATAL_FAILURE(WriteKeyFile(folder.Path() / DecryptionKeyFileName, decryption));

    const auto loaded = LoadConnectionKeys(folder.Path());

    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    EXPECT_TRUE(SameLanes(loaded.Value().encryption, encryption));
    EXPECT_TRUE(SameLanes(loaded.Value().decryption, decryption));
}

class GoldenConnectionKeyFiles : public Client::Tests::GoldenDataTest
{
};

// The lab data folder's keys load, and are the same each loader gives with its file.
TEST_F(GoldenConnectionKeyFiles, LoadsTheKeysOfTheDataFolder)
{
    const auto encryption = LoadKeyFile(DataFile(EncryptionKeyFileName), LoadEncryptionKey);
    const auto decryption = LoadKeyFile(DataFile(DecryptionKeyFileName), LoadDecryptionKey);
    if (!encryption || !decryption)
    {
        FAIL() << "no cargan las claves de la carpeta golden";
    }

    const auto loaded = LoadConnectionKeys(m_dataRoot);

    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    EXPECT_TRUE(SameLanes(loaded.Value().encryption, *encryption));
    EXPECT_TRUE(SameLanes(loaded.Value().decryption, *decryption));
}

// Like the original on Windows, they are found ignoring case: copied to a folder as ENC1.DAT and dec2.dat, they load
// all the same. The folder deletes the copies.
TEST_F(GoldenConnectionKeyFiles, FindsThemWithoutMindingCase)
{
    const auto encryptionFile = DataFile(EncryptionKeyFileName);
    const auto decryptionFile = DataFile(DecryptionKeyFileName);
    if (!encryptionFile || !decryptionFile)
    {
        FAIL() << "no están las claves en la carpeta golden";
    }
    const TemporaryFolder folder("claves-mayusculas");
    std::error_code error;
    std::filesystem::copy_file(*encryptionFile, folder.Path() / "ENC1.DAT", error);
    ASSERT_FALSE(error) << error.message();
    std::filesystem::copy_file(*decryptionFile, folder.Path() / "dec2.dat", error);
    ASSERT_FALSE(error) << error.message();

    const auto loaded = LoadConnectionKeys(folder.Path());

    EXPECT_TRUE(loaded.HasValue()) << (loaded.HasValue() ? std::string() : loaded.Error());
}
} // namespace
