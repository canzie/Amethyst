#include "text/text_test_env.h"

#include "components/text_area.h"
#include "modules/style.h"
#include "utils/packing.h"

#include <gtest/gtest.h>

using namespace Amethyst;
using namespace AmethystTest;

namespace {

struct TextAreaFixture : ::testing::Test {
    TextEnv env;
    TestWindow win;
    LineSource source{{"abc", "abcdefgh", ""}};
    TextArea *area = nullptr;

    void SetUp() override
    {
        area = win->add<TextArea>();
        place(area, 0, 0, 400, 200);
        win.layout();
        area->setSource(&source);
        area->draw(env.ctx);
        area->focus();
    }

    void frame()
    {
        win->tick(0.016f);
        area->draw(env.ctx);
    }
};

} // namespace

TEST_F(TextAreaFixture, TypesAtCursor)
{
    area->setCursorPosition({0, 3});
    typeText("xy");
    frame();
    EXPECT_EQ(source.line(0), "abcxy");
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{0, 5}));
}

// regression: keys were drained before characters, so 'a', Enter, 'b' in one frame became "\nab"
TEST_F(TextAreaFixture, KeysAndCharactersKeepTheirOrder)
{
    area->setCursorPosition({2, 0});
    typeText("a");
    pressKey(KEY_ENTER);
    typeText("b");
    frame();
    EXPECT_EQ(source.line(2), "a");
    EXPECT_EQ(source.line(3), "b");
}

// regression: after an edit rowForLine still answered from the pre-edit rows, so the goal x
// for a following Down was measured on the old, shorter line
TEST_F(TextAreaFixture, CursorXAfterEditUsesTheEditedLine)
{
    area->setCursorPosition({0, 3});
    typeText("de");
    pressKey(KEY_DOWN);
    win->tick(0.016f); // no draw between the edit and the Down
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{1, 5}));
}

TEST_F(TextAreaFixture, BackspaceJoinsLines)
{
    area->setCursorPosition({1, 0});
    pressKey(KEY_BACKSPACE);
    frame();
    EXPECT_EQ(source.line(0), "abcabcdefgh");
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{0, 3}));
}

TEST_F(TextAreaFixture, BackspaceRemovesWholeCodepoint)
{
    area->setCursorPosition({2, 0});
    InputInterface::onChar(0x20ACu);
    frame();
    EXPECT_EQ(source.line(2), "\xE2\x82\xAC");
    pressKey(KEY_BACKSPACE);
    frame();
    EXPECT_EQ(source.line(2), "");
}

TEST_F(TextAreaFixture, SelectAllAndTypeReplaces)
{
    pressKey(KEY_A, MOD_CONTROL);
    typeText("z");
    frame();
    EXPECT_EQ(source.lineCount(), 1u);
    EXPECT_EQ(source.line(0), "z");
}

TEST_F(TextAreaFixture, ShiftSelectionAndCopy)
{
    std::string clipboard;
    InputInterface::onSetClipboardText = [&](const std::string &text) { clipboard = text; };

    area->setCursorPosition({0, 1});
    pressKey(KEY_DOWN, MOD_SHIFT);
    pressKey(KEY_C, MOD_CONTROL);
    frame();
    EXPECT_TRUE(area->hasSelection());
    EXPECT_EQ(clipboard, "bc\na");

    InputInterface::onSetClipboardText = nullptr;
}

TEST_F(TextAreaFixture, PasteStripsCarriageReturns)
{
    InputInterface::onGetClipboardText = [] { return std::string("1\r\n2"); };
    area->setCursorPosition({2, 0});
    pressKey(KEY_V, MOD_CONTROL);
    frame();
    EXPECT_EQ(source.line(2), "1");
    EXPECT_EQ(source.line(3), "2");
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{3, 1}));
    InputInterface::onGetClipboardText = nullptr;
}

TEST_F(TextAreaFixture, ExternalEditClampsCursor)
{
    area->setCursorPosition({1, 8});
    source.replace(TextRange{{1, 2}, {1, 8}}, {});
    area->draw(env.ctx);
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{1, 2}));
}

TEST_F(TextAreaFixture, ReadOnlyIgnoresEdits)
{
    area->setTextAreaProperties({.readOnly = true});
    area->setCursorPosition({0, 0});
    typeText("q");
    pressKey(KEY_DELETE);
    frame();
    EXPECT_EQ(source.line(0), "abc");
}

TEST_F(TextAreaFixture, PointOfAPositionLeadsBackToIt)
{
    const float lineHeight = area->getLineHeight();
    ASSERT_GT(lineHeight, 0.0f);

    const vec2 onF = area->getPointOf({1, 5});
    EXPECT_FLOAT_EQ(onF.y, area->absoluteContentPosition.y + lineHeight);
    EXPECT_EQ(area->getPositionAt(onF + vec2(1.0f, lineHeight * 0.5f)), (TextPosition{1, 5}));

    area->scrollToLine(1);
    area->draw(env.ctx);
    EXPECT_FLOAT_EQ(area->getPointOf({1, 5}).y, area->absoluteContentPosition.y);
    EXPECT_FLOAT_EQ(area->getPointOf({0, 0}).y, area->absoluteContentPosition.y - lineHeight);
}

