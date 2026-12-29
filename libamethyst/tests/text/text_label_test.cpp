#include "text/text_test_env.h"

#include "components/text_button.h"
#include "components/text_label.h"
#include "modules/style.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

using namespace Amethyst;
using namespace AmethystTest;

namespace {

struct LabelFixture : ::testing::Test {
    TextEnv env;
    TestWindow win;

    bool hasGlyphs() const
    {
        GlyphBuffer *buffer = env.geometry->getGlyphBuffer();
        return buffer != nullptr && buffer->hasLiveSlices();
    }

    std::vector<InstanceData> visibleRectsOfColor(const Color4 &color)
    {
        env.geometry->flush();
        InstanceData expected{};
        expected.setFillColor(color);
        std::vector<InstanceData> found;
        for (const InstanceData &data : env.geometry->getAllocations()) {
            if (data.primitiveType == PRIMITIVE_RECT && (data.flags & INSTANCE_FLAG_VISIBLE) != 0 &&
                data.fillColor == expected.fillColor) {
                found.push_back(data);
            }
        }
        return found;
    }
};

} // namespace

// regression: setText("") returned before touching the old glyphs, so the old text stayed up
TEST_F(LabelFixture, ClearingLabelTextReleasesItsGlyphs)
{
    TextLabel *label = win->add<TextLabel>();
    place(label, 0, 0, 200, 30);
    win.layout();

    label->setText("hello");
    label->draw(env.ctx);
    ASSERT_TRUE(hasGlyphs());
    EXPECT_GT(label->getTextSize().x, 0.0f);

    label->setText("");
    label->draw(env.ctx);
    EXPECT_FALSE(hasGlyphs());
    EXPECT_EQ(label->getTextSize().x, 0.0f);

    label->setText("again");
    label->draw(env.ctx);
    EXPECT_TRUE(hasGlyphs());
}

TEST_F(LabelFixture, ClearingButtonTextReleasesItsGlyphs)
{
    TextButton *button = win->add<TextButton>();
    place(button, 0, 0, 200, 30);
    win.layout();

    button->setText("press");
    button->draw(env.ctx);
    ASSERT_TRUE(hasGlyphs());

    button->setText("");
    button->draw(env.ctx);
    EXPECT_FALSE(hasGlyphs());
    EXPECT_EQ(button->getTextSize().x, 0.0f);
}

// the measured block uses the label's own line height, the same one its layout uses
TEST_F(LabelFixture, TextSizeHonoursLineHeight)
{
    TextLabel *label = win->add<TextLabel>();
    place(label, 0, 0, 200, 80);
    win.layout();

    label->setTextStyleProperties({.fontSize = 16.0f, .lineHeight = 2.0f});
    label->setText("a\nb");
    label->draw(env.ctx);

    float line = env.processor.getMetricsAtlas(FontId{}, 16).lineHeight;
    EXPECT_FLOAT_EQ(label->getTextSize().y, 2.0f * line * 2.0f);
}

TEST_F(LabelFixture, FontFamilyChangeRemeasures)
{
    TextLabel *label = win->add<TextLabel>();
    place(label, 0, 0, 300, 30);
    win.layout();

    label->setText("The quick brown fox");
    label->draw(env.ctx);
    float roboto = label->getTextSize().x;

    label->setTextStyleProperties({.fontFamily = "Open Sans"});
    label->draw(env.ctx);
    EXPECT_NE(label->getTextSize().x, roboto);
}

static const Color4 UNDERLINED_TEXT_COLOR{1.0f, 0.0f, 0.0f, 1.0f};

TEST_F(LabelFixture, UnderlineSpansEachLineOfText)
{
    TextLabel *label = win->add<TextLabel>();
    place(label, 0, 0, 300, 80);
    win.layout();

    label->setText("short\na longer line");
    label->setTextStyleProperties({.textColor = UNDERLINED_TEXT_COLOR});
    label->draw(env.ctx);
    EXPECT_TRUE(visibleRectsOfColor(UNDERLINED_TEXT_COLOR).empty());

    label->setTextStyleProperties({.textUnderline = true});
    label->draw(env.ctx);
    const std::vector<InstanceData> underlines = visibleRectsOfColor(UNDERLINED_TEXT_COLOR);
    ASSERT_EQ(underlines.size(), 2u);
    EXPECT_FLOAT_EQ(std::max(underlines[0].scale.x, underlines[1].scale.x), label->getTextSize().x);
    EXPECT_NE(underlines[0].scale.x, underlines[1].scale.x);
    EXPECT_NE(underlines[0].translation.y, underlines[1].translation.y);

    label->setText("");
    label->draw(env.ctx);
    EXPECT_TRUE(visibleRectsOfColor(UNDERLINED_TEXT_COLOR).empty());
}

TEST_F(LabelFixture, UnderlineMovesWithItsLabel)
{
    TextLabel *label = win->add<TextLabel>();
    place(label, 0, 0, 200, 30);
    win.layout();
    label->setText("moved");
    label->setTextStyleProperties({.textColor = UNDERLINED_TEXT_COLOR, .textUnderline = true});
    label->draw(env.ctx);
    const vec2 before = visibleRectsOfColor(UNDERLINED_TEXT_COLOR).at(0).translation;

    place(label, 30, 50, 200, 30);
    win.layout();
    label->draw(env.ctx);
    const vec2 after = visibleRectsOfColor(UNDERLINED_TEXT_COLOR).at(0).translation;
    EXPECT_FLOAT_EQ(after.x - before.x, 30.0f);
    EXPECT_FLOAT_EQ(after.y - before.y, 50.0f);
}

TEST_F(LabelFixture, ThemeUnderlinesAButton)
{
    ASSERT_TRUE(Style::loadFromString(".link { text-color: #FF0000; text-underline: true; }"));
    TextButton *button = win->add<TextButton>();
    place(button, 0, 0, 200, 30);
    button->setText("open");
    win.layout();
    button->draw(env.ctx);
    EXPECT_TRUE(visibleRectsOfColor(UNDERLINED_TEXT_COLOR).empty());

    button->setClasses({"link"});
    win.layout();
    button->draw(env.ctx);
    EXPECT_EQ(visibleRectsOfColor(UNDERLINED_TEXT_COLOR).size(), 1u);

    Style::install(Style{});
}
