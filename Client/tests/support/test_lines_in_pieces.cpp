#include "support/LinesInPieces.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

// What a replay may accept as "the recorded texts, read back in pieces": support/LinesInPieces.h.
namespace Client::Tests
{
namespace
{
constexpr std::string_view Recorded =
    "f1 down step sound=-1 | draw rand=1+2 texts=Fuerza: 30|     || | sent c1040b | overlay=0";

// The recorded line with other texts.
std::string With(std::string_view texts)
{
    return "f1 down step sound=-1 | draw rand=1+2 texts=" + std::string(texts) + " | sent c1040b | overlay=0";
}

TEST(LinesInPiecesTest, TakesTheRecordedLine)
{
    EXPECT_TRUE(IsTheLineInPieces(Recorded, Recorded));
    EXPECT_TRUE(IsTheLineInPieces(With("-"), With("-")));
}

TEST(LinesInPiecesTest, TakesATextCutInPiecesAndAShorterRowOfSpaces)
{
    EXPECT_TRUE(IsTheLineInPieces(With("Fuer|za: |30|     ||"), Recorded));
    EXPECT_TRUE(IsTheLineInPieces(With("Fuerza: 30|  ||"), Recorded));
    // A last text that ends in a space.
    EXPECT_TRUE(IsTheLineInPieces(With("actual| |"), With("actual |")));
}

TEST(LinesInPiecesTest, TakesTheTradesLineWithoutItsUnreadTexts)
{
    const std::string recorded = With("Negociar|Sobre 10||Cuidado!|Noticia|");

    EXPECT_TRUE(IsTheLineInPieces(With("Negociar|Sobre 10|Cuidado!|Noticia|"), recorded));
    // The warning may be missing while the reader met it faint, and only then.
    EXPECT_TRUE(IsTheLineInPieces(With("Negociar|Sobre 10|<faint>|Noticia|"), recorded));
    EXPECT_FALSE(IsTheLineInPieces(With("Negociar|Sobre 10|Noticia|"), recorded));
    EXPECT_FALSE(IsTheLineInPieces(With("Negociar|<faint>|Noticia|"), recorded));
    // Only the recorded line's two texts may be missing: none more, and no other empty one.
    for (const std::string_view texts :
         {"Negociar|Sobre 10|Cuidado!|Cuidado!|Noticia|", "Negociar|Sobre 10|||Noticia|", "Negociar||Sobre 10|Noticia|",
          "Negociar|Sobre 10|Noticia||", "Negociar|Sobre 10|Noticia|Cuidado!|"})
        EXPECT_FALSE(IsTheLineInPieces(With("<faint>|" + std::string(texts)), recorded)) << texts;
    EXPECT_FALSE(IsTheLineInPieces(With("<faint>|Negociar|Noticia|"), With("Negociar||Noticia|")));
    // Only the trade's and the shops' lines have texts the reader leaves out.
    EXPECT_FALSE(IsTheLineInPieces(With("<faint>|Sobre 10|Noticia|"), With("Sobre 10||Cuidado!|Noticia|")));
}

TEST(LinesInPiecesTest, TakesThePersonalShopsLineWithAllItsPulsingTextsOrNone)
{
    const std::string recorded =
        With("Loja pessoal||Cuidado!|Precio|Todos os itens foram vendidos|so pode comprar usando zen|");

    EXPECT_TRUE(IsTheLineInPieces(recorded, recorded));
    EXPECT_TRUE(IsTheLineInPieces(With("Loja pessoal||<faint>|Precio|"), recorded));
    EXPECT_FALSE(IsTheLineInPieces(With("Loja pessoal||Precio|"), recorded));
    // They share one pulse: one alone is never missing, faint or not.
    for (const std::string_view texts :
         {"Loja pessoal||Cuidado!|Precio|so pode comprar usando zen|",
          "Loja pessoal||Precio|Todos os itens foram vendidos|so pode comprar usando zen|",
          "Loja pessoal||Cuidado!|Precio|"})
    {
        EXPECT_FALSE(IsTheLineInPieces(With(texts), recorded)) << texts;
        EXPECT_FALSE(IsTheLineInPieces(With("<faint>|" + std::string(texts)), recorded)) << texts;
    }
    // No other text missing, the empty name among them, and none more.
    for (const std::string_view texts :
         {"Loja pessoal|Precio|", "Loja pessoal||", "Loja pessoal||Precio|Cuidado!|", "Loja pessoal||Precio||"})
        EXPECT_FALSE(IsTheLineInPieces(With("<faint>|" + std::string(texts)), recorded)) << texts;
    // The shops' pulsing texts may not be missing from the trade's line.
    EXPECT_FALSE(IsTheLineInPieces(With("<faint>|Negociar|"), With("Negociar|so pode comprar usando zen|")));
}

TEST(LinesInPiecesTest, RefusesAnotherText)
{
    for (const std::string_view texts :
         {"Fuerza: 31|     ||", "Fuerza: 3|     ||", "Fuerza: 300|     ||", "     ||", "Fuerza: 30|     |Fuerza: 30||",
          "     |Fuerza: 30||", "Fuerza: 30     ||", "Fuerza: 30|     ||x|", "-"})
        EXPECT_FALSE(IsTheLineInPieces(With(texts), Recorded)) << texts;
}

TEST(LinesInPiecesTest, RefusesAnEmptyTextMoreOrLess)
{
    for (const std::string_view texts : {"|Fuerza: 30|     ||", "Fuer||za: 30|     ||", "Fuerza: 30||     ||",
                                         "Fuerza: 30|     |||", "Fuerza: 30|     |"})
        EXPECT_FALSE(IsTheLineInPieces(With(texts), Recorded)) << texts;
}

TEST(LinesInPiecesTest, RefusesARowOfSpacesMissingTwiceWiderOrMoved)
{
    for (const std::string_view texts : {"Fuerza: 30||", "Fuerza: 30|     |     ||", "Fuerza: 30|  |  ||",
                                         "Fuerza: 30|      ||", "Fuerza: 30||     |"})
        EXPECT_FALSE(IsTheLineInPieces(With(texts), Recorded)) << texts;
}

TEST(LinesInPiecesTest, RefusesAnyChangeOutsideTheTexts)
{
    std::string line(Recorded);
    line.insert(line.find("rand="), "|");
    EXPECT_FALSE(IsTheLineInPieces(line, Recorded));
    line = std::string(Recorded);
    line.insert(line.find("040b"), "|");
    EXPECT_FALSE(IsTheLineInPieces(line, Recorded));
    line = std::string(Recorded);
    line.back() = '1';
    EXPECT_FALSE(IsTheLineInPieces(line, Recorded));
}
} // namespace
} // namespace Client::Tests