TEST_F(TextAreaFixture, ReplaceTextPutsTheCursorBehindIt)
{
    area->replaceText({{0, 1}, {1, 6}}, "X\nYZ");
    frame();
    EXPECT_EQ(source.line(0), "aX");
    EXPECT_EQ(source.line(1), "YZgh");
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{1, 2}));

    area->setTextAreaProperties({.readOnly = true});
    area->replaceText({{0, 0}, {0, 1}}, "");
    EXPECT_EQ(source.line(0), "aX");
}

TEST_F(TextAreaFixture, InterceptedKeysNeverReachTheArea)
{
    area->setCursorPosition({0, 0});
    area->interceptKey = [](const KeyEvent &event) { return event.key == KEY_ENTER; };
    pressKey(KEY_ENTER);
    pressKey(KEY_RIGHT);
    frame();
    EXPECT_EQ(source.lineCount(), 3u);
    EXPECT_EQ(area->getCursorPosition(), (TextPosition{0, 1}));
}

namespace {

class LineSourceWithRuns : public LineSource {
  public:
    using LineSource::LineSource;

    void appendLineRuns(uint64_t index, std::vector<TextRun> &out) const override
    {
        if (index == 1) {
            out.push_back({2, 4, Style::classToken("red")});
            out.push_back({6, 7, Style::classToken("green")});
        }
    }
};

struct TextRunFixture : TextAreaFixture {
    LineSourceWithRuns styled{{"abc", "abcdefgh"}};

    void SetUp() override
    {
        ASSERT_TRUE(Style::loadFromString(".red { text-color: #FF0000; } .green { text-color: #00FF00; }"));
        TextAreaFixture::SetUp();
        area->setSource(&styled);
        area->draw(env.ctx);
    }

    void TearDown() override { Style::install(Style{}); }

    std::vector<uint32_t> glyphColors(uint32_t row) const
    {
        const GlyphBuffer *buffer = env.geometry->getGlyphBuffer();
        const GlyphSlice slice = buffer->sliceData()[0];
        const GlyphLine line = buffer->lineData()[slice.firstLine + row];
        std::vector<uint32_t> colors;
        for (uint32_t i = 0; i < line.glyphCount; i++) {
            colors.push_back(buffer->glyphData()[slice.firstGlyph + line.glyphStart + i].color);
        }
        return colors;
    }

    vec2 middleOfCharacter(uint64_t line, std::string_view before, std::string_view character) const
    {
        const float fontSize = area->getTextAreaProperties().text.fontSize;
        const float start = env.processor.measureTextSize(std::string(before), FontId{}, fontSize, 1.0f, 1.0f).x;
        const float width = env.processor.measureTextSize(std::string(character), FontId{}, fontSize, 1.0f, 1.0f).x;
        const float lineHeight = env.processor.getMetricsAtlas(FontId{}, fontSize).lineHeight;
        return area->absoluteContentPosition + vec2(start + width * 0.5f, (static_cast<float>(line) + 0.5f) * lineHeight);
    }
};

} // namespace

TEST_F(TextRunFixture, RunsColorOnlyTheirColumns)
{
    const uint32_t plain = packColor(area->getTextAreaProperties().text.textColor);
    const uint32_t red = packColor(Color4{1.0f, 0.0f, 0.0f, 1.0f});
    const uint32_t green = packColor(Color4{0.0f, 1.0f, 0.0f, 1.0f});
    EXPECT_EQ(glyphColors(0), (std::vector<uint32_t>{plain, plain, plain}));
    EXPECT_EQ(glyphColors(1), (std::vector<uint32_t>{plain, plain, red, red, plain, plain, green, plain}));
}

TEST_F(TextRunFixture, ThemeReloadRecolorsRuns)
{
    ASSERT_TRUE(Style::loadFromString(".red { text-color: #0000FF; }"));
    win.layout();
    area->draw(env.ctx);
    EXPECT_EQ(glyphColors(1).at(2), packColor(Color4{0.0f, 0.0f, 1.0f, 1.0f}));
}

TEST_F(TextRunFixture, FindsTheRunUnderAPoint)
{
    const vec2 onD = middleOfCharacter(1, "abc", "d");
    ASSERT_TRUE(area->getRunAt(onD).has_value());
    EXPECT_EQ(area->getRunAt(onD)->styleClass, Style::classToken("red"));
    EXPECT_EQ(area->getPositionAt(onD), (TextPosition{1, 3}));

    const vec2 onG = middleOfCharacter(1, "abcdef", "g");
    ASSERT_TRUE(area->getRunAt(onG).has_value());
    EXPECT_EQ(area->getRunAt(onG)->styleClass, Style::classToken("green"));
    EXPECT_FALSE(area->getRunAt(middleOfCharacter(1, "abcdefg", "h")).has_value());

    const vec2 onE = middleOfCharacter(1, "abcd", "e");
    EXPECT_FALSE(area->getRunAt(onE).has_value());
    EXPECT_EQ(area->getPositionAt(onE), (TextPosition{1, 4}));
}

TEST_F(TextRunFixture, NoPositionWhereNoTextIsDrawn)
{
    const vec2 pastTheLine = middleOfCharacter(1, "abcdefgh", "wwww");
    const vec2 belowTheText = middleOfCharacter(4, "", "a");
    EXPECT_FALSE(area->getPositionAt(pastTheLine).has_value());
    EXPECT_FALSE(area->getPositionAt(belowTheText).has_value());
    EXPECT_FALSE(area->getPositionAt(area->absoluteContentPosition - vec2(5.0f, 0.0f)).has_value());
}
